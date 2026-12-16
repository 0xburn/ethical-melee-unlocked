/* Optional Source Port movement rules. Match flags and fighter buffers live in
 * the snapshotted guest image, never in the host input pipeline. */
#include <melee/ft/fighter.h>
#include <melee/ft/kinds/ftCommon/forward.h>
#include <melee/ft/kinds/ftCommon/ftCo_EscapeAir.h>
#include <melee/ft/types.h>
#include <melee/gm/gm_1A3F.h>
#include <melee/ft/ftcommon.h>
#include <melee/gm/forward.h>
#include <melee/pl/player.h>
#include <sysdolphin/baselib/controller.h>
#include "mu_native.h"
#include "mu_movement_assists.h"

static unsigned char match_assists, room_assists;
static unsigned match_port_assists;
int mu_online_active(void);
int mu_online_pending(void);


int mu_assist_room_options(void) { return room_assists; }
void mu_assist_set_room_options(int flags) { room_assists = mu_room_flags_ok(flags) ? (unsigned char)flags : 0; }
int mu_assist_match_options(void) { return match_assists; }
void mu_assist_set_match_options(int flags)
{
    match_assists = (unsigned char)mu_assist_room_offer((unsigned)flags, MU_ASSIST_MASK, 1);
    match_port_assists = mu_assist_every_port(match_assists);
}
void mu_assist_set_port_info(const unsigned char* info)
{
    match_assists = mu_assist_read_info(info);
    match_port_assists = mu_assist_read_port_info(info);
}
void mu_assist_record_info(unsigned char* info)
{
    if (match_assists && !(match_assists & MU_ASSIST_DEPTH_MASK)) mu_assist_write_info(info, match_assists);
    else mu_assist_write_port_info(info, match_port_assists);
}
void mu_assist_match_start(void)
{
    const int mode = gm_GetCurrentGameMode();
    mu_assist_set_match_options(!mu_online_active() && !mu_online_pending() &&
        (mode == GM_VS || mode == GM_TRAINING) ? mu_assist_offline_options() : 0);
}
int mu_assist_flags(const Fighter* fp)
{
    if (!match_port_assists || fp->player_idx > 5 || Player_GetPlayerSlotType(fp->player_idx) != Gm_PKind_Human ||
        mu_online_active()) return 0;
    return mu_assist_for_port(match_port_assists, fp->player_idx);
}

static int recovery(int state)
{
    return state == ftCo_MS_Landing ||
           (state >= ftCo_MS_Attack11 && state <= ftCo_MS_LandingAirLw);
}

void mu_assist_motion(Fighter* fp, int state)
{
    if (!fp->mu_assist_age) return;
    if (!recovery(fp->motion_id) ||
        !(recovery(state) || state == ftCo_MS_Wait ||
          (state >= ftCo_MS_Fall && state <= ftCo_MS_FallAerialB))) {
        fp->mu_assist_age = 0;
    }
}

void mu_assist_offer(HSD_GObj* gobj);

void mu_assist_input(HSD_GObj* gobj)
{
    Fighter* fp = GET_FIGHTER(gobj);
    const unsigned depth = mu_assist_buffer_frames(mu_assist_flags(fp));
    if (!depth || fp->input_disabled ||
        fp->stamina_dead || fp->x2219_b5) {
        fp->mu_assist_age = 0;
        fp->input_cb(gobj);
        return;
    }
    const int state = fp->motion_id;
    const unsigned real = fp->input.pressed_buttons;
    const unsigned edge = real & (HSD_PAD_XY | HSD_PAD_A);
    if (real & (HSD_PAD_A | HSD_PAD_B | HSD_PAD_XY | HSD_PAD_Z | HSD_PAD_L | HSD_PAD_R))
        fp->mu_assist_age = 0;
    /* Jabs and some aerials have their own interrupt checks rather than
     * calling Wait/Fall. Aerial interrupt checks can jump but not start an
     * ordinary A aerial, so leave a queued A for the next legal state. */
    if (fp->allow_interrupt && state >= ftCo_MS_Attack11 &&
        (state <= ftCo_MS_AttackLw4 ||
         (state <= ftCo_MS_AttackAirLw && (fp->mu_assist_button & HSD_PAD_XY)))) {
        mu_assist_offer(gobj);
    }
    fp->input_cb(gobj);
    if (!edge && fp->mu_assist_button)
        fp->input.pressed_buttons &= ~(fp->mu_assist_button & ~real);
    if (fp->motion_id != state || !recovery(state)) {
        fp->mu_assist_age = 0;
    } else if (edge) {
        fp->mu_assist_button = (unsigned short)(edge & HSD_PAD_A ? HSD_PAD_A : edge);
        fp->mu_assist_age = (unsigned char)depth;
    } else if (fp->mu_assist_age) {
        --fp->mu_assist_age;
    }
}

/* Called only from vanilla's actionable checks. Never prolong the raw controller edge. */
void mu_assist_offer(HSD_GObj* gobj)
{
    Fighter* fp = GET_FIGHTER(gobj);
    if (fp->mu_assist_age && (mu_assist_flags(fp) & MU_ASSIST_BUFFER)) {
        fp->input.pressed_buttons |= fp->mu_assist_button;
        fp->mu_assist_age = 0;
    }
}

void mu_assist_wavedash(HSD_GObj* gobj)
{
    Fighter* fp = GET_FIGHTER(gobj);
    if (!(mu_assist_flags(fp) & MU_ASSIST_WAVEDASH) ||
        !(fp->input.held_buttons[0] & (HSD_PAD_L | HSD_PAD_R))) return;
    const float x = fp->input.lstick[0].x, y = fp->input.lstick[0].y;
    if (y > 0 || (y > -p_ftCommonData->escapeair_deadzone.y &&
                   x > -p_ftCommonData->escapeair_deadzone.x &&
                   x < p_ftCommonData->escapeair_deadzone.x)) return;
    const float abs_x = x < 0 ? -x : x;
    const float down = -0.577350269f * abs_x;
    if (y > down) fp->input.lstick[0].y = down;
    ftCo_80099A9C(gobj, p_ftCommonData->x334);
    fp->input.lstick[0].y = y;
}
