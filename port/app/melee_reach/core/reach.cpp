// A single, bounded lookahead model for live practice and recorded games.
// Movement branches adapted with permission from Nick Rossi's melee-reach
// (MeleeHeatmap_v27, 7456d4e). No emulator, networking or rendering dependencies.
#include "reach.h"
#if !defined(__wasm__)
#include <cmath>
#include <cstring>
#endif

namespace {

using Byte = unsigned char;
using U16 = unsigned short;
using U32 = unsigned int;
static_assert(sizeof(U32) == 4 && sizeof(U16) == 2 && sizeof(ReachQuery) == 100, "reach ABI");
constexpr int W = REACH_WIDTH, H = REACH_HEIGHT, Horizon = REACH_MAX_FRAMES;
enum FighterId {
    Mario, Fox, Falcon, DonkeyKong, Kirby, Bowser, Link, Sheik, Ness, Peach,
    Popo, Nana, Pikachu, Samus, Yoshi, Puff, Mewtwo, Luigi, Marth, Zelda,
    YoungLink, Doc, Falco, Pichu, GameWatch, Ganondorf, Roy
};

struct Defender { float weight, gravity, fall; };
struct MultiJump { int id, next; float vx, accel, max, vy[5]; };
struct Stats {
    int id;
    float walkAccel, walk, friction, dash, dashAccel, run;
    int squat;
    float jumpX, jumpY, momentum, jumpMax, hop, doubleY, doubleX;
    int jumps;
    float airAccel, airMax, airFriction, fastFall, ledgeX, ledgeY;
    int land[6];
};
struct Profile { short damage, angle, growth, fixed, base, element, targets, dx, dy; };
struct Offset { short x, y; }; // 1/32 unit
struct Stamp { short x, y; U16 profile; Byte radius, frame, back; }; // radius in eighths
struct Move { U16 start, count, root, bottom; Byte length, interrupt; };
struct BoxRange { U16 start, count, boostShift; };
#include "data.inc"

template<class T, decltype(sizeof(0)) N> constexpr int countOf(const T (&)[N]) { return int(N); }
static_assert(countOf(fighters) == countOf(byAction), "one move index per fighter");
static_assert(countOf(stampBoxes) == countOf(stamps) && countOf(boxRanges) == countOf(fighters), "hitbox index");
static_assert(sizeof(ReachFilter) == 64, "hitbox mask ABI");
static_assert(countOf(fighters) == countOf(defenders) && countOf(fighters) == Roy + 1, "full roster");
constexpr int nProfiles = countOf(profiles);
int slot(int id) {
    return id >= 0 && id < countOf(fighters) && fighters[id].id == id ? id : -1;
}
template<class T> T lo(T a, T b) { return a < b ? a : b; }
template<class T> T hi(T a, T b) { return a > b ? a : b; }
template<class T> T limit(T x, T a, T b) { return lo(b, hi(x, a)); }
float absf(float v) { return v < 0 ? -v : v; }
float slow(float v, float by) { return v > 0 ? hi(0.f, v - by) : lo(0.f, v + by); }
int nearest(float x) { return int(x + (x < 0 ? -.5f : .5f)); }
float squareRoot(float v) {
#ifdef __wasm__
    return __builtin_sqrtf(v);
#else
    return std::sqrt(v);
#endif
}
void clear(void* p, unsigned bytes) {
#ifdef __wasm__
    __builtin_memset(p, 0, bytes);
#else
    std::memset(p, 0, bytes);
#endif
}
// The caller may use unaligned byte buffers (in particular, the Python binding).
U32 load(const Byte* p) {
    U32 v;
#ifdef __wasm__
    __builtin_memcpy(&v, p, 4);
#else
    std::memcpy(&v, p, 4);
#endif
    return v;
}
void save(Byte* p, U32 v) {
#ifdef __wasm__
    __builtin_memcpy(p, &v, 4);
#else
    std::memcpy(p, &v, 4);
#endif
}

struct Point { float x, y; };
struct Floor {
    float left, right, y;
    bool spans(float x) const { return left <= x && x <= right; }
};
struct Stage {
    float left, right, top, bottom;
    Floor surfaces[4];
    int count;

    const Floor* under(float x, float y, float tolerance) const {
        const Floor* best = nullptr;
        for (int i = 0; i < count; ++i) {
            auto& floor = surfaces[i];
            if (floor.spans(x) && floor.y <= y + tolerance && (!best || floor.y > best->y))
                best = &floor;
        }
        return best;
    }
};

// External stage IDs. Main floors are flat between the ledges. Moving
// platforms are included only when the attacker actually stands on one.
Stage stageFor(const ReachQuery& q) {
    Stage st{};
    switch (int(q.stage)) {
    case 2: st = {-198.75f, 198.75f, 202.5f, -146.25f,
        {{-63.35f,63.35f,0}, {-14.25f,14.25f,42.75f}}, 2}; break;
    case 3: st = {-230,230,180,-111,
        {{-87.75f,87.75f,0}, {-55,-25,25}, {25,55,25}}, 3}; break;
    case 8: st = {-175.7f,173.6f,169,-91,
        {{-56,56,0}, {-59.5f,-28,23.45f}, {28,59.5f,23.45f}, {-15.75f,15.75f,42}}, 4}; break;
    case 28: st = {-255,255,250,-123,
        {{-77.27f,77.27f,0}, {-61.39f,-31.73f,30.14f}, {31.7f,63.08f,30.24f}, {-19,19,51.43f}}, 4}; break;
    case 31: st = {-224,224,200,-108.8f,
        {{-68.4f,68.4f,0}, {-57.6f,-20,27.2f}, {20,57.6f,27.2f}, {-18.8f,18.8f,54.4f}}, 4}; break;
    case 32: st = {-246,246,188,-140, {{-85.57f,85.57f,0}}, 1}; break;
    default: st = {0,0,0,0, {{-1000,1000,0}}, 1}; break;
    }
    const auto& p = q.attacker;
    if (int(q.stage) == 2 && p.grounded && p.y > 1 && p.y < 41 && absf(p.x) > 12) {
        st.surfaces[st.count++] = p.x < 0 ? Floor{-49.5f,-21,p.y} : Floor{21,49.5f,p.y};
    }
    if (q.left < q.right && q.bottom < q.top) {
        st.left = q.left; st.right = q.right; st.top = q.top; st.bottom = q.bottom;
    }
    return st;
}

enum Tier : int { Light = 1, Grab = 2, Tumble = 3, KO = 4 };
constexpr U32 colors[] = {0, 0x43dcc2, 0xbe91ff, 0xffb547, 0xff414e};
constexpr U32 ports[] = {0xff7998, 0x62b5ff, 0xffdb68, 0x54e6aa};

// ftColl_80079AB0 and ftCo_Damage_CalcKnockback at default damage ratio.
// Use the fresh, uncharged hit. The victim's damage includes the current hit.
// Fixed knockback substitutes a constant damage count, not a fixed speed.
float knockback(const Profile& p, const Defender& d, float percent, bool crouch) {
    const float inner = p.fixed ? 1.f + .5f * p.fixed
        : (int(percent) + p.damage) * (.1f + .05f * p.damage);
    const float kb = p.base + p.growth * .01f * (18.f + 280.f / (100.f + d.weight) * inner);
    return lo(2500.f, kb) * (crouch ? 2.f / 3.f : 1.f);
}

// No-DI flight relative to a putative hit. Cache once per launch definition
// and target posture. The higher blast zone has a separate speed requirement.
struct Trajectories {
    Point samples[8192];
    int used = 0;
    Point* reserve(int n) {
        if (used + n > countOf(samples)) return nullptr;
        used += n;
        return samples + used - n;
    }
};
struct Flight {
    float kb, dx, dy, x, y, high;
    int ticks, peak;
    Point* trace;
    void init(const Profile& h, const Defender& d, float percent, bool ground, bool crouch, Trajectories& cache) {
        kb = knockback(h, d, percent, ground && crouch);
        dx = h.dx / 16384.f; dy = h.dy / 16384.f;
        if (h.angle == 361 && ground) {
            // The grounded 361 angle rises from 0 to 44 over 32..32.1 KB.
            if (kb < 32) { dx = 1; dy = 0; }
            else if (kb >= 32.1f) { dx = .7193398f; dy = .6946584f; }
            else {
                const float a = lo(44.f, 1.f + (kb - 32.f) * 440.f) * .017453293f;
                const float a2 = a * a;
                dx = 1.f - a2 * (.5f - a2 * (1.f/24 - a2/720));
                dy = a * (1.f - a2 * (1.f/6 - a2 * (1.f/120 - a2/5040)));
            }
        }
        ticks = hi(1, int(kb * .4f));
        float speed = kb * .03f, vy = 0;
        x = y = high = 0;
        peak = 0;
        trace = cache.reserve(ticks + 1);
        if (trace) trace[0] = {};
        for (int i = 0; i < ticks; ++i) {
            speed = hi(0.f, speed - .051f);
            vy = hi(-d.fall, vy - d.gravity);
            x += speed * dx;
            y += speed * dy + vy;
            if (trace) {
                trace[i+1] = {x,y};
                if (y > trace[peak].y) peak = i+1;
            }
            if (speed * dy > 2.4f) high = hi(high, y);
        }
    }
    bool crosses(const Stage& stage, const Defender& d, float sx, float sy, int sign) const {
        if (stage.left >= stage.right) return false;
        if (high > 0 && sy + high > stage.top) return true;
        if (sx + x * sign <= stage.right && sx + x * sign >= stage.left && sy + y >= stage.bottom) return false;
        // A flight descends monotonically after its peak. Find the first
        // descending crossing of each floor instead of resimulating the
        // flight for every stamp. Sideways motion is also monotonic.
        if (trace) {
            for (int i = 0; i < stage.count; ++i) {
                const auto& floor = stage.surfaces[i];
                if (peak == ticks || sy + trace[peak].y < floor.y || sy + y > floor.y) continue;
                int a = peak + 1, b = ticks;
                while (a < b) {
                    const int mid = (a+b) / 2;
                    if (sy + trace[mid].y > floor.y) a = mid + 1;
                    else b = mid;
                }
                const float prev = sx + sign * trace[a-1].x;
                if (prev >= stage.left && prev <= stage.right && sy + trace[a-1].y >= stage.bottom &&
                    floor.spans(sx + sign * trace[a].x)) return false;
            }
            return true;
        }
        // Extreme percent values can exhaust the small scratch buffer.
        // Keep computing the remaining flights exactly, without allocation.
        float speed = kb * .03f, vy = 0;
        for (int i = 0; i < ticks; ++i) {
            speed = hi(0.f, speed - .051f);
            vy = hi(-d.fall, vy - d.gravity);
            const float nx = sx + sign * speed * dx, ny = sy + speed * dy + vy;
            if (ny <= sy) {
                const Floor* f = stage.under(nx, sy, 0);
                if (f && ny <= f->y) return false;
            }
            if (nx < stage.left || nx > stage.right || ny < stage.bottom) return true;
            sx = nx; sy = ny;
        }
        return false;
    }
};

// During the union pass the caller's output is a score buffer. A larger word
// wins. Timing compares arrival alone, with grabs winning exact ties.
// The optional record keeps earliest arrival independent from the winning move.
struct Canvas {
    const ReachQuery& q;
    const Stage& stage;
    const Defender& defender;
    Byte* pixels;
    Byte* details;
    Point carry[Horizon + 1] = {};
    Flight flights[2][nProfiles];
    Trajectories cache;
    Byte ready[2][nProfiles];
    // Each entry is a lower bound on the maximum priority of *every*
    // pixel in this 4x4 block. A stamp fully covered at its priority needs
    // no per-pixel blending. A partial block is always painted exactly.
    U16 cover[H/4][W/4];
    int minX = W, minY = H, maxX = -1, maxY = -1;

    Canvas(const ReachQuery& query, const Stage& s, Byte* rgb, Byte* info)
      : q(query), stage(s), defender(defenders[query.defenderCharacter >= 0 && query.defenderCharacter < countOf(defenders)
                ? int(query.defenderCharacter) : 0]), pixels(rgb), details(info) {
        if (q.mode != REACH_TIME) clear(ready, sizeof(ready));
        clear(cover, sizeof(cover));
    }
    // Fighter physics applies decay before displacement. Keep this motion
    // separate from drift: it persists after stun and survives double jumps.
    void knockbackMotion(float vx, float vy) {
        if (!vx && !vy) return;
        const auto& p = q.attacker;
        const float friction = fighters[int(p.character)].friction * 2;
        for (int t = int(p.hitlag) + 1; t <= int(q.frames); ++t) {
            if (p.grounded) {
                vx = slow(vx, friction); vy = 0;
            } else {
                const float speed = squareRoot(vx*vx + vy*vy);
                const float scale = speed > .051f ? (speed - .051f) / speed : 0.f;
                vx *= scale; vy *= scale;
            }
            carry[t] = {carry[t-1].x + vx, carry[t-1].y + vy};
        }
    }
    U32 score(int profile, int frame, float x, float y, int side) {
        const auto& h = profiles[profile];
        // No launch estimates in the timing map or its paused readout.
        // The defender's percent must never change the move or grab color.
        if (q.mode == REACH_TIME) {
            if (h.targets == 2) {
                const float cy = y + q.attacker.y;
                const Floor* floor = stage.under(x + q.attacker.x, cy, 2);
                if (!floor || cy - floor->y >= 12) return 0;
            }
            const int type = h.element == 8 ? Grab : Light;
            return (U32((31 - frame) * 8 + type) << 24) | (frame << 8) | type;
        }
        const float sx = x + q.attacker.x, cy = y + q.attacker.y;
        const Floor* floor = stage.under(sx, cy, 2);
        // The map is a union of contact volumes, not defender origin points.
        // Approximate grounded contact up to body height, feet six units
        // below contact in the air. Use only legal posture-specific boxes.
        const bool low = floor && cy - floor->y < 12;
        if (h.targets == 2 && !low) return 0;
        const int ground = low && (h.targets & 2);
        int power = 0, tier = Grab;
        if (h.element != 8) {
            if (h.element == 11 || h.element == 6) tier = Light;
            else {
                auto& f = flights[ground][profile];
                if (!ready[ground][profile]) {
                    f.init(h, defender, q.defenderPercent, ground, q.mode == REACH_CROUCH, cache);
                    ready[ground][profile] = 1;
                }
                power = lo(255, int(f.kb));
                const float sy = ground ? floor->y : cy - 6;
                tier = f.crosses(stage, defender, sx, sy, side) ? KO : f.kb >= 80 ? Tumble : Light;
            }
        }
        const int rank = tier * 32 + (31 - frame);
        return (U32(rank) << 24) | (power << 16) | (frame << 8) | tier;
    }
    bool dominated(int left, int top, int right, int bottom, U16 rank) const {
        for (int y=top; y<=bottom; ++y) {
            for (int x=left; x<=right; ++x) if (cover[y][x] < rank) return false;
        }
        return true;
    }

    void circle(float x, float y, const Stamp& h, int at, int side, int move) {
        x += carry[at].x;
        y += carry[at].y;
        const int cx = nearest((x - REACH_LEFT) * 2 - .5f), cy = nearest((REACH_TOP - y) * 2 - .5f);
        const int r = hi(1, (h.radius + 2) / 4);
        if (cx + r < 0 || cx - r >= W || cy + r < 0 || cy - r >= H) return;
        const U32 value = score(h.profile, at, x, y, side);
        if (!value) return;
        const int y1 = hi(0, cy - r), y2 = lo(H - 1, cy + r);
        if (!details) {
            const int x1 = hi(0, cx - r) / 4, x2 = lo(W-1, cx + r) / 4;
            // Retain knockback as well as severity and arrival. Equal-time
            // sweet spots can have more force than a covering sour spot.
            const U16 rank = U16(value >> 16);
            if (dominated(x1, y1/4, x2, y2/4, rank)) return;
            for (int by = (y1+3)/4; by*4+3 <= y2; ++by) {
                const int dy = hi(cy - by*4, by*4+3 - cy);
                const int half = int(squareRoot(float(r*r - dy*dy)) + .5f);
                const int a = (hi(0, cx - half) + 3) / 4;
                const int b = lo(W, cx + half + 1) / 4;
                for (int bx=a; bx<b; ++bx) cover[by][bx] = hi(cover[by][bx], rank);
            }
        }
        minX = lo(minX, hi(cx - r, 0)); maxX = hi(maxX, lo(cx + r, W - 1));
        minY = lo(minY, y1); maxY = hi(maxY, y2);
        for (int row = y1; row <= y2; ++row) {
            const int dy = row - cy;
            const int span = int(squareRoot(float(r * r - dy * dy)) + .5f);
            const int start = 4 * (row * W + hi(0, cx - span));
            const int end = 4 * (row * W + lo(W - 1, cx + span));
            if (!details) {
                for (int i = start; i <= end; i += 4) save(pixels + i, hi(load(pixels + i), value));
            } else {
                for (int i = start; i <= end; i += 4) {
                    auto* d = details + i;
                    if (!d[0] || at < d[0]) d[0] = Byte(at);
                    if (value <= load(pixels + i)) continue;
                    save(pixels + i, value);
                    d[1] = Byte(at); d[2] = Byte(move);
                    // Keep the low action bit and tier compatible with the
                    // original readout. Bit 4 extends the action for Kirby.
                    // Bits 5-6 describe the jump on this specific path.
                    d[3] = Byte(((move >> 8) & 1) | ((value & 255) << 1) | ((move >> 9) << 4));
                }
            }
        }
    }
    void color() {
        const U32 player = ports[int(q.port) - 1];
        for (int y = minY; y <= maxY; ++y) for (int x = minX; x <= maxX; ++x) {
            auto* dot = pixels + (y * W + x) * 4;
            const U32 v = load(dot);
            if (!v) continue;
            const int tier = v & 255, frame = (v >> 8) & 255;
            const U32 rgb = (q.mode == REACH_TIME && tier != Grab) ? player : colors[tier];
            dot[0] = Byte(rgb >> 16); dot[1] = Byte(rgb >> 8); dot[2] = Byte(rgb);
            // Tumble covers a wide range of knockback. Retain strength
            // within the tier so harder launches are brighter.
            // Timing always uses arrival, including for a tumble.
            const int power = (v >> 16) & 255;
            dot[3] = q.mode != REACH_TIME && tier == Tumble
                ? Byte(limit(4 + 2 * (power - 80), 4, 240))
                : Byte(240 - 208 * (frame - 1) / hi(1, int(q.frames) - 1));
        }
    }
};

Offset rootAt(const Move& m, int t) {
    return roots[m.root ? m.root + limit(t, 0, int(m.length)) : 0];
}
float feetAt(const Move& m, int t) {
    return m.bottom && t >= 0 && t < m.length ? bottoms[m.bottom + t] / 16.f : 0.f;
}
struct Path {
    Point pos[Horizon + 1];
    int land; // exclusive
    int setup; // inspection metadata for new attacks, never an active move
};
constexpr int ViaHop = 1 << 10, ViaDoubleJump = 2 << 10;

// Enumerate one movement followed by one attack, never a combo. Positions in
// the planner are relative to the recorded origin. Stage tests use world space.
struct Planner {
    Canvas& out;
    const ReachFighter& p;
    const Stats& s;
    const Defender& body;
    const U16* index;
    const ReachFilter* filter;
    const int window, face, action, now, mask;
    const bool spaceAnimal;
    // Specials have their own motion after the jump. Retain just the
    // movement label without applying a normal aerial's trajectory twice.
    int specialSetup = 0;
    // Retain the earliest start in each slot. A hash collision may cause a
    // redundant draw, but cannot suppress a different movement or evict an
    // earlier start when the lookahead window expands.
    using Key = unsigned long long;
    Key seen[4096];
    Planner(Canvas& c, int i, const ReachFilter* selected = nullptr)
      : out(c), p(c.q.attacker), s(fighters[i]), body(defenders[s.id]), index(byAction[i]), filter(selected),
        window(int(c.q.frames)), face(p.facing > 0 ? 1 : -1), action(int(p.action)), now(hi(0, int(p.frame))),
        mask(int(c.q.attacks)),
        spaceAnimal(s.id == Fox || s.id == Falco) {
        clear(seen, sizeof(seen));
    }
    const Move& move(int a) const { return moves[a >= 0 && a < countOf(byAction[0]) ? index[a] : 0]; }
    bool includes(int actionId, int stamp) const {
        if (!filter) return true;
        const int bit = stampBoxes[stamp] + (actionId == REACH_BOOST_GRAB ? boxRanges[s.id].boostShift : 0);
        return filter->bits[bit >> 3] & (1u << (bit & 7));
    }
    bool commandGrab() const {
        return s.id == Falcon || s.id == Ganondorf || s.id == Mewtwo || s.id == Kirby ||
            s.id == Bowser || s.id == Yoshi;
    }
    bool tether(int a) const {
        return (s.id == Samus && a == 357) || ((s.id == Link || s.id == YoungLink) && a == 360);
    }
    const MultiJump* multi() const {
        for (const auto& jumps : multiJumps) if (s.id == jumps.id) return &jumps;
        return nullptr;
    }
    bool multiJumping() const {
        return (s.id == Puff && action >= 341 && action <= 345)
            || (s.id == Kirby && action >= 341 && action <= 350);
    }
    bool animatedJump() const {
        return s.id == Ness || s.id == Peach || s.id == Yoshi || s.id == Mewtwo;
    }
    int aerial(int a) const {
        // Game & Watch uses item-specific states for three of his aerials.
        if (s.id == GameWatch) {
            if (a == 347) return 65;
            if (a == 348) return 67;
            if (a == 349) return 68;
        }
        return a >= 65 && a <= 69 ? a : 0;
    }

    bool repeated(int kind, int t, Point xy, int f, float vx = 0, float vy = 0) {
        if (t >= window) return true;
        // Vary sampling with the time of the proposed start, not the user's
        // horizon. Increasing the horizon should preserve short moves.
        const int band = t > 10 ? 2 : t > 6 ? 1 : 0;
        const float scale = band == 2 ? .53f : band == 1 ? .72f : 1.5f;
        const Key key = (Key(band) << 43) | (Key(kind) << 40) | (Key(f > 0) << 39)
            | (Key(nearest(xy.x * scale) & 1023) << 29) | (Key(nearest(xy.y * scale) & 1023) << 19)
            | (Key(nearest(vx * 2) & 127) << 12) | (Key(nearest(vy * 2) & 127) << 5);
        auto& entry = seen[((key >> 5) * 11400714819323198485ull) >> 52];
        if (entry && int(entry & 31) <= t) return (entry & ~Key(31)) == key;
        entry = key | t;
        return false;
    }

    void attack(int a, int start, Point origin, int f, const Path* path = nullptr, int elapsed = -1, float speed = 0) {
        if (start >= window) return;
        const bool dashGrab = a == 214 || a == REACH_BOOST_GRAB;
        // Skull Bash retains the strike when it enters the aerial travel
        // state. The latter has no hit commands of its own.
        const bool bash = (s.id == Pikachu || s.id == Pichu) && (a == 347 || a == 350 || a == 352);
        const Move& m = s.id == Popo && (a == 359 || a == 360) ? moves[byAction[Nana][a]]
            : move(dashGrab ? 214 : bash && a == 350 ? 352 : a);
        const bool active = elapsed >= 0;
        const int delay = active ? -elapsed : (a == 212 || dashGrab || tether(a)) ? 1 : 0;
        const int display = a | (active ? 0 : path ? path->setup : specialSetup);
        const Offset done = rootAt(m, active ? elapsed : 0);
        const Floor* floor = dashGrab ? out.stage.under(p.x + origin.x, p.y + origin.y, 1) : nullptr;
        float slide = 0, velocity = active ? f * p.groundVx : speed;
        int slideTick = 0;
        for (int i = m.start, end = m.start + m.count; i < end; ++i) {
            const Stamp& h = stamps[i];
            if (active && h.frame <= elapsed) continue;
            const int dt = hi(1, delay + h.frame);
            const int t = start + dt;
            if (t > window || (path && t >= path->land)) break;
            const Profile& hit = profiles[h.profile];
            if (!(mask & (hit.element == 8 ? REACH_GRABS : REACH_STRIKES))) continue;
            if (!includes(a, i)) continue;
            const Offset root = rootAt(m, h.frame);
            Point base = path ? path->pos[t] : origin;
            // CatchDash applies friction on entry (animation tick zero).
            // Some fighters instead move by the grab animation itself.
            if (dashGrab) {
                if (!m.root) {
                    while (slideTick < dt) {
                        velocity = slow(velocity, s.friction);
                        slide += velocity;
                        ++slideTick;
                    }
                    base.x += f * slide;
                }
                if (floor && !floor->spans(p.x + base.x + f * (root.x - done.x) / 32.f)) break;
            }
            if (s.id == Peach && (a == 356 || a == 360)) {
                // ftPe_SpecialAirSJump_Phys. The strong Bomber slows after
                // the command on tick four. The trigger is live for ten ticks.
                float vx = active ? f * p.vx : 3.5f, vy = active ? p.vy : .5f;
                for (int j = active ? elapsed + 1 : 0; j <= h.frame; ++j) {
                    if (j >= 4) vx = slow(vx, .34f);
                    vy = hi(-1.5f, vy - .08f);
                    base.x += f*vx; base.y += vy;
                }
            }
            if (bash) {
                // Minimum-charge launch, or the actual velocity once it has
                // left the ground. Travel starts at animation tick four.
                const bool launched = active && elapsed >= 4;
                const int n = launched ? dt : h.frame - 3;
                const float gravity = s.id == Pikachu ? .01f : .007f;
                const float vy = launched ? p.vy : s.id == Pikachu ? .4933333f : .2777778f;
                base.x += n * (launched ? p.vx : 1.7333333f * f);
                base.y += n * (vy - gravity * (n+1) * .5f);
            }
            const float x = base.x + f * ((root.x - done.x + h.x) / 32.f);
            const float y = base.y + (root.y - done.y + h.y) / 32.f;
            out.circle(x, y, h, t, h.x < 0 ? -f : f, display);
            // On the first live tick of a continuing hitbox the game sweeps
            // from the previous joint position. That volume would otherwise
            // vanish from the map as soon as its original frame is past.
            if (active && dt == 1 && h.back) {
                const auto& prev = stamps[i - h.back];
                const float dx = origin.x + f * prev.x / 32.f - x - (out.carry[t].x - out.carry[t-1].x);
                const float dy = origin.y + prev.y / 32.f - y - (out.carry[t].y - out.carry[t-1].y);
                const int steps = 1 + int(squareRoot(dx*dx + dy*dy) / hi(1.f, h.radius * .1f));
                for (int j = 1; j <= steps; ++j)
                    out.circle(x + dx*j/steps, y + dy*j/steps, h, t, h.x < 0 ? -f : f, a);
            }
        }
    }

    // Dash attack can transition to CatchDash after ticks 1, 2 or 3.
    // Keep the travel up to the cancel and cap inherited speed when leaving
    // animation-driven motion. A recorded dash attack has already moved
    // through 'elapsed' ticks. Its current input can cancel it immediately.
    void boostGrabs(int start, Point origin, int f, int elapsed = 0) {
        const Move& dash = move(50);
        const Move& grab = move(214);
        if (!(mask & REACH_GRABS) || elapsed > 3 || !dash.root || !grab.count ||
            start + 1 + stamps[grab.start].frame > window) return;
        const auto* floor = out.stage.under(p.x + origin.x, p.y + origin.y, 1);
        const int done = rootAt(dash, elapsed).x;
        for (int tick = hi(1, elapsed); tick <= 3; ++tick) {
            const int cancel = start + tick - elapsed;
            if (cancel + 1 + stamps[grab.start].frame > window) break;
            const int offset = rootAt(dash, tick).x;
            const Point pos{origin.x + f * (offset - done) / 32.f, origin.y};
            if (floor && !floor->spans(p.x + pos.x)) break;
            const float vx = tick == elapsed ? f * p.groundVx : (offset - rootAt(dash, tick - 1).x) / 32.f;
            attack(REACH_BOOST_GRAB, cancel, pos, f, nullptr, -1, limit(vx, -s.run, s.run));
        }
    }

    // Pikachu's hitbox stays live as the animation freezes for the first
    // five ticks of Quick Attack. Sample the cardinal and diagonal inputs,
    // including the swept volume. Pichu's Agility has no such hitbox.
    void quickAttack(int t, Point pos, int f, bool air, int elapsed = 0) {
        if (!(mask & REACH_STRIKES) || t + 13 - elapsed > window) return;
        const int a = air ? 356 : 353;
        if (!includes(a, move(a).start)) return;
        const Stamp& h = stamps[move(a).start];
        const int start = t + 13 - elapsed;
        const Point origin{pos.x + f * h.x/32.f, pos.y + h.y/32.f};
        if (start > t) out.circle(origin.x, origin.y, h, start, f, a | specialSetup);
        constexpr float d = .70710678f;
        constexpr Point directions[] = {{0,1},{d,d},{-d,d},{1,0},{-1,0},{0,-1},{d,-d},{-d,-d}};
        for (const auto dir : directions) {
            if (!air && dir.y < 0) continue;
            Point prev = origin;
            for (int tick = 1; tick <= 5 && start+tick <= window; ++tick) {
                const float r = 9.895833f * tick + 7.9f;
                Point end{pos.x + r*dir.x - f*.96f*dir.y, pos.y + r*dir.y + f*.96f*dir.x};
                const float dx = end.x - prev.x, dy = end.y - prev.y;
                const int steps = 1 + int(squareRoot(dx*dx + dy*dy));
                for (int j = 1; j <= steps; ++j)
                    out.circle(prev.x + dx*j/steps, prev.y + dy*j/steps, h, start+tick, dir.x < 0 ? -1 : 1, a | specialSetup);
                prev = end;
            }
        }
    }

    void side(int t, Point pos, int f, bool air) {
        if (t >= window) return;
        switch (s.id) {
        case Fox: case Falco:
            attack(air ? 351 : 348, t + move(air ? 350 : 347).length, pos, f);
            break;
        case Falcon: case Ganondorf: attack(air ? 351 : 349, t, pos, f); break;
        case DonkeyKong: attack(air ? 380 : 379, t, pos, f); break;
        case Kirby: attack(air ? 384 : 383, t, pos, f); break;
        case Bowser: attack(air ? 353 : 347, t, pos, f); break;
        case Sheik: attack(air ? 352 : 349, t, pos, f); break;
        case Peach:
            if (!air) { pos.x -= 4*f; pos.y += 3.5f; }
            attack(360, t + move(air ? 357 : 354).length, pos, f);
            break;
        case Puff: attack(air ? 364 : 363, t, pos, f); break;
        case Luigi: attack(air ? 353 : 347, t + move(air ? 349 : 343).length, pos, f); break;
        case Popo: case Nana:
            if (mask & REACH_PAIRED) {
                // The second climber snaps to the leader, then swings from
                // the opposite side. Each animation has its own live ticks.
                attack(air ? 346 : 344, t, pos, f);
                attack(air ? 360 : 359, t, pos, f);
            } else attack(air ? 345 : 343, t, pos, f);
            break;
        case Pikachu: case Pichu:
            attack(air ? 352 : 347, t + move(air ? 348 : 343).length, pos, f);
            break;
        case Mewtwo: attack(air ? 352 : 351, t, pos, f); break;
        case Marth: case Roy:
            attack(air ? 358 : 349, t, pos, f);
            attack(air ? 359 : 350, t + 14, pos, f);
            attack(air ? 360 : 351, t + 14, pos, f);
            break;
        case Mario: case Doc: attack(air ? 346 : 345, t, pos, f); break;
        case GameWatch:
            // Judge is a random roll. All nine outcomes share the startup.
            for (int n = 0; n < 9; ++n) attack((air ? 364 : 355) + n, t, pos, f);
            break;
        }
    }
    void specials(int t, Point pos, int f, bool air, bool upOnly = false, const Path* path = nullptr) {
        // Only immediate, uncharged branches. A follow-up state with a
        // mandatory startup (e.g. Shield Breaker) may not start on frame one.
        if (!upOnly) side(t, pos, f, air);
        switch (s.id) {
        case Fox: case Falco:
            if (!upOnly) attack(air ? 365 : 360, t, pos, f);
            if (s.id == Fox) attack(air ? 354 : 353, t, pos, f);
            break;
        case Falcon: case Ganondorf:
            attack(air ? 354 : 353, t, pos, f);
            if (!upOnly) attack(air ? 359 : 357, t, pos, f);
            break;
        case DonkeyKong:
            attack(air ? 382 : 381, t, pos, f);
            if (!upOnly && !air) attack(384, t + move(383).length, pos, f);
            break;
        case Kirby:
            attack(390, t + move(air ? 389 : 385).length - 1, pos, f);
            if (!upOnly) {
                attack(air ? 371 : 353, t, pos, f);
                if (air) attack(397, t + move(396).length - 1, pos, f);
            }
            break;
        case Bowser: attack(air ? 360 : 359, t, pos, f); break;
        case Link: case YoungLink: attack(air ? 357 : 356, t, pos, f); break;
        case Sheik: break; // Vanish takes 36 frames, only a live startup can reach.
        case Ness: break; // PK Thunder requires a projectile hit to launch Ness.
        case Popo: case Nana: if (!upOnly) attack(air ? 342 : 341, t, pos, f); break;
        case Samus: attack(air ? 354 : 353, t, pos, f); break;
        case Yoshi:
            if (!upOnly) {
                attack(air ? 351 : 346, t, pos, f);
                attack(air ? 368 : 366, t, pos, f);
            }
            break;
        case Mewtwo:
            if (!upOnly) attack(air ? 347 : 342, t + move(air ? 346 : 341).length - 1, pos, f);
            break;
        case Pikachu: quickAttack(t, pos, f, air); break;
        case Pichu: break; // Agility does not strike.
        case Zelda:
            if (!upOnly) attack(air ? 342 : 341, t, pos, f);
            attack(air ? 352 : 349, t, pos, f);
            break;
        case GameWatch:
            if (!upOnly) attack(air ? 354 : 353, t, pos, f);
            attack(air ? 374 : 373, t, pos, f);
            break;
        case Peach:
            attack(air ? 363 : 361, t, pos, f);
            break;
        case Puff:
            if (!upOnly) attack(369 + (f > 0 ? 2 : 0) + int(air), t, pos, f, path);
            attack(365 + (f > 0 ? 2 : 0) + int(air), t, pos, f);
            break;
        case Luigi:
            attack(air ? 356 : 355, t, pos, f);
            if (!upOnly) attack(air ? 358 : 357, t, pos, f);
            break;
        case Marth: case Roy:
            attack(air ? 368 : 367, t, pos, f);
            if (!upOnly) attack(air ? 347 : 343, t + move(air ? 345 : 341).length - 1, pos, f);
            break;
        case Mario: case Doc:
            attack(air ? 348 : 347, t, pos, f);
            if (!upOnly) attack(air ? 350 : 349, t, pos, f);
            break;
        }
    }

    enum Ground { Stand = 1, Dash, Guard, InitialDash };
    void grounded(Ground kind, int t, Point pos, int f, float speed = 0) {
        if (repeated(kind, t, pos, f, speed)) return;
        if (mask & REACH_GRABS) {
            if (kind == Dash || kind == InitialDash) {
                attack(214, t, pos, f, nullptr, -1, lo(speed, s.run));
                if (kind == Dash) boostGrabs(t, pos, f);
                attack(212, t + 1, pos, f);
            } else attack(212, t, pos, f);
        }
        if (mask & REACH_STRIKES) {
            if (kind == Dash || kind == InitialDash) {
                if (kind == Dash) attack(50, t, pos, f);
                else if (s.id == Peach) for (int a = 349; a <= 351; ++a) attack(a, t, pos, f);
                else for (int a = 58; a <= 62; ++a) attack(a, t, pos, f);
                side(t, pos, f, false);
                // Dash can be jump-cancelled into a standing grab or up smash.
                attack(63, t + 1, pos, f);
            }
            else if (kind == Guard) attack(63, t+1, pos, f);
            else {
                attack(44, t, pos, f);
                for (int a = 51; a <= 64; ++a) attack(a, t, pos, f);
                if (s.id == Peach) for (int a = 349; a <= 351; ++a) attack(a, t, pos, f);
            }
        }
        if ((mask & REACH_STRIKES) || commandGrab())
            specials(t + (kind == Stand ? 0 : 1), pos, f, false, kind != Stand);
    }

    // Model drift, short/full hop, jump consumption, fast fall and float.
    // Each aerial follows the branch's own momentum until it meets a floor.
    void fly(Path& path, Point start, int t0, float vx, float vy, int drift,
             int jump, int fast, int jumps, bool floating, const Move* active = nullptr,
             bool interrupted = false) const {
        Point cur = start;
        path.pos[t0] = cur;
        path.land = window + 1;
        path.setup = 0;
        const MultiJump* extra = multi();
        bool flutter = extra && multiJumping() && !active && !interrupted;
        const Move* lift = !active && !interrupted && !floating && animatedJump() && (action == 27 || action == 28)
            ? &move(action) : nullptr;
        int launch = t0 - now;
        // Ness's horizontal velocity includes the previous animation delta.
        if (lift && s.id == Ness && now > 0)
            vx -= face * (rootAt(*lift, now).x - rootAt(*lift, now-1).x) / 32.f;
        for (int t = t0 + 1; t <= window; ++t) {
            if (t == jump && jumps > 0) {
                path.setup = ViaDoubleJump;
                if (extra) {
                    vy = extra->vy[limit(5 - jumps, 0, 4)];
                    vx = extra->vx * drift;
                    flutter = true;
                } else {
                    // Holding back on the cancel tick turns a reflector.
                    // Jump with a neutral stick, then drift back one tick later.
                    const bool turn = spaceAnimal && action >= 365 && action <= 369 && drift * face < 0;
                    vx = turn ? 0.f : s.doubleX * drift;
                    if (animatedJump()) {
                        lift = &move(drift * face < 0 && s.id != Yoshi ? 28 : 27);
                        launch = t;
                    } else vy = s.jumpY * s.doubleY;
                }
            }
            const float max = flutter ? s.airMax * extra->max : s.airMax;
            const float accel = flutter ? s.airAccel * extra->accel : s.airAccel;
            const bool locked = t < int(p.hitlag) + int(p.hitstun);
            if (locked || !drift || absf(vx) > max) vx = slow(vx, s.airFriction);
            if (!locked && drift && t != jump && vx * drift < max) vx = drift * lo(max, vx * drift + accel);
            if (lift && t - launch <= lift->length) {
                const Offset prev = rootAt(*lift, t - launch - 1), next = rootAt(*lift, t - launch);
                vy = (next.y - prev.y) / 32.f;
                cur.x += face * (next.x - prev.x) / 32.f;
            } else if (floating) vy = 0;
            else if (t >= fast && vy <= 0) vy = -s.fastFall;
            // Standard double jumps apply gravity on the launch tick too.
            else if (vy >= -body.fall) vy = hi(vy - body.gravity, -body.fall);
            cur.x += vx;
            const float y = p.y + cur.y + out.carry[t-1].y;
            cur.y += vy;
            if (!floating && p.y + cur.y + out.carry[t].y <= y) {
                const float prevFeet = active ? feetAt(*active, now + t - t0 - 1) : 0;
                const float feet = active ? feetAt(*active, now + t - t0) : 0;
                const Floor* floor = out.stage.under(p.x + cur.x + out.carry[t].x, y + prevFeet, .001f);
                if (floor && p.y + cur.y + out.carry[t].y + feet <= floor->y) {
                    cur.y = floor->y - p.y - out.carry[t].y;
                    path.pos[t] = cur;
                    path.land = t;
                    break;
                }
            }
            path.pos[t] = cur;
        }
    }
    void aerials(int t0, Point origin, float vx, float vy, int f, int jumps, int actFrom, int drift,
                 int jump = 99, int fast = 99, bool floating = false, bool hop = false) {
        if (actFrom >= window || t0 >= window) return;
        Path path;
        fly(path, origin, t0, vx, vy, drift, jump, fast, jumps, floating);
        if (hop && !path.setup) path.setup = ViaHop;
        const bool interruptLift = animatedJump() && !floating && (jump < 99 || action == 27 || action == 28);
        const int start = hi(actFrom, t0);
        for (int t = start; t < path.land && t < window; t += t >= 10 ? 2 : 1) {
            const auto here = path.pos[t], next = path.pos[t+1];
            if (repeated(floating ? 6 : 5, t, here, f, next.x - here.x, next.y - here.y)) continue;
            if (mask & REACH_STRIKES) {
                // An aerial interrupts the animation driving a double jump.
                // Preserve the velocity at that instant, not the remaining rise.
                Path cancelled;
                const Path* travel = &path;
                if (interruptLift) {
                    float dx = vx, dy = vy;
                    if (t > t0) {
                        dx = here.x - path.pos[t-1].x;
                        dy = here.y - path.pos[t-1].y;
                    }
                    fly(cancelled, here, t, dx, dy, drift, 99, fast, 0, false, nullptr, true);
                    cancelled.setup = path.setup;
                    travel = &cancelled;
                }
                const int first = floating ? 344 : 65;
                for (int a = first; a < first + 5; ++a) attack(a, t, here, f, travel);
                if (s.id == Link || s.id == YoungLink || s.id == Samus)
                    attack(s.id == Samus ? 357 : 360, t, here, f, travel);
            }
            if (!floating && ((mask & REACH_STRIKES) || commandGrab())) {
                specialSetup = path.setup;
                specials(t, here, f, true, false, &path);
                specialSetup = 0;
            }
        }
        if (path.land <= window) {
            const int t = hi(path.land + s.land[0], actFrom);
            grounded(Stand, t, path.pos[path.land], f);
            grounded(Stand, t + 1, path.pos[path.land], -f);
        }
    }
    void airborne(int t0, Point origin, float vx, float vy, int f, int jumps, int actFrom, int drift,
                  bool hop = false) {
        aerials(t0, origin, vx, vy, f, jumps, actFrom, drift, 99, 99, false, hop);
        int nextJump = actFrom + 1;
        if (multiJumping()) nextJump += hi(0, multi()->next - now - 1);
        if (jumps > 0) for (int j = nextJump; j < window; j += j >= 10 ? 6 : 4)
            aerials(t0, origin, vx, vy, f, jumps, j, drift, j);
        const int apex = t0 + hi(1, int(vy / body.gravity));
        for (int k = hi(actFrom + 1, apex); k < window; k += k >= 10 ? 6 : 4)
            aerials(t0, origin, vx, vy, f, jumps, actFrom, drift, 99, k, false, hop);
        if (s.id == Peach)
            aerials(t0, origin, vx, 0, f, jumps, actFrom, drift, 99, 99, true);
    }
    void hops(int leave, Point origin, float groundVx, int f) {
        if (leave >= window) return;
        for (int drift = -1; drift <= 1; ++drift) {
            const float vx = limit(s.momentum * groundVx + drift * s.jumpX, -s.jumpMax, s.jumpMax);
            airborne(leave, origin, vx, s.hop + body.gravity, f, s.jumps - 1, leave + 1, drift, true);
            airborne(leave, origin, vx, s.jumpY + body.gravity, f, s.jumps - 1, leave + 1, drift, true);
        }
    }
    void ground(int t0, bool shielding) {
        const Floor* floor = out.stage.under(p.x, p.y, 1);
        auto onFloor = [&](float x) { return !floor || floor->spans(x + p.x); };
        if (shielding) {
            grounded(Guard, t0, {}, face);
            grounded(Stand, t0 + 15, {}, face);
            grounded(Stand, t0 + 16, {}, -face);
        } else {
            const bool running = action == 20 || action == 21;
            for (int drift = -1; drift <= 1; ++drift) {
                float v = p.groundVx, x = 0;
                for (int t = t0; t < window && onFloor(x); ++t) {
                    if (!running || t > t0) {
                        grounded(Stand, t, {x,0}, face);
                        grounded(Stand, t+1, {x,0}, -face);
                    }
                    v = drift ? limit(v + drift * s.walkAccel, -s.walk, s.walk) : slow(v, s.friction);
                    x += v;
                }
            }
            for (int f = -1; f <= 1; f += 2) {
                const int begin = t0 + (f == face ? 0 : 1);
                const bool continuing = f == face && running;
                // Holding forward + attack on the first three dash ticks
                // gives a forward smash. Z can already dash grab then.
                const int dashTicks = continuing ? (action == 21 ? 4 : now) : 0;
                float v = continuing ? hi(0.f, p.groundVx * f) : s.dash;
                float x = 0;
                for (int t = begin; t < window && onFloor(x); ++t) {
                    // The first dash tick sets ground speed without shifting
                    // the fighter. Subsequent ticks accelerate before moving.
                    if (!continuing && t == begin) continue;
                    grounded(dashTicks + t - begin < 4 ? InitialDash : Dash, t, {x,0}, f, v);
                    if ((t - begin) % (t >= 10 ? 6 : 4) == 2) hops(t + s.squat, {x,0}, f * v, f);
                    v = v > s.run ? hi(s.run, v - s.friction) : lo(v + s.dashAccel, s.run);
                    x += f * v;
                }
            }
        }
        hops(t0 + s.squat, {}, p.groundVx, face);
        const int dodge = t0 + s.squat + 1;
        for (int d = -2; d <= 2; ++d) if (d != 0) {
            float x = 0, v = 1.48f * d;
            for (int t = dodge; t < window; ++t) {
                v = slow(v, s.friction * (absf(v) > s.walk ? 2 : 1));
                x += v;
                if (!onFloor(x)) break;
                if (t >= dodge + 10) {
                    grounded(Stand, t, {x,0}, face);
                    grounded(Stand, t + 1, {x,0}, -face);
                }
            }
        }
        if (p.y > 1) {
            for (int d = -1; d <= 1; ++d)
                airborne(t0 + 1, {0,-1}, p.groundVx, -.5f, face, s.jumps - 1, t0 + 2, d);
        }
    }

    // Fox and Falco cannot start a fresh attack while firing. Complete the
    // startup, current shot and end animation without assuming another input.
    // Landing during any aerial phase cancels the blaster into normal landing.
    void blaster(int frozen) {
        const bool air = action >= 344;
        const int end = air ? 346 : 343;
        int free = frozen + hi(0, int(move(action).length) - now);
        for (int a = action+1; a <= end; ++a) free += move(a).length;
        if (!air) {
            if (free < window) ground(free, false);
            return;
        }
        for (int d = -1; d <= 1; ++d) {
            if (free < window)
                airborne(frozen, {}, p.vx, p.vy, face, int(p.jumps), free, d);
            for (int fast = 0; fast < 2; ++fast) {
                Path path;
                fly(path, {}, frozen, p.vx, p.vy, d, 99, fast ? frozen+1 : 99, 0, false);
                if (path.land > free || path.land > window) continue;
                const int t = path.land + hi(0, s.land[0]-1);
                grounded(Stand, t, path.pos[path.land], face);
                grounded(Stand, t+1, path.pos[path.land], -face);
            }
        }
    }

    void reflector(int frozen) {
        // Startup, loop, reflect, release and turn have different interrupt
        // rules. A 3-frame turn is not a fresh 3-frame startup. A release
        // must finish before the player can attack or jump again.
        const int phase = (action - 360) % 5;
        const int remaining = phase == 0 ? 3 : phase == 1 ? 0 : phase == 4 ? 2 : move(action).length - 1;
        const int wait = frozen + hi(0, remaining - now);
        if (wait >= window) return;
        if (phase == 3) {
            if (p.grounded) ground(wait, false);
            else for (int d = -1; d <= 1; ++d)
                airborne(frozen, {}, p.vx, p.vy, face, int(p.jumps), wait, d);
            return;
        }
        if (p.grounded) {
            hops(wait + s.squat, {}, 0, face);
        } else if (p.jumps) {
            Point pos{};
            float vx = p.vx, vy = p.vy;
            for (int t = frozen; t < wait; ++t) {
                vx = slow(vx, s.airFriction);
                if (phase != 0) vy = hi(-body.fall, vy - .026666667f);
                pos.x += vx; pos.y += vy;
            }
            for (int d = -1; d <= 1; ++d)
                aerials(wait, pos, vx, vy, face, int(p.jumps), wait + 1, d, wait + 1);
        }
        // Releasing the button is also an option, even without an air jump.
        const int free = wait + move(p.grounded ? 363 : 368).length;
        if (free >= window) return;
        if (p.grounded) ground(free, false);
        else for (int d = -1; d <= 1; ++d)
            airborne(wait, {}, p.vx, p.vy, face, int(p.jumps), free, d);
    }

    void plan() {
        const int frozen = int(p.hitlag), stun = int(p.hitstun);
        if (frozen >= window || action < 14 || (action >= 35 && action <= 37)) return;
        const bool damage = action >= 75 && action <= 91;
        const bool ledge = action == 252 || action == 253;
        const bool shield = action >= 178 && action <= 182 && action != 180;
        const bool shine = spaceAnimal && action >= 360 && action <= 369;
        const bool floatMove = s.id == Peach && action >= 341 && action <= 343;
        const bool neutral = action <= 41 || (action >= 244 && action <= 246) || action == 251 || floatMove || multiJumping();
        const Move& m = move(action);
        // Damage_Anim clears the last tick of hitstun before IASA checks
        // inputs in that same tick. Shield stun is a separate animation.
        int wait = frozen + (damage ? hi(0, stun - 1) : action == 181 ? stun : 0);
        if (wait >= window) return;
        if (ledge) {
            if (action == 252) wait += hi(0, int(m.length) - now);
            attack(p.percent >= 100 ? 256 : 257, wait, {}, face);
            for (int d = -1; d <= 1; ++d) {
                airborne(wait+1, {-float(face),-1}, 0, -.5f, face, s.jumps-1, wait+2, d);
                airborne(wait+10, {}, face*s.ledgeX, s.ledgeY, face, s.jumps-1, wait+10, d);
            }
            return;
        }
        if (s.id == Yoshi && action >= 341 && action <= 345) {
            // Egg shield can grab, but cannot jump-cancel into attacks.
            if (action == 344) return;
            if (action != 343) attack(212, frozen, {}, face);
            ground(frozen + hi(0, int(move(343).length) - (action == 343 ? now : 0)), false);
            return;
        }
        if (action == 24) {
            if (now < s.squat - 1) {
                attack(212, frozen, {}, face);
                attack(63, frozen, {}, face);
                specials(frozen, {}, face, false, true);
            }
            hops(frozen + hi(0, s.squat - now - 1), {}, p.groundVx, face);
            return;
        }
        // Continue mandatory transitions without giving the fighter a fresh
        // choice of moves at the end of the first state's animation.
        if ((action == 50 || (s.id == Kirby && action == 351)) && p.grounded)
            boostGrabs(frozen, {}, face, now);
        if (spaceAnimal && action >= 341 && action <= 346) {
            blaster(frozen);
            return;
        }
        if (s.id == Puff && action >= 369 && action <= 372) {
            // Changing between air/ground Rest preserves the animation tick.
            // Neither contact nor landing ends its long recovery.
            attack(action, frozen, {}, face, nullptr, now);
            wait += hi(0, int(m.length) - now);
            if (wait >= window) return;
            if (p.grounded) ground(wait, false);
            else for (int d = -1; d <= 1; ++d)
                airborne(frozen, {}, p.vx, p.vy, face, int(p.jumps), wait, d);
            return;
        }
        if (spaceAnimal && action >= 347 && action <= 352) {
            const int phase = (action - 347) % 3;
            if (phase == 0) attack(action+1, frozen + hi(0, int(m.length)-now), {}, face);
            else if (phase == 1) attack(action, frozen, {}, face, nullptr, now);
            else attack(action-1, frozen, {}, face, nullptr, move(action-1).length + now);
            return;
        }
        if (spaceAnimal && (action == 353 || action == 354)) {
            attack(action, frozen, {}, face, nullptr, now);
            attack(action+2, frozen + hi(0, int(m.length)-now-1), {}, face);
            return;
        }
        if (s.id == Peach && (action == 354 || action == 357)) {
            const Point pos = action == 354 ? Point{-4.f*face,3.5f} : Point{};
            attack(360, frozen + hi(0, int(m.length)-now), pos, face);
            return;
        }
        if ((s.id == Marth || s.id == Roy) && (action == 341 || action == 345)) {
            attack(action+2, frozen + hi(0, int(m.length)-now-1), {}, face);
            return;
        }
        if (s.id == Luigi && (action == 343 || action == 349)) {
            attack(action+4, frozen + hi(0, int(m.length)-now), {}, face);
            return;
        }
        if ((s.id == Pikachu || s.id == Pichu) && (action == 343 || action == 348)) {
            attack(action+4, frozen + hi(0, int(m.length)-now), {}, face);
            return;
        }
        if ((s.id == Pikachu || s.id == Pichu) && action == 350) {
            // The travel transition keeps the animation tick and hitboxes
            // from the startup state, even though state 350 has no script.
            attack(action, frozen, {}, face, nullptr, now);
            return;
        }
        if (s.id == Pikachu && (action == 353 || action == 356)) {
            quickAttack(frozen, {}, face, action == 356, lo(13, now));
            return;
        }
        if (s.id == Kirby && (action == 385 || action == 389 || action == 396)) {
            attack(action == 396 ? 397 : 390, frozen + hi(0, int(m.length)-now-1), {}, face);
            return;
        }
        if (s.id == DonkeyKong && action == 383) {
            attack(384, frozen + hi(0, int(m.length)-now), {}, face);
            return;
        }
        if (s.id == Mewtwo && (action == 341 || action == 346)) {
            attack(action+1, frozen + hi(0, int(m.length)-now-1), {}, face);
            return;
        }
        if (s.id == GameWatch && action >= 350 && action <= 352) {
            const int aerialLag[] = {1, 3, 4};
            if (m.count) attack(action, frozen, {}, face, nullptr, now);
            ground(frozen + hi(0, s.land[aerialLag[action-350]]-now-1), false);
            return;
        }
        if (m.count) {
            if (aerial(action) || tether(action)) {
                Path path;
                fly(path, {}, frozen, p.vx, p.vy, 0, 99, 99, 0, false, &m);
                attack(action, frozen, {}, face, &path, now);
                if (path.land <= window && path.land < frozen + int(m.interrupt) - now) {
                    const int next = path.land + (tether(action) ? s.land[0] : s.land[aerial(action)-64] / 2);
                    grounded(Stand, next, path.pos[path.land], face);
                    grounded(Stand, next + 1, path.pos[path.land], -face);
                    return;
                }
            } else attack(action, frozen, {}, face, nullptr, now);
        }
        if (s.id == Sheik && (action == 355 || action == 358)) return;
        if (action == 184 || action == 192) {
            attack(action == 184 ? 187 : 195, frozen, {}, face);
            return;
        }
        if (action == 42 || action == 43 || (action >= 70 && action <= 74)) {
            const int lag = action == 42 ? s.land[0] : action == 43 ? 10 : s.land[action-69] / 2;
            wait += hi(0, lag - now - 1);
        } else if (shine) {
            reflector(frozen);
            return;
        } else if (!neutral && !damage && !shield) {
            // No invented free attacks for unknown states, captures, throws
            // or respawns. Never use animation length for an idle loop.
            if (!m.length || (action >= 341 && !m.count)) return;
            wait += hi(0, int(m.interrupt) - now - 1);
        }
        if (wait >= window) return;
        if (p.grounded) ground(wait, shield);
        else for (int d = -1; d <= 1; ++d)
            airborne(frozen, {}, p.vx, p.vy, face, int(p.jumps), wait, d);
    }
};

bool valid(const ReachQuery& q) {
    // Reject non-finite or torn snapshots before indexing or converting
    // counters. UI bounds are enforced here as well as in the three clients.
    const auto& p = q.attacker;
    auto between = [](float v, float a, float b) { return v >= a && v <= b; };
    auto code = [&](float v, int a, int b) { return between(v, float(a), float(b)) && v == int(v); };
    return code(p.character, 0, 26) && code(p.action, 0, 65535) && between(p.frame, -100, 1e7f)
        && between(p.x,-10000,10000) && between(p.y,-10000,10000) && (p.facing == 1 || p.facing == -1)
        && code(p.grounded,0,1) && between(p.vx,-100,100) && between(p.vy,-100,100)
        && between(p.groundVx,-100,100) && code(p.jumps,0,10) && between(p.percent,0,9999)
        && between(p.hitlag,0,9999) && between(p.hitstun,0,9999) && code(q.defenderCharacter,-1,255)
        && between(q.defenderPercent,0,9999) && code(q.stage,0,65535) && code(q.frames,1,Horizon)
        && code(q.mode,0,2) && (code(q.attacks,1,3) || (p.character == Popo && code(q.attacks,5,7))) && code(q.port,1,4)
        && between(q.left,-10000,10000) && between(q.right,-10000,10000)
        && between(q.top,-10000,10000) && between(q.bottom,-10000,10000);
}
} // namespace

extern "C" int reach_supported(int id) { return slot(id) >= 0; }
extern "C" int reach_hitbox_count(int id) { return slot(id) < 0 ? 0 : boxRanges[id].count; }
extern "C" const ReachHitbox* reach_hitboxes(int id) {
    return slot(id) < 0 ? nullptr : hitboxes + boxRanges[id].start;
}

extern "C" int reach_render_filtered(const ReachQuery* q, Byte* rgba, Byte* details, float kbX, float kbY,
                                     const ReachFilter* filter) {
    if (!rgba) return 0;
    clear(rgba, W * H * 4);
    if (details) clear(details, W * H * 4);
    if (!q || !valid(*q) || !(absf(kbX) <= 100 && absf(kbY) <= 100)) return 0;
    const int i = slot(int(q->attacker.character));
    if (i < 0) return 0;
    const Stage stage = stageFor(*q);
    Canvas canvas(*q, stage, rgba, details);
    canvas.knockbackMotion(kbX, kbY);
    Planner planner(canvas, i, filter);
    planner.plan();
    canvas.color();
    return 1;
}

extern "C" int reach_render_motion(const ReachQuery* q, Byte* rgba, Byte* details, float kbX, float kbY) {
    return reach_render_filtered(q, rgba, details, kbX, kbY, nullptr);
}

extern "C" int reach_render(const ReachQuery* q, Byte* rgba, Byte* details) {
    return reach_render_motion(q, rgba, details, 0.f, 0.f);
}

#include "style.inc"

#ifdef __wasm__
static_assert(sizeof(ReachHitbox) == 16, "wasm hitbox ABI");
extern "C" ReachFilter* reach_filter() { static ReachFilter filter; return &filter; }
extern "C" float* reach_paths() { static float paths[REACH_PATH_FLOATS]; return paths; }
extern "C" ReachQuery* reach_query() { static ReachQuery query; return &query; }
extern "C" Byte* reach_pixels() { static Byte pixels[W * H * 4]; return pixels; }
extern "C" Byte* reach_details() { static Byte details[W * H * 4]; return details; }
#endif
