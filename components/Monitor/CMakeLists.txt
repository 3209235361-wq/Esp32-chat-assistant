idf_component_register(SRCS "Monitor.c"
        INCLUDE_DIRS "."
        REQUIRES "driver" "freertos" "check_err" "My_Can")
