/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef ALLMIIBO_DEVICES_H
#define ALLMIIBO_DEVICES_H
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stddef.h>
#define LCD_WIDTH 128u
#define LCD_HEIGHT 64u
#define LCD_COLUMNS 132u
#define NOR_SIZE (2u * 1024u * 1024u)
typedef struct {
    uint8_t ram[8][LCD_COLUMNS];
    uint8_t page, col, start_line;
    bool on, reverse, all_on, adc_reverse, common_reverse, contrast_arg;
    uint64_t writes;
} lcd_t;
void lcd_reset(lcd_t *d);
void lcd_write(lcd_t *d, bool data, uint8_t value);
bool lcd_pixel(const lcd_t *d, unsigned x, unsigned y);
bool lcd_pbm(const lcd_t *d, FILE *f);
typedef struct {
    uint8_t *bytes;
    uint8_t command, count;
    uint32_t address;
    bool selected, wel, asleep;
} nor_t;
void nor_reset(nor_t *n);
void nor_select(nor_t *n, bool selected);
void nor_write(nor_t *n, uint8_t v);
uint8_t nor_read(nor_t *n);
#endif
