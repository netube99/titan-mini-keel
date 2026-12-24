keel_add_host_test(product_ssd1283_tests
    SRCS test_ssd1283.c
    DRIVERS ssd1283
)

keel_add_host_test(product_rt_scene_tests
    SRCS ${CMAKE_SOURCE_DIR}/targets/cm85_rt_npu/rt_scene.c
    LIBS m
)
target_compile_definitions(product_rt_scene_tests PRIVATE RT_SCENE_HOST)
