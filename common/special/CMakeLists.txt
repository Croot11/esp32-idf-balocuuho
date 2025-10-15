set(app_src special.c)

idf_component_register(SRCS ${app_src}
                    INCLUDE_DIRS "."
                    REQUIRES )