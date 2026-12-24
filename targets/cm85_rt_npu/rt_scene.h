#ifndef TARGETS_CM85_RT_NPU_RT_SCENE_H
#define TARGETS_CM85_RT_NPU_RT_SCENE_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C"
{
#endif

#define RT_LOW_W 65u
#define RT_LOW_H 65u
#define RT_OUT_W 130u
#define RT_OUT_H 130u
#define RT_GBUF_CHANNELS 6u
#define RT_GBUF_SIZE ((size_t)RT_LOW_W * (size_t)RT_LOW_H * (size_t)RT_GBUF_CHANNELS)

/**
 * @brief Render one 65x65 1-spp frame of the ice-rink Christmas tree.
 *
 * The camera is fixed. `time_s` spins the tree about Y. Per-pixel INT8 layout
 * (one affine, see rt_npu_quant.h), NHWC:
 *   [0..2] tone-mapped RGB, [3] normal.x, [4] normal.y, [5] inv-depth.
 */
void rt_scene_render_1spp(int8_t *gbuf_out, float time_s, uint32_t frame_idx);

#ifdef RT_SCENE_HOST
/** @brief Physical G-buffer floats, same 6 channels as the INT8 frame, before quantization. */
void rt_scene_render_gbuf_f32(float *gbuf_out, float time_s, uint32_t frame_idx);

/** @brief Tone-mapped RGB float, row-major, size RT_OUT_W * RT_OUT_H * 3. */
void rt_scene_render_target_f32(float *rgb_out, float time_s, int spp);
#endif

#ifdef __cplusplus
}
#endif

#endif /* TARGETS_CM85_RT_NPU_RT_SCENE_H */
