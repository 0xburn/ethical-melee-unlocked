// The mouse in Melee's menus, under the Beta lobby switch (owner 12-04: "full mouse control"). Outside a match only:
// the pointer is Melee's own character select hand (from the player's disc, as the launcher's), the left button is A,
// the right button is B and the wheel is Up / Down. The YouGame page takes the pointer itself (hover, click to join,
// wheel to turn the friends carousel); every other menu gets the presses on the first controller, one step upstream of
// the game, as a controller's own press. Any controller input hides the hand until the mouse moves again.
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <cstdint>
#include <vector>

namespace host {
struct PadState;
void refresh_pointer();   // window.cpp: the window sets its pointer again now (Windows: a WM_SETCURSOR)
}

namespace host::mouse_menu {

bool on();                                   // the Beta switch is on (MELEE_LOBBY_BETA=1) and the mouse is not switched off
void set_enabled(bool on);                   // Controls > Mouse in menus (settings key mouse_menus, on by default)
bool enabled();
// The window's messages, client pixels. Window thread.
void on_move(int x, int y);
void on_button(int which);                   // 0 left (A), 1 right (B), 2 the Back side button (B held 45 polls)
void on_wheel(int notches);                  // + away from the player (Up)
void on_client_size(int w, int h);
// The game's picture inside the window (client pixels), from the overlay each frame; without it the picture is taken
// as centred and as tall as the window.
void set_game_rect(float x0, float y0, float x1, float y1);
// Where the pointer is, in a 1440 x 1080 capture of the game's 4:3 picture (centred on x 720, scaled by the height,
// so the menus' places hold in widescreen too). False while the hand is hidden.
bool pointer(float* cx, float* cy);
// The pointer moved since the last call (the YouGame page hovers only then, so a controller keeps its cursor).
bool moved();
bool hand_shown();                           // the window shows the hand now (outside a match, after the mouse moved)
// What the mouse did since the last take: the YouGame page's share while it shows.
struct Events { int left = 0, right = 0, wheel = 0, back = 0; };
Events take();
void page_polled();                          // the YouGame page drew this frame: it takes the events itself
// The character select asked where the pointer is this frame (owner 12-04: one hand, not two): the game's own hand
// follows the mouse there, so the window hides its hand. The port the mouse's clicks press.
void css_polled();
bool take_css_back();                         // single click on the character-select Back sign
bool css_hand();   // the select's own hand is the pointer: the Windows one hides
// The select's overlay says, each frame, whether something it drew (the Controls card, the help text) lies over the
// hand (owner 12-08: the hand was drawn behind them). While it does the window's hand, the same picture, is the
// pointer on top of everything and the game hides its own (the 0x76 reply's 8th byte).
void set_hand_covered(bool covered);
bool hand_covered();
int press_port();
// Once a game poll, after the controllers were read: hides the hand on controller input, and presses what the mouse
// asked on the first controller (outside a match and the YouGame page).
void apply(PadState out[4]);
// The door card open on the select (the Friends room's Controls card, PC1), as the overlay drew it this frame, in
// client pixels: each shown row's box with its row number, the card's box and the highlighted row. A click on a row
// moves the highlight there and presses A; a click off the card closes it (B) and then clicks (owner 12-08).
struct CardRow { int row; float x0, y0, x1, y1; };
void set_door_card(const std::vector<CardRow>& rows, int current);
// The select's top-bar buttons (owner 12-08, Brawl's top bar): their boxes this frame, client pixels; a click on one
// presses its controller button (Rules: L, Lobby: R).
struct TopButton { float x0, y0, x1, y1; uint16_t press; };
void set_top_buttons(const std::vector<TopButton>& buttons);
// The hand for WM_SETCURSOR (pose 0 pointing, 1 grab while held, 2 open over something to click); null when the disc
// has no hand (the arrow shows).
void* cursor(int pose);
// The hand's picture (straight alpha ARGB, top row first) for a pointer `height` pixels tall, and its fingertip.
struct HandImage { int w = 0, h = 0, hot_x = 0, hot_y = 0; std::vector<uint32_t> argb; };
bool hand_image(int pose, int height, HandImage* out);
int hand_height();                           // the pointer's height for the window now

}  // namespace host::mouse_menu
