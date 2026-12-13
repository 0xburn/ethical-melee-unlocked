/* A pro AI's name tag: the small white robot after the name (owner 11-19).
 * Drawn by the game with the tag's own letters (the name tag text's render callback), at the place
 * the tag set this frame, so it is part of the tag: it cannot lag, drift or shake against the name
 * the way a picture drawn over the window from a reported position did. Display only. */
#include "mu_native.h"
#include <dolphin/gx.h>
#include <dolphin/os.h>
#include <dolphin/vi.h>
#include <melee/gm/gmvs.h>
#include <melee/pl/player.h>
#include <sysdolphin/baselib/gobj.h>
#include <sysdolphin/baselib/sislib.h>
#include <sysdolphin/baselib/jobj.h>
#include <sysdolphin/baselib/dobj.h>
int mu_nametag_position(int slot, float* x, float* y);   /* if/ifnametag.c */

/* The name tag's 3D model for a slot: the GX link 9 object at the tag's point (its array is ifnametag.c's own). */
static HSD_JObj* tag_model(int slot)
{
    float x = 0.0f, y = 0.0f;
    HSD_GObj* it;
    if (HSD_GObjGXLinkHead == NULL || !mu_nametag_position(slot, &x, &y)) return NULL;
    for (it = HSD_GObjGXLinkHead[9]; it != NULL; it = it->next_gx) {
        HSD_JObj* j = it->hsd_obj;
        if (j != NULL && j->translate.x == x && -j->translate.y == y) return j;
    }
    return NULL;
}

/* The tag's arrow: the model's one mesh (probe 11-30: the model is a root and one joint with a DObj; the tag's
 * letters are SIS text, not part of it). The game sets and clears that joint's HIDDEN every frame, so the arrow
 * is hidden through its mesh's own flag, which the game never touches (owner 11-30: hide it while they talk). */
static HSD_DObj* tag_arrow_mesh(HSD_JObj* root)
{
    if (root == NULL || root->child == NULL) return NULL;
    return root->child->u.dobj;
}
static HSD_DObj* hidden_arrow[4];
static void tag_arrow_show(int slot, int show)
{
    HSD_DObj* now = tag_arrow_mesh(tag_model(slot));
    HSD_DObj* mesh = show ? hidden_arrow[slot] : now;
    HSD_DObj* d;
    /* The tag that hid it is gone (its player stopped talking as the match or scene ended, which frees the
     * tag): the kept mesh is freed memory, and the new tag's arrow was never hidden (1.0.72 crash reports). */
    if (show && mesh != now) { hidden_arrow[slot] = NULL; return; }
    if (mesh == NULL) return;
    d = mesh->next;   /* the arrow: the mesh's second part (11-30 captures: the first is the P letters, the last their backing) */
    if (mesh->next == NULL) return;   /* a single part is the whole tag: never hidden */
    if (show) HSD_DObjClearFlags(d, DOBJ_HIDDEN); else HSD_DObjSetFlags(d, DOBJ_HIDDEN);
    hidden_arrow[slot] = show ? NULL : mesh;
}

int mu_nametag_position(int slot, float* x, float* y);        /* if/ifnametag.c: the tag, 640x480 units */
int mu_pro_tag_icon(int slot, float* dx, float* width);       /* if/ifnametag.c: the room left for the robot */
int mu_player_badge(int slot);                                /* shim/mu_entry.c: 1 the developer's tag, 2 Seimi's, 0 none */
const char* mu_test_getenv(const char* name);                 /* tests only: the host's test variables */
int mu_player_voice(int slot);                                /* shim/mu_entry.c: 1 that player is heard now */

#define ROBOT_SIZE 64            /* texels a side */
#define ROBOT_SPAN 12.0f         /* the picture's side in robot units; the robot is 11.2 wide */
#define ROBOT_TOP (-6.325f)      /* the picture's top edge in robot units (the robot is centred in it) */
#define ARROW_DY (-12.0f)        /* the tag's arrow's middle above the tag's point, 480 units */
#define ROBOT_DY (-32.8f)        /* the robot's middle above the tag's point, 480 units: the letters' middle (measured) */
#define ROBOT_HEIGHT 14.5f       /* at most the letters' height, 480 units (ten robot units) */
#define DEV_DY (-28.0f)          /* owner 12-04: in the P1 letters' place (they hide), over the arrow */

static unsigned char robot_image[ROBOT_SIZE * ROBOT_SIZE * 4];   /* GX RGBA8: 4x4 tiles, AR then GB */
static int robot_built;

static int in_box(float x, float y, float x0, float y0, float x1, float y1, float r)
{
    float dx, dy;
    if (x < x0 || x > x1 || y < y0 || y > y1) return 0;
    dx = x < x0 + r ? x0 + r - x : x > x1 - r ? x - (x1 - r) : 0.0f;
    dy = y < y0 + r ? y0 + r - y : y > y1 - r ? y - (y1 - r) : 0.0f;
    return dx * dx + dy * dy <= r * r;
}

static int in_disc(float x, float y, float cx, float cy, float r)
{
    return (x - cx) * (x - cx) + (y - cy) * (y - cy) <= r * r;
}

/* 0 nothing, 1 white, 2 dark, at a point in robot units (x right, y down, the head's middle near 0). */
static int robot_at(float x, float y)
{
    int v = 0;
    if (in_disc(x, y, 0.0f, -4.3f, 1.05f)) v = 1;                           /* antenna ball */
    if (in_box(x, y, -0.35f, -3.6f, 0.35f, -2.4f, 0.0f)) v = 1;             /* antenna */
    if (in_box(x, y, -5.6f, -0.9f, -4.0f, 1.9f, 0.6f)) v = 1;               /* ears */
    if (in_box(x, y, 4.0f, -0.9f, 5.6f, 1.9f, 0.6f)) v = 1;
    if (in_box(x, y, -4.4f, -2.9f, 4.4f, 4.7f, 1.6f)) v = 1;                /* head */
    if (in_disc(x, y, -1.75f, 0.2f, 1.2f) || in_disc(x, y, 1.75f, 0.2f, 1.2f)) v = 2;   /* eyes */
    if (in_box(x, y, -2.3f, 2.3f, 2.3f, 3.6f, 0.5f)) v = 2;                 /* mouth */
    if (in_box(x, y, -0.95f, 2.5f, -0.55f, 3.4f, 0.0f) || in_box(x, y, 0.55f, 2.5f, 0.95f, 3.4f, 0.0f)) v = 1;
    return v;
}

static void robot_build(void)
{
    int px, py, sx, sy;
    for (py = 0; py < ROBOT_SIZE; py++) {
        for (px = 0; px < ROBOT_SIZE; px++) {
            int white = 0, dark = 0;
            unsigned char* tile = robot_image + ((py / 4) * (ROBOT_SIZE / 4) + px / 4) * 64;
            const int at = (py % 4) * 4 + px % 4;
            unsigned r = 255, g = 255, b = 255;
            for (sy = 0; sy < 4; sy++) {
                for (sx = 0; sx < 4; sx++) {
                    const float x = ((float) px + ((float) sx + 0.5f) / 4.0f) / ROBOT_SIZE * ROBOT_SPAN - ROBOT_SPAN / 2;
                    const float y = ((float) py + ((float) sy + 0.5f) / 4.0f) / ROBOT_SIZE * ROBOT_SPAN + ROBOT_TOP;
                    const int v = robot_at(x, y);
                    if (v == 1) white++;
                    else if (v == 2) dark++;
                }
            }
            if (white + dark > 0) {   /* the covered part's colour; the edge's cover is the alpha */
                r = (unsigned) (255 * white + 24 * dark) / (unsigned) (white + dark);
                g = (unsigned) (255 * white + 24 * dark) / (unsigned) (white + dark);
                b = (unsigned) (255 * white + 34 * dark) / (unsigned) (white + dark);
            }
            tile[at * 2] = (unsigned char) ((white + dark) * 255 / 16);
            tile[at * 2 + 1] = (unsigned char) r;
            tile[32 + at * 2] = (unsigned char) g;
            tile[32 + at * 2 + 1] = (unsigned char) b;
        }
    }
    robot_built = 1;
}

/* The developer's tag: D, E and V, each its own 64x64 picture (white, the edge's cover as alpha), drawn over the
 * whole plate and tinted per letter with a hue that cycles (owner 11-29: rainbow). */
static unsigned char dev_image[3][ROBOT_SIZE * ROBOT_SIZE * 4];
static int dev_built;
static unsigned dev_frame;
static void* gear_text;   /* the tags' text object the gear roll was made for */
static int gear_on;

static float seg_dist2(float x, float y, float ax, float ay, float bx, float by)
{
    const float vx = bx - ax, vy = by - ay;
    float t = ((x - ax) * vx + (y - ay) * vy) / (vx * vx + vy * vy);
    if (t < 0.0f) t = 0.0f;
    if (t > 1.0f) t = 1.0f;
    return (x - ax - t * vx) * (x - ax - t * vx) + (y - ay - t * vy) * (y - ay - t * vy);
}

/* 1 inside the letter, at a point in letter units (x -6..6 right, y -6..6 down). */
static int dev_at(int letter, float x, float y)
{
    if (letter == 0)   /* D: a rounded box with its middle cut out, flat on the left */
        return (in_box(x, y, -4.2f, -5.2f, 4.2f, 5.2f, 3.6f) || in_box(x, y, -4.2f, -5.2f, 0.0f, 5.2f, 0.0f)) &&
               !(in_box(x, y, -1.9f, -3.0f, 2.0f, 3.0f, 1.6f) || in_box(x, y, -1.9f, -3.0f, 0.0f, 3.0f, 0.0f));
    if (letter == 1)   /* E */
        return in_box(x, y, -4.2f, -5.2f, -1.9f, 5.2f, 0.3f) || in_box(x, y, -4.2f, -5.2f, 4.0f, -3.0f, 0.3f) ||
               in_box(x, y, -4.2f, -1.1f, 2.8f, 1.1f, 0.3f) || in_box(x, y, -4.2f, 3.0f, 4.0f, 5.2f, 0.3f);
    /* V */
    return seg_dist2(x, y, -3.6f, -4.6f, 0.0f, 4.6f) <= 1.25f * 1.25f || seg_dist2(x, y, 3.6f, -4.6f, 0.0f, 4.6f) <= 1.25f * 1.25f;
}

static void dev_build(void)
{
    int letter, px, py, sx, sy;
    for (letter = 0; letter < 3; letter++) {
        for (py = 0; py < ROBOT_SIZE; py++) {
            for (px = 0; px < ROBOT_SIZE; px++) {
                int cover = 0;
                unsigned char* tile = dev_image[letter] + ((py / 4) * (ROBOT_SIZE / 4) + px / 4) * 64;
                const int at = (py % 4) * 4 + px % 4;
                for (sy = 0; sy < 4; sy++)
                    for (sx = 0; sx < 4; sx++) {
                        const float x = ((float) px + ((float) sx + 0.5f) / 4.0f) / ROBOT_SIZE * 12.0f - 6.0f;
                        const float y = ((float) py + ((float) sy + 0.5f) / 4.0f) / ROBOT_SIZE * 12.0f - 6.0f;
                        cover += dev_at(letter, x, y);
                    }
                tile[at * 2] = (unsigned char) (cover * 255 / 16);
                tile[at * 2 + 1] = 255;
                tile[32 + at * 2] = 255;
                tile[32 + at * 2 + 1] = 255;
            }
        }
    }
    dev_built = 1;
}

/* The holders' tags, as their launcher tags look (owner 12-06: "same colours and attributes as their launcher tag",
 * launcher_yglobby.cpp draw_tag): a rounded plate with the word DEV, in the P letters' place over the arrow.
 *  1 the developer (TAG_PURPLE_RAINBOW_GEAR): a purple-leaning rainbow drifting (4 s) under dark letters, a gear turning
 *    once every 2.4 s; in the last 8 s of some 45 s windows it blends into a gold, soft or plain look, and about one window
 *    in six a shine sweeps across once.
 *  2 Seimi (TAG_HEART_PURPLE): violet to electric purple, a pink heart that beats every 1.4 s, light letters. */
static unsigned char gear_image[ROBOT_SIZE * ROBOT_SIZE * 4], heart_image[ROBOT_SIZE * ROBOT_SIZE * 4];
static int icons_built;

static int gear_at(float x, float y)
{
    const float r = __builtin_sqrtf(x * x + y * y);
    float a, tooth;
    if (r < 1.7f || r > 5.6f) return 0;                    /* the hole, and past the teeth */
    if (r <= 4.2f) return 1;                               /* the body */
    a = __builtin_atan2f(y, x) * 8.0f / 6.2831853f;        /* eight teeth */
    tooth = a - __builtin_floorf(a);
    return tooth > 0.25f && tooth < 0.75f;
}
static int heart_at(float x, float y)
{
    const float u = x / 4.2f, v = -(y - 0.6f) / 4.2f;      /* the classic heart curve, point down, its box centred */
    const float s = u * u + v * v - 1.0f;
    return s * s * s - u * u * v * v * v <= 0.0f;
}
static void icon_build(unsigned char* image, int (*at)(float, float))
{
    int px, py, sx, sy;
    for (py = 0; py < ROBOT_SIZE; py++)
        for (px = 0; px < ROBOT_SIZE; px++) {
            int cover = 0;
            unsigned char* tile = image + ((py / 4) * (ROBOT_SIZE / 4) + px / 4) * 64;
            const int k = (py % 4) * 4 + px % 4;
            for (sy = 0; sy < 4; sy++)
                for (sx = 0; sx < 4; sx++)
                    cover += at(((float) px + ((float) sx + 0.5f) / 4.0f) / ROBOT_SIZE * 12.0f - 6.0f,
                                ((float) py + ((float) sy + 0.5f) / 4.0f) / ROBOT_SIZE * 12.0f - 6.0f);
            tile[k * 2] = (unsigned char) (cover * 255 / 16);
            tile[k * 2 + 1] = 255;
            tile[32 + k * 2] = 255;
            tile[32 + k * 2 + 1] = 255;
        }
}

static GXColor rgb(unsigned c) { GXColor g = { (u8) (c >> 16), (u8) (c >> 8), (u8) c, 255 }; return g; }
static unsigned mix(unsigned a, unsigned b, float k)
{
    unsigned out = 0;
    int sh;
    for (sh = 16; sh >= 0; sh -= 8) {
        const float ca = (float) ((a >> sh) & 255), cb = (float) ((b >> sh) & 255);
        out |= (unsigned) (ca + (cb - ca) * k + 0.5f) << sh;
    }
    return out;
}
/* A colour along an 8-stop cyclic band at u (0..1). */
static unsigned band_at(const unsigned* cols, float u)
{
    float f;
    int i;
    u -= __builtin_floorf(u);
    f = u * 8.0f;
    i = (int) f;
    return mix(cols[i & 7], cols[(i + 1) & 7], f - (float) i);
}

static void set_solid(GXColor c)
{
    GXSetTevColor(GX_TEVREG0, c);
    GXSetTevColorIn(GX_TEVSTAGE0, GX_CC_ZERO, GX_CC_ZERO, GX_CC_ZERO, GX_CC_C0);
    GXSetTevAlphaIn(GX_TEVSTAGE0, GX_CA_ZERO, GX_CA_ZERO, GX_CA_ZERO, GX_CA_A0);
    GXSetTevColorOp(GX_TEVSTAGE0, GX_TEV_ADD, GX_TB_ZERO, GX_CS_SCALE_1, GX_FALSE, GX_TEVPREV);
    GXSetTevAlphaOp(GX_TEVSTAGE0, GX_TEV_ADD, GX_TB_ZERO, GX_CS_SCALE_1, GX_FALSE, GX_TEVPREV);
}
static void set_picture(const unsigned char* image, GXColor c)
{
    GXTexObj tex;
    GXInitTexObj(&tex, (void*) image, ROBOT_SIZE, ROBOT_SIZE, GX_TF_RGBA8, GX_CLAMP, GX_CLAMP, GX_FALSE);
    GXInitTexObjLOD(&tex, GX_LINEAR, GX_LINEAR, 0, 0, 0, GX_FALSE, GX_FALSE, GX_ANISO_1);
    GXLoadTexObj(&tex, GX_TEXMAP0);
    GXSetTevColor(GX_TEVREG0, c);
    GXSetTevColorIn(GX_TEVSTAGE0, GX_CC_ZERO, GX_CC_TEXC, GX_CC_C0, GX_CC_ZERO);
    GXSetTevAlphaIn(GX_TEVSTAGE0, GX_CA_ZERO, GX_CA_TEXA, GX_CA_A0, GX_CA_ZERO);
    GXSetTevColorOp(GX_TEVSTAGE0, GX_TEV_ADD, GX_TB_ZERO, GX_CS_SCALE_1, GX_FALSE, GX_TEVPREV);
    GXSetTevAlphaOp(GX_TEVSTAGE0, GX_TEV_ADD, GX_TB_ZERO, GX_CS_SCALE_1, GX_FALSE, GX_TEVPREV);
}
/* A picture centred at (cx, cy), `half` a side (480 units), turned by `angle` radians. */
static void picture_quad(HSD_Text* text, float cx, float cy, float half, float ws, float angle)
{
    static const float uv[4][2] = { { 0, 0 }, { 1, 0 }, { 1, 1 }, { 0, 1 } };
    const float c = __builtin_cosf(angle), s = __builtin_sinf(angle);
    int i;
    GXBegin(GX_QUADS, GX_VTXFMT0, 4);
    for (i = 0; i < 4; i++) {
        const float px = (uv[i][0] * 2 - 1) * half, py = (uv[i][1] * 2 - 1) * half;
        GXPosition3f32(cx + (px * c - py * s) * ws, -(cy + px * s + py * c), text->pos_z);
        GXTexCoord2f32(uv[i][0], uv[i][1]);
    }
    GXEnd();
}

/* One quad (480 units, y down), corners given clockwise from the top left. */
__attribute__((unused)) static void wii_quad(HSD_Text* text, float ws, float x0, float y0, float x1, float y1, float x2, float y2, float x3, float y3)
{
    GXBegin(GX_QUADS, GX_VTXFMT0, 4);
    GXPosition3f32(x0 * ws, -y0, text->pos_z); GXTexCoord2f32(0, 0);
    GXPosition3f32(x1 * ws, -y1, text->pos_z); GXTexCoord2f32(0, 0);
    GXPosition3f32(x2 * ws, -y2, text->pos_z); GXTexCoord2f32(0, 0);
    GXPosition3f32(x3 * ws, -y3, text->pos_z); GXTexCoord2f32(0, 0);
    GXEnd();
}
/* A rounded pill (ends of radius h/2) as strips, centred on cx (unwidened units), filled with c0 at the top to c1 at
 * the bottom (the strips are vertical: the gradient is drawn as two halves). */
__attribute__((unused)) static void wii_pill(HSD_Text* text, float ws, float cx, float cy, float w, float h, unsigned c0, unsigned c1)
{
    const int strips = 24;
    const float r = h * 0.5f, left = cx - w * 0.5f;
    int i;
    for (i = 0; i < strips; i++) {
        const float u0 = (float) i / strips, u1 = (float) (i + 1) / strips, um = (u0 + u1) * 0.5f;
        const float from_edge = (um < 0.5f ? um : 1.0f - um) * w;
        float inset = 0.0f, top, bot, mid;
        if (from_edge < r) { const float q = r - from_edge; inset = r - __builtin_sqrtf(r * r - q * q); }
        top = cy - r + inset; bot = cy + r - inset; mid = (top + bot) * 0.5f;
        set_solid(rgb(c0));
        wii_quad(text, ws, (left + u0 * w), top, (left + u1 * w), top, (left + u1 * w), mid, (left + u0 * w), mid);
        set_solid(rgb(c1));
        wii_quad(text, ws, (left + u0 * w), mid, (left + u1 * w), mid, (left + u1 * w), bot, (left + u0 * w), bot);
    }
}
/* Melee for the Wii (owner 12-11: "a Wii badge next to the player name like the DEV tag, in the style of the Wii"):
 * the Wii menu's look, a white channel plate with its light blue edge and grey "Wii" letters, right of the P letters. */
__attribute__((unused)) static void wii_badge_draw(HSD_Text* text, float x, float y)
{
    const float ws = mu_widescreen() ? 0.26952344f / 0.4f : 1.0f;
    const float h = 11.0f, w = 25.0f, edge = 1.1f;
    const float cx = x / ws + 22.0f + w * 0.5f, cy = y + ROBOT_DY;   /* beside "P2" (about 30 units wide), on the letters' middle */
    const float lh = h * 0.56f, lt = cy - lh * 0.5f, lb = cy + lh * 0.5f, sw = 1.25f;   /* letters: height, top, bottom, stroke */
    float lx;
    wii_pill(text, ws, cx, cy, w + edge * 2.0f, h + edge * 2.0f, 0x34BEED, 0x34BEED);   /* the blue edge */
    wii_pill(text, ws, cx, cy, w, h, 0xFFFFFF, 0xDDE2E6);                              /* the white plate */
    set_solid(rgb(0x8A8F94));
    lx = cx - 7.6f;   /* "W": four strokes */
    wii_quad(text, ws, lx, lt, lx + sw, lt, lx + 2.2f + sw * 0.5f, lb, lx + 2.2f - sw * 0.5f, lb);
    wii_quad(text, ws, lx + 2.2f - sw * 0.5f, lb, lx + 2.2f + sw * 0.5f, lb, lx + 4.4f + sw * 0.5f, lt + lh * 0.25f, lx + 4.4f - sw * 0.5f, lt + lh * 0.25f);
    wii_quad(text, ws, lx + 4.4f - sw * 0.5f, lt + lh * 0.25f, lx + 4.4f + sw * 0.5f, lt + lh * 0.25f, lx + 6.6f + sw * 0.5f, lb, lx + 6.6f - sw * 0.5f, lb);
    wii_quad(text, ws, lx + 6.6f - sw * 0.5f, lb, lx + 6.6f + sw * 0.5f, lb, lx + 8.8f, lt, lx + 8.8f - sw, lt);
    lx = cx + 2.6f;   /* "ii": two stems under two dots */
    wii_quad(text, ws, lx, lt + lh * 0.32f, lx + sw, lt + lh * 0.32f, lx + sw, lb, lx, lb);
    wii_quad(text, ws, lx, lt, lx + sw, lt, lx + sw, lt + sw, lx, lt + sw);
    lx += 3.2f;
    wii_quad(text, ws, lx, lt + lh * 0.32f, lx + sw, lt + lh * 0.32f, lx + sw, lb, lx, lb);
    wii_quad(text, ws, lx, lt, lx + sw, lt, lx + sw, lt + sw, lx, lt + sw);
    /* The tag's letters are drawn after this callback with SIS's colour in C0 and their font texture: give them back
     * the textured stage (texture times C0), as the robot's picture leaves it. */
    GXSetTevColor(GX_TEVREG0, rgb(0xFFFFFF));
    GXSetTevColorIn(GX_TEVSTAGE0, GX_CC_ZERO, GX_CC_TEXC, GX_CC_C0, GX_CC_ZERO);
    GXSetTevAlphaIn(GX_TEVSTAGE0, GX_CA_ZERO, GX_CA_TEXA, GX_CA_A0, GX_CA_ZERO);
}

static void dev_tag_draw(HSD_Text* text, float x, float y, float dx, float width, int style)
{
    static const unsigned base[8] = { 0x7B4FD0, 0xA855FF, 0xFF5FD2, 0x5BC0FF, 0xA855FF, 0x7B4FD0, 0xA855FF, 0x7B4FD0 };
    static const unsigned gold[8] = { 0x7B4FD0, 0xA17BFF, 0xFF5FD2, 0xFFC371, 0xFFE08A, 0xA17BFF, 0x7B4FD0, 0x7B4FD0 };
    static const unsigned soft[8] = { 0xF07C86, 0xFFCE8C, 0xF5F38E, 0x83E8B4, 0x7FCBFF, 0xB497FF, 0xFF7FDB, 0xF07C86 };
    const float ws = mu_widescreen() ? 0.26952344f / 0.4f : 1.0f;
    const float t = (float) dev_frame / 60.0f;
    const float span = 2.0f * dx + width;          /* the room, 640x480 units */
    float side = span / 3.0f / ws * 1.08f * 0.78f; /* one letter, a little smaller than before: the plate holds it */
    float h, lead, pad, w, left, cy = y + DEV_DY;
    unsigned cols[8];
    float shine = -1.0f;
    /* Without the plate (owner 12-06: "try a version without the background"): the plate's colours go on the letters
     * and the icon. MELEE_TEST_DEV_PLATE=1 draws the plate. */
    static int plate = -1;
    if (plate < 0) { const char* v = mu_test_getenv("MELEE_TEST_DEV_PLATE"); plate = v != NULL && v[0] == '1'; }
    int letter, i;
    if (side > ROBOT_HEIGHT * 1.25f * 0.78f) side = ROBOT_HEIGHT * 1.25f * 0.78f;
    if (!dev_built) dev_build();
    if (!icons_built) { icon_build(gear_image, gear_at); icon_build(heart_image, heart_at); icons_built = 1; }
    h = side * 1.18f;                               /* the plate's height (480 units) */
    lead = style == 2 || gear_on ? h * 0.72f : 0.0f;   /* the icon's room on the left, as the launcher's tag_lead */
    pad = h * 0.22f;
    w = lead + 3.0f * side * 0.86f + pad * 2.0f;    /* unwidened width */
    left = x - w * 0.5f * ws;
    if (style == 2) {   /* hers (owner 12-06): a slow violet to pink shimmer drifting through, as her launcher tag */
        static const unsigned hers[8] = { 0x8B5CF6, 0xA855FF, 0xD27BFF, 0xFF8FD0, 0xD27BFF, 0xA855FF, 0x8B5CF6, 0x8B5CF6 };
        for (i = 0; i < 8; i++) cols[i] = hers[i];
    } else {
        const unsigned win = (unsigned) (t / 45.0f);
        unsigned long long hsh = (unsigned long long) win * 0x9E3779B97F4A7C15ull;
        const float in_win = t - (float) win * 45.0f;
        const unsigned* alt;
        float k = 0.0f;
        hsh ^= hsh >> 29; hsh *= 0xBF58476D1CE4E5B9ull; hsh ^= hsh >> 32;
        alt = hsh % 3 == 0 ? gold : hsh % 3 == 1 ? soft : base;
        if (hsh % 4 != 3 && in_win >= 37.0f)
            k = in_win < 38.5f ? (in_win - 37.0f) / 1.5f : in_win > 43.5f ? (45.0f - in_win) / 1.5f : 1.0f;
        for (i = 0; i < 8; i++) cols[i] = mix(base[i], alt[i], k);
        if (in_win >= 20.0f && in_win < 21.2f && (hsh >> 8) % 6 == 0) shine = (in_win - 20.0f) / 1.2f;
    }
    if (plate) {
    /* The plate: 32 strips, each its colour of the band (the band is twice the plate wide and drifts across it, as the
     * launcher's), its ends rounded (radius 0.29 of the height). */
    {
        const int strips = 32;
        const float r = h * 0.29f, top = cy - h * 0.5f, phase = style == 2 ? t / 5.0f : t / 4.0f;
        for (i = 0; i < strips; i++) {
            const float u0 = (float) i / strips, u1 = (float) (i + 1) / strips, um = (u0 + u1) * 0.5f;
            const float from_edge = (um < 0.5f ? um : 1.0f - um) * w;   /* unwidened */
            float inset = 0.0f;
            unsigned c;
            if (from_edge < r) { const float q = r - from_edge; inset = r - __builtin_sqrtf(r * r - q * q); }
            c = band_at(cols, um * 0.5f - phase);
            if (shine >= 0.0f) {   /* the white sweep: 0.4 of the plate wide, from off the left to off the right */
                const float bx = -0.6f + shine * 1.9f, d = (um - (bx + 0.2f)) / 0.2f;
                if (d > -1.0f && d < 1.0f) c = mix(c, 0xFFFFFF, (1.0f - (d < 0 ? -d : d)) * 150.0f / 255.0f);
            }
            set_solid(rgb(c));
            GXBegin(GX_QUADS, GX_VTXFMT0, 4);
            GXPosition3f32(left + u0 * w * ws, -(top + inset), text->pos_z); GXTexCoord2f32(0, 0);
            GXPosition3f32(left + u1 * w * ws, -(top + inset), text->pos_z); GXTexCoord2f32(1, 0);
            GXPosition3f32(left + u1 * w * ws, -(top + h - inset), text->pos_z); GXTexCoord2f32(1, 1);
            GXPosition3f32(left + u0 * w * ws, -(top + h - inset), text->pos_z); GXTexCoord2f32(0, 1);
            GXEnd();
        }
    }
    }
    /* The icon in the lead: the gear turning, or the heart beating. */
    {
        const float icx = left + (h * 0.30f + h * 0.18f) * ws;
        if (style == 2) {
            const float ph = t / 1.4f - __builtin_floorf(t / 1.4f);
            const float k = ph < 0.15f ? 1 + 0.25f * ph / 0.15f : ph < 0.30f ? 1.25f - 0.25f * (ph - 0.15f) / 0.15f
                          : ph < 0.45f ? 1 + 0.15f * (ph - 0.30f) / 0.15f : ph < 0.60f ? 1.15f - 0.15f * (ph - 0.45f) / 0.15f : 1.0f;
            set_picture(heart_image, rgb(0xFF8FD0));
            picture_quad(text, icx, cy, h * 0.42f * k * 0.95f, ws, 0.0f);
        } else if (gear_on) {
            set_picture(gear_image, rgb(plate ? 0x1B1424 : band_at(cols, 0.05f - t / 4.0f)));
            picture_quad(text, icx, cy, h * 0.78f * 0.5f, ws, t / 2.4f * 6.2831853f);
        }
    }
    /* DEV, after the icon: dark on his, light on hers. */
    for (letter = 0; letter < 3; letter++) {
        const float cx = left + (lead + pad + side * 0.43f + (float) letter * side * 0.86f) * ws;
        const float lu = (lead + pad + side * 0.43f + (float) letter * side * 0.86f) / w;   /* the letter's place on the plate */
        set_picture(dev_image[letter], rgb(plate ? (style == 2 ? 0xFFE3F6 : 0x1B1424)
                                                 : band_at(cols, lu * 0.5f - t / (style == 2 ? 5.0f : 4.0f))));
        picture_quad(text, cx, cy, side * 0.5f, ws, 0.0f);
    }
}

/* Voice chat (owner 11-29, spec 1b): a speaker over a talking player's tag, in the player's colour with a thin dark
 * edge and a dark shadow down and right, as the tag's letters have; centred on the tag's arrow. */
static unsigned char speaker_image[ROBOT_SIZE * ROBOT_SIZE * 4];
static int speaker_built;

static int speaker_inner(float x, float y)
{
    float d, h;
    if (x >= -5.6f && x <= -3.0f && y >= -1.9f && y <= 1.9f) return 1;                 /* the box */
    h = 1.9f + (x + 3.0f) * (4.7f - 1.9f) / 3.2f;                                      /* the cone */
    if (x >= -3.0f && x <= 0.2f && y >= -h && y <= h) return 1;
    if (x > 0.9f) {                                                                    /* two waves */
        d = __builtin_sqrtf((x - 0.2f) * (x - 0.2f) + y * y);
        if ((y < 0 ? -y : y) < (x - 0.2f) * 1.15f && ((d >= 2.2f && d <= 3.3f) || (d >= 4.3f && d <= 5.4f))) return 1;
    }
    return 0;
}

/* 0 nothing, 1 the colour, 2 the dark edge or shadow. */
static int speaker_at(float x, float y)
{
    if (speaker_inner(x, y)) return 1;
    if (speaker_inner(x - 0.6f, y) || speaker_inner(x + 0.6f, y) || speaker_inner(x, y - 0.6f) || speaker_inner(x, y + 0.6f) ||
        speaker_inner(x - 0.9f, y - 0.9f)) return 2;
    return 0;
}

static void speaker_build(void)
{
    int px, py, sx, sy;
    for (py = 0; py < ROBOT_SIZE; py++) {
        for (px = 0; px < ROBOT_SIZE; px++) {
            int lit = 0, dark = 0;
            unsigned char* tile = speaker_image + ((py / 4) * (ROBOT_SIZE / 4) + px / 4) * 64;
            const int at = (py % 4) * 4 + px % 4;
            unsigned c = 255;
            for (sy = 0; sy < 4; sy++) {
                for (sx = 0; sx < 4; sx++) {
                    const float x = ((float) px + ((float) sx + 0.5f) / 4.0f) / ROBOT_SIZE * ROBOT_SPAN - ROBOT_SPAN / 2;
                    const float y = ((float) py + ((float) sy + 0.5f) / 4.0f) / ROBOT_SIZE * ROBOT_SPAN - ROBOT_SPAN / 2;
                    const int v = speaker_at(x, y);
                    if (v == 1) lit++;
                    else if (v == 2) dark++;
                }
            }
            if (lit + dark > 0) c = (unsigned) (255 * lit + 16 * dark) / (unsigned) (lit + dark);
            tile[at * 2] = (unsigned char) ((lit + dark) * 255 / 16);
            tile[at * 2 + 1] = (unsigned char) c;
            tile[32 + at * 2] = (unsigned char) c;
            tile[32 + at * 2 + 1] = (unsigned char) c;
        }
    }
    speaker_built = 1;
}

static void speaker_draw(HSD_Text* text, int slot, float x, float y, float tag_half)
{
    static const float uv[4][2] = { { 0, 0 }, { 1, 0 }, { 1, 1 }, { 0, 1 } };
    static const GXColor port_colour[4] = { { 240, 60, 60, 255 }, { 70, 120, 255, 255 }, { 255, 215, 40, 255 }, { 60, 205, 80, 255 } };
    const float ws = mu_widescreen() ? 0.26952344f / 0.4f : 1.0f;
    const float side = 21.0f;                                  /* 480 units: covers the arrow */
    /* Owner 11-30: in the tag's arrow's place, centred under the letters, whatever the tag says. */
    const float cx = x - 3.0f * ws, cy = y + ARROW_DY;   /* the waves make the picture right-heavy: centred by eye */
    (void) tag_half;
    GXTexObj tex;
    int i;
    if (!speaker_built) speaker_build();
    GXInitTexObj(&tex, (void*) speaker_image, ROBOT_SIZE, ROBOT_SIZE, GX_TF_RGBA8, GX_CLAMP, GX_CLAMP, GX_FALSE);
    GXInitTexObjLOD(&tex, GX_LINEAR, GX_LINEAR, 0, 0, 0, GX_FALSE, GX_FALSE, GX_ANISO_1);
    GXLoadTexObj(&tex, GX_TEXMAP0);
    GXSetTevColor(GX_TEVREG0, port_colour[slot & 3]);
    GXSetTevColorIn(GX_TEVSTAGE0, GX_CC_ZERO, GX_CC_TEXC, GX_CC_C0, GX_CC_ZERO);
    GXSetTevAlphaIn(GX_TEVSTAGE0, GX_CA_ZERO, GX_CA_TEXA, GX_CA_A0, GX_CA_ZERO);
    GXSetTevColorOp(GX_TEVSTAGE0, GX_TEV_ADD, GX_TB_ZERO, GX_CS_SCALE_1, GX_FALSE, GX_TEVPREV);
    GXSetTevAlphaOp(GX_TEVSTAGE0, GX_TEV_ADD, GX_TB_ZERO, GX_CS_SCALE_1, GX_FALSE, GX_TEVPREV);
    GXBegin(GX_QUADS, GX_VTXFMT0, 4);
    for (i = 0; i < 4; i++) {
        GXPosition3f32(cx + (uv[i][0] * 2 - 1) * side * 0.5f * ws, -(cy + (uv[i][1] * 2 - 1) * side * 0.5f), text->pos_z);
        GXTexCoord2f32(uv[i][0], uv[i][1]);
    }
    GXEnd();
}

/* The name tag text's render callback: SIS has set its camera, vertex layout (position and one
 * texture coordinate, direct) and blending, and sets the letters' own state again after this. */
void mu_pro_tag_robot_draw(void* object)
{
    HSD_GObj* gobj = object;
    HSD_Text* text = gobj != NULL ? gobj->user_data : NULL;
    static const float uv[4][2] = { { 0, 0 }, { 1, 0 }, { 1, 1 }, { 0, 1 } };
    const GXColor white = { 255, 255, 255, 255 };
    int slot, i, state_set = 0;
    if (text == NULL) return;
    int new_match = 0;
    {   /* display only: one step a frame (the callback runs once per tag text, so counting calls ran the looks fast) */
        static u32 last_retrace;
        const u32 now = VIGetRetraceCount();
        if (now - last_retrace > 60u) new_match = 1;   /* no tags for a second: a new match */
        if (now != last_retrace) { last_retrace = now; dev_frame++; }
    }
    /* His gear shows in about one match in ten (owner 12-06), rolled when a new match's tags appear. */
    if (text != gear_text || new_match) {
        u32 h = (u32) OSGetTick() * 2654435761u;
        h ^= h >> 15;
        gear_text = text;
        gear_on = h % 10 == 0 || (mu_test_getenv("MELEE_TEST_DEV_GEAR") != NULL);
    }
    for (slot = 0; slot < 4; slot++) {
        float x = 0.0f, y = 0.0f, dx = 0.0f, width = 0.0f, u, half, cx, cy;
        float ws;
        if (Player_GetPlayerSlotType(slot) == Gm_PKind_NA) continue;
        if (!mu_nametag_position(slot, &x, &y)) continue;
        {
            const int icon = mu_pro_tag_icon(slot, &dx, &width) && width > 0.0f;
            const int badge = mu_player_badge(slot), dev = badge == 1 || badge == 2;   /* 3: the Wii badge */
            /* 3, Melee for the Wii: by the name on the HUD (mu_slippi_splash.c), never over the head (owner 12-13) */
            /* The developer's DEV always shows (owner 11-30), with the icon's room or, without one, a tag's usual room. */
            const float room_dx = icon ? dx : 6.0f, room_w = icon ? width : 12.0f;
            const float tag_half = dev ? (2.0f * room_dx + room_w) * 0.5f : (icon ? dx + width : 24.0f);   /* "P2" is about 30 units wide with its shadow */
            if (dev) {   /* the P letters hide (the mesh's first part; the game never touches its flag), DEV in their place */
                HSD_DObj* letters = tag_arrow_mesh(tag_model(slot));
                if (letters != NULL && letters->next != NULL) {
                    HSD_DObj* part;
                    HSD_DObjSetFlags(letters, DOBJ_HIDDEN);                                       /* the P letters */
                    for (part = letters->next->next; part != NULL; part = part->next) HSD_DObjSetFlags(part, DOBJ_HIDDEN);   /* their backing */
                }
                dev_tag_draw(text, x, y, room_dx, room_w, badge); state_set = 0;
            }
            if (mu_player_voice(slot)) { tag_arrow_show(slot, 0); speaker_draw(text, slot, x, y, tag_half); state_set = 0; }   /* talking */
            else if (hidden_arrow[slot] != NULL) tag_arrow_show(slot, 1);
            if (dev || !icon) continue;   /* the developer: DEV, no robot; no icon room: no robot */
        }
        /* The name sits half the robot's room left of the tag's point; the robot's middle is half the
         * name plus half its room right of the name's middle: the tag's point plus half the name. */
        /* True widescreen stretches this canvas sideways; the tag narrows its letters by ws to stay in
         * shape (NAMETAG_TEXT_SCALE_X), and so does the robot. */
        ws = mu_widescreen() ? 0.26952344f / 0.4f : 1.0f;
        u = ROBOT_HEIGHT / 10.0f;
        if (width / ws * 0.98f / 11.2f < u) u = width / ws * 0.98f / 11.2f;
        if (u < 0.05f) continue;
        half = u * ROBOT_SPAN / 2;
        cx = x + dx;
        cy = y + ROBOT_DY + (ROBOT_TOP + ROBOT_SPAN / 2) * u;   /* the picture's middle; the head's stays on the line */
        if (!state_set) {
            GXTexObj tex;
            if (!robot_built) robot_build();
            GXInitTexObj(&tex, (void*) robot_image, ROBOT_SIZE, ROBOT_SIZE, GX_TF_RGBA8, GX_CLAMP, GX_CLAMP, GX_FALSE);
            GXInitTexObjLOD(&tex, GX_LINEAR, GX_LINEAR, 0, 0, 0, GX_FALSE, GX_FALSE, GX_ANISO_1);
            GXLoadTexObj(&tex, GX_TEXMAP0);
            GXSetTevColor(GX_TEVREG0, white);
            GXSetTevColorIn(GX_TEVSTAGE0, GX_CC_ZERO, GX_CC_TEXC, GX_CC_C0, GX_CC_ZERO);
            GXSetTevAlphaIn(GX_TEVSTAGE0, GX_CA_ZERO, GX_CA_TEXA, GX_CA_A0, GX_CA_ZERO);
            GXSetTevColorOp(GX_TEVSTAGE0, GX_TEV_ADD, GX_TB_ZERO, GX_CS_SCALE_1, GX_FALSE, GX_TEVPREV);
            GXSetTevAlphaOp(GX_TEVSTAGE0, GX_TEV_ADD, GX_TB_ZERO, GX_CS_SCALE_1, GX_FALSE, GX_TEVPREV);
            state_set = 1;
        }
        GXBegin(GX_QUADS, GX_VTXFMT0, 4);
        for (i = 0; i < 4; i++) {
            GXPosition3f32(cx + (uv[i][0] * 2 - 1) * half * ws, -(cy + (uv[i][1] * 2 - 1) * half), text->pos_z);
            GXTexCoord2f32(uv[i][0], uv[i][1]);
        }
        GXEnd();
    }
}

/* Snapshot exclusions: the baked picture is not game state. */
MU_EXCLUSIONS(pro_tag_robot,
              MU_EXCLUDE(robot_image),
              MU_EXCLUDE(robot_built),
              MU_EXCLUDE(speaker_image),
              MU_EXCLUDE(speaker_built),
              MU_EXCLUDE(dev_image),
              MU_EXCLUDE(dev_built),
              MU_EXCLUDE(dev_frame), MU_EXCLUDE(gear_text), MU_EXCLUDE(gear_on),
              MU_EXCLUDE(gear_image), MU_EXCLUDE(heart_image), MU_EXCLUDE(icons_built))

/* A text's whole buffer reserved at once (12-13): SIS grows a buffer 128 bytes at a time into a new block and never
 * reuses the old one for a larger size, so a text that keeps growing (the name tags, a sub-text per respawn) used up
 * the match's text heap ("Memory Empty" at sislib.c:86, 1.0.71). Contents only shrink in place, so a reserved buffer
 * never moves. Display only. */
void mu_sis_reserve(HSD_Text* t, unsigned size)
{
    SisBuffer* a = t != NULL ? t->alloc_data : NULL;
    u8* nb;
    unsigned used;
    if (a == NULL || a->data == NULL || a->size >= size) return;
    used = (unsigned) (a->end - a->data) + 1u;
    nb = HSD_SisLib_Alloc((s32) size);
    __builtin_memcpy(nb, a->data, used);
    HSD_SisLib_Free(a->data);
    a->end = nb + (used - 1u);
    a->data = nb;
    a->size = size;
    t->sis_buffer = nb;
}
