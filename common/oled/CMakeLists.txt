set(app_src ssd1306.c)

idf_component_register(SRCS ${app_src}
                    INCLUDE_DIRS "."
                    REQUIRES driver)