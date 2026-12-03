idf_component_register(SRCS "my_can.c"
        INCLUDE_DIRS "."
        REQUIRES "driver" "freertos" "check_err")
