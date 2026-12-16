/* Based on Squad Strike by Chris (x9x9x9x9x9), 58f338e7
 * (src/melee/ft/ftdata.c and ftkinds/ftCaptain/ftcaptainspeciallw.c),
 * used with the author's permission (11-03-2026).
 * The move is the 20XX HackPack's SD Remix Falcon variant, not Melee 1.03. */
#include "mu_squad_falcon.h"

#if MU_SQUAD
#include "mu_disc.h"
#include "mu_native.h"
#include "mu_squad.h"
#include <Runtime/platform.h>
#include <melee/ft/fighter.h>
#include <melee/ft/ftanim.h>
#include <melee/ft/ftparts.h>
#include <melee/ft/kinds/ftCommon/ftCo_Jump.h>
#include <melee/ft/kinds/ftCommon/ftCo_Turn.h>
#include <melee/ft/types.h>
#include <melee/gm/gm_1A3F.h>
#include <sysdolphin/baselib/controller.h>
#include <string.h>


/* 82 is the retail LightThrowLw figatree. Replace Grounded SpecialLw
 * (311) and remove its kick end (312). Air SpecialLw stays untouched. */
enum {
    CaLightThrowLw = 82,
    CaSpecialLw = 311,
    CaSpecialLwEnd = 312,
    FalconTableMax = 400
};
static const u8 falcon_shine_script[] __attribute__((aligned(4))) = {
    0x44, 0x00, 0x00, 0x00, 0x00, 0x00, 0xEA, 0xA6, 0x00, 0x00, 0x7F, 0x40,
    0x54, 0x00, 0x00, 0x00, 0x28, 0x00, 0x00, 0x00, 0x04, 0x0E, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0xAC, 0x01, 0x80, 0x00, 0x44, 0x00, 0x00, 0x00, 0x00, 0x00, 0xEA, 0xAC,
    0x00, 0x00, 0x7F, 0x40, 0x2C, 0x00, 0x18, 0x0A, 0x09, 0x50, 0x00, 0x00,
    0xFD, 0x00, 0x00, 0x00, 0x2A, 0x0C, 0x80, 0x12, 0x29, 0x04, 0x01, 0x23,
    0x2C, 0x80, 0x18, 0x0A, 0x03, 0x00, 0x00, 0x00, 0xF8, 0x00, 0x08, 0x00,
    0x2A, 0x0C, 0x80, 0x12, 0x29, 0x04, 0x01, 0x23, 0x2D, 0x00, 0x18, 0x0A,
    0x03, 0x00, 0x00, 0x00, 0xF8, 0x00, 0xF7, 0xFF, 0x2A, 0x0C, 0x80, 0x12,
    0x29, 0x04, 0x01, 0x23, 0x08, 0x00, 0x00, 0x02, 0x40, 0x00, 0x00, 0x00,
    0xB8, 0x2C, 0x00, 0x00, 0x04, 0x00, 0x00, 0x0E, 0x54, 0x00, 0x00, 0x00,
    0x04, 0x00, 0x00, 0x18, 0x00, 0x00, 0x00, 0x00,
};
static struct Fighter_WaitAnimData tables[4][FalconTableMax];
static unsigned picks, match_picks, replay_picks;

bool mu_squad_falcon_local(void)
{
    return gm_GetCurrentGameMode() == GM_VS &&
           !mu_online_active() && !mu_online_pending() && !mu_replay_on() &&
           !gmSquad_OnlineChosen() && !mu_mex_active();
}

void mu_squad_falcon_clear_picks(void) { picks = match_picks = 0; }

bool mu_squad_falcon_selected(int port)
{
    return (unsigned)port < 4 && ((picks >> port) & 1);
}

void mu_squad_falcon_toggle(int port)
{
    if ((unsigned)port < 4 && mu_squad_falcon_local()) picks ^= 1u << port;
}

void mu_squad_falcon_replay_setup(unsigned mask)
{
    replay_picks = mask & 0xF;
    if (mu_replay_on()) match_picks = replay_picks;
}

void mu_squad_falcon_match_start(void)
{
    if (mu_replay_on()) match_picks = gmSquad_Live() ? replay_picks : 0;
    else match_picks = mu_squad_falcon_local() && gmSquad_Live() ? picks : 0;
}

static bool named(const struct Fighter_WaitAnimData* entry, const char* suffix)
{
    const char* name = DP(entry->x0);
    if (name == NULL) return false;
    const size_t n = strlen(name), k = strlen(suffix);
    return n >= k && strcmp(name + n - k, suffix) == 0;
}

bool mu_squad_falcon_is_variant(const Fighter* fp)
{
    const int port = fp->player_idx;
    return fp->kind == Ft_Kind_Captain && (unsigned)port < 4 && ((match_picks >> port) & 1) &&
           fp->x24 == tables[port];
}

void mu_squad_falcon_apply(Fighter* fp)
{
    const int port = fp->player_idx;
    const unsigned count = fp->x58C;
    struct Fighter_WaitAnimData* disc;
    struct Fighter_WaitAnimData* mine;

    if (fp->kind != Ft_Kind_Captain || (unsigned)port >= 4 ||
        !((match_picks >> port) & 1) || fp->ft_data == NULL) return;
    disc = DP(fp->ft_data->xC);
    if (disc == NULL || count <= CaSpecialLwEnd || count > FalconTableMax ||
        !named(&disc[CaLightThrowLw], "_LightThrowLw_figatree") ||
        !named(&disc[CaSpecialLw], "_SpecialLw_figatree") ||
        !named(&disc[CaSpecialLwEnd], "_SpecialLwEnd_figatree")) {
        OSReport("squad: 20XX Falcon unavailable on this fighter archive; using normal Falcon\n");
        return;
    }
    mine = tables[port];
    memcpy(mine, disc, count * sizeof(*mine));
    mine[CaSpecialLw] = disc[CaLightThrowLw];
    DISC_SET(mine[CaSpecialLw].xC, falcon_shine_script);
    mine[CaSpecialLw].x10_animCurrFlags = 2;
    memset(&mine[CaSpecialLwEnd], 0, sizeof(*mine));
    fp->x24 = mine;
}

void mu_squad_falcon_interrupt(HSD_GObj* gobj)
{
    Fighter* fp = GET_FIGHTER(gobj);
    if (!mu_squad_falcon_is_variant(fp)) return;
    /* x9 measures this in cur_anim_frame. Hitbox timing comes from the
     * exact script above, while hold and jump begin on frame 4. */
    const bool hold = fp->ground_or_air == GA_Ground &&
                      fp->cur_anim_frame >= 4 &&
                      (fp->input.held_buttons[0] & HSD_PAD_B);
    if (hold) {
        if (fp->frame_speed_mul != 0.0f) ftAnim_SetAnimRate(gobj, 0.0f);
    } else if (fp->frame_speed_mul == 0.0f) {
        ftAnim_SetAnimRate(gobj, 1.0f);
    }
    if (fp->ground_or_air != GA_Ground) return;
    if (fp->cur_anim_frame < 18 && ftCo_800C97A8(gobj)) {
        fp->facing_dir = -fp->facing_dir;
        ftPartSetRotY(fp, FtPart_TopN, M_PI_2_F * fp->facing_dir);
    }
    if (fp->cur_anim_frame >= 4) ftCo_Jump_CheckInput(gobj);
}
#endif
