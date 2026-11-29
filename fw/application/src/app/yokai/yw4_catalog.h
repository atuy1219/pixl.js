/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef YW4_CATALOG_H
#define YW4_CATALOG_H
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#define YW4_TAG_SIZE 180
#define YW4_MISSING UINT16_MAX
typedef struct {
    char code[4];
    const char *name;
    uint16_t payload_index;
    uint8_t category;
    uint8_t daily;
} yw4_catalog_entry_t;
extern const yw4_catalog_entry_t yw4_catalog[];
extern const size_t yw4_catalog_count;
/* Restore an original archived image into caller-owned RAM. */
bool yw4_catalog_image(size_t index, uint8_t out[YW4_TAG_SIZE]);
/* Regenerate the UID of a verified built-in virtual tag in RAM only. */
bool yw4_catalog_reset_uid(uint8_t image[YW4_TAG_SIZE]);
#endif
