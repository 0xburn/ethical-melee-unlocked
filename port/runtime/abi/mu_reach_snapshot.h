/* Optional native game export. The host owns this copy, never a game pointer.
 * All fields are native 32-bit numbers in both builds. No console headers here.
 * SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once

typedef struct MuReachFighter {
    int present, team, kind, motion;
    float frame, x, y, facing;
    int grounded, jumps;
    float vx, vy, ground_vx, percent, hitlag, stun;
} MuReachFighter;

typedef struct MuReachSnapshot {
    int stage, teams;
    float left, right, top, bottom;
    /* Cached world-to-eye matrix and the projection of the match camera used
     * for this picture. Orthographic bounds already include any widening. */
    float view[3][4];
    int orthographic;
    float fov, aspect;
    float ortho_left, ortho_right, ortho_top, ortho_bottom;
    MuReachFighter fighters[4];
} MuReachSnapshot;
