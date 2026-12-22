#include "timer_ui.h"

#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "lcd_panel.h"
#include "timer_config.h"

#define SIZE LCD_PANEL_WIDTH
#define BORDER 48
#define INNER_LAST (SIZE - BORDER - 1)
#define BAND_ROWS 8
#define SIDE_SIZE 40
#define CLOCK_W 216
#define CLOCK_H 96
#define CLOCK_X ((SIZE - CLOCK_W) / 2)
#define CLOCK_Y ((SIZE - CLOCK_H) / 2)
#define STATUS_H 14
#define RGB(r, g, b) ((uint16_t)((((r) >> 3) << 11) | (((g) >> 2) << 5) | ((b) >> 3)))
#define BG RGB(7, 19, 30)
#define CENTER RGB(11, 27, 41)
#define SELECTED RGB(11, 41, 44)
#define LINE RGB(56, 80, 99)
#define ACTIVE RGB(88, 218, 204)
#define MUTED RGB(159, 183, 197)
#define CLOCK RGB(244, 251, 252)
#define ERROR_COLOR RGB(255, 105, 90)

_Static_assert(LCD_PANEL_WIDTH == LCD_PANEL_HEIGHT, "UI requires a square panel");
_Static_assert(SIDE_SIZE + 8 <= BORDER, "Rotated side labels need edge margins");
_Static_assert(CLOCK_W < SIZE - 2 * BORDER, "Clock must clear the frame");

static uint16_t s_band[SIZE * BAND_ROWS];
static uint16_t s_clock[CLOCK_W * CLOCK_H];
static uint16_t s_rotated[CLOCK_W * CLOCK_H];
static uint16_t s_side[SIDE_SIZE * SIDE_SIZE];
static uint16_t s_status[CLOCK_W * STATUS_H];

static const uint8_t s_font[36][7] = {
    {14,17,17,31,17,17,17}, {30,17,17,30,17,17,30},
    {15,16,16,16,16,16,15}, {30,17,17,17,17,17,30},
    {31,16,16,30,16,16,31}, {31,16,16,30,16,16,16},
    {15,16,16,23,17,17,15}, {17,17,17,31,17,17,17},
    {14,4,4,4,4,4,14}, {7,2,2,2,2,18,12},
    {17,18,20,24,20,18,17}, {16,16,16,16,16,16,31},
    {17,27,21,21,17,17,17}, {17,25,21,19,17,17,17},
    {14,17,17,17,17,17,14}, {30,17,17,30,16,16,16},
    {14,17,17,17,21,18,13}, {30,17,17,30,20,18,17},
    {15,16,16,14,1,1,30}, {31,4,4,4,4,4,4},
    {17,17,17,17,17,17,14}, {17,17,17,17,17,10,4},
    {17,17,17,21,21,21,10}, {17,17,10,4,10,17,17},
    {17,17,10,4,4,4,4}, {31,1,2,4,8,16,31},
    {14,17,19,21,25,17,14}, {4,12,4,4,4,4,14},
    {14,17,1,2,4,8,31}, {30,1,1,14,1,1,30},
    {2,6,10,18,31,2,2}, {31,16,16,30,1,1,30},
    {14,16,16,30,17,17,14}, {31,1,2,4,8,8,8},
    {14,17,17,14,17,17,14}, {14,17,17,15,1,1,14},
};

static void fill(uint16_t *pixels, int width, int height, uint16_t color)
{
    for (int i = 0; i < width * height; ++i) { pixels[i] = color; }
}

static void rect(uint16_t *pixels, int width, int height,
                  int x0, int y0, int w, int h, uint16_t color)
{
    for (int y = y0; y < y0 + h; ++y) {
        for (int x = x0; x < x0 + w; ++x) {
            if (x >= 0 && x < width && y >= 0 && y < height) {
                pixels[y * width + x] = color;
            }
        }
    }
}

static void rotate_point(int x, int y, int width, int height, int rotation,
                          int *dx, int *dy)
{
    switch (rotation) {
    case 1: *dx = height - 1 - y; *dy = x; break;
    case 2: *dx = width - 1 - x; *dy = height - 1 - y; break;
    case 3: *dx = y; *dy = width - 1 - x; break;
    default: *dx = x; *dy = y; break;
    }
}

/* Rotate both the bitmap and its screen position about the panel center. */
static esp_err_t blit_rotated(int x, int y, int width, int height,
                               const uint16_t *pixels, int rotation)
{
    if (rotation == 0) { return lcd_panel_draw_rgb565(x, y, width, height, pixels); }
    const int target_w = rotation == 2 ? width : height;
    for (int sy = 0; sy < height; ++sy) {
        for (int sx = 0; sx < width; ++sx) {
            int dx, dy;
            rotate_point(sx, sy, width, height, rotation, &dx, &dy);
            s_rotated[dy * target_w + dx] = pixels[sy * width + sx];
        }
    }
    int target_x, target_y;
    if (rotation == 1) {
        target_x = SIZE - y - height;
        target_y = x;
    } else if (rotation == 2) {
        target_x = SIZE - x - width;
        target_y = SIZE - y - height;
    } else {
        target_x = y;
        target_y = SIZE - x - width;
    }
    return lcd_panel_draw_rgb565(target_x, target_y, target_w,
                                  rotation == 2 ? height : width, s_rotated);
}

static uint16_t icon_color(int x, int y, int rotation, app_ble_state_t state)
{
    rotate_point(x, y, SIZE, SIZE, rotation == 0 ? 0 : 4 - rotation, &x, &y);
    static const uint8_t bluetooth[12] = {
        0x10, 0x18, 0x14, 0x92, 0x54, 0x38,
        0x54, 0x92, 0x14, 0x18, 0x10, 0x00,
    };
    if (x >= 226 && x < 234 && y >= 64 && y < 76 &&
        (bluetooth[y - 64] & (0x80 >> (x - 226)))) {
        switch (state) {
        case APP_BLE_ADVERTISING: return MUTED;
        case APP_BLE_CONNECTED: return RGB(90, 164, 255);
        case APP_BLE_READY: return ACTIVE;
        case APP_BLE_SYNCED: return RGB(108, 235, 130);
        case APP_BLE_ERROR: return ERROR_COLOR;
        default: return LINE;
        }
    }
    if (x >= 244 && x <= 259 && y >= 65 && y <= 74 &&
        (x == 244 || x == 259 || y == 65 || y == 74)) { return MUTED; }
    return x >= 260 && x <= 262 && y >= 68 && y <= 71 ? MUTED : 0;
}

static esp_err_t draw_background(const app_view_t *view, int rotation)
{
    for (int top = 0; top < SIZE; top += BAND_ROWS) {
        const int rows = SIZE - top < BAND_ROWS ? SIZE - top : BAND_ROWS;
        for (int row = 0; row < rows; ++row) {
            const int y = top + row;
            for (int x = 0; x < SIZE; ++x) {
                uint16_t color = BG;
                const bool selected =
                    (view->selected_side == 0 && y < BORDER && x >= y && x <= SIZE - 1 - y) ||
                    (view->selected_side == 1 && x > INNER_LAST && y >= SIZE - 1 - x && y <= x) ||
                    (view->selected_side == 2 && y > INNER_LAST && x >= SIZE - 1 - y && x <= y) ||
                    (view->selected_side == 3 && x < BORDER && y >= x && y <= SIZE - 1 - x);
                if (selected) { color = SELECTED; }
                if (x >= BORDER && x <= INNER_LAST && y >= BORDER && y <= INNER_LAST) {
                    color = CENTER;
                    if (x == BORDER || x == INNER_LAST || y == BORDER || y == INNER_LAST) {
                        const bool active =
                            (view->selected_side == 0 && y == BORDER) ||
                            (view->selected_side == 1 && x == INNER_LAST) ||
                            (view->selected_side == 2 && y == INNER_LAST) ||
                            (view->selected_side == 3 && x == BORDER);
                        color = active ? ACTIVE : LINE;
                    }
                }
                if ((y <= BORDER && (x == y || x == SIZE - 1 - y)) ||
                    (y >= INNER_LAST && (x == SIZE - 1 - y || x == y))) {
                    color = LINE;
                }
                const uint16_t icon = icon_color(x, y, rotation, view->ble_state);
                if (icon != 0) { color = icon; }
                s_band[row * SIZE + x] = color;
            }
        }
        const esp_err_t err = lcd_panel_draw_rgb565(0, top, SIZE, rows, s_band);
        if (err != ESP_OK) { return err; }
    }
    return ESP_OK;
}

static void digit(uint16_t *pixels, int buffer_w, int buffer_h,
                   int x, int y, int w, int h, int thick, char character,
                   uint16_t color)
{
    static const uint8_t segments[10] = {
        0x3F, 0x06, 0x5B, 0x4F, 0x66, 0x6D, 0x7D, 0x07, 0x7F, 0x6F,
    };
    if (character < '0' || character > '9') { return; }
    const uint8_t mask = segments[character - '0'];
    const int half = h / 2;
    if (mask & 0x01) rect(pixels, buffer_w, buffer_h, x + thick, y, w - 2 * thick, thick, color);
    if (mask & 0x02) rect(pixels, buffer_w, buffer_h, x + w - thick, y + thick, thick, half - thick, color);
    if (mask & 0x04) rect(pixels, buffer_w, buffer_h, x + w - thick, y + half, thick, half - thick, color);
    if (mask & 0x08) rect(pixels, buffer_w, buffer_h, x + thick, y + h - thick, w - 2 * thick, thick, color);
    if (mask & 0x10) rect(pixels, buffer_w, buffer_h, x, y + half, thick, half - thick, color);
    if (mask & 0x20) rect(pixels, buffer_w, buffer_h, x, y + thick, thick, half - thick, color);
    if (mask & 0x40) rect(pixels, buffer_w, buffer_h, x + thick, y + half - thick / 2, w - 2 * thick, thick, color);
}

static esp_err_t draw_side_numbers(const app_view_t *view, int rotation)
{
    /* Physical preset positions stay fixed; every label follows the reader. */
    static const int origins[4][2] = {{140, 4}, {276, 140}, {140, 276}, {4, 140}};
    for (int side = 0; side < TIMER_SIDE_COUNT; ++side) {
        char text[4];
        snprintf(text, sizeof(text), "%u", (unsigned)timer_preset_minutes(side));
        const int count = (int)strlen(text);
        const int start = (SIDE_SIZE - (count * 14 + (count - 1) * 4)) / 2;
        const bool selected = side == view->selected_side;
        fill(s_side, SIDE_SIZE, SIDE_SIZE, selected ? SELECTED : BG);
        for (int i = 0; i < count; ++i) {
            digit(s_side, SIDE_SIZE, SIDE_SIZE, start + i * 18, 8,
                    14, 24, 2, text[i], selected ? ACTIVE : MUTED);
        }
        if (rotation != 0) {
            for (int y = 0; y < SIDE_SIZE; ++y) {
                for (int x = 0; x < SIDE_SIZE; ++x) {
                    int dx, dy;
                    rotate_point(x, y, SIDE_SIZE, SIDE_SIZE, rotation, &dx, &dy);
                    s_rotated[dy * SIDE_SIZE + dx] = s_side[y * SIDE_SIZE + x];
                }
            }
        }
        const esp_err_t err = lcd_panel_draw_rgb565(
            origins[side][0], origins[side][1], SIDE_SIZE, SIDE_SIZE,
            rotation == 0 ? s_side : s_rotated);
        if (err != ESP_OK) { return err; }
    }
    return ESP_OK;
}

static esp_err_t draw_clock(const app_view_t *view, int rotation)
{
    char text[16];
    snprintf(text, sizeof(text), "%u:%02u", (unsigned)(view->remaining_seconds / 60),
             (unsigned)(view->remaining_seconds % 60));
    const int count = (int)strlen(text);
    int total_width = (count - 1) * 8;
    for (int i = 0; i < count; ++i) { total_width += text[i] == ':' ? 10 : 36; }
    int x = (CLOCK_W - total_width) / 2;
    const uint16_t color = view->state == APP_VIEW_INPUT_FAULT ? ERROR_COLOR : CLOCK;
    fill(s_clock, CLOCK_W, CLOCK_H, CENTER);
    for (int i = 0; i < count; ++i) {
        if (text[i] == ':') {
            rect(s_clock, CLOCK_W, CLOCK_H, x + 1, 28, 8, 8, color);
            rect(s_clock, CLOCK_W, CLOCK_H, x + 1, 60, 8, 8, color);
            x += 10;
        } else {
            digit(s_clock, CLOCK_W, CLOCK_H, x, 12, 36, 72, 6, text[i], color);
            x += 36;
        }
        if (i != count - 1) { x += 8; }
    }
    return blit_rotated(CLOCK_X, CLOCK_Y, CLOCK_W, CLOCK_H, s_clock, rotation);
}

static esp_err_t draw_status(const app_view_t *view, int rotation)
{
    char text[20];
    switch (view->state) {
    case APP_VIEW_RUNNING: strcpy(text, "RUN"); break;
    case APP_VIEW_PAUSED: strcpy(text, "PAUSE"); break;
    case APP_VIEW_COMPLETED: strcpy(text, "DONE"); break;
    case APP_VIEW_INPUT_FAULT:
        snprintf(text, sizeof(text), "FAULT %d", view->fault_reason);
        break;
    default: strcpy(text, "WAIT"); break;
    }
    fill(s_status, CLOCK_W, STATUS_H, CENTER);
    const int start = (CLOCK_W - (int)strlen(text) * 12) / 2;
    for (size_t i = 0; text[i] != '\0'; ++i) {
        const char c = text[i];
        const int index = c >= 'A' && c <= 'Z' ? c - 'A' :
                          c >= '0' && c <= '9' ? 26 + c - '0' : -1;
        if (index < 0) { continue; }
        for (int y = 0; y < 7; ++y) {
            for (int x = 0; x < 5; ++x) {
                if (s_font[index][y] & (1u << (4 - x))) {
                    rect(s_status, CLOCK_W, STATUS_H,
                         start + (int)i * 12 + x * 2, y * 2, 2, 2,
                         view->state == APP_VIEW_INPUT_FAULT ? ERROR_COLOR : ACTIVE);
                }
            }
        }
    }
    return blit_rotated(CLOCK_X, 226, CLOCK_W, STATUS_H, s_status, rotation);
}

esp_err_t timer_ui_render(const app_view_t *view, const app_view_t *previous, bool first)
{
    if (view == NULL || (!first && previous == NULL) ||
        view->selected_side < -1 || view->selected_side >= TIMER_SIDE_COUNT) {
        return ESP_ERR_INVALID_ARG;
    }
    const int rotation = view->selected_side < 0 ? 0 : view->selected_side;
    const bool redraw = first || view->selected_side != previous->selected_side ||
                        view->state != previous->state ||
                        view->fault_reason != previous->fault_reason ||
                        view->ble_state != previous->ble_state;
    esp_err_t err = ESP_OK;
    if (redraw) {
        err = draw_background(view, rotation);
        if (err == ESP_OK) { err = draw_side_numbers(view, rotation); }
        if (err == ESP_OK) { err = draw_status(view, rotation); }
    }
    if (err == ESP_OK && (redraw || view->remaining_seconds != previous->remaining_seconds)) {
        err = draw_clock(view, rotation);
    }
    return err;
}
