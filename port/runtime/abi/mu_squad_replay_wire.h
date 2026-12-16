/* Based on Squad Strike by Chris (x9x9x9x9x9), v1.0.0, used with permission. */
/* SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef MU_SQUAD_REPLAY_WIRE_H
#define MU_SQUAD_REPLAY_WIRE_H

#include "mu_squad_wire.h"

/* V1 and V2 stay 44 bytes even in a build which cannot play it. Spectator feeds still
 * need to identify the extension so different lineups never share a feed tag. */
#define MU_SQUAD_REPLAY_SIZE 44
#if MU_SQUAD
#define MU_SQUAD_OP_REPLAY_DESC 14
#define MU_SQUAD_OP_REPLAY_SETUP 15
#define MU_SQUAD_REPLAY_PORTS 4
#define MU_SQUAD_REPLAY_VERSION 1
#define MU_SQUAD_REPLAY_FALCON_VERSION 2
#define MU_SQUAD_REPLAY_FALCON_KIND 0 /* CSS (external) fighter ID */
#define MU_SQUAD_REPLAY_STAGE_EXP 1
#define MU_SQUAD_REPLAY_FROZEN 2
#if MU_SQUAD_REPLAY_SIZE != (8 + MU_SQUAD_REPLAY_PORTS * (1 + 2 * MU_SQUAD_LINEUP))
#error "Squad replay v1 layout changed"
#endif

/* A replay describes physical ports, not the two compact network seats. Unlike online 4v4,
 * local squads may be asymmetrical or occupy noncontiguous ports. */
typedef struct MuSquadReplay {
    unsigned char stocks, stage_flags;
    MuSquadSide ports[MU_SQUAD_REPLAY_PORTS];
    unsigned char falcon_mask;
} MuSquadReplay;

static inline int mu_squad_replay_valid(const MuSquadReplay* desc)
{
    unsigned p, i, players = 0, stocks = 0, falcon_ports = 0;
    if (!desc || (desc->stage_flags & ~(MU_SQUAD_REPLAY_STAGE_EXP | MU_SQUAD_REPLAY_FROZEN))) return 0;
    for (p = 0; p < MU_SQUAD_REPLAY_PORTS; ++p) {
        const MuSquadSide* side = &desc->ports[p];
        if (!side->count) continue;
        if (side->count > MU_SQUAD_LINEUP) return 0;
        ++players;
        if (side->count > stocks) stocks = side->count;
        for (i = 0; i < side->count; ++i) {
            if (side->members[i].color >= mu_squad_colors(side->members[i].kind)) return 0;
            if (side->members[i].kind == MU_SQUAD_REPLAY_FALCON_KIND) falcon_ports |= 1u << p;
        }
    }
    return players == 2 && stocks == desc->stocks && !(desc->falcon_mask & ~falcon_ports);
}

static inline size_t mu_squad_replay_encode(const MuSquadReplay* desc, unsigned char* out, size_t cap)
{
    size_t at = 8;
    unsigned p, i;
    if (!out || cap < MU_SQUAD_REPLAY_SIZE || !mu_squad_replay_valid(desc)) return 0;
    memset(out, 0, MU_SQUAD_REPLAY_SIZE);
    out[0] = 'M'; out[1] = 'U'; out[2] = 'Q'; out[3] = 'S';
    out[4] = desc->falcon_mask ? MU_SQUAD_REPLAY_FALCON_VERSION : MU_SQUAD_REPLAY_VERSION;
    out[5] = desc->stage_flags; out[6] = desc->stocks; out[7] = desc->falcon_mask;
    for (p = 0; p < MU_SQUAD_REPLAY_PORTS; ++p) {
        const MuSquadSide* side = &desc->ports[p];
        out[at++] = side->count;
        for (i = 0; i < MU_SQUAD_LINEUP; ++i) {
            if (i < side->count) { out[at] = side->members[i].kind; out[at + 1] = side->members[i].color; }
            at += 2;
        }
    }
    return at;
}

static inline int mu_squad_replay_decode(const unsigned char* bytes, size_t size, MuSquadReplay* out)
{
    MuSquadReplay value;
    size_t at = 8;
    unsigned p, i;
    if (!bytes || !out || size != MU_SQUAD_REPLAY_SIZE || memcmp(bytes, "MUQS", 4) ||
        !((bytes[4] == MU_SQUAD_REPLAY_VERSION && !bytes[7]) ||
          (bytes[4] == MU_SQUAD_REPLAY_FALCON_VERSION && bytes[7]))) return 0;
    memset(&value, 0, sizeof(value));
    value.stage_flags = bytes[5]; value.stocks = bytes[6]; value.falcon_mask = bytes[7];
    for (p = 0; p < MU_SQUAD_REPLAY_PORTS; ++p) {
        MuSquadSide* side = &value.ports[p];
        side->count = bytes[at++];
        for (i = 0; i < MU_SQUAD_LINEUP; ++i) {
            if (i >= side->count && (bytes[at] || bytes[at + 1])) return 0;
            side->members[i].kind = bytes[at++]; side->members[i].color = bytes[at++];
        }
    }
    if (!mu_squad_replay_valid(&value)) return 0;
    *out = value;
    return 1;
}
#endif
#endif
