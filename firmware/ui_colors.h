/* SPDX-License-Identifier: GPL-3.0-only
 * OpenPocket — the blocks' colours (RGB565), on the pedal's tiles and in the web editor (px_editor.h CAT_BLOCK). */
#pragma once
static const uint16_t BLK_COL[PX_NBLK] = {
    0x5D9F, 0x5D9F,   /* GT (GATE), DYN (COMP): blue (INPUT) */
    0xC31F,           /* PIT (PITCH): purple */
    0xFB20,           /* SYN: orange (the AMP button's) */
    0xFB1A,           /* SFX: pink (TONE) */
    0x6FE8,           /* EQ: light green (TONE) */
    0x7D5F,           /* MOD: lavender */
    0x47FF,           /* DRV (DRIVE, the DLY button's): cyan */
    0x8FE0,           /* FLT (FILTER, the REV button's): green */
    0xFEE0,           /* BST: yellow (PRE / BOOST, in the FX group with GT, CMP, SFX, EQ) */
};
