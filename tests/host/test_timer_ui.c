#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "timer_ui.h"
#include "lcd_panel.h"

#define CHECK(c) do { if (!(c)) { fprintf(stderr, "%s:%d: %s\n", __func__, __LINE__, #c); return EXIT_FAILURE; } } while (0)
#define SIZE 320

static uint16_t screen[SIZE * SIZE];
static uint16_t reference[SIZE * SIZE];
static uint16_t before[SIZE * SIZE];
static bool label_masks[4][40 * 40];
static unsigned draw_calls;
static unsigned drawn_pixels;
static const int origins[4][2] = {{140, 4}, {276, 140}, {140, 276}, {4, 140}};

esp_err_t lcd_panel_draw_rgb565(int x, int y, int width, int height, const uint16_t *pixels)
{
    if (pixels == NULL || x < 0 || y < 0 || width <= 0 || height <= 0 ||
        x + width > SIZE || y + height > SIZE) { return ESP_ERR_INVALID_ARG; }
    for (int row = 0; row < height; ++row) {
        memcpy(&screen[(y + row) * SIZE + x], &pixels[row * width],
               (size_t)width * sizeof(uint16_t));
    }
    ++draw_calls;
    drawn_pixels += (unsigned)(width * height);
    return ESP_OK;
}

static void inverse(int x, int y, int size, int rotation, int *sx, int *sy)
{
    if (rotation == 1) { *sx = y; *sy = size - 1 - x; }
    else if (rotation == 2) { *sx = size - 1 - x; *sy = size - 1 - y; }
    else if (rotation == 3) { *sx = size - 1 - y; *sy = x; }
    else { *sx = x; *sy = y; }
}

static bool label_lit(uint16_t color)
{
    return color == 0x5ED9u || color == 0x9DB8u;
}

static bool save_preview(const char *folder, int rotation)
{
    char path[1024];
    const int length = snprintf(path, sizeof(path), "%s/ui_side_%d.ppm", folder, rotation);
    if (length < 0 || (size_t)length >= sizeof(path)) { return false; }
    FILE *file = fopen(path, "wb");
    if (file == NULL) { return false; }
    fprintf(file, "P6\n320 320\n255\n");
    for (size_t i = 0; i < SIZE * SIZE; ++i) {
        const unsigned char rgb[] = {
            (unsigned char)(((screen[i] >> 11) & 31) * 255 / 31),
            (unsigned char)(((screen[i] >> 5) & 63) * 255 / 63),
            (unsigned char)((screen[i] & 31) * 255 / 31),
        };
        if (fwrite(rgb, 1, 3, file) != 3) { fclose(file); return false; }
    }
    return fclose(file) == 0;
}

int main(int argc, char **argv)
{
    app_view_t previous = {.state = APP_VIEW_WAITING, .selected_side = -1};
    CHECK(timer_ui_render(NULL, NULL, true) == ESP_ERR_INVALID_ARG);
    CHECK(timer_ui_render(&previous, NULL, false) == ESP_ERR_INVALID_ARG);
    CHECK(timer_ui_render(&previous, NULL, true) == ESP_OK);
    app_view_t base = {.state = APP_VIEW_RUNNING, .selected_side = 0, .remaining_seconds = 599};
    CHECK(timer_ui_render(&base, &previous, false) == ESP_OK);
    memcpy(reference, screen, sizeof(screen));
    for (int side = 0; side < 4; ++side) {
        unsigned lit = 0;
        for (int y = 0; y < 40; ++y) {
            for (int x = 0; x < 40; ++x) {
                const bool on = label_lit(screen[(origins[side][1] + y) * SIZE + origins[side][0] + x]);
                label_masks[side][y * 40 + x] = on;
                lit += on;
            }
        }
        CHECK(lit > 30);
    }
    previous = base;
    for (int rotation = 0; rotation < 4; ++rotation) {
        app_view_t view = base;
        view.selected_side = rotation;
        CHECK(timer_ui_render(&view, &previous, rotation == 0) == ESP_OK);
        for (int y = 49; y < 271; ++y) {
            for (int x = 49; x < 271; ++x) {
                int sx, sy;
                inverse(x, y, SIZE, rotation, &sx, &sy);
                CHECK(screen[y * SIZE + x] == reference[sy * SIZE + sx]);
            }
        }
        for (int side = 0; side < 4; ++side) {
            for (int y = 0; y < 40; ++y) {
                for (int x = 0; x < 40; ++x) {
                    int sx, sy;
                    inverse(x, y, 40, rotation, &sx, &sy);
                    CHECK(label_lit(screen[(origins[side][1] + y) * SIZE + origins[side][0] + x]) ==
                          label_masks[side][sy * 40 + sx]);
                }
            }
        }
        if (argc > 1) { CHECK(save_preview(argv[1], rotation)); }
        memcpy(before, screen, sizeof(screen));
        draw_calls = 0;
        drawn_pixels = 0;
        app_view_t tick = view;
        --tick.remaining_seconds;
        CHECK(timer_ui_render(&tick, &view, false) == ESP_OK);
        CHECK(draw_calls == 1 && drawn_pixels == 216u * 96u);
        const int x0 = rotation % 2 == 0 ? 52 : 112;
        const int y0 = rotation % 2 == 0 ? 112 : 52;
        const int w = rotation % 2 == 0 ? 216 : 96;
        const int h = rotation % 2 == 0 ? 96 : 216;
        for (int y = 0; y < SIZE; ++y) {
            for (int x = 0; x < SIZE; ++x) {
                if (x < x0 || x >= x0 + w || y < y0 || y >= y0 + h) {
                    CHECK(screen[y * SIZE + x] == before[y * SIZE + x]);
                }
            }
        }
        app_view_t paused = tick;
        paused.state = APP_VIEW_PAUSED;
        CHECK(timer_ui_render(&paused, &tick, false) == ESP_OK);
        CHECK(memcmp(before, screen, sizeof(screen)) != 0);
        draw_calls = 0;
        CHECK(timer_ui_render(&paused, &paused, false) == ESP_OK && draw_calls == 0);
        app_view_t done = paused;
        done.state = APP_VIEW_COMPLETED;
        done.remaining_seconds = 0;
        CHECK(timer_ui_render(&done, &paused, false) == ESP_OK);
        app_view_t fault = done;
        fault.state = APP_VIEW_INPUT_FAULT;
        fault.fault_reason = 1;
        CHECK(timer_ui_render(&fault, &done, false) == ESP_OK);
        previous = fault;
        memcpy(before, screen, sizeof(screen));
        app_view_t linked = fault;
        linked.ble_state = APP_BLE_SYNCED;
        CHECK(timer_ui_render(&linked, &fault, false) == ESP_OK);
        CHECK(memcmp(before, screen, sizeof(screen)) != 0);
        CHECK(timer_ui_render(&fault, &linked, false) == ESP_OK);
        CHECK(memcmp(before, screen, sizeof(screen)) == 0);
        printf("PASS: UI rotation %d, side glyphs, partial tick, pause, fault and BLE status\n", rotation);
    }
    return EXIT_SUCCESS;
}
