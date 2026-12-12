#pragma once
#include "lcd.h"

enum { THEME_ORIGINAL, THEME_NIGHT_GREEN, THEME_COUNT };

/* Colores RGB565 antes de la inversión del panel. Conservar el contraste de
 * la selección, los avisos y los indicadores aun con un solo tono. */
static inline uint16_t theme_color(uint8_t theme, uint16_t c)
{
    if (theme != THEME_NIGHT_GREEN) return c;
    switch (c) {
    case C_BLACK: return C_BLACK;
    case RGB(10, 20, 40):
    case RGB(20, 20, 30):
    case RGB(30, 30, 40): return RGB(0, 20, 0);
    case RGB(40, 40, 40): return RGB(0, 36, 0);
    case RGB(0, 70, 140): return RGB(0, 60, 0); /* fila seleccionada */
    case C_DGRAY:
    case RGB(60, 60, 60): return RGB(0, 80, 0);
    case C_GRAY: return RGB(0, 136, 0);
    case C_GREEN: return RGB(0, 148, 0);
    case C_YELLOW:
    case C_ORANGE: return RGB(0, 184, 0);
    case C_RED: return RGB(0, 208, 0);
    default: return RGB(0, 168, 0);
    }
}
