/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "devices.h"
#include <string.h>

void lcd_reset(lcd_t *d) { memset(d, 0, sizeof(*d)); d->common_reverse = true; }
void lcd_write(lcd_t *d, bool data, uint8_t v) {
    if (data) {
        if (d->page < 8 && d->col < LCD_COLUMNS) {
            d->ram[d->page][d->col++] = v;
            ++d->writes;
        }
        return;
    }
    if (d->contrast_arg) { d->contrast_arg = false; return; }
    if (v == 0xe2) { lcd_reset(d); return; }
    if (v == 0x81) { d->contrast_arg = true; return; }
    if ((v & 0xf0) == 0xb0) d->page = v & 0x0f;
    else if ((v & 0xf0) == 0x10) d->col = (d->col & 0x0f) | ((v & 0x0f) << 4);
    else if ((v & 0xf0) == 0x00) d->col = (d->col & 0xf0) | (v & 0x0f);
    else if ((v & 0xc0) == 0x40) d->start_line = v & 0x3f;
    else if (v == 0xae || v == 0xaf) d->on = (v == 0xaf);
    else if (v == 0xa6 || v == 0xa7) d->reverse = (v == 0xa7);
    else if (v == 0xa4 || v == 0xa5) d->all_on = (v == 0xa5);
    else if (v == 0xa0 || v == 0xa1) d->adc_reverse = (v == 0xa1);
    else if ((v & 0xf0) == 0xc0) d->common_reverse = (v & 8) != 0;
}
bool lcd_pixel(const lcd_t *d, unsigned x, unsigned y) {
    if (!d->on || x >= LCD_WIDTH || y >= LCD_HEIGHT) return false;
    if (d->all_on) return true;
    unsigned c = d->adc_reverse ? LCD_COLUMNS - 1 - x : x;
    unsigned r = ((d->common_reverse ? y : LCD_HEIGHT - 1 - y) + d->start_line) % LCD_HEIGHT;
    bool bit = (d->ram[r / 8][c] >> (r % 8)) & 1;
    return bit != d->reverse;
}
bool lcd_pbm(const lcd_t *d, FILE *f) {
    if (fprintf(f, "P4\n128 64\n") < 0) return false;
    for (unsigned y = 0; y < LCD_HEIGHT; ++y)
        for (unsigned x = 0; x < LCD_WIDTH; x += 8) {
            uint8_t b = 0;
            for (unsigned i = 0; i < 8; ++i) b |= lcd_pixel(d, x+i, y) << (7-i);
            if (fputc(b, f) == EOF) return false;
        }
    return !ferror(f);
}
void nor_reset(nor_t *n) {
    n->command = n->count = 0; n->address = 0;
    n->selected = n->wel = n->asleep = false;
}
void nor_select(nor_t *n, bool selected) {
    if (!selected && n->selected) {
        if (n->command == 0x02 || n->command == 0x20 || n->command == 0x52 || n->command == 0xd8 || n->command == 0x01 || n->command == 0xc7 || n->command == 0x60) n->wel = false;
    }
    if (selected && !n->selected) {
        n->command = n->count = 0; n->address = 0;
    }
    n->selected = selected;
}
void nor_write(nor_t *n, uint8_t v) {
    if (!n->selected) return;
    if (n->count == 0) {
        n->command = v; n->count = 1;
        if (v == 0xab) n->asleep = false;
        if (n->asleep) return;
        if (v == 0x06) n->wel = true;
        if (v == 0x04) n->wel = false;
        if (v == 0xb9) n->asleep = true;
        if ((v == 0xc7 || v == 0x60) && n->wel) memset(n->bytes, 0xff, NOR_SIZE);
        return;
    }
    if (n->asleep) return;
    if (n->command == 0x03 || n->command == 0x02 || n->command == 0x20 || n->command == 0x52 || n->command == 0xd8 || n->command == 0x0b) {
        if (n->count < 4) {
            n->address = (n->address << 8) | v; ++n->count;
            if (n->count == 4 && n->wel && (n->command==0x20||n->command==0x52||n->command==0xd8)) {
                uint32_t size=n->command==0x20?4096u:n->command==0x52?32768u:65536u;
                uint32_t a=(n->address%NOR_SIZE)&~(size-1);
                memset(n->bytes+a,0xff,size);
            }
            return;
        }
        if (n->command == 0x0b && n->count == 4) { ++n->count; return; }
        if (n->command == 0x02 && n->wel) {
            n->bytes[n->address % NOR_SIZE] &= v;
            n->address = (n->address & ~255u) | ((n->address + 1) & 255u);
        }
    }
}
uint8_t nor_read(nor_t *n) {
    if (!n->selected || n->asleep) return 0xff;
    if (n->command == 0x05) return n->wel ? 2 : 0;
    if (n->command == 0x35) return 0;
    if (n->command == 0x9f) {
        static const uint8_t id[] = {0xef, 0x40, 0x15};
        if (n->count >= 1 && n->count <= 3) return id[n->count++ - 1];
        return 0xff;
    }
    if ((n->command == 0x03 && n->count >= 4) || (n->command == 0x0b && n->count >= 5))
        return n->bytes[n->address++ % NOR_SIZE];
    return 0xff;
}
