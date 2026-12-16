/* Tests the real native assist shim with deterministic fighter callbacks. */
#include <melee/ft/fighter.h>
#include <melee/ft/kinds/ftCommon/forward.h>
#include <melee/ft/types.h>
#include <melee/gm/gm_1A3F.h>
#include <melee/pl/player.h>
#include <sysdolphin/baselib/controller.h>
#include "mu_movement_assists.h"
#include <melee/ft/ftwalljump.c> /* Compile the real collision/input branch as part of the fixture. */

int printf(const char*, ...);
#define CHECK(x) do { if (!(x)) { printf("line %d: %s\n", __LINE__, #x); return 1; } } while (0)

static ftCommonData common;
ftCommonData* p_ftCommonData = &common;
static int scene = GM_VS, active, pending, legal, airborne_dodges, cpu;
static unsigned seen;
static float dodge_y;
static unsigned wall_jumps;

bool mpGetSpeed(int line, Vec3* pos, Vec3* speed)
{
    (void)line; (void)pos;
    speed->x = speed->y = speed->z = 0;
    return true;
}

void ftCo_800C1E64(Fighter_GObj* gobj, int state, int timer, int used, float side)
{
    (void)gobj; (void)state; (void)timer; (void)used; (void)side;
    ++wall_jumps;
}

int mu_online_active(void) { return active; }
int mu_online_pending(void) { return pending; }
int mu_online_proai_port(void) { return -1; }
int mu_assist_offline_options(void) { return MU_ASSIST_MASK; }
u8 gm_GetCurrentGameMode(void) { return scene; }
Gm_PKind Player_GetPlayerSlotType(s32 slot) { (void)slot; return cpu ? Gm_PKind_Cpu : Gm_PKind_Human; }
void mu_assist_offer(HSD_GObj*);
void mu_assist_wavedash(HSD_GObj*);
int mu_assist_flags(const Fighter*);
void mu_assist_motion(Fighter*, int);

void ftCo_80099A9C(Fighter_GObj* gobj, int timer)
{
    (void)timer;
    ++airborne_dodges;
    dodge_y = GET_FIGHTER(gobj)->input.lstick[0].y;
}

static void input(HSD_GObj* gobj)
{
    if (legal) mu_assist_offer(gobj);
    seen = GET_FIGHTER(gobj)->input.pressed_buttons;
}

int main(void)
{
    Fighter fighter = {0};
    HSD_GObj obj = {0};
    obj.user_data = &fighter;
    fighter.input_cb = input;
    fighter.motion_id = ftCo_MS_Attack11;
    mu_assist_match_start();
    CHECK(mu_assist_match_options() == MU_ASSIST_MASK);
    pending = 1; mu_assist_match_start(); CHECK(mu_assist_match_options() == 0);
    pending = 0;
    active = 1; mu_assist_match_start(); CHECK(mu_assist_match_options() == 0);
    active = 0;
    scene = GM_CLASSIC; mu_assist_match_start(); CHECK(mu_assist_match_options() == 0);
    scene = GM_TRAINING; mu_assist_match_start(); CHECK(mu_assist_match_options() == MU_ASSIST_MASK);

    fighter.input.pressed_buttons = HSD_PAD_X;
    mu_assist_input(&obj);
    CHECK(fighter.mu_assist_age == 2);
    fighter.input.pressed_buttons = 0;
    mu_assist_input(&obj);
    CHECK(fighter.mu_assist_age == 1);
    legal = 1;
    mu_assist_input(&obj);
    CHECK(seen == HSD_PAD_X && fighter.input.pressed_buttons == 0 && fighter.mu_assist_age == 0);
    mu_assist_input(&obj);
    CHECK(seen == 0);

    legal = 0;
    fighter.input.pressed_buttons = HSD_PAD_A; mu_assist_input(&obj);
    fighter.input.pressed_buttons = 0; mu_assist_input(&obj); mu_assist_input(&obj);
    legal = 1; mu_assist_input(&obj);
    CHECK(seen == 0);
    legal = 0;
    fighter.input.pressed_buttons = HSD_PAD_A; mu_assist_input(&obj);
    mu_assist_motion(&fighter, ftCo_MS_Guard);
    CHECK(fighter.mu_assist_age == 0);

    fighter.input.pressed_buttons = HSD_PAD_X;
    mu_assist_input(&obj);
    fighter.input.pressed_buttons = 0;
    fighter.allow_interrupt = true;
    mu_assist_input(&obj);
    CHECK(seen == HSD_PAD_X && fighter.input.pressed_buttons == 0 && fighter.mu_assist_age == 0);

    common.escapeair_deadzone.x = common.escapeair_deadzone.y = 0.3f;
    fighter.input.held_buttons[0] = HSD_PAD_L;
    fighter.input.lstick[0].y = 0.8f;
    mu_assist_wavedash(&obj);
    fighter.input.lstick[0].y = 0;
    mu_assist_wavedash(&obj);
    CHECK(airborne_dodges == 0);
    fighter.input.lstick[0].x = 0.8f;
    mu_assist_wavedash(&obj);
    CHECK(airborne_dodges == 1 && dodge_y < -0.45f && fighter.input.lstick[0].y == 0);
    fighter.input.lstick[0].y = -0.8f;
    mu_assist_wavedash(&obj);
    CHECK(airborne_dodges == 2 && dodge_y == -0.8f);
    cpu = 1; mu_assist_wavedash(&obj);
    CHECK(airborne_dodges == 2);
    cpu = 0;
    common.x768 = 5;
    common.x76C = 0.6f;
    common.x770 = 5;
    fighter.coll_data.env_flags = Collide_RightWallHug;
    fighter.x2110_walljumpWallSide = -1;
    fighter.input.lstick[0].x = 0;
    fighter.input.pressed_buttons = HSD_PAD_X;
    CHECK(!ftWallJump_8008169C(&obj));
    fighter.can_walljump = 1;
    fighter.wall_jump_input_timer = 0;
    {
        unsigned char info[0x60] = {0}, replay[0x60] = {0};
        const unsigned word = MU_ASSIST_WAVEDASH | (MU_ASSIST_BUFFER << 3) | (MU_ASSIST_WALLJUMP << 15);
        mu_assist_write_port_info(info, word);
        mu_assist_set_port_info(info);
        Fighter test = {0};
        test.player_idx = 0; CHECK(mu_assist_flags(&test) == MU_ASSIST_WAVEDASH);
        test.player_idx = 1; CHECK(mu_assist_flags(&test) == MU_ASSIST_BUFFER);
        test.player_idx = 2; CHECK(mu_assist_flags(&test) == 0);
        test.player_idx = 5; CHECK(mu_assist_flags(&test) == MU_ASSIST_WALLJUMP);
        mu_assist_record_info(replay);
        CHECK(mu_assist_read_port_info(replay) == word);
    }
    mu_assist_set_match_options(0);
    CHECK(!ftWallJump_8008169C(&obj));
    mu_assist_set_match_options(MU_ASSIST_WALLJUMP);
    CHECK(ftWallJump_8008169C(&obj) && wall_jumps == 1);
    CHECK(!ftWallJump_8008169C(&obj));
    printf("movement assists: offline scope, buffer, wavedash and wall-jump tests passed\n");
    {
        const unsigned depths[] = {0, 1, 2, 3};
        fighter.allow_interrupt = false;
        for (unsigned i = 0; i < sizeof(depths) / sizeof(depths[0]); ++i) {
            const unsigned depth = depths[i];
            const unsigned flags = mu_assist_buffer_depth(0, depth);
            mu_assist_set_match_options(flags);
            for (unsigned wait = depth; wait <= depth + 1; ++wait) {
                legal = 0;
                fighter.input.pressed_buttons = HSD_PAD_X;
                mu_assist_input(&obj);
                CHECK(fighter.mu_assist_age == depth);
                for (unsigned f = 1; f <= wait; ++f) {
                    legal = f == wait;
                    fighter.input.pressed_buttons = 0;
                    mu_assist_input(&obj);
                }
                if (wait) CHECK(seen == (wait == depth ? HSD_PAD_X : 0));
            }
        }
        const unsigned custom = mu_assist_buffer_depth(MU_ASSIST_WAVEDASH, 3);
        CHECK(mu_assist_buffer_frames(mu_assist_buffer_step(0, 0)) == 2);
        CHECK(mu_assist_buffer_frames(mu_assist_buffer_step(custom, 1)) == 3);
        CHECK(mu_assist_buffer_frames(mu_assist_buffer_step(custom, -1)) == 2);
        CHECK(mu_assist_buffer_step(mu_assist_buffer_step(custom, 0), 0) == custom);
        unsigned char info[0x60] = {0}, replay[0x60] = {0};
        const unsigned word = mu_assist_port_bits(custom, 0) |
            mu_assist_port_bits(mu_assist_buffer_depth(MU_ASSIST_WALLJUMP, 1), 1) |
            mu_assist_port_bits(MU_ASSIST_MASK, 4) | mu_assist_port_bits(MU_ASSIST_WALLJUMP, 5);
        mu_assist_write_port_info(info, word);
        CHECK(info[0x5C] == 'N' && info[0x5D] == 0xA7 && info[0x5E] == 0 && info[0x5F] == 0x8D);
        mu_assist_set_port_info(info);
        Fighter test = {0};
        CHECK(mu_assist_buffer_frames(mu_assist_flags(&test)) == 3);
        test.player_idx = 1; CHECK(mu_assist_buffer_frames(mu_assist_flags(&test)) == 1);
        test.player_idx = 4; CHECK(mu_assist_flags(&test) == MU_ASSIST_MASK);
        test.player_idx = 5; CHECK(mu_assist_flags(&test) == MU_ASSIST_WALLJUMP);
        mu_assist_record_info(replay);
        CHECK(mu_assist_read_port_info(replay) == word);
        mu_assist_set_match_options(custom);
        mu_assist_record_info(replay);
        CHECK(mu_assist_read_port_info(replay) == mu_assist_every_port(custom));
    }
    printf("input buffer: Off, 1, 2 and 3 frames, preference and replay tests passed\n");
    return 0;
}
