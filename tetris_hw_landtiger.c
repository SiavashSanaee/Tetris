#include "tetris_hw.h"
#include "Main.h"
#include <string.h>

extern volatile uint32_t tick;

static inline int clamp_int(int v, int lo, int hi) {
    if (v < lo) return lo;
    if (v > hi) return hi;
    return v;
}

void HW_LCD_Clear(uint16_t rgb565) {
    LCD_Clear(rgb565);
}

void HW_LCD_FillRect(int x, int y, int w, int h, uint16_t rgb565) {
    if (w <= 0 || h <= 0) return;

    int x0 = clamp_int(x, 0, (int)MAX_X - 1);
    int y0 = clamp_int(y, 0, (int)MAX_Y - 1);
    int x1 = clamp_int(x + w - 1, 0, (int)MAX_X - 1);
    int y1 = clamp_int(y + h - 1, 0, (int)MAX_Y - 1);

    if (x0 == 0 && y0 == 0 && x1 == (int)MAX_X - 1 && y1 == (int)MAX_Y - 1) {
        LCD_Clear(rgb565);
        return;
    }

    LCD_FillRect((uint16_t)x0, (uint16_t)y0,
                 (uint16_t)(x1 - x0 + 1), (uint16_t)(y1 - y0 + 1),
                 rgb565);
}


void HW_LCD_DrawRect(int x, int y, int w, int h, uint16_t rgb565) {
    if (w <= 0 || h <= 0) return;

    int x0 = x;
    int y0 = y;
    int x1 = x + w;
    int y1 = y + h;

    LCD_DrawLine((uint16_t)x0, (uint16_t)y0, (uint16_t)x1, (uint16_t)y0, rgb565);
    LCD_DrawLine((uint16_t)x0, (uint16_t)y1, (uint16_t)x1, (uint16_t)y1, rgb565);
    LCD_DrawLine((uint16_t)x0, (uint16_t)y0, (uint16_t)x0, (uint16_t)y1, rgb565);
    LCD_DrawLine((uint16_t)x1, (uint16_t)y0, (uint16_t)x1, (uint16_t)y1, rgb565);
}

void HW_LCD_DrawText(int x, int y, const char *text, uint16_t rgb565) {
    if (!text) return;
    GUI_Text((uint16_t)x, (uint16_t)y, (uint8_t*)text, rgb565, Black);
}

uint32_t HW_Millis(void) {
    return tick;
}

uint32_t HW_RandSeed(void) {
    return tick ^ (tick << 16);
}
