#ifndef TETRIS_HW_H
#define TETRIS_HW_H

#include <stdint.h>
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

void HW_LCD_Clear(uint16_t rgb565);
void HW_LCD_FillRect(int x, int y, int w, int h, uint16_t rgb565);
void HW_LCD_DrawRect(int x, int y, int w, int h, uint16_t rgb565);
void HW_LCD_DrawText(int x, int y, const char *text, uint16_t rgb565);

uint32_t HW_Millis(void);
uint32_t HW_RandSeed(void);

#ifdef __cplusplus
}
#endif

#endif // TETRIS_HW_H
