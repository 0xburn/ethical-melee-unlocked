// Online menu row labels made at run time (the Lobbies page, owner 11-29: lobby names on the menu's own plates).
// The same image the baked rows use (sourceport/game/shim/mu_menu_label_art.h: GX IA4, 176x30 in a 176x32 buffer,
// 8x4 texel tiles, alpha in the high nibble), lettered with the game's own font from the DOL (the table the
// pause menus read, practice_menu.cpp font_load): white letters with a dark rim, which the plate's material tints
// as it does the baked words. Display only.
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <cstdint>
#include <string>
#include <vector>

namespace menu_label_art {
constexpr int kWidth = 176, kHeight = 30, kBytes = 176 * 32;
// The label for `text` (ASCII; others drawn as spaces), shrunk to fit the width. Empty when the disc has no font.
std::vector<uint8_t> make(const std::string& text);
}
