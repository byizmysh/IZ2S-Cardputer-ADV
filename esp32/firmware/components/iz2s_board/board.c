// SPDX-License-Identifier: GPL-2.0-or-later
#include "iz2s_board.h"
#include <string.h>
#include "driver/gpio.h"
#include "driver/i2c_master.h"
#include "driver/spi_master.h"
#include "esp_lcd_panel_io.h"
#include "esp_lcd_panel_ops.h"
#include "esp_lcd_panel_vendor.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"

/* Cardputer ADV K132-Adv, https://docs.m5stack.com/en/core/Cardputer-Adv */
enum { LCD_RST = 33, LCD_DC = 34, LCD_MOSI = 35, LCD_CLK = 36,
       LCD_CS = 37, LCD_BL = 38, KEY_SDA = 8, KEY_SCL = 9, KEY_INT = 11 };
enum { KEY_CFG = 0x01, KEY_INT_STAT = 0x02, KEY_COUNT = 0x03,
       KEY_EVENT = 0x04, KEY_MATRIX_ROWS = 0x1d, KEY_MATRIX_COLS = 0x1e };
static const char *TAG = "iz2s-board";
static esp_lcd_panel_handle_t panel;
static i2c_master_dev_handle_t keyboard;
static SemaphoreHandle_t transfer_done;
static bool display_failed, keyboard_ready;
static bool key_down[80];
static unsigned keyboard_errors;

static bool lcd_done(esp_lcd_panel_io_handle_t io,
                     esp_lcd_panel_io_event_data_t *event, void *user)
{
    (void)io; (void)event; (void)user;
    BaseType_t woken = pdFALSE;
    xSemaphoreGiveFromISR(transfer_done, &woken);
    return woken == pdTRUE;
}

static esp_err_t read_key_reg(uint8_t reg, uint8_t *value)
{
    return i2c_master_transmit_receive(keyboard, &reg, 1, value, 1, 25);
}

static esp_err_t write_key_reg(uint8_t reg, uint8_t value)
{
    const uint8_t data[] = {reg, value};
    return i2c_master_transmit(keyboard, data, sizeof(data), 25);
}

static esp_err_t init_keyboard(void)
{
    i2c_master_bus_handle_t bus;
    const i2c_master_bus_config_t bus_config = {
        .i2c_port = I2C_NUM_0, .sda_io_num = KEY_SDA, .scl_io_num = KEY_SCL,
        .clk_source = I2C_CLK_SRC_DEFAULT, .glitch_ignore_cnt = 7,
        .flags.enable_internal_pullup = true,
    };
    esp_err_t err = i2c_new_master_bus(&bus_config, &bus);
    if (err != ESP_OK) return err;
    const i2c_device_config_t config = {
        .dev_addr_length = I2C_ADDR_BIT_LEN_7, .device_address = 0x34,
        .scl_speed_hz = 400000,
    };
    err = i2c_master_bus_add_device(bus, &config, &keyboard);
    if (err != ESP_OK) return err;
    gpio_config_t irq_config = {
        .pin_bit_mask = 1ULL << KEY_INT, .mode = GPIO_MODE_INPUT,
        .pull_up_en = GPIO_PULLUP_ENABLE,
    };
    err = gpio_config(&irq_config);
    if (err != ESP_OK) return err;
    /* Seven row and eight column lines; debounce enabled (zero DIS registers).
     * Poll the FIFO rather than doing I2C from an ISR. */
    const uint8_t settings[][2] = {
        {KEY_CFG, 0}, {0x23, 0}, {0x24, 0}, {0x25, 0},
        {KEY_MATRIX_ROWS, 0x7f}, {KEY_MATRIX_COLS, 0xff}, {0x1f, 0},
        {0x29, 0}, {0x2a, 0}, {0x2b, 0},
    };
    for (size_t i = 0; i < sizeof(settings) / sizeof(settings[0]); ++i) {
        err = write_key_reg(settings[i][0], settings[i][1]);
        if (err != ESP_OK) return err;
    }
    /* Discard stale power-on events before enabling user commands. */
    for (unsigned i = 0; i < 10; ++i) {
        uint8_t event;
        err = read_key_reg(KEY_EVENT, &event);
        if (err != ESP_OK) return err;
        if (!event) break;
    }
    err = write_key_reg(KEY_INT_STAT, 0x1f);
    if (err != ESP_OK) return err;
    err = write_key_reg(KEY_CFG, 0x09); /* key + overflow interrupt status */
    keyboard_ready = err == ESP_OK;
    return err;
}

esp_err_t iz2s_board_init(void)
{
    transfer_done = xSemaphoreCreateBinary();
    if (!transfer_done) return ESP_ERR_NO_MEM;
    gpio_config_t light = {
        .pin_bit_mask = 1ULL << LCD_BL, .mode = GPIO_MODE_OUTPUT,
    };
    esp_err_t err = gpio_config(&light);
    if (err != ESP_OK) return err;
    gpio_set_level(LCD_BL, 0);
    const spi_bus_config_t bus = {
        .mosi_io_num = LCD_MOSI, .miso_io_num = -1, .sclk_io_num = LCD_CLK,
        .quadwp_io_num = -1, .quadhd_io_num = -1,
        .max_transfer_sz = IZ2S_DISPLAY_WIDTH * IZ2S_DISPLAY_STRIP_ROWS * 2,
    };
    err = spi_bus_initialize(SPI3_HOST, &bus, SPI_DMA_CH_AUTO);
    if (err != ESP_OK) return err;
    const esp_lcd_panel_io_spi_config_t io_config = {
        .dc_gpio_num = LCD_DC, .cs_gpio_num = LCD_CS, .pclk_hz = 40000000,
        .lcd_cmd_bits = 8, .lcd_param_bits = 8, .spi_mode = 0,
        .trans_queue_depth = 1, .on_color_trans_done = lcd_done,
    };
    esp_lcd_panel_io_handle_t io;
    err = esp_lcd_new_panel_io_spi((esp_lcd_spi_bus_handle_t)SPI3_HOST, &io_config, &io);
    if (err != ESP_OK) return err;
    const esp_lcd_panel_dev_config_t panel_config = {
        .reset_gpio_num = LCD_RST, .rgb_ele_order = LCD_RGB_ELEMENT_ORDER_BGR,
        .bits_per_pixel = 16,
    };
    err = esp_lcd_new_panel_st7789(io, &panel_config, &panel);
    if (err != ESP_OK) return err;
    if ((err = esp_lcd_panel_reset(panel)) != ESP_OK) return err;
    if ((err = esp_lcd_panel_init(panel)) != ESP_OK) return err;
    if ((err = esp_lcd_panel_invert_color(panel, true)) != ESP_OK) return err;
    if ((err = esp_lcd_panel_swap_xy(panel, true)) != ESP_OK) return err;
    if ((err = esp_lcd_panel_mirror(panel, true, false)) != ESP_OK) return err;
    /* Official M5GFX portrait offset (52,40), rotated one quarter turn:
     * x=40, y=240-(135+52)=53. Visible area is 240x135. */
    if ((err = esp_lcd_panel_set_gap(panel, 40, 53)) != ESP_OK) return err;
    if ((err = esp_lcd_panel_disp_on_off(panel, true)) != ESP_OK) return err;
    gpio_set_level(LCD_BL, 1);
    err = init_keyboard();
    if (err != ESP_OK) ESP_LOGE(TAG, "ADV keyboard: %s", esp_err_to_name(err));
    /* Keep display diagnostics available if the keyboard could not start. */
    return ESP_OK;
}

bool iz2s_board_keyboard_ready(void) { return keyboard_ready; }

static iz2s_key_t keyboard_error(void)
{
    if (++keyboard_errors >= 3) {
        keyboard_ready = false;
        ESP_LOGE(TAG, "Keyboard stopped responding; input disabled until restart");
    }
    return IZ2S_KEY_NONE;
}

iz2s_key_t iz2s_board_poll_key(void)
{
    if (!keyboard_ready) return IZ2S_KEY_NONE;
    uint8_t count, status;
    if (read_key_reg(KEY_INT_STAT, &status) != ESP_OK ||
        read_key_reg(KEY_COUNT, &count) != ESP_OK) return keyboard_error();
    if (status & 0x08) {
        /* Dropped release/press events make the FIFO ambiguous. Drain rather
         * than accidentally confirming installation after an overflow. */
        for (unsigned i = 0; i < 10; ++i) {
            uint8_t discarded;
            if (read_key_reg(KEY_EVENT, &discarded) != ESP_OK) return keyboard_error();
            if (!discarded) break;
        }
        memset(key_down, 0, sizeof(key_down));
        if (write_key_reg(KEY_INT_STAT, 0x1f) != ESP_OK) return keyboard_error();
        keyboard_errors = 0;
        return IZ2S_KEY_NONE;
    }
    if (!(count & 0x0f)) {
        if (status && write_key_reg(KEY_INT_STAT, status) != ESP_OK) return keyboard_error();
        keyboard_errors = 0;
        return IZ2S_KEY_NONE;
    }
    uint8_t event;
    if (read_key_reg(KEY_EVENT, &event) != ESP_OK) return keyboard_error();
    keyboard_errors = 0;
    unsigned code = event & 0x7f;
    if (!code || code >= sizeof(key_down)) return IZ2S_KEY_NONE;
    bool was_down = key_down[code];
    key_down[code] = (event & 0x80) != 0;
    return was_down ? IZ2S_KEY_NONE : iz2s_key_from_tca8418(event);
}

esp_err_t iz2s_board_write_strip(int y, int rows, uint16_t *pixels)
{
    if (!panel || display_failed) return ESP_ERR_INVALID_STATE;
    if (!pixels || y < 0 || rows < 1 || rows > IZ2S_DISPLAY_STRIP_ROWS ||
        y + rows > IZ2S_DISPLAY_HEIGHT) return ESP_ERR_INVALID_ARG;
    for (int i = 0; i < IZ2S_DISPLAY_WIDTH * rows; ++i)
        pixels[i] = __builtin_bswap16(pixels[i]);
    esp_err_t err = esp_lcd_panel_draw_bitmap(panel, 0, y,
        IZ2S_DISPLAY_WIDTH, y + rows, pixels);
    if (err != ESP_OK) { display_failed = true; return err; }
    /* The renderer must never reuse a strip while DMA still reads it. */
    if (xSemaphoreTake(transfer_done, pdMS_TO_TICKS(1000)) != pdTRUE) {
        display_failed = true;
        return ESP_ERR_TIMEOUT;
    }
    return ESP_OK;
}
