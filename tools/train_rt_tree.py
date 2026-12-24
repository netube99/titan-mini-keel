#!/usr/bin/env python3
"""Train the ice-tree 1-spp denoiser / 2x packer and emit the Ethos-U55 model.

The teacher and the noisy G-buffer come from the same C shader as the firmware
(targets/cm85_rt_npu/rt_scene.c). Vela compiles the INT8 network for U55-256,
Shared SRAM, COP1. IFM and OFM are placed in the scratch arena; the header
records those byte offsets.
"""

import os
import subprocess
import sys
from pathlib import Path

os.environ.setdefault("CUDA_VISIBLE_DEVICES", "")
os.environ.setdefault("TF_CPP_MIN_LOG_LEVEL", "2")

import numpy as np
import tensorflow as tf

ROOT = Path(__file__).resolve().parents[1]
SCENE = ROOT / "targets" / "cm85_rt_npu" / "rt_scene.c"
GEN = ROOT / "build" / "rt_tree_gen"
DATA = ROOT / "build" / "rt_tree_data"
WORK = ROOT / "build" / "rt_tree_train"
MODEL_H = ROOT / "targets" / "cm85_rt_npu" / "rt_npu_model.h"
QUANT_H = ROOT / "targets" / "cm85_rt_npu" / "rt_npu_quant.h"
PY = Path("/home/netube/.local/share/titan-mini-npu-venv/bin/python")
VELA = Path("/home/netube/.local/bin/vela")

ANGLES = 192
SEEDS = 4
SPP = 12
EPOCHS = 8
LOW = 65
HI = 130


def build_gen() -> None:
    GEN.parent.mkdir(parents=True, exist_ok=True)
    cmd = [
        "gcc", "-O2", "-std=c17", "-Wall", "-Wextra", "-Werror",
        "-DRT_SCENE_HOST", "-D_POSIX_C_SOURCE=200809L",
        f"-I{ROOT}", str(SCENE), "-lm", "-o", str(GEN),
    ]
    subprocess.check_call(cmd)


def generate() -> tuple[np.ndarray, np.ndarray]:
    DATA.mkdir(parents=True, exist_ok=True)
    in_path = DATA / "inputs_f32.bin"
    tg_path = DATA / "targets_f32.bin"
    expect_in = ANGLES * SEEDS * LOW * LOW * 6 * 4
    expect_tg = ANGLES * SEEDS * HI * HI * 3 * 4
    if not (in_path.is_file() and tg_path.is_file() and in_path.stat().st_size == expect_in
            and tg_path.stat().st_size == expect_tg):
        subprocess.check_call([str(GEN), "gen", str(DATA), str(ANGLES), str(SEEDS), str(SPP)])
    gbuf = np.fromfile(in_path, dtype=np.float32).reshape(-1, LOW, LOW, 6)
    rgb = np.fromfile(tg_path, dtype=np.float32).reshape(-1, HI, HI, 3)
    packed = rgb.reshape(-1, LOW, 2, LOW, 2, 3).transpose(0, 1, 3, 2, 4, 5).reshape(-1, LOW, LOW, 12)
    return gbuf, packed


def edge_loss(y_true: tf.Tensor, y_pred: tf.Tensor) -> tf.Tensor:
    err = tf.sqrt(tf.square(y_true - y_pred) + 1.0e-4)
    luma = 0.25 * y_true[..., 0::3] + 0.65 * y_true[..., 1::3] + 0.10 * y_true[..., 2::3]
    dx = tf.abs(luma[:, :, 1:, :] - luma[:, :, :-1, :])
    dy = tf.abs(luma[:, 1:, :, :] - luma[:, :-1, :, :])
    dx = tf.pad(dx, [[0, 0], [0, 0], [0, 1], [0, 0]])
    dy = tf.pad(dy, [[0, 0], [0, 1], [0, 0], [0, 0]])
    # luma above is per packed subpixel channel-group; broadcast over RGB by repeat.
    edge = tf.repeat(0.5 * (dx + dy), 3, axis=-1)
    weight = 1.0 + (6.0 * edge)
    return tf.reduce_mean(err * weight)


def build_model() -> tf.keras.Model:
    inp = tf.keras.Input((LOW, LOW, 6), name="gbuf")
    x = tf.keras.layers.Conv2D(32, 5, padding="same", activation="relu")(inp)
    for _ in range(3):
        x = tf.keras.layers.DepthwiseConv2D(5, padding="same", activation="relu")(x)
        x = tf.keras.layers.Conv2D(32, 1, padding="same", activation="relu")(x)
    x = tf.keras.layers.Conv2D(12, 3, padding="same")(x)
    return tf.keras.Model(inp, x)


def quantize(model: tf.keras.Model, samples: np.ndarray) -> bytes:
    def rep():
        for i in range(min(128, samples.shape[0])):
            yield [samples[i : i + 1].astype(np.float32)]
        lo = np.full((1, LOW, LOW, 6), -1.0, np.float32)
        hi = np.full((1, LOW, LOW, 6), 1.0, np.float32)
        yield [lo]
        yield [hi]

    conv = tf.lite.TFLiteConverter.from_keras_model(model)
    conv.optimizations = [tf.lite.Optimize.DEFAULT]
    conv.representative_dataset = rep
    conv.target_spec.supported_ops = [tf.lite.OpsSet.TFLITE_BUILTINS_INT8]
    conv.inference_input_type = tf.int8
    conv.inference_output_type = tf.int8
    return conv.convert()


def psnr(model_bytes: bytes, xs: np.ndarray, ys: np.ndarray) -> float:
    itp = tf.lite.Interpreter(model_content=model_bytes)
    itp.allocate_tensors()
    ind = itp.get_input_details()[0]
    oud = itp.get_output_details()[0]
    scale, zp = ind["quantization"]
    oscale, ozp = oud["quantization"]
    acc = 0.0
    n = min(24, xs.shape[0])
    for i in range(n):
        q = np.clip(np.round(xs[i] / scale) + zp, -128, 127).astype(np.int8)
        itp.set_tensor(ind["index"], q[None, ...])
        itp.invoke()
        out = itp.get_tensor(oud["index"]).astype(np.float32)
        pred = (out - ozp) * oscale
        err = pred[0] - ys[i]
        acc += float(np.mean(err * err))
    mse = acc / n
    if mse <= 1.0e-12:
        return 99.0
    return float(10.0 * np.log10(1.0 / mse))


def c_bytes(name: str, data: bytes) -> str:
    rows = []
    for i in range(0, len(data), 12):
        chunk = ", ".join(f"0x{b:02X}u" for b in data[i : i + 12])
        rows.append(f"    {chunk},")
    body = "\n".join(rows)
    return f"static const uint8_t {name}[{len(data)}] KEEL_ALIGNED(16) = {{\n{body}\n}};"


def emit(cms: bytes, weights: bytes, scratch: int, in_off: int, out_off: int, in_q, out_q) -> None:
    in_scale, in_zp = in_q
    out_scale, out_zp = out_q
    text = f"""#ifndef TARGETS_CM85_RT_NPU_RT_NPU_MODEL_H
#define TARGETS_CM85_RT_NPU_RT_NPU_MODEL_H

#include "core/types.h"

#include <stdint.h>

/* Auto-generated by tools/train_rt_tree.py via Vela 5.3.0 for Ethos-U55-256.
 * Memory mode Shared_Sram, COP1. IFM/OFM are offsets into the scratch arena.
 * Input:  [1, 65, 65, 6]  INT8 (noisy RGB + normal.xy + inv-depth)
 * Output: [1, 65, 65, 12] INT8 (2x2 sub-pixels x RGB -> 130x130)
 */
#define RT_NPU_CMS_SIZE {len(cms)}u
#define RT_NPU_WEIGHTS_SIZE {len(weights)}u
#define RT_NPU_SCRATCH_SIZE {scratch}u
#define RT_NPU_INPUT_OFFSET {in_off}u
#define RT_NPU_OUTPUT_OFFSET {out_off}u

{c_bytes("g_rt_npu_cms", cms)}

{c_bytes("g_rt_npu_weights", weights)}

#endif /* TARGETS_CM85_RT_NPU_RT_NPU_MODEL_H */
"""
    MODEL_H.write_text(text)
    QUANT_H.write_text(f"""#ifndef TARGETS_CM85_RT_NPU_RT_NPU_QUANT_H
#define TARGETS_CM85_RT_NPU_RT_NPU_QUANT_H

/* Affine from the INT8 TFLite tensors (tools/train_rt_tree.py).
 * int8 = round(x / scale) + zero_point.
 */
#define RT_Q_IN_SCALE ({in_scale:.8e}f)
#define RT_Q_IN_ZP ({int(in_zp)})
#define RT_Q_OUT_SCALE ({out_scale:.8e}f)
#define RT_Q_OUT_ZP ({int(out_zp)})

#endif /* TARGETS_CM85_RT_NPU_RT_NPU_QUANT_H */
""")


def vela_compile(tflite_path: Path) -> tuple[bytes, bytes, int, int, int]:
    out = WORK / "vela"
    out.mkdir(parents=True, exist_ok=True)
    cmd = [
        str(VELA), str(tflite_path),
        "--accelerator-config", "ethos-u55-256",
        "--system-config", "Ethos_U55_High_End_Embedded",
        "--memory-mode", "Shared_Sram",
        "--cop-format", "COP1",
        "--output-dir", str(out),
    ]
    proc = subprocess.run(cmd, check=True, text=True, capture_output=True)
    summary = proc.stdout + proc.stderr
    if "CPU operators = 0" not in summary:
        sys.stderr.write(summary)
        raise SystemExit("Vela left CPU operators; Ethos-U55 cannot run this graph")
    compiled = next(out.glob("*_vela.tflite"))
    from tensorflow.lite.python import schema_py_generated as schema

    model = schema.Model.GetRootAsModel(compiled.read_bytes(), 0)
    graph = model.Subgraphs(0)
    in_index = graph.Inputs(0)
    out_index = graph.Outputs(0)
    cms = b""
    weights = b""
    scratch = 0
    for i in range(graph.TensorsLength()):
        tensor = graph.Tensors(i)
        name = tensor.Name() or b""
        buf = model.Buffers(tensor.Buffer())
        raw = bytes(buf.DataAsNumpy()) if buf.DataLength() else b""
        if name == b"ethos_u_command_stream":
            cms = raw
        elif name == b"read_only":
            weights = raw
        elif name == b"scratch":
            scratch = int(tensor.Shape(0))
    meta = None
    for i in range(model.MetadataLength()):
        md = model.Metadata(i)
        if md.Name() == b"OfflineMemoryAllocation":
            buf = model.Buffers(md.Buffer())
            meta = np.frombuffer(bytes(buf.DataAsNumpy()), dtype=np.int32)
    if cms[:4] != b"COP1" or not weights or scratch <= 0 or meta is None:
        raise SystemExit("Vela tflite is missing COP1 command stream, weights, or arena metadata")
    offsets = meta[3 : 3 + graph.TensorsLength()]
    in_off = int(offsets[in_index])
    out_off = int(offsets[out_index])
    in_bytes = LOW * LOW * 6
    out_bytes = LOW * LOW * 12
    if in_off < 0 or out_off < 0:
        raise SystemExit(f"IFM/OFM were not placed in scratch (offsets {in_off}, {out_off})")
    if in_off + in_bytes > scratch or out_off + out_bytes > scratch:
        raise SystemExit("IFM/OFM do not fit in the scratch arena")
    # Overlap is legal: Vela reuses the IFM bytes for the OFM after the input is consumed.
    # Firmware copies the G-buffer in before invoke and reads the OFM back out after.
    print(summary)
    print(f"cms={len(cms)} weights={len(weights)} scratch={scratch} in@{in_off} out@{out_off}")
    return cms, weights, scratch, in_off, out_off


def main() -> None:
    build_gen()
    gbuf, packed = generate()
    print(f"dataset {gbuf.shape[0]}  gbuf mean {gbuf[..., :3].mean():.3f}  target mean {packed.mean():.3f}")
    # Hold out every 8th angle (all of its noise seeds) so the spin is unseen.
    per = SEEDS
    angle = np.arange(gbuf.shape[0]) // per
    val = (angle % 8) == 0
    x_train, y_train = gbuf[~val], packed[~val]
    x_val, y_val = gbuf[val], packed[val]

    model = build_model()
    model.compile(optimizer=tf.keras.optimizers.Adam(1.0e-3), loss=edge_loss)
    model.fit(x_train, y_train, validation_data=(x_val, y_val), epochs=EPOCHS, batch_size=16, verbose=2)

    WORK.mkdir(parents=True, exist_ok=True)
    blob = quantize(model, x_train)
    tflite_path = WORK / "tree_int8.tflite"
    tflite_path.write_bytes(blob)
    score = psnr(blob, x_val, y_val)
    print(f"int8 val PSNR {score:.2f} dB")
    if score < 18.0:
        raise SystemExit("denoiser PSNR is too low to ship")

    itp = tf.lite.Interpreter(model_content=blob)
    itp.allocate_tensors()
    in_q = itp.get_input_details()[0]["quantization"]
    out_q = itp.get_output_details()[0]["quantization"]
    print("input quant", in_q, "output quant", out_q)
    cms, weights, scratch, in_off, out_off = vela_compile(tflite_path)
    emit(cms, weights, scratch, in_off, out_off, in_q, out_q)
    print(f"wrote {MODEL_H}")


if __name__ == "__main__":
    main()
