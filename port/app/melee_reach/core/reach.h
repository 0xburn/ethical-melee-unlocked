#pragma once

// Shared C ABI. All numbers in queries are float32, including integer codes.
// Fighter IDs are internal (fp+4), actions and counters are the raw in-game values.
// A map is attached to the attacker's position on the current frame. Row 0 is
// at the top. Each pixel covers half a world unit along each axis.
enum {
    REACH_WIDTH = 384, REACH_HEIGHT = 288, REACH_LEFT = -96, REACH_TOP = 88,
    REACH_RISK = 0, REACH_TIME = 1, REACH_CROUCH = 2,
    REACH_STRIKES = 1, REACH_GRABS = 2, REACH_BOTH = 3,
    REACH_PAIRED = 4, // allow partner attacks when Nana can join Popo
    REACH_MAX_FRAMES = 30, REACH_FILTER_BYTES = 64,
    // Ten-bit action field. Kirby uses 511 for aerial Chef.
    REACH_BOOST_GRAB = 1023,
    REACH_PATH_FLOATS = 32768
};

// Index bits from the attacker's catalog, least significant bit first.
// Persist keys (action << 10 | script ID << 8 | first frame), not indices.
struct ReachFilter { unsigned char bits[REACH_FILTER_BYTES]; };
struct ReachHitbox {
    const char *move, *label;
    unsigned key;
    unsigned char damage, first, last, category; // ground, air, special, grab
};

struct ReachFighter {
    float character, action, frame, x, y, facing; // facing is -1 or 1
    float grounded, vx, vy, groundVx, jumps, percent; // remaining jumps
    float hitlag, hitstun; // remaining frames, only supply real hitstun
};
struct ReachQuery {
    ReachFighter attacker;
    float defenderCharacter, defenderPercent; // use -1 for an unknown character
    float stage; // external stage ID (2, 3, 8, 28, 31, 32), 0 when unknown
    float frames, mode, attacks, port; // 1..30, risk/time, bit mask, 1..4
    float left, right, top, bottom; // optional blast zone override, all zero for auto
};
#if defined(_WIN32) && defined(REACH_SHARED)
#define REACH_API __declspec(dllexport)
#else
#define REACH_API
#endif
extern "C" {
REACH_API int reach_supported(int internalCharacter);
REACH_API int reach_hitbox_count(int internalCharacter);
REACH_API const ReachHitbox* reach_hitboxes(int internalCharacter);
// Writes REACH_WIDTH * REACH_HEIGHT * 4 bytes of straight-alpha RGBA.
// Return 1 for a supported query (possibly empty), 0 for invalid/unsupported.
// Optional details is the same size, with 4 bytes per cell, see the README.
REACH_API int reach_render(const ReachQuery* query, unsigned char* rgba, unsigned char* details);
// The game integrates knockback separately from a fighter's own velocity.
// Use this variant when the snapshot supplies both components.
REACH_API int reach_render_motion(const ReachQuery* query, unsigned char* rgba, unsigned char* details,
                                  float knockbackX, float knockbackY);
// Null includes every hitbox allowed by query.attacks. An empty filter draws nothing.
REACH_API int reach_render_filtered(const ReachQuery* query, unsigned char* rgba, unsigned char* details,
                                    float knockbackX, float knockbackY, const ReachFilter* filter);
// Paint the fresh render buffer in place. Does not touch inspection data.
// Supply space for REACH_PATH_FLOATS floats. Returns floats used. Each closed
// path is [kind, length, x0, y0, x1, y1, ...] in local 384 x 288 grid units.
// Kind 0 is the port outline. The client sets line width in display pixels.
REACH_API int reach_paint(unsigned char* rgba, int mode, float* paths);
}
