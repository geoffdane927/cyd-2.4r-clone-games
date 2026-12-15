idf_component_register(
    SRCS "main.c" "game.cpp"
    INCLUDE_DIRS "."
    REQUIRES arduino bluepad32 bluepad32_arduino btstack tft_espi_component xpt2046_component
)
