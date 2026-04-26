#include "Main.h"
#include "tetris.h"
#include "tetris_hw.h"
#include "audio.h"

extern volatile uint8_t g_key1_event;
extern volatile uint8_t g_key2_event;

static uint32_t read_input_mask(void) {
    uint32_t m = 0;

    uint32_t j = LPC_GPIO1->FIOPIN;
    if ((j & (1u << 27)) == 0) m |= TIN_LEFT;
    if ((j & (1u << 28)) == 0) m |= TIN_RIGHT;
    if ((j & (1u << 29)) == 0) m |= TIN_UP;
    if ((j & (1u << 26)) == 0) m |= TIN_DOWN;

    if (g_key1_event) { m |= TIN_KEY1; g_key1_event = 0; }
    if (g_key2_event) { m |= TIN_KEY2; g_key2_event = 0; }

    return m;
}

int main(void) {

    LCD_Initialization();
    LCD_Clear(Black);

    joystick_init();
    BUTTON_init();

    init_timer_SRI(3, 3000, 0b011);
    enable_timer(3);

    ADC_init();
    DAC_init();
    Audio_Init();
    Tetris_Init();
    Audio_StartMusic();  // Start background music

    #define UPDATE_INTERVAL_MS 10u
    #define ADC_UPDATE_INTERVAL_MS 100u
    
    uint32_t last_update_ms = HW_Millis();
    uint32_t last_adc_ms = HW_Millis();

    while (1) {
        uint32_t now = HW_Millis();
        
        // Update ADC every 100ms
        if ((now - last_adc_ms) >= ADC_UPDATE_INTERVAL_MS) {
            last_adc_ms = now;
            ADC_start_conversion();
        }
        
        if ((now - last_update_ms) >= UPDATE_INTERVAL_MS) {
            last_update_ms = now;
            uint32_t in = read_input_mask();
            Tetris_Update(now, in);
        }
    }
}
