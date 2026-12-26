/* Where the camera and the fighters are, for a picture that follows a rollback (display only).
 * Its own export, so an older host or game library goes on without it. */
#pragma once
#define MU_MOTION_PORTS 6

typedef struct MuMotionFighter {
    int present, motion;      /* motion: the action state */
    float x, y, z, facing, anim;
} MuMotionFighter;
typedef struct MuMotionFrame {
    int valid, frame;         /* frame: the engine's frame, for telling neighbours */
    float view[3][4];         /* the match camera's cached world-to-eye matrix, its shake included */
    MuMotionFighter fighters[MU_MOTION_PORTS][2];   /* [1]: Nana */
} MuMotionFrame;
