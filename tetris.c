#include "tetris.h"
#include "tetris_hw.h"
#include "audio.h"
#include <string.h>

// --- Config -----
#define FIELD_W 10
#define FIELD_H 20

// Visual layout
#define BLOCK_PX 10
#define FIELD_X0 10
#define FIELD_Y0 10

#define INFO_X0 130
#define INFO_Y0 10

// Timing - Speed now controlled by ADC (1-5 squares/second)
// ADC value from potentiometer
extern unsigned short AD_current;  // 0-4095 from ADC

// Input debounce
#define EDGE_DEBOUNCE_MS 80u


#define RENDER_MIN_FRAME_MS 50u

// Colors (RGB565)
#define C_BLACK 0x0000
#define C_WHITE 0xFFFF
#define C_GRAY  0x8410
#define C_RED   0xF800
#define C_GREEN 0x07E0
#define C_BLUE  0x001F
#define C_YELLOW 0xFFE0
#define C_CYAN   0x07FF
#define C_MAGENTA 0xF81F
#define C_ORANGE 0xFD20
#define C_GOLD   0xFFFF  // Powerup: Clear Half (WHITE to make it very visible)
#define C_PURPLE 0xF81F  // Powerup: Slowdown (bright purple)

// Powerup types (stored in grid as values 8 and 9)
#define POWERUP_NONE 0
#define POWERUP_CLEAR_HALF 8
#define POWERUP_SLOWDOWN 9

static const uint16_t kPieceColor[10] = {
    C_BLACK,   // 0: empty (not used)
    C_CYAN,    // 1: I
    C_YELLOW,  // 2: O
    C_MAGENTA, // 3: T
    C_BLUE,    // 4: J
    C_ORANGE,  // 5: L
    C_GREEN,   // 6: S
    C_RED,     // 7: Z
    C_GOLD,    // 8: Powerup Clear Half
    C_PURPLE   // 9: Powerup Slowdown
};

// Shapes
const int8_t tetrominocad_shape[7][4][4][2] = {
    
    {
        {{0,1},{1,1},{2,1},{3,1}}, 
        {{2,0},{2,1},{2,2},{2,3}},
        {{0,2},{1,2},{2,2},{3,2}},
        {{1,0},{1,1},{1,2},{1,3}}
    },
    // O (yellow)
    {
        {{1,0},{2,0},{1,1},{2,1}},
        {{1,0},{2,0},{1,1},{2,1}},
        {{1,0},{2,0},{1,1},{2,1}},
        {{1,0},{2,0},{1,1},{2,1}}
    },
    // T (magenta)
    {
        {{1,0},{0,1},{1,1},{2,1}},
        {{1,0},{1,1},{2,1},{1,2}},
        {{0,1},{1,1},{2,1},{1,2}},
        {{1,0},{0,1},{1,1},{1,2}}
    },
    // J (blue)
    {
        {{0,0},{0,1},{1,1},{2,1}},
        {{1,0},{2,0},{1,1},{1,2}},
        {{0,1},{1,1},{2,1},{2,2}},
        {{1,0},{1,1},{0,2},{1,2}}
    },
    // L (orange)
    {
        {{2,0},{0,1},{1,1},{2,1}},
        {{1,0},{1,1},{1,2},{2,2}},
        {{0,1},{1,1},{2,1},{0,2}},
        {{0,0},{1,0},{1,1},{1,2}}
    },
    // S (green)
    {
        {{1,0},{2,0},{0,1},{1,1}},
        {{1,0},{1,1},{2,1},{2,2}},
        {{1,1},{2,1},{0,2},{1,2}},
        {{0,0},{0,1},{1,1},{1,2}}
    },
    // Z (red)
    {
        {{0,0},{1,0},{1,1},{2,1}},
        {{2,0},{1,1},{2,1},{1,2}},
        {{0,1},{1,1},{1,2},{2,2}},
        {{1,0},{0,1},{1,1},{0,2}}
    }
};

//Game state
typedef struct {
    uint8_t type;      
    uint8_t rot;      
    int8_t  x;   // top-left of 4x4 local grid in field coords
    int8_t  y;
} Piece;

static uint8_t grid[FIELD_H][FIELD_W]; // 0 empty, else 1..7 piece id
static Piece cur;
static bool paused = true;
static bool game_over = false;
static bool started = false; // false in initial/reset state

static uint32_t score = 0;
static uint32_t highscore = 0;
static uint32_t lines_cleared = 0;
static uint32_t lines_since_last_malus = 0;   // Track for malus (every 10 lines)
static uint32_t lines_since_last_powerup = 0; // Track for powerups (every 5 lines)

// Slowdown powerup state
static bool     slowdown_active = false;
static uint32_t slowdown_end_time = 0;
static uint32_t saved_speed_before_slowdown = 0;  // ADC value backup

static uint32_t next_fall_ms = 0;

// edge detection
static uint32_t prev_input = 0;
static uint32_t last_key1_edge_ms = 0;
static uint32_t last_key2_edge_ms = 0;

// render control
static uint8_t  dirty = 1;
static uint32_t last_render_ms = 0;
static uint32_t last_piece_render_ms = 0;
static uint8_t  border_drawn = 0;

// info panel caching
static uint8_t  info_title_drawn = 0;
static uint32_t disp_score = 0xFFFFFFFFu;
static uint32_t disp_high  = 0xFFFFFFFFu;
static uint32_t disp_lines = 0xFFFFFFFFu;
static uint8_t  disp_mode  = 0xFF;

// PRNG
static uint32_t rng_state = 0x12345678u;
static uint32_t rng_u32(void) {
    uint32_t x = rng_state;
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    rng_state = x ? x : 0xA5A5A5A5u;
    return rng_state;
}

// Decimal formatter
static char* u32_to_dec(uint32_t v, char *out) {
    char tmp[10];
    int i = 0;
    if (v == 0) {
        *out++ = '0';
        *out = '\0';
        return out;
    }
    while (v > 0 && i < (int)sizeof(tmp)) {
        tmp[i++] = (char)('0' + (v % 10u));
        v /= 10u;
    }
    while (i-- > 0) {
        *out++ = tmp[i];
    }
    *out = '\0';
    return out;
}

static inline void request_render(void) { dirty = 1; }

static inline void maybe_render(uint32_t now_ms) {
    if (dirty && (uint32_t)(now_ms - last_render_ms) >= RENDER_MIN_FRAME_MS) {
        Tetris_RenderFull();
        dirty = 0;
        last_render_ms = now_ms;
    }
}

// Get fall time in milliseconds based on ADC value
// ADC 0V (value 0)  1 square/second (1000ms)
// ADC max (value 4095) 5 squares/second (200ms)
// Slowdown powerup overrides to 1 sq/sec for 15 seconds
static uint32_t get_fall_ms_from_adc(void) {
    // If slowdown is active, force 1 sq/sec
    if (slowdown_active) {
        return 1000;
    }
    
    // Map ADC value (0-4095) to speed (1-5 squares/sec)
    // Speed = 1 + (ADC_value * 4) / 4095
    // Fall_ms = 1000 / Speed
    uint32_t adc = AD_current;
    if (adc > 4095) adc = 4095;
    
    // Calculate speed: 1 to 5
    // speed_x10 = 10 + (adc * 40) / 4095  (using fixed point for precision)
    uint32_t speed_x10 = 10 + (adc * 40) / 4095;  // 10-50 representing 1.0-5.0
    
    // fall_ms = 10000 / speed_x10
    uint32_t fall_ms = 10000 / speed_x10;
    
    // Clamp to reasonable range
    if (fall_ms > 1000) fall_ms = 1000;  // Min speed: 1 sq/sec
    if (fall_ms < 200) fall_ms = 200;     // Max speed: 5 sq/sec
    
    return fall_ms;
}

//Helpers 
static inline bool cell_in_bounds(int x, int y) {
    return (x >= 0 && x < FIELD_W && y >= 0 && y < FIELD_H);
}

static bool piece_collides(const Piece *p) {
    for (int b = 0; b < 4; b++) {
        int gx = p->x + tetrominocad_shape[p->type][p->rot][b][0];
        int gy = p->y + tetrominocad_shape[p->type][p->rot][b][1];
        if (gx < 0 || gx >= FIELD_W || gy < 0 || gy >= FIELD_H) return true;
        if (grid[gy][gx] != 0) return true;
    }
    return false;
}

// Spawn powerup in random occupied cell (Spec 2: every 5 cleared lines)
// Activate Clear Half powerup (clears bottom half of lines)
static void activate_clear_half_powerup(void) {
    // Count lines with blocks
    int lines_with_blocks = 0;
    for (int y = 0; y < FIELD_H; y++) {
        bool has_blocks = false;
        for (int x = 0; x < FIELD_W; x++) {
            if (grid[y][x] != 0) {
                has_blocks = true;
                break;
            }
        }
        if (has_blocks) lines_with_blocks++;
    }
    
    // Calculate bottom half
    int lines_to_clear = lines_with_blocks / 2;
    
    if (lines_to_clear == 0) {
        // No lines to clear, no points awarded
        return;
    }
    
    // Clear bottom half from bottom up
    int cleared_count = 0;
    for (int y = FIELD_H - 1; y >= 0 && cleared_count < lines_to_clear; y--) {
        // Check if this line has blocks
        bool has_blocks = false;
        for (int x = 0; x < FIELD_W; x++) {
            if (grid[y][x] != 0) {
                has_blocks = true;
                break;
            }
        }
        
        if (has_blocks) {
            // Clear this line
            memset(grid[y], 0, FIELD_W);
            cleared_count++;
        }
    }
    
    // Shift down remaining blocks (gravity) - compact grid by removing empty rows
    // Repeat until no changes (all blocks have fallen)
    bool changed = true;
    while (changed) {
        changed = false;
        for (int y = FIELD_H - 1; y > 0; y--) {
            // Check if current row is empty and row above has blocks
            bool current_empty = true;
            bool above_has_blocks = false;
            
            for (int x = 0; x < FIELD_W; x++) {
                if (grid[y][x] != 0) current_empty = false;
                if (grid[y-1][x] != 0) above_has_blocks = true;
            }
            
            // If current is empty and above has blocks, swap them
            if (current_empty && above_has_blocks) {
                memcpy(grid[y], grid[y - 1], FIELD_W);
                memset(grid[y - 1], 0, FIELD_W);
                changed = true;
            }
        }
    }
    
    // Award points in groups of 4
    uint32_t points = 0;
    int full_groups = lines_to_clear / 4;
    int remainder = lines_to_clear % 4;
    
    // Each full group of 4 awards the usual "Tetris" points 
    points += (uint32_t)full_groups * 600u;
    
    // Remainder awards normal line clear points
    if (remainder > 0) {
        points += 100u * (uint32_t)remainder;
    }
    
    score += points;
    request_render();
}

// Activate Slowdown powerup (slows to 1 sq/sec for 15 seconds)
static void activate_slowdown_powerup(uint32_t now_ms) {
    // If slowdown is already active, reset the timer
    if (slowdown_active) {
        slowdown_end_time = now_ms + 15000;  // Reset to 15 seconds
        request_render();
        return;
    }
    
    // Calculate what the speed would be without slowdown active
    bool saved_slowdown = slowdown_active;
    slowdown_active = false;  // Temporarily disable to get real speed
    uint32_t current_fall_ms = get_fall_ms_from_adc();
    slowdown_active = saved_slowdown;  // Restore
    
    // Only activate if speed > 1 sq/sec (< 1000ms)
    if (current_fall_ms >= 1000) {
        // Already at minimum speed, powerup has no effect
        return;
    }
    
    // Activate slowdown
    slowdown_active = true;
    slowdown_end_time = now_ms + 15000;  // 15 seconds
    saved_speed_before_slowdown = AD_current;  // Save current ADC value
    
    request_render();
}

// Spawn powerup in random occupied cell (Spec 2: every 5 cleared lines)
static void spawn_powerup(void) {
    // First pass: count occupied cells (non-empty, non-powerup)
    int count = 0;
    for (int y = 0; y < FIELD_H; y++) {
        for (int x = 0; x < FIELD_W; x++) {
            uint8_t v = grid[y][x];
            // Only count normal blocks (1-7), not empty or existing powerups
            if (v >= 1 && v <= 7) {
                count++;
            }
        }
    }
    
    // If no occupied cells, cant spawn powerup
    if (count == 0) return;
    
    // Choose a random index
    int target_idx = rng_u32() % count;
    
    // Second pass: find the target cell
    int current_idx = 0;
    for (int y = 0; y < FIELD_H; y++) {
        for (int x = 0; x < FIELD_W; x++) {
            uint8_t v = grid[y][x];
            if (v >= 1 && v <= 7) {
                if (current_idx == target_idx) {
                    // Found our target cell
                    // Randomly choose powerup type   50/50
                    uint8_t powerup_type = (rng_u32() % 2 == 0) ? POWERUP_CLEAR_HALF : POWERUP_SLOWDOWN;
                    grid[y][x] = powerup_type;
                    request_render();
                    return;
                }
                current_idx++;
            }
        }
    }
}

// Generate and insert malus line at bottom (Spec 3: every 10 cleared lines)
static void spawn_malus_line(void) {
    // Shift entire grid up by 1 row
    for (int y = 0; y < FIELD_H - 1; y++) {
        memcpy(grid[y], grid[y + 1], FIELD_W);
    }
    
    // Generate random line with 7 blocks and 3 holes
    // Create array of positions and shuffle
    uint8_t positions[FIELD_W];
    for (int i = 0; i < FIELD_W; i++) {
        positions[i] = (uint8_t)i;
    }
    
    // Fisher-Yates shuffle
    for (int i = FIELD_W - 1; i > 0; i--) {
        int j = rng_u32() % (i + 1);
        uint8_t temp = positions[i];
        positions[i] = positions[j];
        positions[j] = temp;
    }
    
    // Clear the bottom line first
    memset(grid[FIELD_H - 1], 0, FIELD_W);
    
    // Place 7 random blocks (first 7 positions from shuffled array)
    for (int i = 0; i < 7; i++) {
        int x = positions[i];
        // Use random piece color (1-7)
        grid[FIELD_H - 1][x] = (uint8_t)((rng_u32() % 7) + 1);
    }
    // Remaining 3 positions stay empty (holes)
    
    // Check if top row has blocks (game over condition)
    for (int x = 0; x < FIELD_W; x++) {
        if (grid[0][x] != 0) {
            game_over = true;
            break;
        }
    }
    
    request_render();
}

static void lock_piece(void) {
    // Place current piece into grid
    for (int b = 0; b < 4; b++) {
        int gx = cur.x + tetrominocad_shape[cur.type][cur.rot][b][0];
        int gy = cur.y + tetrominocad_shape[cur.type][cur.rot][b][1];
        if (cell_in_bounds(gx, gy)) {
            grid[gy][gx] = (uint8_t)(cur.type + 1);
        }
    }

    score += 10;

    // Clear lines and detect powerups
    int cleared_now = 0;
    bool clear_half_collected = false;
    bool slowdown_collected = false;
    uint32_t now_ms = HW_Millis();
    
    for (int y = FIELD_H - 1; y >= 0; y--) {
        bool full = true;
        for (int x = 0; x < FIELD_W; x++) {
            if (grid[y][x] == 0) { full = false; break; }
        }
        if (full) {
            // Check for powerups in this line before clearing
            for (int x = 0; x < FIELD_W; x++) {
                if (grid[y][x] == POWERUP_CLEAR_HALF) {
                    clear_half_collected = true;
                } else if (grid[y][x] == POWERUP_SLOWDOWN) {
                    slowdown_collected = true;
                }
            }
            
            cleared_now++;
            for (int yy = y; yy > 0; yy--) {
                memcpy(grid[yy], grid[yy - 1], FIELD_W);
            }
            memset(grid[0], 0, FIELD_W);
            y++;
        }
    }

    if (cleared_now > 0) {
        lines_cleared += (uint32_t)cleared_now;
        lines_since_last_malus += (uint32_t)cleared_now;
        lines_since_last_powerup += (uint32_t)cleared_now;
        
        // Audio feedback for line clearing
        if (cleared_now == 4) {
            score += 600;
            Audio_PlayTetris();  // Special sound for Tetris
        } else {
            score += 100u * (uint32_t)cleared_now;
            Audio_PlayLineClear();  // Normal line clear sound
        }
        
        // Spec 2: Spawn powerup every 5 cleared lines
        while (lines_since_last_powerup >= 5) {
            lines_since_last_powerup -= 5;
            spawn_powerup();
        }
        
        // Spec 3: Spawn malus line every 10 cleared lines
        // Use while loop in case multiple maluses should spawn (eg 20+ lines)
        while (lines_since_last_malus >= 10) {
            lines_since_last_malus -= 10;
            spawn_malus_line();
            Audio_PlayMalus();  // Warning sound for malus
            // Stop spawning if game over from previous malus
            if (game_over) break;
        }
    }
    
    // Activate collected powerups AFTER clearing and spawning
    if (clear_half_collected) {
        activate_clear_half_powerup();
        Audio_PlayPowerup();  // Powerup collected sound
    }
    if (slowdown_collected) {
        activate_slowdown_powerup(now_ms);
        Audio_PlayPowerup();  // Powerup collected sound
    }

    request_render();

}

static void spawn_piece(void) {
    cur.type = (uint8_t)(rng_u32() % 7u);
    cur.rot  = (uint8_t)(rng_u32() % 4u);

    cur.x = 3;
    cur.y = 0;

    if (piece_collides(&cur)) {
        game_over = true;
    }
}

static void start_new_game(void) {
    memset(grid, 0, sizeof(grid));
    score = 0;
    lines_cleared = 0;
    lines_since_last_malus = 0;   // Reset malus counter
    lines_since_last_powerup = 0; // Reset powerup counter
    slowdown_active = false;       // Deactivate slowdown
    slowdown_end_time = 0;
    game_over = false;
    paused = false;
    started = true;

    spawn_piece();

    uint32_t now = HW_Millis();
    next_fall_ms = now + get_fall_ms_from_adc();
    info_title_drawn = 0;
    disp_score = disp_high = disp_lines = 0xFFFFFFFFu;
    disp_mode = 0xFF;
    border_drawn = 0;
    request_render();
}

static void back_to_initial_paused_keep_hs(void) {
    paused = true;
    game_over = false;
    started = false;
    score = 0;
    lines_cleared = 0;
    lines_since_last_malus = 0;   // Reset malus counter
    lines_since_last_powerup = 0; // Reset powerup counter
    slowdown_active = false;       // Deactivate slowdown
    slowdown_end_time = 0;
    memset(grid, 0, sizeof(grid));
    spawn_piece(); 
    info_title_drawn = 0;
    disp_score = disp_high = disp_lines = 0xFFFFFFFFu;
    disp_mode = 0xFF;
    border_drawn = 0;
    request_render();
}

//Rendering 
static void draw_cell(int gx, int gy, uint16_t color) {
    int px = FIELD_X0 + gx * BLOCK_PX;
    int py = FIELD_Y0 + gy * BLOCK_PX;
    HW_LCD_FillRect(px, py, BLOCK_PX-1, BLOCK_PX-1, color);
}

static void draw_field_border(void) {
    HW_LCD_DrawRect(FIELD_X0 - 1, FIELD_Y0 - 1, FIELD_W * BLOCK_PX + 1, FIELD_H * BLOCK_PX + 1, C_WHITE);
}

static inline void ensure_field_border(void) {
    if (!border_drawn) {
        draw_field_border();
        border_drawn = 1;
    }
}


static void render_piece_delta_throttled(const Piece *oldp, const Piece *newp, uint32_t now_ms) {
    if ((now_ms - last_piece_render_ms) < 16u) {
        return;
    }
    last_piece_render_ms = now_ms;
    
    ensure_field_border();

    if (oldp) {
        for (int b = 0; b < 4; b++) {
            int gx = oldp->x + tetrominocad_shape[oldp->type][oldp->rot][b][0];
            int gy = oldp->y + tetrominocad_shape[oldp->type][oldp->rot][b][1];
            if (!cell_in_bounds(gx, gy)) continue;
            uint8_t v = grid[gy][gx];
            uint16_t c = (v == 0) ? C_BLACK : kPieceColor[v];
            draw_cell(gx, gy, c);
        }
    }

    if (newp && !game_over) {
        uint16_t c = kPieceColor[newp->type + 1];  // +1 because pieces are 1-7 in array
        for (int b = 0; b < 4; b++) {
            int gx = newp->x + tetrominocad_shape[newp->type][newp->rot][b][0];
            int gy = newp->y + tetrominocad_shape[newp->type][newp->rot][b][1];
            if (cell_in_bounds(gx, gy)) draw_cell(gx, gy, c);
        }
    }
}

static void render_grid_only(void) {
    for (int y = 0; y < FIELD_H; y++) {
        for (int x = 0; x < FIELD_W; x++) {
            uint8_t v = grid[y][x];
            uint16_t c = (v == 0) ? C_BLACK : kPieceColor[v];
            draw_cell(x, y, c);
        }
    }
}

static void render_piece_overlay(void) {
    if (game_over) return;

    uint16_t c = kPieceColor[cur.type + 1];  // +1 because pieces are 1-7 in array
    for (int b = 0; b < 4; b++) {
        int gx = cur.x + tetrominocad_shape[cur.type][cur.rot][b][0];
        int gy = cur.y + tetrominocad_shape[cur.type][cur.rot][b][1];
        if (cell_in_bounds(gx, gy)) draw_cell(gx, gy, c);
    }
}

static void clear_info_rect(int x, int y, int w, int h) {
    HW_LCD_FillRect(x, y, w, h, C_BLACK);
}

static void draw_info_value_line(int y, const char *label, uint32_t value) {
    char buf[32];
    char *p = buf;
    while (*label) *p++ = *label++;
    *p++ = ' ';
    u32_to_dec(value, p);

    clear_info_rect(INFO_X0, y, 190, 16);
    HW_LCD_DrawText(INFO_X0, y, buf, C_WHITE);
}

static void render_info_panel(void) {
    if (!info_title_drawn) {
        clear_info_rect(INFO_X0, INFO_Y0 + 0, 190, 16);
        HW_LCD_DrawText(INFO_X0, INFO_Y0 + 0, "TETRIS", C_WHITE);
        info_title_drawn = 1;
    }

    if (score != disp_score) {
        draw_info_value_line(INFO_Y0 + 20, "Score:", score);
        disp_score = score;
    }
    if (highscore != disp_high) {
        draw_info_value_line(INFO_Y0 + 40, "High:", highscore);
        disp_high = highscore;
    }
    if (lines_cleared != disp_lines) {
        draw_info_value_line(INFO_Y0 + 60, "Lines:", lines_cleared);
        disp_lines = lines_cleared;
    }

    uint8_t mode = game_over ? 2u : (paused ? 1u : 0u);
    if (mode != disp_mode) {
        clear_info_rect(INFO_X0, INFO_Y0 + 100, 190, 90);

        if (game_over) {
            HW_LCD_DrawText(INFO_X0, INFO_Y0 + 100, "GAME OVER", C_RED);
            HW_LCD_DrawText(INFO_X0, INFO_Y0 + 120, "Press KEY1", C_WHITE);
        } else if (paused) {
            HW_LCD_DrawText(INFO_X0, INFO_Y0 + 100, "PAUSED", C_YELLOW);
            HW_LCD_DrawText(INFO_X0, INFO_Y0 + 120, "Press KEY1", C_WHITE);
        } else {
            HW_LCD_DrawText(INFO_X0, INFO_Y0 + 100, "PLAYING", C_GREEN);
            HW_LCD_DrawText(INFO_X0, INFO_Y0 + 120, "JOY: L/R/U", C_WHITE);
            HW_LCD_DrawText(INFO_X0, INFO_Y0 + 140, "Hold DOWN: soft", C_WHITE);
            HW_LCD_DrawText(INFO_X0, INFO_Y0 + 160, "KEY2: hard drop", C_WHITE);
        }
        disp_mode = mode;
    }
}

void Tetris_RenderFull(void) {
    draw_field_border();
    border_drawn = 1;
    render_grid_only();
    render_piece_overlay();
    render_info_panel();
}

//----- Public API --------
void Tetris_Init(void) {
    rng_state = HW_RandSeed();
    if (rng_state == 0) rng_state = 0x12345678u;

    memset(grid, 0, sizeof(grid));
    score = 0;
    lines_cleared = 0;
    lines_since_last_malus = 0;   // Initialize malus counter
    lines_since_last_powerup = 0; // Initialize powerup counter
    slowdown_active = false;       // Initialize slowdown state
    slowdown_end_time = 0;
    paused = true;
    game_over = false;
    started = false;

    spawn_piece();

    prev_input = 0;
    last_key1_edge_ms = 0;
    last_key2_edge_ms = 0;

    next_fall_ms = HW_Millis() + get_fall_ms_from_adc();

    info_title_drawn = 0;
    disp_score = disp_high = disp_lines = 0xFFFFFFFFu;
    disp_mode = 0xFF;
    dirty = 1;
    last_render_ms = 0;
    border_drawn = 0;
    Tetris_RenderFull();
    dirty = 0;
    last_render_ms = HW_Millis();
}

void Tetris_ResetToInitialPaused(void) {
    back_to_initial_paused_keep_hs();
}

uint32_t Tetris_GetScore(void) { return score; }
uint32_t Tetris_GetHighScore(void) { return highscore; }
uint32_t Tetris_GetLinesCleared(void) { return lines_cleared; }
bool     Tetris_IsPaused(void) { return paused; }
bool     Tetris_IsGameOver(void) { return game_over; }

static void try_move(int dx, int dy, uint32_t now_ms) {
    Piece old = cur;
    Piece p = cur;
    p.x = (int8_t)(p.x + dx);
    p.y = (int8_t)(p.y + dy);
    if (!piece_collides(&p)) {
        cur = p;
        render_piece_delta_throttled(&old, &cur, now_ms);
        // Play move sound only for horizontal movement
        if (dx != 0) {
            Audio_PlayMove();
        }
    } else if (dy == 1 && dx == 0) {
        lock_piece();
        spawn_piece();
        if (game_over) {
            if (score > highscore) highscore = score;
            Audio_PlayGameOver();  // Game over sound
            back_to_initial_paused_keep_hs();
        }
    }
}

static void try_rotate(uint32_t now_ms) {
    Piece old = cur;
    Piece p = cur;
    p.rot = (uint8_t)((p.rot + 1u) & 3u);

    if (!piece_collides(&p)) { 
        cur = p; 
        render_piece_delta_throttled(&old, &cur, now_ms); 
        Audio_PlayRotate();  // Rotation sound
        return; 
    }
    Piece k = p;
    k.x = (int8_t)(k.x - 1);
    if (!piece_collides(&k)) { 
        cur = k; 
        render_piece_delta_throttled(&old, &cur, now_ms); 
        Audio_PlayRotate();  // Rotation sound
        return; 
    }
    k = p;
    k.x = (int8_t)(k.x + 1);
    if (!piece_collides(&k)) { 
        cur = k; 
        render_piece_delta_throttled(&old, &cur, now_ms); 
        Audio_PlayRotate();  // Rotation sound
        return; 
    }
}

static void do_hard_drop(uint32_t now_ms) {
    Piece old = cur;
    Piece p = cur;
    while (1) {
        p.y = (int8_t)(p.y + 1);
        if (piece_collides(&p)) break;
        cur = p;
    }
    render_piece_delta_throttled(&old, &cur, now_ms);
    Audio_PlayHardDrop();  // Hard drop sound
    try_move(0, 1, now_ms);
}

void Tetris_Update(uint32_t now_ms, uint32_t input_mask) {
    // Check slowdown timer expiration
    if (slowdown_active && now_ms >= slowdown_end_time) {
        slowdown_active = false;
        // Speed returns to normal automatically via get_fall_ms_from_adc()
        request_render();
    }
    
    uint32_t rising = (input_mask) & (~prev_input);

    bool key1_rise = (rising & TIN_KEY1) != 0;
    bool key2_rise = (rising & TIN_KEY2) != 0;

    if (key1_rise && (now_ms - last_key1_edge_ms) >= EDGE_DEBOUNCE_MS) {
        last_key1_edge_ms = now_ms;

        if (!started) {
            start_new_game();
            next_fall_ms = now_ms + get_fall_ms_from_adc();
        } else {
            paused = !paused;
            request_render();
            if (!paused) {
                next_fall_ms = now_ms + get_fall_ms_from_adc();
            }
        }
    }

    if (key2_rise && (now_ms - last_key2_edge_ms) >= EDGE_DEBOUNCE_MS) {
        last_key2_edge_ms = now_ms;
        if (!paused && !game_over) {
            do_hard_drop(now_ms);
        }
    }

    if (paused || game_over) {
        maybe_render(now_ms);
        prev_input = input_mask;
        return;
    }

    if ((rising & TIN_LEFT)  != 0) try_move(-1, 0, now_ms);
    if ((rising & TIN_RIGHT) != 0) try_move(+1, 0, now_ms);
    if ((rising & TIN_UP)    != 0) try_rotate(now_ms);

    // Get current fall speed from ADC (1-5 sq/sec)
    uint32_t base_fall_ms = get_fall_ms_from_adc();
    
    // Soft drop: double the current speed (half the time)
    uint32_t fall_ms = (input_mask & TIN_DOWN) ? (base_fall_ms / 2) : base_fall_ms;

    if ((input_mask & TIN_DOWN) != 0) {
        // Soft drop active - update next fall time if needed
        uint32_t target = now_ms + (base_fall_ms / 2);
        if ((int32_t)(next_fall_ms - target) > 0) {
            next_fall_ms = target;
        }
    }
    if (now_ms >= next_fall_ms) {
        try_move(0, 1, now_ms);
        next_fall_ms = now_ms + fall_ms;
    }

    maybe_render(now_ms);
    prev_input = input_mask;
}
