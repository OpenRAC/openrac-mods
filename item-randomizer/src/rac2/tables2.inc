/* SPDX-License-Identifier: GPL-3.0-or-later
 * Going Commando's experience tables and models, from the Archipelago world for the game
 * (ArchipelagoRAC2's native data, from APRac2, MIT): the game's own values, which the XP
 * multipliers and Extended Weapon Progression scale and extend (rac2_tweaks.inc). */

/* Each weapon record (0xE0 bytes in the table at 0x239BA0 on NTSC-U v1.01): the experience it
 * needs to level up, and the record it levels up to. */
static const struct { uint8_t record; uint16_t xp; uint8_t next; } k_weapon_xp[] = {
    {9, 2500, 73}, {16, 900, 72}, {22, 400, 65}, {23, 150, 66}, {24, 1050, 67}, {25, 3500, 70}, {26, 750, 68}, {27, 4000, 69}, {28, 2100, 62}, {29, 1400, 63}, {30, 280, 60}, {31, 1200, 61}, {32, 1000, 78}, {37, 1700, 76}, {41, 750, 64}, {42, 200, 71}, {45, 450, 77}, {79, 8000, 80}, {81, 12000, 82}, {83, 5000, 84}, {85, 10600, 86}, {87, 4400, 88}, {89, 6000, 90}, {91, 7000, 92}, {93, 4000, 94}, {95, 4000, 96}, {97, 5000, 98}, {99, 8000, 100}, {101, 8000, 102}, {103, 10000, 104}, {105, 8000, 106}, {107, 6000, 108}
};
/* Extended Weapon Progression: a level-2 record, the weapon's base record and its level-3 one, in
 * the order the extension is made (each row can raise a later row's base). */
static const struct { uint8_t tier2, base, tier3; } k_extended[] = {
    {60, 30, 79}, {71, 42, 81}, {65, 22, 83}, {67, 24, 85}, {66, 23, 87}, {64, 41, 89}, {68, 26, 91}, {61, 31, 93}, {63, 29, 95}, {76, 37, 97}, {69, 27, 99}, {62, 28, 101}, {70, 25, 103}, {78, 32, 105}, {77, 45, 107}, {18, 18, 114}, {12, 12, 115}, {53, 53, 116}, {14, 14, 117}, {17, 17, 118}
};
/* The experience of each nanotech level (66 levels). */
static const uint16_t k_nanotech_xp[] = {
    180, 210, 240, 270, 300, 330, 360, 390, 420, 450, 480, 500,
    520, 520, 520, 520, 520, 520, 520, 520, 520, 530, 530, 560,
    580, 600, 620, 640, 660, 680, 700, 720, 740, 760, 780, 800,
    840, 810, 945, 1080, 1215, 1350, 1485, 1620, 1755, 1890, 2025, 2160,
    2250, 2340, 2340, 2340, 2340, 2340, 2340, 2340, 2340, 2340, 2385, 2475,
    2520, 2610, 2700, 2790, 2880, 3000,
};
/* Each item's model (moby class), for a vendor slot's picture of its reward. */
static const uint16_t k_item_model[56] = {
    [2] = 0x025F, [3] = 0x0260, [5] = 0x1235, [7] = 0x112F, [8] = 0x096C, [9] = 0x0ED8, [12] = 0x00C0, [13] = 0x00D0, [14] = 0x00A3, [16] = 0x0A5D, [17] = 0x0232, [18] = 0x00B1, [19] = 0x00AD, [20] = 0x00C3, [21] = 0x0047, [22] = 0x0879, [23] = 0x05CB, [24] = 0x05CE, [25] = 0x0A5B, [26] = 0x05D1, [27] = 0x05CF, [28] = 0x0C4A, [29] = 0x05C9, [30] = 0x05D2, [31] = 0x0CB2, [32] = 0x0907, [36] = 0x0825, [37] = 0x0E14, [38] = 0x0870, [39] = 0x0FB0, [41] = 0x0C5A, [42] = 0x0CE3, [43] = 0x0EC8, [44] = 0x0A67, [45] = 0x0A5C, [46] = 0x00BC, [49] = 0x0047, [50] = 0x1238, [51] = 0x0BD3, [53] = 0x00B4, [54] = 0x0E70, [55] = 0x0950
};
