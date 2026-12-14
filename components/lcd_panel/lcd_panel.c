/* Initialization adapted from projects/st7796-orientation and screen-test. */
#include "lcd_panel.h"

#include <stdbool.h>
#include <stddef.h>
#include "board.h"
#include "driver/gpio.h"
#include "driver/spi_master.h"
#include "esp_attr.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#define LCD_RAM_ROWS 480
#define TRANSFER_ROWS 8

static spi_device_handle_t s_spi;
static const board_config_t *s_board;
static bool s_ready;
static DMA_ATTR uint8_t s_wire[LCD_PANEL_WIDTH * TRANSFER_ROWS * 2];

static esp_err_t transmit(bool data, const void *bytes, size_t size)
{
    if (size == 0) { return ESP_OK; }
    esp_err_t err = gpio_set_level((gpio_num_t)s_board->lcd_dc_gpio, data);
    if (err != ESP_OK) { return err; }
    spi_transaction_t transaction = {.length = size * 8, .tx_buffer = bytes};
    return spi_device_polling_transmit(s_spi, &transaction);
}

static esp_err_t command(uint8_t cmd, const void *data, size_t size)
{
    esp_err_t err = gpio_set_level((gpio_num_t)s_board->lcd_cs_gpio, 0);
    if (err == ESP_OK) { err = transmit(false, &cmd, 1); }
    if (err == ESP_OK) { err = transmit(true, data, size); }
    const esp_err_t cs_err = gpio_set_level((gpio_num_t)s_board->lcd_cs_gpio, 1);
    return err != ESP_OK ? err : cs_err;
}

static uint16_t wire_color(uint16_t rgb)
{
    if (!s_board->lcd_swap_red_blue) { return rgb; }
    return (uint16_t)(((rgb & 0x001Fu) << 11) | (rgb & 0x07E0u) |
                      ((rgb & 0xF800u) >> 11));
}

static esp_err_t draw(int x, int y, int width, int height,
                       const uint16_t *pixels, uint16_t solid)
{
    if (!s_ready) { return ESP_ERR_INVALID_STATE; }
    if (x < 0 || y < 0 || width <= 0 || height <= 0 ||
        width > LCD_PANEL_WIDTH || height > LCD_RAM_ROWS ||
        x > LCD_PANEL_WIDTH - width || y > LCD_RAM_ROWS - height) {
        return ESP_ERR_INVALID_ARG;
    }
    const int x1 = x + width - 1;
    const int y1 = y + height - 1;
    const uint8_t columns[] = {x >> 8, x, x1 >> 8, x1};
    const uint8_t rows[] = {y >> 8, y, y1 >> 8, y1};
    esp_err_t err = command(0x2A, columns, sizeof(columns));
    if (err == ESP_OK) { err = command(0x2B, rows, sizeof(rows)); }
    if (err != ESP_OK) { return err; }
    const uint8_t write_ram = 0x2C;
    err = gpio_set_level((gpio_num_t)s_board->lcd_cs_gpio, 0);
    if (err == ESP_OK) { err = transmit(false, &write_ram, 1); }
    for (int row = 0; row < height && err == ESP_OK; row += TRANSFER_ROWS) {
        const int count = height - row < TRANSFER_ROWS ? height - row : TRANSFER_ROWS;
        for (int index = 0; index < width * count; ++index) {
            const uint16_t color = wire_color(
                pixels != NULL ? pixels[row * width + index] : solid);
            s_wire[index * 2] = (uint8_t)(color >> 8);
            s_wire[index * 2 + 1] = (uint8_t)color;
        }
        /* Completion is synchronous; the next band may safely reuse s_wire. */
        err = transmit(true, s_wire, (size_t)width * count * 2);
    }
    const esp_err_t cs_err = gpio_set_level((gpio_num_t)s_board->lcd_cs_gpio, 1);
    return err != ESP_OK ? err : cs_err;
}

esp_err_t lcd_panel_fill_rect(int x, int y, int width, int height, uint16_t rgb565)
{
    return draw(x, y, width, height, NULL, rgb565);
}

esp_err_t lcd_panel_draw_rgb565(int x, int y, int width, int height,
                               const uint16_t *pixels)
{
    if (pixels == NULL) { return ESP_ERR_INVALID_ARG; }
    return draw(x, y, width, height, pixels, 0);
}

esp_err_t lcd_panel_init(void)
{
    if (s_spi != NULL) { return ESP_ERR_INVALID_STATE; }
    s_board = board_get_config();
    const gpio_config_t pins = {
        .pin_bit_mask = (1ULL << s_board->lcd_cs_gpio) |
                        (1ULL << s_board->lcd_dc_gpio) | (1ULL << s_board->lcd_rst_gpio),
        .mode = GPIO_MODE_OUTPUT,
    };
    esp_err_t err = gpio_config(&pins);
    if (err != ESP_OK) { return err; }
    ESP_ERROR_CHECK(gpio_set_level((gpio_num_t)s_board->lcd_cs_gpio, 1));
    ESP_ERROR_CHECK(gpio_set_level((gpio_num_t)s_board->lcd_dc_gpio, 1));
    ESP_ERROR_CHECK(gpio_set_level((gpio_num_t)s_board->lcd_rst_gpio, 1));
    const spi_bus_config_t bus = {
        .mosi_io_num = s_board->lcd_mosi_gpio,
        .miso_io_num = -1,
        .sclk_io_num = s_board->lcd_sclk_gpio,
        .quadwp_io_num = -1,
        .quadhd_io_num = -1,
        .max_transfer_sz = sizeof(s_wire),
    };
    err = spi_bus_initialize(SPI2_HOST, &bus, SPI_DMA_CH_AUTO);
    if (err != ESP_OK) { return err; }
    const spi_device_interface_config_t device = {
        .clock_speed_hz = s_board->lcd_clock_hz,
        .mode = 0,
        .spics_io_num = -1,
        .queue_size = 1,
    };
    err = spi_bus_add_device(SPI2_HOST, &device, &s_spi);
    if (err != ESP_OK) { return err; }
    ESP_ERROR_CHECK(gpio_set_level((gpio_num_t)s_board->lcd_rst_gpio, 0));
    vTaskDelay(pdMS_TO_TICKS(20));
    ESP_ERROR_CHECK(gpio_set_level((gpio_num_t)s_board->lcd_rst_gpio, 1));
    vTaskDelay(pdMS_TO_TICKS(120));
    err = command(0x01, NULL, 0);
    if (err != ESP_OK) { return err; }
    vTaskDelay(pdMS_TO_TICKS(150));
    err = command(0x11, NULL, 0);
    if (err != ESP_OK) { return err; }
    vTaskDelay(pdMS_TO_TICKS(120));
    const uint8_t rgb565 = 0x55;
    const uint8_t madctl = 0x40;
    if ((err = command(0x3A, &rgb565, 1)) != ESP_OK ||
        (err = command(0x36, &madctl, 1)) != ESP_OK ||
        (err = command(0x21, NULL, 0)) != ESP_OK ||
        (err = command(0x13, NULL, 0)) != ESP_OK ||
        (err = command(0x29, NULL, 0)) != ESP_OK) { return err; }
    vTaskDelay(pdMS_TO_TICKS(20));
    s_ready = true;
    err = lcd_panel_fill_rect(0, 0, LCD_PANEL_WIDTH, LCD_RAM_ROWS, 0x0841);
    if (err != ESP_OK) { return err; }
    ESP_LOGI("LCD", "ST7796 ready: 320x320, RGB565, SPI=%dHz, MADCTL=0x40",
             s_board->lcd_clock_hz);
    return ESP_OK;
}
