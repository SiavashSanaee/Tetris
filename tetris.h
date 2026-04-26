#ifndef TETRIS_H
#define TETRIS_H

#include <stdint.h>
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    TIN_NONE   = 0,
    TIN_LEFT   = (1u << 0),
    TIN_RIGHT  = (1u << 1),
    TIN_UP     = (1u << 2),
    TIN_DOWN   = (1u << 3),
    TIN_KEY1   = (1u << 4),
    TIN_KEY2   = (1u << 5),
} TetrisInputMask;

void     Tetris_Init(void);
void     Tetris_ResetToInitialPaused(void);
void     Tetris_Update(uint32_t now_ms, uint32_t input_mask);
void     Tetris_RenderFull(void);

uint32_t Tetris_GetScore(void);
uint32_t Tetris_GetHighScore(void);
uint32_t Tetris_GetLinesCleared(void);
bool     Tetris_IsPaused(void);
bool     Tetris_IsGameOver(void);

#ifdef __cplusplus
}
#endif

#endif // TETRIS_H
