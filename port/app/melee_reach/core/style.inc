// Presentation only. The inspector always samples the original contact grid.
// Keep this pass independent of platform, viewport size and UI scale. Native,
// Qt and Fast 3D all stroke the same subpixel paths at display resolution.
namespace {
struct Shape {
    // Bits in clockwise order name the occupied quadrants around a grid
    // corner, starting at top left. The upper nibble marks walked half-edges.
    Byte corners[H + 1][W + 1];
    int x0 = W, x1 = -1, y0 = H, y1 = -1;
    float* paths;
    int used = 0;

    Shape(const Byte* pixels, float* output) : paths(output) {
        clear(&corners[0][0], sizeof corners);
        for (int y = 0; y < H; ++y) {
            int left = W, right = -1;
            const Byte* row = pixels + 4 * W * y;
            for (int x = 0; x < W; ++x) {
                if (!row[x * 4 + 3]) continue;
                left = lo(left, x);
                right = x;
                corners[y][x] |= 4;
                corners[y][x+1] |= 8;
                corners[y+1][x] |= 2;
                corners[y+1][x+1] |= 1;
            }
            if (right < 0) continue;
            x0 = lo(x0, left); x1 = hi(x1, right);
            y0 = lo(y0, y); y1 = y;
        }
    }

    // Each edge midpoint has exactly one successor. Diagonally touching
    // islands stay separate and interior holes get their own closed path.
    // Using the output as temporary storage bounds even malformed input.
    int loop(int ox, int oy, int start, float* out, int capacity) {
        static constexpr int dx[] = {0,1,0,-1}, dy[] = {-1,0,1,0};
        int x = ox, y = oy, side = start, n = 0;
        do {
            auto& c = corners[y][x];
            c |= Byte(16 << side);
            if (n < capacity) {
                out[n*2] = x + .5f * dx[side];
                out[n*2 + 1] = y + .5f * dy[side];
            }
            ++n;
            do { side = (side + 3) & 3; } while (c & (1 << side));
            x += dx[side]; y += dy[side];
            side ^= 2;
        } while (x != ox || y != oy || side != start);
        return n <= capacity ? n : 0;
    }

    // Circular low-pass filter, followed by an evenly spaced decimation
    // and a short cubic smoothing kernel. Scale down for tiny hitboxes.
    static int smooth(float* p, int n) {
        if (n < 12) return n;
        const int radius = lo(6, n / 13);
        const int count = (n + 1) / 2;
        const float scale = 1.f / (1 + radius * 2);
        Point centers[REACH_PATH_FLOATS / 4];
        float sx = 0, sy = 0;
        auto advance = [n](int a) { return a >= n ? a - n : a; };
        int a = advance(n - radius), b = a;
        for (int i = 0; i < 2 * radius + 1; ++i) {
            sx += p[2*b]; sy += p[2*b+1];
            b = advance(b + 1);
        }
        for (int i = 0; i < n; ++i) {
            if (!(i & 1)) centers[i/2] = {sx * scale, sy * scale};
            sx += p[2*b] - p[2*a]; sy += p[2*b+1] - p[2*a+1];
            a = advance(a + 1); b = advance(b + 1);
        }
        for (int i = 0; i < count; ++i) {
            const auto& l = centers[i ? i - 1 : count - 1];
            const auto& m = centers[i];
            const auto& r = centers[i + 1 == count ? 0 : i + 1];
            p[2*i] = (l.x + 4.f*m.x + r.x) / 6.f;
            p[2*i + 1] = (l.y + 4.f*m.y + r.y) / 6.f;
        }
        return count;
    }

    int contours() {
        for (int y = y0; y <= y1 + 1; ++y) for (int x = x0; x <= x1 + 1; ++x) {
            const int c = corners[y][x] & 15;
            if (c == 0 || c == 15) continue;
            for (int side = 0; side < 4; ++side) {
                if (!(c & (1 << side)) || (c & (1 << ((side + 1) & 3))) ||
                        (corners[y][x] & (16 << side))) continue;
                if (REACH_PATH_FLOATS - used < 10) return used;
                auto* out = paths + used + 2;
                const int n = loop(x, y, side, out, (REACH_PATH_FLOATS - used - 2) / 2);
                if (n < 4) continue;
                // Suppress pinholes between adjacent stamps. Preserve even
                // the smallest disconnected attack, which winds clockwise.
                if (n < 32) {
                    float area = 0;
                    for (int i = 0, j = n-1; i < n; j = i++)
                        area += out[2*j] * out[2*i+1] - out[2*i] * out[2*j+1];
                    if (area < 0 && area > -60) continue;
                }
                const int count = smooth(out, n);
                paths[used] = 0;
                paths[used+1] = float(count);
                used += count * 2 + 2;
            }
        }
        return used;
    }

    // Equal-weight moving sum in four independent channels. Two passes per
    // axis form a soft triangular filter, in linear time for any radius.
    static void blur(Byte* p, int len, int step, int radius) {
        Byte original[W * 4];
        int total[4] = {};
        for (int i = -radius; i < len; ++i) {
            const int next = i + radius, prev = i - radius - 1;
            if (next < len) {
                const Byte* at = p + next * step;
                save(original + next * 4, load(at));
                for (int k = 0; k < 4; ++k) total[k] += at[k];
            }
            if (prev >= 0)
                for (int k = 0; k < 4; ++k) total[k] -= original[prev * 4 + k];
            if (i >= 0)
                for (int k = 0; k < 4; ++k) p[i * step + k] = Byte((total[k] + radius) / (2 * radius + 1));
        }
    }

    void paint(Byte* pixels, int mode) {
        const bool time = mode == REACH_TIME;
        U32 light = colors[Light];
        // Separate the tier intensities before filtering. Do not blend the
        // player's stroke into the attack colors or color empty locations.
        for (int y = y0; y <= y1; ++y) for (int x = x0; x <= x1; ++x) {
            Byte* p = pixels + (y*W+x)*4;
            // Reuse contour scratch as a short distance transform. Feather
            // inward to avoid a second, blocky rim alongside the vector line.
            const int left = x == x0 ? 0 : corners[y][x-1];
            const int above = y == y0 ? 0 : corners[y-1][x];
            corners[y][x] = p[3] ? Byte(lo(5, 1 + lo(left, above))) : 0;
            if (!p[3]) continue;
            const U32 rgb = (U32(p[0]) << 16) | (p[1] << 8) | p[2];
            const int tier = rgb == colors[Grab] ? Grab : rgb == colors[KO] ? KO :
                rgb == colors[Tumble] ? Tumble : Light;
            if (time && tier == Light) light = rgb;
            const int strength = p[3];
            const int value = tier == KO ? 96 + strength * 58 / 240 :
                tier == Tumble ? 48 + strength / 4 :
                tier == Grab ? 58 + strength * 54 / 240 :
                time ? 24 + strength * 96 / 240 : 33 + strength * 64 / 240;
            save(p, 0);
            p[tier-1] = Byte(value);
        }
        const int width = x1 - x0 + 1, height = y1 - y0 + 1;
        constexpr int radius = 5;
        for (int y = y0; y <= y1; ++y) {
            auto* row = pixels + (y*W+x0)*4;
            blur(row, width, 4, radius);
            blur(row, width, 4, radius);
        }
        for (int x = x0; x <= x1; ++x) {
            auto* col = pixels + (y0*W+x)*4;
            blur(col, height, W*4, radius);
            blur(col, height, W*4, radius);
        }
        for (int y = y1; y >= y0; --y) for (int x = x1; x >= x0; --x) {
            auto* p = pixels + (y*W+x)*4;
            const int low = p[0], grab = p[1], knock = p[2], ko = p[3];
            const int sum = low + grab + knock + ko;
            const int right = x == x1 ? 0 : corners[y][x+1];
            const int below = y == y1 ? 0 : corners[y+1][x];
            const int depth = corners[y][x] = Byte(lo(int(corners[y][x]), 1 + lo(right, below)));
            if (!depth || sum < 2) { save(p, 0); continue; }
            for (int k = 0; k < 3; ++k) {
                const int shift = (2-k)*8;
                const auto channel = [shift](U32 c) { return int((c >> shift) & 255); };
                p[k] = Byte((low * channel(light) + grab * channel(colors[Grab]) +
                             knock * channel(colors[Tumble]) + ko * channel(colors[KO]) + sum/2) / sum);
            }
            static constexpr int fade[] = {0, 12, 40, 85, 113, 128};
            p[3] = Byte(lo(255, (sum * fade[depth] + 64) >> 7));
        }
    }
};
} // namespace

extern "C" int reach_paint(Byte* rgba, int mode, float* paths) {
    if (!rgba || !paths || mode < 0 || mode > REACH_CROUCH) return 0;
    Shape field(rgba, paths);
    if (field.x1 < 0) return 0;
    const int used = field.contours();
    field.paint(rgba, mode);
    return used;
}
