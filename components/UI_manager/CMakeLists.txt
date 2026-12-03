idf_component_register(SRCS "device_manager.c"
        INCLUDE_DIRS "."
        REQUIRES "LED_and_KEY" "Monitor" "Audio" "http_client" "My_Can")
