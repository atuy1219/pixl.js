/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef YOKAI_SWORD_H
#define YOKAI_SWORD_H
#include <stdbool.h>
#include <stdint.h>
/* Construct an experimental YW4 NTAG213 from a known type code and stable seed. */
bool yokai_sword_generate(const char code[4],const uint8_t seed[8],uint8_t tag[180]);
#endif
