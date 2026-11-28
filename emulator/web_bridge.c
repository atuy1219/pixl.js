/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <emscripten.h>
#include "devices.h"
#include "nrf52832.h"
#include "fault.h"
#include <stdlib.h>
#include <string.h>

static lcd_t lcd;
static nor_t nor;
static NRF52832_t *chip;
static pins_t *pins;
static bool stopped;
static uint8_t rgba[LCD_WIDTH * LCD_HEIGHT * 4];
static void lcd_wr(uint8_t b, void *u) { (void)u; lcd_write(&lcd, pins_is_set(pins, 28), b); }
static uint8_t lcd_rd(void *u) { (void)u; return 0xff; }
static void lcd_rst(void *u) { (void)u; lcd_reset(&lcd); }
static void nor_wr(uint8_t b, void *u) { (void)u; nor_write(&nor, b); }
static uint8_t nor_rd(void *u) { (void)u; return nor_read(&nor); }
static void nor_rst(void *u) { (void)u; nor_reset(&nor); }
static void nor_cs(bool s, void *u) { (void)u; nor_select(&nor, s); }

EMSCRIPTEN_KEEPALIVE int allmiibo_init(const uint8_t *image, size_t size) {
    if (chip || stopped || !image || size != NRF52832_FLASH_SIZE) return -1;
    nor.bytes = malloc(NOR_SIZE);
    if (!nor.bytes) return -2;
    memset(nor.bytes, 0xff, NOR_SIZE);
    jmp_buf fault;
    int code = setjmp(fault);
    if (code) { stopped = true; fault_clear_jmp(); return code; }
    fault_set_jmp(&fault);
    program_t *program = program_new(size);
    program_load_binary(program, 0, image, size);
    state_store_t *store = state_store_new();
    chip = nrf52832_new(program, NRF52832_SRAM_SIZE, store);
    program_free(program);
    pins = nrf52832_get_pins(chip);
    bus_spi_add_slave(nrf52832_get_spi(chip), 27, (spi_slave_t){
        .userdata = &lcd, .write = lcd_wr, .read = lcd_rd, .reset = lcd_rst});
    bus_spi_add_slave(nrf52832_get_spi(chip), 18, (spi_slave_t){
        .userdata = &nor, .write = nor_wr, .read = nor_rd, .reset = nor_rst, .cs_changed = nor_cs});
    nrf52832_reset(chip);
    pins_set(pins, 27); pins_set(pins, 18); pins_set(pins, 29);
    for (int i = 5; i <= 7; ++i) pins_set(pins, i);
    pins_set_voltage(pins, 2, 1500); pins_set(pins, 3);
    fault_clear_jmp();
    return 0;
}
EMSCRIPTEN_KEEPALIVE int allmiibo_step(unsigned count) {
    if (!chip || stopped || count > 1000000u) return -1;
    jmp_buf fault;
    int code = setjmp(fault);
    if (code) { stopped = true; fault_clear_jmp(); return code; }
    fault_set_jmp(&fault);
    bool reset = pins_is_set(pins, 29);
    for (unsigned i = 0; i < count; ++i) {
        nrf52832_step(chip);
        bool next = pins_is_set(pins, 29);
        if (reset && !next) lcd_reset(&lcd);
        reset = next;
    }
    fault_clear_jmp();
    return 0;
}
EMSCRIPTEN_KEEPALIVE void allmiibo_button(unsigned button, unsigned pressed) {
    if (!chip || stopped || button < 1 || button > 3) return;
    if (pressed) pins_clear(pins, button + 4);
    else pins_set(pins, button + 4);
}
EMSCRIPTEN_KEEPALIVE const uint8_t *allmiibo_screen(void) {
    for (unsigned y = 0; y < LCD_HEIGHT; ++y) for (unsigned x = 0; x < LCD_WIDTH; ++x) {
        unsigned i = (y * LCD_WIDTH + x) * 4;
        bool on = lcd_pixel(&lcd, x, y);
        rgba[i] = on ? 26 : 186;
        rgba[i+1] = on ? 35 : 200;
        rgba[i+2] = on ? 26 : 174;
        rgba[i+3] = 255;
    }
    return rgba;
}
EMSCRIPTEN_KEEPALIVE uint32_t allmiibo_lcd_writes(void) { return (uint32_t)lcd.writes; }
