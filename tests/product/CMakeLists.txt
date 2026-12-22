keel_add_host_test(product_ipc_tests
    SRCS test_ipc_channel.c
    MIDDLEWARE ipc_channel
    LIBS pthread
)
