/* Small native fixture for the real variant code, without starting a game. */
#include "mu_squad_falcon.h"
#include "mu_disc.h"
#include "mu_native.h"
#include "mu_squad.h"
#include <Runtime/platform.h>
#include <melee/ft/fighter.h>
#include <melee/ft/ftanim.h>
#include <melee/ft/ftparts.h>
#include <melee/ft/types.h>
#include <melee/gm/gm_1A3F.h>
#include <sysdolphin/baselib/controller.h>
#include <sysdolphin/baselib/gobj.h>

static int online, pending, console, replay, mex;
static bool remote_squad, lobby_squad, live, turn;
static u8 mode = GM_VS;
static int jumps, rotations, rate_changes, refused_archives;
static Fighter_WaitAnimData table[400];
static ftData data;
static char light[] = "PlyCaptain5K_Share_ACTION_LightThrowLw_figatree";
static char down[] = "PlyCaptain5K_Share_ACTION_SpecialLw_figatree";
static char end[] = "PlyCaptain5K_Share_ACTION_SpecialLwEnd_figatree";
static char other[] = "PlyCaptain5K_Share_ACTION_SomeMod_figatree";

int mu_online_active(void) { return online; }
int mu_online_pending(void) { return pending; }
int mu_console_active(void) { return console; }
int mu_replay_on(void) { return replay; }
int mu_mex_active(void) { return mex; }
bool gmSquad_OnlineChosen(void) { return remote_squad; }
bool gmSquad_LobbyChosen(void) { return lobby_squad; }
bool gmSquad_Live(void) { return live; }
u8 gm_GetCurrentGameMode(void) { return mode; }
void OSReport(char* msg, ...) { (void)msg; ++refused_archives; }
void mu_addr32_failed(const void* p, const char* file, int line)
{ (void)p; (void)file; (void)line; __builtin_trap(); }

bool ftCo_800C97A8(Fighter_GObj* gobj) { (void)gobj; return turn; }
bool ftCo_Jump_CheckInput(Fighter_GObj* gobj) { (void)gobj; ++jumps; return false; }
void ftPartSetRotY(Fighter* fp, int part, f32 rot)
{ (void)fp; (void)part; (void)rot; ++rotations; }
void ftAnim_SetAnimRate(Fighter_GObj* gobj, float rate)
{
    Fighter* fp = gobj->user_data;
    fp->frame_speed_mul = rate;
    ++rate_changes;
}

#ifdef MU_TEST_FALCON_ANIM
static bool has_frames;
static int ordinary_end, plain_fall;
bool ftAnim_IsFramesRemaining(HSD_GObj* gobj) { (void)gobj; return has_frames; }
void ftCommon_8007D92C(HSD_GObj* gobj) { (void)gobj; ++plain_fall; }
static void ftCa_SpecialLw_Anim_inline(HSD_GObj* gobj, s32 condition)
{ (void)gobj; ordinary_end = 1 + condition; }
#include "captain_anim_slice.h"
#endif

#define CHECK(x) do { if (!(x)) return __LINE__; } while (0)

static void initialize(Fighter* fp, int port)
{
    fp->kind = Ft_Kind_Captain;
    fp->player_idx = port;
    fp->ft_data = &data;
    fp->x58C = 400;
    fp->x24 = table;
}

int main(void)
{
    Fighter p1 = {0}, p2 = {0};
    HSD_GObj g = {0};
    g.user_data = &p1;
    DISC_SET(data.xC, table);
    DISC_SET(table[82].x0, light);
    DISC_SET(table[311].x0, down);
    DISC_SET(table[312].x0, end);
    table[82].x4 = 20;
    table[82].x8 = 40;
    table[312].x8 = 51;
    initialize(&p1, 0);
    initialize(&p2, 1);
    CHECK(!mu_squad_falcon_selected(0) && !mu_squad_falcon_selected(-1));
    mu_squad_falcon_toggle(0);
    CHECK(mu_squad_falcon_selected(0) && !mu_squad_falcon_selected(1));
    mu_squad_falcon_match_start();
    mu_squad_falcon_apply(&p1);
    CHECK(!mu_squad_falcon_is_variant(&p1)); /* no Squad */
    live = true;
    mu_squad_falcon_match_start();
    mu_squad_falcon_apply(&p1);
    mu_squad_falcon_apply(&p2);
    CHECK(mu_squad_falcon_is_variant(&p1) && !mu_squad_falcon_is_variant(&p2));
    CHECK(p1.x24 != table && p1.x24[311].x4 == 20 && p1.x24[311].x8 == 40);
    CHECK(p1.x24[311].x10_animCurrFlags == 2 && !DISC_NULL(p1.x24[311].xC));
    CHECK(p1.x24[312].x8 == 0 && table[312].x8 == 51);
    CHECK(DP(table[311].x0) == down && DISC_NULL(table[311].xC));
    CHECK(p1.x24[310].x8 == table[310].x8 && p1.x24[313].x8 == table[313].x8);

    p1.ground_or_air = GA_Ground;
    p1.cur_anim_frame = 3;
    p1.frame_speed_mul = 1.0f;
    p1.input.held_buttons[0] = HSD_PAD_B;
    mu_squad_falcon_interrupt(&g);
    CHECK(!rate_changes && !jumps);
    p1.cur_anim_frame = 4;
    mu_squad_falcon_interrupt(&g);
    CHECK(rate_changes == 1 && p1.frame_speed_mul == 0 && jumps == 1);
    p1.ground_or_air = GA_Air; /* steps off a ledge while still holding B */
    mu_squad_falcon_interrupt(&g);
    CHECK(rate_changes == 2 && p1.frame_speed_mul == 1 && jumps == 1);
    p1.ground_or_air = GA_Ground;
    p1.input.held_buttons[0] = 0;
    p1.cur_anim_frame = 17;
    p1.facing_dir = 1;
    turn = true;
    mu_squad_falcon_interrupt(&g);
    CHECK(rotations == 1 && p1.facing_dir == -1 && jumps == 2);
    p1.cur_anim_frame = 18;
    mu_squad_falcon_interrupt(&g);
    CHECK(rotations == 1 && p1.facing_dir == -1 && jumps == 3);

#ifdef MU_TEST_FALCON_ANIM
    p1.ground_or_air = GA_Air;
    p1.cmd_vars[0] = p1.cmd_vars[1] = p1.cmd_vars[2] = p1.throw_flags = 5;
    has_frames = true;
    ftCa_SpecialLw_Anim(&g);
    CHECK(!plain_fall && !ordinary_end && p1.cmd_vars[0] == 5);
    has_frames = false;
    ftCa_SpecialLw_Anim(&g);
    CHECK(plain_fall == 1 && !ordinary_end && !p1.cmd_vars[0] &&
          !p1.cmd_vars[1] && !p1.cmd_vars[2] && !p1.throw_flags);
    p1.ground_or_air = GA_Ground;
    ftCa_SpecialLw_Anim(&g);
    CHECK(plain_fall == 1 && ordinary_end == 1);
    g.user_data = &p2;
    p2.ground_or_air = GA_Air;
    ftCa_SpecialLw_Anim(&g);
    CHECK(plain_fall == 1 && ordinary_end == 2);
    g.user_data = &p1;
#endif

    int* denies[] = { &online, &pending, &console, &replay, &mex };
    for (unsigned i = 0; i < sizeof denies / sizeof *denies; ++i) {
        initialize(&p1, 0);
        *denies[i] = 1;
        mu_squad_falcon_match_start();
        mu_squad_falcon_toggle(0);
        mu_squad_falcon_apply(&p1);
        CHECK(!mu_squad_falcon_is_variant(&p1) && mu_squad_falcon_selected(0));
        *denies[i] = 0;
    }
    lobby_squad = true;
    CHECK(!mu_squad_falcon_local());
    lobby_squad = false;
    remote_squad = true;
    CHECK(!mu_squad_falcon_local());
    remote_squad = false;
    mode = GM_TRAINING;
    CHECK(!mu_squad_falcon_local());
    mode = GM_VS;
    DISC_SET(table[311].x0, other); /* version/signature mismatch */
    mu_squad_falcon_match_start();
    mu_squad_falcon_apply(&p1);
    CHECK(!mu_squad_falcon_is_variant(&p1) && refused_archives == 1);
    mu_squad_falcon_clear_picks();
    CHECK(!mu_squad_falcon_selected(0));
    return 0;
}
