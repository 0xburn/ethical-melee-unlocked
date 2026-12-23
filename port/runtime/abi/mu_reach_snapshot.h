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

enum { MU_REACH_PORTS = 4, MU_REACH_FIGHTERS = 2 * MU_REACH_PORTS };

/* Keep the v1 export and layout for installed hosts. */
typedef struct MuReachSnapshot {
    int stage, teams;
    float left, right, top, bottom;
    /* Cached world-to-eye matrix and the projection of the match camera used
     * for this picture. Orthographic bounds already include any widening. */
    float view[3][4];
    int orthographic;
    float fov, aspect;
    float ortho_left, ortho_right, ortho_top, ortho_bottom;
    MuReachFighter fighters[MU_REACH_PORTS];
} MuReachSnapshot;

typedef struct MuReachKnockback {
    float x, y;
} MuReachKnockback;

/* Keep new values outside the caller-owned v1 buffer. The first four
 * velocities belong to the main fighters, then four for their partners. */
typedef struct MuReachFrame {
    MuReachSnapshot match;
    MuReachFighter partners[MU_REACH_PORTS];
    MuReachKnockback knockback[MU_REACH_FIGHTERS];
} MuReachFrame;
