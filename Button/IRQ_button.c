#include "../Main.h"
#include "LPC17xx.h"

#define DEBOUNCE_MS 80

extern volatile uint32_t tick;
volatile uint8_t g_key1_event = 0;
volatile uint8_t g_key2_event = 0;

static uint32_t last_key1_ms = 0;
static uint32_t last_key2_ms = 0;

void EINT0_IRQHandler (void)
{
    LPC_SC->EXTINT &= (1 << 0);
}

void EINT1_IRQHandler (void)
{
    // KEY1: start/pause toggle
    if ((tick - last_key1_ms) >= DEBOUNCE_MS) {
        last_key1_ms = tick;
        g_key1_event = 1;
    }
    LPC_SC->EXTINT &= (1 << 1);
}

void EINT2_IRQHandler (void)
{
    // KEY2: hard drop
    if ((tick - last_key2_ms) >= DEBOUNCE_MS) {
        last_key2_ms = tick;
        g_key2_event = 1;
    }
    LPC_SC->EXTINT &= (1 << 2);
}
