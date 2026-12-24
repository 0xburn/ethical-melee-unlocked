/* Shared Source Port draw and host mouse geometry, in the 1440 x 1080 menu coordinates. */
/* SPDX-License-Identifier: GPL-2.0-or-later */
#pragma once

typedef struct MuYgMenuRect {
    float x, y, w, h;
} MuYgMenuRect;

typedef struct MuYgMenuLayout {
    MuYgMenuRect panel, join, carousel;
} MuYgMenuLayout;

static inline MuYgMenuLayout mu_yg_menu_layout(int main_menu, int oj)
{
    const float x = 946.0f;
    /* The stock menu has extra space to the right. Keep its row-side edge fixed and its lower edge
     * above the stock descriptions. Preserve the approved Online Play bounds in both skins. */
    /* Owner 12-08: Online Play's panel a little bigger, still clear of the mode rows (its left edge stays) and of the
     * frame on the right (about 30 units free there). */
    /* Owner 12-24 ("match my mockup better"): on Online Play the panel is the NF4 mockup's size: from the mode rows' end to
     * the party box's right edge (1323), and from the mockup's top (232) down, the Join box included, at the picture's own
     * proportions. */
    const float w = main_menu ? 332.0f : 377.0f;
    const float h = main_menu ? (oj ? 436.0f : 510.0f) * 290.0f / 360.0f * 1.12f : w * (oj ? 596.0f : 700.0f) / 492.0f;
    const float carousel_h = main_menu ? 510.0f * 290.0f / 360.0f * 1.12f : w * 700.0f / 492.0f;
    const float join_h = w * 112.0f / 492.0f, join_y = main_menu ? 303.0f - (w - 290.0f) * 112.0f / 492.0f : 232.0f;
    const float y = main_menu ? 373.0f : join_y + join_h + 5.0f;
    const MuYgMenuLayout layout = {
        { x, y, w, h },
        { x, join_y, w, join_h },
        { x, y + 39.0f * carousel_h / 700.0f, w, 116.0f * carousel_h / 700.0f }
    };
    return layout;
}

static inline float mu_yg_menu_pointer_x(int main_menu, float x)
{
    /* The main menu's text-camera horizontal projection is 1.095x the height-normalized
     * pointer span (measured at both edges of the 4:3 panel). Unproject around the same center.
     * The Online Play input profile is unchanged. */
    return main_menu ? 720.0f + (x - 720.0f) / 1.095f : x;
}

static inline int mu_yg_menu_contains(MuYgMenuRect r, float x, float y)
{
    return x >= r.x && x < r.x + r.w && y >= r.y && y < r.y + r.h;
}
