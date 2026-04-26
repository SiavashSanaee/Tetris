/*********************************************************************************************************
**--------------File Info---------------------------------------------------------------------------------
** File name:           audio.c
** Descriptions:        Audio system for Tetris game
** Correlated files:    audio.h
**--------------------------------------------------------------------------------------------------------       
*********************************************************************************************************/

#include "audio.h"
#include "LPC17xx.h"
#include "DAC/DAC.h"
#include "Timer/timer.h"

extern volatile uint32_t tick;

#define SIN_TABLE_SIZE 45

// Audio freq Timer2 MR0 values
static const uint16_t freqs[8] = {4240, 3779, 3367, 3175, 2834, 2525, 2249, 2120};

#define NOTE_C3 freqs[0]
#define NOTE_D3 freqs[1]
#define NOTE_E3 freqs[2]
#define NOTE_F3 freqs[3]
#define NOTE_G3 freqs[4]
#define NOTE_A3 freqs[5]
#define NOTE_B3 freqs[6]
#define NOTE_C4 freqs[7]

// One octave higher (higher pitch = smaller MR0)
#define NOTE_C5 (NOTE_C4 >> 1)
#define NOTE_D4 (NOTE_D3 >> 1)
#define NOTE_E4 (NOTE_E3 >> 1)
#define NOTE_F4 (NOTE_F3 >> 1)
#define NOTE_G4 (NOTE_G3 >> 1)
#define NOTE_A4 (NOTE_A3 >> 1)
#define NOTE_B4 (NOTE_B3 >> 1)
#define NOTE_D5 (NOTE_D4 >> 1)
#define NOTE_E5 (NOTE_E4 >> 1)
#define NOTE_F5 (NOTE_F4 >> 1)
#define NOTE_G5 (NOTE_G4 >> 1)
#define NOTE_A5 (NOTE_A4 >> 1)
#define NOTE_REST 0

// Sound effect types
typedef enum {
    SFX_NONE = 0,
    SFX_MOVE,
    SFX_ROTATE,
    SFX_LINE_CLEAR,
    SFX_TETRIS,
    SFX_HARD_DROP,
    SFX_GAME_OVER,
    SFX_POWERUP,
    SFX_MALUS
} SoundEffect;

// Music note structure
typedef struct {
    uint16_t mr0;          // Timer2 MR0 interval (pitch)
    uint16_t duration_ms;
} Note;

// Simplified Tetris theme 
static const Note tetris_theme[] = {
    // Retuned higher 
    {NOTE_E5, 400}, {NOTE_B4, 200}, {NOTE_C5, 200}, {NOTE_D5, 400},
    {NOTE_C5, 200}, {NOTE_B4, 200}, {NOTE_A4, 400}, {NOTE_A4, 200},
    {NOTE_C5, 200}, {NOTE_E5, 400}, {NOTE_D5, 200}, {NOTE_C5, 200},
    {NOTE_B4, 600}, {NOTE_C5, 200}, {NOTE_D5, 400}, {NOTE_E5, 400},
    {NOTE_C5, 400}, {NOTE_A4, 400}, {NOTE_A4, 400}, {NOTE_REST, 400},

    {NOTE_D5, 400}, {NOTE_F5, 200}, {NOTE_A5, 400}, {NOTE_G5, 200},
    {NOTE_F5, 200}, {NOTE_E5, 600}, {NOTE_C5, 200}, {NOTE_E5, 400},
    {NOTE_D5, 200}, {NOTE_C5, 200}, {NOTE_B4, 400}, {NOTE_B4, 200},
    {NOTE_C5, 200}, {NOTE_D5, 400}, {NOTE_E5, 400}, {NOTE_C5, 400},
    {NOTE_A4, 400}, {NOTE_A4, 400}, {NOTE_REST, 400}
};

#define THEME_LENGTH (sizeof(tetris_theme) / sizeof(Note))

// Audio state
static bool music_enabled = false;
static uint32_t music_index = 0;
static uint32_t music_note_end_ms = 0;

typedef struct {
    uint16_t mr0;
    uint16_t duration_ms;
} Tone;

static const Tone *active_sfx = 0;
static uint8_t sfx_step = 0;
static uint32_t sfx_step_end_ms = 0;

static uint16_t current_mr0 = NOTE_C4; // last programmed Timer2 MR0 (pitch)
static uint8_t sin_index = 0;

// Sine wave lookup table
static const uint16_t SinTable[45] = {
    410, 467, 523, 576, 627, 673, 714, 749, 778,
    799, 813, 819, 817, 807, 789, 764, 732, 694, 
    650, 602, 550, 495, 438, 381, 324, 270, 217,
    169, 125, 87,  55,  30,  12,  2,   0,   6,   
    20,  41,  70,  105, 146, 193, 243, 297, 353
};

// Program Timer2 MR0 to set the pitch (interrupt rate). Keep it running even during rests.
static void timer2_set_mr0(uint16_t mr0) {
    if (mr0 == NOTE_REST) return;           // keep last rate (so Audio_Update keeps running)
    if (mr0 == current_mr0) return;
    current_mr0 = mr0;
    LPC_TIM2->MR0 = mr0;
    // If TC already passed the new MR0, force a reset so we dont miss the match
    if (LPC_TIM2->TC >= mr0) {
        LPC_TIM2->TC = 0;
        LPC_TIM2->PC = 0;
    }
}

static uint16_t next_sine_sample(void) {
    uint16_t raw = SinTable[sin_index];
    sin_index++;
    if (sin_index >= SIN_TABLE_SIZE) sin_index = 0;

   
    int32_t v = (int32_t)raw + (512 - 410);     // DC center ≈ 512
    v = 512 + (((v - 512) * 3) / 4);           // 75% volume
    if (v < 0) v = 0;
    if (v > 1023) v = 1023;
    return (uint16_t)v;
}

static void start_sfx(const Tone *seq, uint32_t now_ms) {
    active_sfx = seq;
    sfx_step = 0;
    sfx_step_end_ms = now_ms + seq[0].duration_ms;
}

// Initialize audio system
void Audio_Init(void) {
    // DAC already initialized in main
    
    // Initialize Timer2 
    init_timer_SRI(2, NOTE_C4, 0b011);  // Interrupt on MR0 + Reset on MR0
    enable_timer(2);
    
    music_enabled = false;
    music_index = 0;
    music_note_end_ms = 0;
    active_sfx = 0;
    sfx_step = 0;
    sfx_step_end_ms = 0;
    current_mr0 = NOTE_C4;
    sin_index = 0;
}

// Start background music
void Audio_StartMusic(void) {
    uint32_t now_ms = tick;
    music_enabled = true;
    music_index = 0;
    music_note_end_ms = now_ms + tetris_theme[0].duration_ms;
    timer2_set_mr0(tetris_theme[0].mr0);
}

// Stop background music
void Audio_StopMusic(void) {
    music_enabled = false;
}

// Play sound effects
void Audio_PlayMove(void) {
    static const Tone seq[] = {{NOTE_C4, 25}, {NOTE_REST, 0}};
    start_sfx(seq, tick);
}

void Audio_PlayRotate(void) {
    static const Tone seq[] = {{NOTE_E3, 25}, {NOTE_REST, 0}};
    start_sfx(seq, tick);
}

void Audio_PlayLineClear(void) {
    static const Tone seq[] = {{NOTE_C4, 80}, {NOTE_E3, 80}, {NOTE_REST, 0}};
    start_sfx(seq, tick);
}

void Audio_PlayTetris(void) {
    static const Tone seq[] = {
        {NOTE_C4, 90}, {NOTE_E3, 90}, {NOTE_G3, 90}, {NOTE_C4, 140}, {NOTE_REST, 0}
    };
    start_sfx(seq, tick);
}

void Audio_PlayHardDrop(void) {
    static const Tone seq[] = {{NOTE_A3, 100}, {NOTE_REST, 0}};
    start_sfx(seq, tick);
}

void Audio_PlayGameOver(void) {
    static const Tone seq[] = {
        {NOTE_E3, 250}, {NOTE_D3, 250}, {NOTE_C3, 350}, {NOTE_REST, 0}
    };
    start_sfx(seq, tick);
}

void Audio_PlayPowerup(void) {
    static const Tone seq[] = {
        {NOTE_C3, 80}, {NOTE_E3, 80}, {NOTE_C4, 120}, {NOTE_REST, 0}
    };
    start_sfx(seq, tick);
}

void Audio_PlayMalus(void) {
    static const Tone seq[] = {
        {NOTE_A3, 60}, {NOTE_D3, 60}, {NOTE_A3, 60}, {NOTE_D3, 60}, {NOTE_A3, 60}, {NOTE_REST, 0}
    };
    start_sfx(seq, tick);
}

// Audio update function (called from Timer2 interrupt)
void Audio_Update(void) {
    uint32_t now_ms = tick;

    // Advance SFX (time-based and  independent of Timer2 rate)
    if (active_sfx) {
        while (now_ms >= sfx_step_end_ms) {
            sfx_step++;
            if (active_sfx[sfx_step].duration_ms == 0) {
                active_sfx = 0;
                break;
            }
            sfx_step_end_ms = now_ms + active_sfx[sfx_step].duration_ms;
        }
    }

    // Advance music only when no SFX is playing (SFX has priority)
    if (!active_sfx && music_enabled) {
        while (now_ms >= music_note_end_ms) {
            music_index = (music_index + 1) % THEME_LENGTH;
            music_note_end_ms = now_ms + tetris_theme[music_index].duration_ms;
        }
    }

    // Choose pitch (MR0) based on priority
    uint16_t mr0 = NOTE_REST;
    if (active_sfx) {
        mr0 = active_sfx[sfx_step].mr0;
    } else if (music_enabled) {
        mr0 = tetris_theme[music_index].mr0;
    }

    timer2_set_mr0(mr0);

    // Output next sine sample (or silence)
    uint16_t sample = 512;
    if (mr0 != NOTE_REST) {
        sample = next_sine_sample();
    }
    DAC_write(sample & 0x3FF);
}
