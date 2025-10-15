set(app_src eg800k_vs2.c)

idf_component_register(SRCS ${app_src}
                    INCLUDE_DIRS "."
                    REQUIRES driver)