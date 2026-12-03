idf_component_register(SRCS "handle_cmd.c"
                        INCLUDE_DIRS "."
                        REQUIRES "Monitor" "LED_and_KEY" "UI_manager" "Audio" "http_client" "My_Can")
