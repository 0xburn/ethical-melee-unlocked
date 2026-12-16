#ifndef MU_MOVEMENT_ASSISTS_H
#define MU_MOVEMENT_ASSISTS_H
#define MU_ASSIST_WAVEDASH 1u
#define MU_ASSIST_BUFFER 2u
#define MU_ASSIST_WALLJUMP 4u
#define MU_ASSIST_MASK 7u
/* Old flags encode a two-frame buffer. The two upper bits store a preference
 * override without changing the host's permission mask or existing saves. */
#define MU_ASSIST_BUFFER_DEFAULT 2u
#define MU_ASSIST_DEPTH_MASK 0x18u
#define MU_ASSIST_BUFFER_LEFT 10u
#define MU_ASSIST_BUFFER_RIGHT 11u
static inline unsigned mu_assist_preferred_depth(unsigned flags)
{
    const unsigned depth = (flags & MU_ASSIST_DEPTH_MASK) >> 3;
    return depth == 1 || depth == 3 ? depth : MU_ASSIST_BUFFER_DEFAULT;
}
static inline unsigned mu_assist_prefs(unsigned flags)
{
    const unsigned depth = mu_assist_preferred_depth(flags);
    return (flags & MU_ASSIST_MASK) | (depth == MU_ASSIST_BUFFER_DEFAULT ? 0 : depth << 3);
}
static inline unsigned mu_assist_buffer_frames(unsigned flags)
{
    return flags & MU_ASSIST_BUFFER ? mu_assist_preferred_depth(flags) : 0;
}
static inline unsigned mu_assist_buffer_depth(unsigned flags, unsigned depth)
{
    flags = mu_assist_prefs(flags);
    if (depth == 0) return flags & ~MU_ASSIST_BUFFER;
    if (depth > 3) depth = MU_ASSIST_BUFFER_DEFAULT;
    return (flags & MU_ASSIST_MASK) | MU_ASSIST_BUFFER | (depth == MU_ASSIST_BUFFER_DEFAULT ? 0 : depth << 3);
}
static inline unsigned mu_assist_buffer_step(unsigned flags, int direction)
{
    const unsigned depth = mu_assist_buffer_frames(flags);
    if (!direction) return mu_assist_prefs(flags) ^ MU_ASSIST_BUFFER;
    return mu_assist_buffer_depth(flags, direction < 0 ? (depth ? depth - 1 : 0) : (depth < 3 ? depth + 1 : 3));
}
static inline unsigned mu_assist_room_offer(unsigned flags, unsigned room, int variable_buffer)
{
    const unsigned base = flags & room & MU_ASSIST_MASK;
    return base | ((variable_buffer && (base & MU_ASSIST_BUFFER)) ? (mu_assist_prefs(flags) & MU_ASSIST_DEPTH_MASK) : 0);
}
static inline int mu_assist_valid_offer(unsigned flags)
{
    return flags == mu_assist_room_offer(flags, MU_ASSIST_MASK, 1);
}
/* The final byte of a Friends lobby's authenticated RulesX snapshot. A zero
 * profile is the legacy format; its low bits used to force movement assists. */
#define MU_ROOM_ALLOW_20XX 0x08u
#define MU_ROOM_DENY_TAP 0x10u
#define MU_ROOM_DENY_TILT 0x20u
#define MU_ROOM_PERSONAL 0x40u
#define MU_ROOM_RULE_FLAGS 0x7Fu
#define MU_ROOM_RULES_DEFAULT MU_ROOM_PERSONAL
static inline int mu_room_flags_ok(unsigned flags)
{
    return flags <= MU_ASSIST_MASK || ((flags & MU_ROOM_PERSONAL) && !(flags & ~MU_ROOM_RULE_FLAGS));
}
/* Z Controls request IDs. Sit Out is separate and 20XX is a shared room option. */
static inline int mu_room_control_available(unsigned flags, unsigned row)
{
    if (row == 1) return !(flags & MU_ROOM_DENY_TAP);
    if (row == 2) return !(flags & MU_ROOM_DENY_TILT);
    if (row == MU_ASSIST_BUFFER_LEFT || row == MU_ASSIST_BUFFER_RIGHT) row = 8;
    if (row >= 7 && row <= 9) return (flags & (1u << (row - 7))) != 0;
    return row <= 4;
}
/* Keep the original 18 low bits for legacy peers and setup hashes. Each
 * port has two additional bits above them for the optional depth override. */
#define MU_ASSIST_PORT_WORD_MASK 0x3FFFFu
static inline unsigned mu_assist_for_port(unsigned word, int port)
{
    if (port < 0 || port >= 6) return 0;
    return mu_assist_room_offer(((word >> (3 * port)) & MU_ASSIST_MASK) |
        (((word >> (18 + 2 * port)) & 3u) << 3), MU_ASSIST_MASK, 1);
}
static inline unsigned mu_assist_port_bits(unsigned flags, int port)
{
    if (port < 0 || port >= 6) return 0;
    flags = mu_assist_room_offer(flags, MU_ASSIST_MASK, 1);
    return ((flags & MU_ASSIST_MASK) << (3 * port)) |
        ((flags & MU_ASSIST_DEPTH_MASK) << (15 + 2 * port));
}
static inline unsigned mu_assist_every_port(unsigned flags)
{
    unsigned result = 0;
    for (int p = 0; p < 6; ++p) result |= mu_assist_port_bits(flags, p);
    return result;
}
/* Native-only Game Info extension in the spare bytes after callback slots. */
#define MU_ASSIST_INFO_OFFSET 0x5Cu
static inline unsigned mu_assist_read_info(const unsigned char* g)
{
    g += MU_ASSIST_INFO_OFFSET;
    return g[0] == 'M' && g[1] == 'A' && g[2] == 1 && g[3] <= MU_ASSIST_MASK ? g[3] : 0;
}
static inline unsigned mu_assist_read_port_info(const unsigned char* g)
{
    const unsigned char* a = g + MU_ASSIST_INFO_OFFSET;
    if (a[0] == 'N') {
        const unsigned compact = (unsigned)a[1] | ((unsigned)a[2] << 8) | ((unsigned)a[3] << 16);
        unsigned result = 0;
        for (int p = 0; p < 6; ++p) {
            const unsigned slot = (compact >> (4 * p)) & 15u;
            const unsigned flags = mu_assist_buffer_depth((slot & 1u) | ((slot >> 1) & MU_ASSIST_WALLJUMP), (slot >> 1) & 3u);
            result |= mu_assist_port_bits(flags, p);
        }
        return result;
    }
    if (a[0] == 'M' && (a[3] & 0xFCu) == 0xACu)
        return (unsigned)a[1] | ((unsigned)a[2] << 8) | (((unsigned)a[3] & 3u) << 16);
    return mu_assist_every_port(mu_assist_read_info(g));
}
static inline void mu_assist_write_port_info(unsigned char* g, unsigned word)
{
    unsigned char* a = g + MU_ASSIST_INFO_OFFSET;
    if (word & ~MU_ASSIST_PORT_WORD_MASK) {
        // Version 3 stores six nibbles. Bit 0 is wavedash, bits 1-2
        // the actual buffer depth (0 disables it), bit 3 wall jump.
        unsigned compact = 0;
        for (int p = 0; p < 6; ++p) {
            const unsigned flags = mu_assist_for_port(word, p);
            const unsigned slot = (flags & MU_ASSIST_WAVEDASH) | (mu_assist_buffer_frames(flags) << 1) |
                ((flags & MU_ASSIST_WALLJUMP) << 1);
            compact |= slot << (4 * p);
        }
        a[0] = 'N'; a[1] = (unsigned char)compact; a[2] = (unsigned char)(compact >> 8);
        a[3] = (unsigned char)(compact >> 16);
        return;
    }
    if (!word) return;
    a[0] = 'M'; a[1] = (unsigned char)word; a[2] = (unsigned char)(word >> 8);
    a[3] = (unsigned char)(0xACu | (word >> 16));
}
static inline void mu_assist_write_info(unsigned char* g, unsigned flags)
{
    if (!flags || flags > MU_ASSIST_MASK) return;
    g += MU_ASSIST_INFO_OFFSET;
    g[0] = 'M'; g[1] = 'A'; g[2] = 1; g[3] = (unsigned char)flags;
}
#endif
