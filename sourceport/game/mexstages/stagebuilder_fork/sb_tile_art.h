/* The Custom stage tile's picture, drawn in code (original art, no game data): a blueprint sky with a stage
 * being built on it. rgba: w*h*4 bytes, row-major, straight alpha. */
static float sb_art_clamp01(float v) { return v < 0.0f ? 0.0f : (v > 1.0f ? 1.0f : v); }

static void sb_art_blend(unsigned char* p, float r, float g, float b, float a)
{
    p[0] = (unsigned char) (p[0] + (r * 255.0f - p[0]) * a);
    p[1] = (unsigned char) (p[1] + (g * 255.0f - p[1]) * a);
    p[2] = (unsigned char) (p[2] + (b * 255.0f - p[2]) * a);
}

static void sb_tile_art(unsigned char* rgba, int w, int h)
{
    for (int y = 0; y < h; y++) {
        for (int x = 0; x < w; x++) {
            unsigned char* p = rgba + 4 * (y * w + x);
            const float u = ((float) x + 0.5f) / (float) w, v = ((float) y + 0.5f) / (float) h;
            /* sky: deep blue at the top to teal at the bottom */
            p[0] = (unsigned char) (255.0f * (0.09f + 0.02f * v));
            p[1] = (unsigned char) (255.0f * (0.16f + 0.26f * v));
            p[2] = (unsigned char) (255.0f * (0.42f + 0.14f * v));
            p[3] = 255;
            /* blueprint grid: 12 cells across, square cells */
            const float cell = (float) w / 12.0f;
            const float gx = (float) x / cell, gy = (float) y / cell;
            const float fx = gx - (float) (int) gx, fy = gy - (float) (int) gy;
            if (fx < 1.0f / cell || fy < 1.0f / cell) {
                sb_art_blend(p, 0.55f, 0.78f, 1.0f, 0.22f);
            }
            /* soft light from the top centre */
            {
                const float dx = u - 0.5f, dy = v - 0.05f;
                const float glow = sb_art_clamp01(1.0f - (dx * dx * 2.2f + dy * dy * 3.0f));
                sb_art_blend(p, 0.6f, 0.85f, 1.0f, 0.18f * glow);
            }
            /* main stage: a slab with a tapering underside */
            if (v >= 0.62f && v < 0.70f && u >= 0.16f && u < 0.84f) {
                const float edge = (v < 0.635f) ? 1.0f : 0.0f;
                sb_art_blend(p, 0.98f, 0.68f + 0.2f * edge, 0.25f + 0.4f * edge, 1.0f);
            } else if (v >= 0.70f && v < 0.88f) {
                const float t = (v - 0.70f) / 0.18f; /* 0 at the slab, 1 at the tip */
                const float half = 0.34f - 0.22f * t;
                if (u >= 0.5f - half && u < 0.5f + half) {
                    const float shade = 0.75f - 0.25f * t;
                    sb_art_blend(p, 0.72f * shade, 0.40f * shade, 0.14f * shade, 1.0f);
                }
            }
            /* two floating platforms */
            if (v >= 0.43f && v < 0.47f && ((u >= 0.22f && u < 0.42f) || (u >= 0.58f && u < 0.78f))) {
                sb_art_blend(p, 0.92f, 0.97f, 1.0f, 1.0f);
            }
            /* a platform being placed: dashed yellow outline */
            {
                const float x0 = 0.38f, x1 = 0.62f, y0 = 0.22f, y1 = 0.28f;
                const float lw = 1.2f / (float) h, lu = 1.2f / (float) w;
                const int on_h = (u >= x0 && u < x1) && ((v >= y0 && v < y0 + lw) || (v >= y1 - lw && v < y1));
                const int on_v = (v >= y0 && v < y1) && ((u >= x0 && u < x0 + lu) || (u >= x1 - lu && u < x1));
                const int dash = ((int) (u * 40.0f) + (int) (v * 40.0f)) % 2 == 0;
                if ((on_h || on_v) && (dash || on_v)) {
                    sb_art_blend(p, 1.0f, 0.88f, 0.35f, 1.0f);
                }
            }
            /* a plus sign, top right: something new goes here */
            {
                const float cx = 0.80f, cy = 0.20f, arm = 0.07f;
                const float tw = 1.6f / (float) w, th = 1.6f / (float) h;
                const float du = u - cx, dv = v - cy;
                if ((du > -arm && du < arm && dv > -th && dv < th) ||
                    (dv > -arm * (float) w / (float) h && dv < arm * (float) w / (float) h && du > -tw && du < tw)) {
                    sb_art_blend(p, 1.0f, 0.88f, 0.35f, 1.0f);
                }
            }
            /* vignette */
            {
                const float dx = u - 0.5f, dy = v - 0.5f;
                const float d = sb_art_clamp01((dx * dx + dy * dy) * 2.0f - 0.25f);
                sb_art_blend(p, 0.02f, 0.04f, 0.12f, 0.45f * d);
            }
        }
    }
}
