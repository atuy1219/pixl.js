/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef YOKAI_SWORD_H
#define YOKAI_SWORD_H
#include <stdint.h>
#define YOKAI_SWORD_TAG_SIZE 180
/* Returns a read-only internal Flash image, or NULL for an unknown code. */
const uint8_t *yokai_sword_data(const char code[4]);
#endif
