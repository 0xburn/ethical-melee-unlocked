/* Based on Squad Strike by Chris (x9x9x9x9x9), https://github.com/x9x9x9x9x9/squad-strike (src/melee/gr/grstageexp.c,
 * commit 58f338e7), used with the author's permission (11-03-2026). UnclePunch's "Stage Expansion" Gecko code, as he
 * ported it to C: Castle, Onett, Mute City, Garden (Jungle Japes' twin), Great Bay, Yoshi's Island, Green Greens,
 * Fourside, Mushroom Kingdom I and II and Flat Zone as hazard-free tournament layouts. Per-stage patches to the stage
 * file once it is loaded (mu_stageexp_tables.h), plus hazards switched off in each stage's code (the grStageExp_On()
 * checks in gr*.c, sourceport/patches/melee-native.patch).
 *
 * Stage Expansion defaults to on in Squad Strike only. Online the host publishes the agreed rule,
 * not the live setting. Rainbow Cruise stays as Melee has it (its expanded layout crashes). */
#include "mu_stageexp.h"
#include "mu_native.h"
#include "mu_disc.h"
#include "mu_squad.h"

#include <melee/gr/grdatfiles.h>
#include <melee/gr/types.h>
#include <sysdolphin/baselib/archive.h>

#include "mu_stageexp_tables.h"

/* The setting as the stage in play was loaded with: taken once per stage load (grStageExp_Latch), so nothing can
 * leave a stage half expanded. */
static bool s_on;
static bool s_next_frozen, s_frozen;

void grStageExp_SetFrozenPick(bool picked) { s_next_frozen = picked; }
bool grStageExp_PendingFrozenPick(void) { return s_next_frozen; }
bool grStageExp_FrozenPick(void)
{
#if MU_SQUAD
    return s_frozen && gmSquad_Live();
#else
    return false;
#endif
}

void grStageExp_Latch(void)
{
    s_frozen = s_next_frozen;
    s_next_frozen = false;
#if MU_SQUAD
    /* A retained CSS lineup is not proof that this match accepted Squad rules. */
    if (!gmSquad_ReplayStageRule(&s_on))
        s_on = gmSquad_Live() && (mu_game_options2() & MU_TE2_SQUAD_STAGE_EXP) != 0;
#else
    s_on = 0;
#endif
    if (s_on) OSReport("stage expansion: on for this Squad Strike stage\n");
    if (grStageExp_FrozenPick()) OSReport("squad stage select: Frozen Stadium rule applied\n");
}

bool grStageExp_On(void)
{
#if MU_SQUAD
    return s_on && gmSquad_Live();
#else
    return false;
#endif
}

/* Rainbow Cruise's layout crashes (on Dolphin with the Gecko code too): his standalone keeps it out unless a test
 * switch asks, and this port leaves Rainbow Cruise as Melee has it. */
bool grStageExp_RCruiseOn(void) { return false; }

/* The file's data is big-endian, as on the GameCube. */
static void store_be32(u8* p, u32 v)
{
    p[0] = (u8) (v >> 24);
    p[1] = (u8) (v >> 16);
    p[2] = (u8) (v >> 8);
    p[3] = (u8) v;
}

/* Offsets are relative to the file header. Validate the whole table before
 * changing anything in a replacement or truncated stage archive. */
static bool stage_table_fits(const u32* e, u32 data_size)
{
    while (*e != 0xFFFFFFFFu) {
        const u32 tag = e[0] >> 24;
        const u32 off = e[0] & 0x00FFFFFFu;
        const u32 len = tag == 0xCD ? e[1] : 4;
        if ((tag != 0 && tag != 0xCC && tag != 0xCD) || off < 0x20 ||
            (off & 3) != 0 || len == 0 || (len & 3) != 0 ||
            off - 0x20 > data_size || len > data_size - (off - 0x20) ||
            (tag == 0xCC && e[1] >= data_size)) {
            return false;
        }
        e += tag == 0xCD ? 3 : 2;
    }
    return true;
}

void grStageExp_PatchStageFile(StKind stkind)
{
    const u32* e;
    UnkArchiveStruct* arc;
    u8* file; /* the .dat file's first byte: its 0x20-byte header */

    if (!grStageExp_On() || (unsigned) stkind > 32 || (e = grSe_Lists[stkind]) == NULL) return;
    if (stkind == St_Kind_RCruise && !grStageExp_RCruiseOn()) return;
    arc = grDatFiles_GetArchive();
    if (arc == NULL || arc->unk0 == NULL || arc->unk0 == (void*) -1 ||
        arc->unk0->data == NULL ||
        !stage_table_fits(e, arc->unk0->header.data_size)) {
        s_on = false;
        OSReport("stage expansion: stage %d archive does not fit its layout; using its original rules\n",
                 (int) stkind);
        return;
    }
    file = (u8*) arc->unk0->data - 0x20;

    while (*e != 0xFFFFFFFFu) {
        u32 tag = e[0] >> 24;
        u32 off = e[0] & 0x00FFFFFF;
        if (tag == 0xCD) {
            /* (offset, length, value): fill length bytes with value */
            u32 len = e[1];
            while (len != 0) {
                len -= 4;
                store_be32(file + off + len, e[2]);
            }
            e += 3;
        } else if (tag == 0xCC) {
            /* (offset, target): a pointer to the file's data + target, as the archive's own relocations write one */
            store_be32(file + off, mu_addr32(file + 0x20 + e[1]));
            e += 2;
        } else {
            store_be32(file + off, e[1]);
            e += 2;
        }
    }
    OSReport("stage expansion: stage %d's layout patched\n", (int) stkind);
}
