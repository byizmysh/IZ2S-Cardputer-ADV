idf_component_register(SRCS "storage.c" INCLUDE_DIRS "include"
    PRIV_INCLUDE_DIRS "${PROJECT_DIR}/main"
    REQUIRES esp_partition mbedtls)
