#ifndef TARGETS_CM85_RT_NPU_RT_NPU_QUANT_H
#define TARGETS_CM85_RT_NPU_RT_NPU_QUANT_H

/* Affine from the INT8 TFLite tensors (tools/train_rt_tree.py).
 * int8 = round(x / scale) + zero_point.
 */
#define RT_Q_IN_SCALE (7.84313772e-03f)
#define RT_Q_IN_ZP (-1)
#define RT_Q_OUT_SCALE (2.22360669e-03f)
#define RT_Q_OUT_ZP (-128)

#endif /* TARGETS_CM85_RT_NPU_RT_NPU_QUANT_H */
