/*********************************************************************************************************
**--------------File Info---------------------------------------------------------------------------------
** File name:           audio.h
** Descriptions:        Audio system for Tetris game
** Correlated files:    audio.c
**--------------------------------------------------------------------------------------------------------       
*********************************************************************************************************/

#ifndef __AUDIO_H
#define __AUDIO_H

#include <stdint.h>
#include <stdbool.h>

// Audio system
void Audio_Init(void);
void Audio_Update(void);

// Background music control
void Audio_StartMusic(void);
void Audio_StopMusic(void);

// Sound effects
void Audio_PlayMove(void);
void Audio_PlayRotate(void);
void Audio_PlayLineClear(void);
void Audio_PlayTetris(void);
void Audio_PlayHardDrop(void);
void Audio_PlayGameOver(void);
void Audio_PlayPowerup(void);
void Audio_PlayMalus(void);

#endif /* __AUDIO_H */
