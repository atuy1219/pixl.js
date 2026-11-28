/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "devices.h"
#include <stdlib.h>
#include <string.h>
#define CHECK(x) do { if (!(x)) { fprintf(stderr, "FAIL line %d: %s\n", __LINE__, #x); return 1; } } while (0)
int main(void) {
    lcd_t lcd;
    lcd_reset(&lcd);
    lcd_write(&lcd, false, 0xa0);
    lcd_write(&lcd, false, 0xc8);
    lcd_write(&lcd, false, 0xaf);
    lcd_write(&lcd, false, 0x81);
    lcd_write(&lcd, false, 0x32);
    lcd_write(&lcd, false, 0x10);
    lcd_write(&lcd, false, 0x00);
    lcd_write(&lcd, false, 0xb0);
    lcd_write(&lcd, true, 0x01);
    lcd_write(&lcd, true, 0x80);
    CHECK(lcd_pixel(&lcd, 0, 0));
    CHECK(lcd_pixel(&lcd, 1, 7));
    CHECK(!lcd_pixel(&lcd, 0, 7));
    lcd_write(&lcd, false, 0xa7);
    CHECK(!lcd_pixel(&lcd, 0, 0));
    lcd_write(&lcd, false, 0xae);
    CHECK(!lcd_pixel(&lcd, 1, 0));

    nor_t nor = {0};
    nor.bytes = malloc(NOR_SIZE);
    CHECK(nor.bytes != NULL);
    memset(nor.bytes, 0xff, NOR_SIZE);
    nor_reset(&nor);
    nor_select(&nor, true); nor_write(&nor, 0x9f);
    CHECK(nor_read(&nor) == 0xef);
    CHECK(nor_read(&nor) == 0x40);
    CHECK(nor_read(&nor) == 0x15);
    nor_select(&nor, false);
    nor_select(&nor, true); nor_write(&nor, 0x06); nor_select(&nor, false);
    nor_select(&nor, true); nor_write(&nor, 0x02);
    nor_write(&nor, 0); nor_write(&nor, 0); nor_write(&nor, 255);
    nor_write(&nor, 0x55); nor_write(&nor, 0xaa); nor_select(&nor, false);
    CHECK(nor.bytes[255] == 0x55 && nor.bytes[0] == 0xaa);
    CHECK(!nor.wel);
    nor_select(&nor, true); nor_write(&nor, 0x03);
    nor_write(&nor, 0); nor_write(&nor, 0); nor_write(&nor, 0);
    CHECK(nor_read(&nor) == 0xaa); nor_select(&nor, false);
    nor_select(&nor, true); nor_write(&nor, 0x06); nor_select(&nor, false);
    nor_select(&nor, true); nor_write(&nor, 0x20);
    nor_write(&nor, 0); nor_write(&nor, 0); nor_write(&nor, 0);
    nor_select(&nor, false);
    CHECK(nor.bytes[0] == 0xff && nor.bytes[255] == 0xff);
    free(nor.bytes);
    puts("Allmiibo peripheral tests passed");
    return 0;
}
