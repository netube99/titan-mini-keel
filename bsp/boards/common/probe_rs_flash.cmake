# Optional probe-rs flash helper invoked by root CMakeLists.txt via keel_board_add_flash_target().
function(keel_board_add_flash_target TARGET_NAME)
    find_program(_probe_rs probe-rs HINTS "$ENV{HOME}/.cargo/bin")
    if(NOT _probe_rs)
        return()
    endif()
    add_custom_target(flash
        COMMAND "${_probe_rs}" download --chip R7KA8P1KF "$<TARGET_FILE:${TARGET_NAME}>"
        DEPENDS ${TARGET_NAME}
        USES_TERMINAL
        COMMENT "Flashing ${TARGET_NAME} to RA8P1 (R7KA8P1KF) via probe-rs"
    )
endfunction()
