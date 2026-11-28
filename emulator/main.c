/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "devices.h"
#include "nrf52832.h"
#include "fault.h"
#include <stdlib.h>
#include <string.h>
#include <inttypes.h>

#define LCD_CS 27
#define LCD_DC 28
#define LCD_RESET 29
#define FLASH_CS 18

static lcd_t lcd;
static nor_t nor;
static NRF52832_t *chip;
static pins_t *pins;
static uint8_t image[NRF52832_FLASH_SIZE];
static void lcd_wr(uint8_t b, void *unused) { (void)unused; lcd_write(&lcd, pins_is_set(pins, LCD_DC), b); }
static uint8_t lcd_rd(void *unused) { (void)unused; return 0xff; }
static void lcd_rst(void *unused) { (void)unused; lcd_reset(&lcd); }
static void nor_wr(uint8_t b, void *unused) { (void)unused; nor_write(&nor, b); }
static uint8_t nor_rd(void *unused) { (void)unused; return nor_read(&nor); }
static void nor_rst(void *unused) { (void)unused; nor_reset(&nor); }
static void nor_cs(bool selected, void *unused) { (void)unused; nor_select(&nor, selected); }

static bool load_exact(const char *path, uint8_t *data, size_t size) {
    FILE *f = fopen(path, "rb");
    if (!f) { perror(path); return false; }
    bool ok = fread(data, 1, size, f) == size && fgetc(f) == EOF && !ferror(f);
    fclose(f);
    if (!ok) fprintf(stderr, "Expected exactly %zu bytes: %s\n", size, path);
    return ok;
}
static void initial_pins(void) {
    pins_set(pins, LCD_CS); pins_set(pins, FLASH_CS); pins_set(pins, LCD_RESET);
    for (int i = 5; i <= 7; ++i) pins_set(pins, i);
    pins_set_voltage(pins, 2, 1500);
    pins_set(pins, 3);
}
static void dump_screen(const char *path) {
    FILE *f = fopen(path, "wb");
    if (!f) { perror(path); return; }
    bool ok = lcd_pbm(&lcd, f);
    if (fclose(f)) ok = false;
    printf("screen %s, LCD writes=%" PRIu64 "\n", ok ? path : "write failed", lcd.writes);
}
int main(int argc, char **argv) {
    if (argc != 2) {
        fprintf(stderr, "Usage: allmiibo-emu full-flash.bin\n");
        return 2;
    }
    if (!load_exact(argv[1], image, sizeof(image))) return 2;
    nor.bytes = malloc(NOR_SIZE);
    if (!nor.bytes) return 2;
    memset(nor.bytes, 0xff, NOR_SIZE);
    program_t *program = program_new(sizeof(image));
    program_load_binary(program, 0, image, sizeof(image));
    state_store_t *store = state_store_new();
    jmp_buf fault;
    int error = setjmp(fault);
    if (error) {
        fprintf(stderr, "Emulation stopped at fault %d; this is not a firmware acceptance test.\n", error);
        dump_screen("fault-screen.pbm");
        return 1;
    }
    fault_set_jmp(&fault);
    chip = nrf52832_new(program, NRF52832_SRAM_SIZE, store);
    pins = nrf52832_get_pins(chip);
    program_free(program);
    bus_spi_add_slave(nrf52832_get_spi(chip), LCD_CS, (spi_slave_t){
        .userdata = &lcd, .write = lcd_wr, .read = lcd_rd, .reset = lcd_rst});
    bus_spi_add_slave(nrf52832_get_spi(chip), FLASH_CS, (spi_slave_t){
        .userdata = &nor, .write = nor_wr, .read = nor_rd, .reset = nor_rst, .cs_changed = nor_cs});
    nrf52832_reset(chip);
    initial_pins();
    puts("Allmiibo LCD: run <instruction count>, button <1-3> <0 release|1 press>, screen <path>, quit");
    char line[512], path[400];
    while (fgets(line, sizeof(line), stdin)) {
        uint64_t steps; unsigned button, pressed;
        if (sscanf(line, "run %" SCNu64, &steps) == 1) {
            if (steps > 100000000) { puts("limit: 100000000 instructions per command"); continue; }
            bool reset = pins_is_set(pins, LCD_RESET);
            for (uint64_t i = 0; i < steps; ++i) {
                nrf52832_step(chip);
                bool next = pins_is_set(pins, LCD_RESET);
                if (reset && !next) lcd_reset(&lcd);
                reset = next;
            }
            printf("cycles=%" PRIu64 ", LCD writes=%" PRIu64 "\n", nrf52832_get_cycle_counter(chip), lcd.writes);
        } else if (sscanf(line, "button %u %u", &button, &pressed) == 2 && button >= 1 && button <= 3 && pressed <= 1) {
            if (pressed) pins_clear(pins, button + 4); else pins_set(pins, button + 4);
        } else if (sscanf(line, "screen %399s", path) == 1) dump_screen(path);
        else if (strncmp(line, "quit", 4) == 0) break;
        else puts("Unknown command");
        fflush(stdout);
    }
    // InfiniEmu's state store and device teardown have overlapping ownership;
    // this short-lived standalone process lets the OS reclaim both.
    fault_clear_jmp();
    return 0;
}
