#include "bsp/bsp_titan_mini.h"
#include "core/err.h"
#include "mcu_port.h"

#include <stddef.h>
#include <stdint.h>

keel_err_t bsp_npu_init(void)
{
    return ra8p1_npu_init();
}

keel_err_t bsp_npu_invoke(const void *cms_data, size_t cms_size, uint64_t *base_addrs,
                          const size_t *base_sizes, size_t num_tensors)
{
    return ra8p1_npu_invoke(cms_data, cms_size, base_addrs, base_sizes, num_tensors);
}
