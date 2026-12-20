/* Slippi online menus: VS splash, in-game name tags and the online results screen, native.
 * Covers GALE01r2.ini codes InitVsSplash (4913) + CheckAltStageName (5658) + FG_CreateSubtext
 * (5844, plain mode), PlayOpponentCharAnnouncer (5033), HideAllJObjs (5055), HideLetterJObjs
 * (5076), SkipStageNumberShow (5093), InitInGame (4039), ParseNumbersBetter (4230, removed in
 * Slippi 3.7.0), ControlAllPanels (4231), GrayPanelsForRemotePlayers (4245). Every entry point is inert unless
 * the menus flag is on and the matching online scene is current. Console struct offsets from the
 * asm are translated to decomp field names; MSRB game info stays console layout (raw bytes). */
#include <string.h>
#include <stdio.h>
#include <math.h>
#include <melee/ft/ftanim.h>
#include <melee/ft/ftparts.h>
#include <melee/ft/types.h>
#include <melee/gm/gm_1601.h>
#include <melee/gm/gmmain_lib.h>
#include <melee/gm/types.h>
#include <melee/if/ifall.h>
#include <melee/lb/lbarchive.h>
#include <melee/lb/lbspdisplay.h>
#include <melee/pl/player.h>
#include <melee/sc/types.h>
#include <sysdolphin/baselib/cobj.h>
#include <sysdolphin/baselib/controller.h>
#include <sysdolphin/baselib/dobj.h>
#include <sysdolphin/baselib/gobj.h>
#include <sysdolphin/baselib/gobjgxlink.h>
#include <sysdolphin/baselib/gobjobject.h>
#include <sysdolphin/baselib/gobjproc.h>
#include <sysdolphin/baselib/jobj.h>
#include <sysdolphin/baselib/mobj.h>
#include <sysdolphin/baselib/sislib.h>
#include <sysdolphin/baselib/sislib_font.h>
#include <mu_native.h>
#include <mu_ranked.h>
#if MU_SQUAD
#include "mu_squad.h"
#include "mu_face_mesh.h"
#endif

/* MSRB game info (console StartMeleeData): rules 0x60 bytes, then 0x24 per player. */
#define GI_IS_TEAMS 0x8
#define GI_STAGE 0xE
#define GI_PLAYER(i) (0x60 + (i) * 0x24)
#define GP_CKIND 0x0
#define GP_SLOT_TYPE 0x1
#define GP_COSTUME 0x3
#define GP_TEAM 0x9

static const MuMatchState* load_ms(void)
{
    mu_slippi_load_match_state(NULL);
    return mu_slippi_match_state();
}

static int gi_u8(const MuMatchState* ms, int off)
{
    return ms->game_info[off];
}

/* ---------------------------------------------------------------- VS splash (8:4) */

int mu_slippi_splash_active(void)
{
    return mu_slippi_menus_enabled() && mu_slippi_on_online_splash();
}

/* FG_CreateSubtext, plain mode: init, size, colour, then the formatted contents. */
static int create_subtext(HSD_Text* t, const GXColor* color, float scale, float x, float y,
                          const char* fmt, const char* arg)
{
    int idx = HSD_SisLib_803A6B98(t, x, y, fmt, arg);
    HSD_SisLib_803A7548(t, idx, scale, scale);
    HSD_SisLib_803A74F0(t, idx, (GXColor*) color);
    HSD_SisLib_803A70A0(t, idx, (char*) fmt, arg);
    return idx;
}

/* Stage-name SIS ids by stage-select id (mnstagesw.c mnStageSw_stageIcons, static there;
 * the asm reads it at mnStageSw_803ED488 + 0x5C). */
static const char* seat_name_plain(int seat);
static const u8 stage_name_ids[0x1D] = {
    0x08, 0x09, 0x11, 0x0A, 0x0C, 0x06, 0x0B, 0x07, 0x0E, 0x0D,
    0x1D, 0x17, 0x0F, 0x10, 0x12, 0x13, 0x14, 0x15, 0x1A, 0x1B,
    0x1C, 0x16, 0x18, 0x1F, 0x20, 0x21, 0x22, 0x23, 0x24,
};

static const GXColor splash_colors[5] = {
    { 0xE5, 0x4C, 0x4C, 0xFF }, /* red */
    { 0x4B, 0x4C, 0xE5, 0xFF }, /* blue */
    { 0xFF, 0xCB, 0x00, 0xFF }, /* yellow */
    { 0x00, 0xB2, 0x00, 0xFF }, /* green */
    { 0xFF, 0xFF, 0xFF, 0xFF }, /* white */
};
static const char* const team_labels[3] = { "RT", "BT", "GT" };

static void splash_player(HSD_Text* t, const MuMatchState* ms, int p, float x, float y)
{
    const float size = 0.5f;
    if (gi_u8(ms, GI_IS_TEAMS) == 0) {
        char port_label[3] = { 'P', (char) ('1' + p), 0 };   /* P1-P6 */
        create_subtext(t, &splash_colors[p & 3], size, x, y, "%s", port_label);
    } else {
        int team = gi_u8(ms, GI_PLAYER(p) + GP_TEAM);
        int col = team >= 2 ? team + 1 : team; /* team 2 is green: skip yellow */
        if (col > 4) {
            col = 4;
        }
        create_subtext(t, &splash_colors[col], size, x, y, "%s",
                       team < 3 ? team_labels[team] : "");
    }
    {   /* The name fits the screen: about 10.5 units a letter at this size, ".." where it is cut (a long name in the
         * right column ran past the edge). */
        const char* name = p < 4 ? ms->names[p] : seat_name_plain(p);
        char fit[32];
        int room = (int) ((632.0f - (x + 36.0f)) / 10.5f), n = 0;
        if (room < 4) room = 4;
        if (room > 31) room = 31;
        while (name[n] != 0 && n < 31) n++;
        if (n > room) {
            int k;
            for (k = 0; k < room - 2; k++) fit[k] = name[k];
            fit[k++] = '.';
            fit[k++] = '.';
            fit[k] = 0;
            name = fit;
        }
        create_subtext(t, &splash_colors[4], size, x + 36.0f, y, "%s", name);
    }
}

/* ---- your own face on the versus screen (owner 12-20: "you can move the character's face around") ----
 * The stick turns this player's fighter's head and pulls its face along: eyes, brows, cheeks, nose and mouth
 * (mu_face_mesh.c). The C-stick grabs the mouth and nose, A shuts the eyes; let go and it all springs back. Picture only, on this machine: the fighters here are the intro's own models, gone before the match loads.
 * The turn is made about the screen's axes and then brought into each bone's own, so it needs no per-fighter tuning. */
typedef struct MuFaceBone {
    HSD_JObj* jobj;
    Quaternion base, wrote;   /* the intro motion's own rotation, and what this left on the joint last frame */
    int held;
    float share;              /* of the whole turn */
} MuFaceBone;
static struct {
    HSD_GObj* gobj;
    MuFaceBone bone[2];       /* the neck, then the head */
    Vec3 scale, scale_wrote;
    float x[4], v[4];         /* turn right, look up, wider, taller: value and speed of each spring */
    float pull[4], pull_v[4]; /* the face itself (stick, C-stick): looser springs, so it wobbles after the head */
    int mesh, age;            /* its points follow (mu_face_mesh_start, once the model's pieces are out) */
    int eyes;
} mu_face;

static void mu_face_axis(HSD_JObj* parent, int axis, Vec3* out)
{
    /* The screen's axis in the parent's own space: a row of its world rotation, its scale taken off. */
    float c[3];
    int i;
    for (i = 0; i < 3; i++) {
        const float len = sqrtf(parent->mtx[0][i] * parent->mtx[0][i] + parent->mtx[1][i] * parent->mtx[1][i] +
                                parent->mtx[2][i] * parent->mtx[2][i]);
        c[i] = len > 1e-6f ? parent->mtx[axis][i] / len : 0.0f;
    }
    out->x = c[0]; out->y = c[1]; out->z = c[2];
}

static void mu_face_spin(Quaternion* q, const Vec3* axis, float angle)   /* q = turn(axis, angle) * q */
{
    const float s = sinf(angle * 0.5f), w = cosf(angle * 0.5f), x = axis->x * s, y = axis->y * s, z = axis->z * s;
    const Quaternion a = *q;
    q->x = w * a.x + x * a.w + y * a.z - z * a.y;
    q->y = w * a.y - x * a.z + y * a.w + z * a.x;
    q->z = w * a.z + x * a.y - y * a.x + z * a.w;
    q->w = w * a.w - x * a.x - y * a.y - z * a.z;
}

static void mu_face_from_euler(const Quaternion* r, Quaternion* q)
{
    static const Vec3 ax = { 1, 0, 0 }, ay = { 0, 1, 0 }, az = { 0, 0, 1 };
    q->x = q->y = q->z = 0.0f; q->w = 1.0f;
    mu_face_spin(q, &ax, r->x);
    mu_face_spin(q, &ay, r->y);
    mu_face_spin(q, &az, r->z);
}

static void mu_face_turn(MuFaceBone* b, float right, float up)
{
    HSD_JObj* j = b->jobj;
    HSD_JObj* parent = j != NULL ? j->parent : NULL;
    Quaternion q;
    Vec3 axis;
    const int quat = j != NULL && (j->flags & JOBJ_USE_QUATERNION) != 0;
    if (parent == NULL) return;
    /* The motion writes the joint only while it plays: what is still ours from last frame is not the pose. */
    if (!b->held || memcmp(&j->rotate, &b->wrote, quat ? sizeof b->wrote : sizeof(Vec3)) != 0) b->base = j->rotate;
    if (quat) q = b->base; else mu_face_from_euler(&b->base, &q);
    HSD_JObjSetupMatrix(parent);
    mu_face_axis(parent, 0, &axis);
    mu_face_spin(&q, &axis, -up * b->share);
    mu_face_axis(parent, 1, &axis);
    mu_face_spin(&q, &axis, right * b->share);
    if (quat) {
        j->rotate = q;
    } else {   /* back to the joint's own X, Y, Z angles */
        const float s = 2.0f * (q.w * q.y - q.z * q.x);
        j->rotate.x = atan2f(2.0f * (q.w * q.x + q.y * q.z), 1.0f - 2.0f * (q.x * q.x + q.y * q.y));
        j->rotate.y = asinf(s > 1.0f ? 1.0f : s < -1.0f ? -1.0f : s);
        j->rotate.z = atan2f(2.0f * (q.w * q.z + q.x * q.y), 1.0f - 2.0f * (q.y * q.y + q.z * q.z));
    }
    b->wrote = j->rotate;
    b->held = 1;
    HSD_JObjSetMtxDirty(j);
}

static void mu_face_proc(HSD_GObj* gobj)
{
    float want[4] = { 0, 0, 0, 0 };
    HSD_JObj* head = mu_face.bone[1].jobj;
    int i, k, a = 0;
    if (gobj != mu_face.gobj || head == NULL || !mu_slippi_splash_active()) return;
    for (i = 0; i < 4; i++) {   /* whichever controller is pushed furthest: one person plays this screen */
        const HSD_PadStatus* p = &HSD_PadCopyStatus[i];
        const float in[4] = { p->nml_stickX, p->nml_stickY, p->nml_subStickX, p->nml_subStickY };
        if (p->err != 0) continue;
        for (k = 0; k < 4; k++)
            if (fabsf(in[k]) > 0.12f && fabsf(in[k]) > fabsf(want[k])) want[k] = in[k];
        if (p->button & HSD_PAD_A) a = 1;
    }
    {   /* Tests only (MELEE_TEST_SPLASH_FACE=1): the stick goes round and the C-stick after it, so a picture shows each. */
        extern const char* mu_test_getenv(const char* name);
        static int t;
        if (mu_test_getenv("MELEE_TEST_SPLASH_FACE") != NULL) {
            const int at = t++ % 140;
            const float turn = (float) at * (6.2831853f / 76.0f);
            for (k = 0; k < 4; k++) want[k] = 0.0f;
            if (at < 76) { want[0] = sinf(turn); want[1] = cosf(turn); }   /* the stick once round, from up */
            else if (at < 124) {                                           /* the C-stick: right, up, left, down */
                static const signed char pull[4][2] = { { 1, 0 }, { 0, 1 }, { -1, 0 }, { 0, -1 } };
                want[2] = pull[(at - 76) / 12][0]; want[3] = pull[(at - 76) / 12][1];
            } else a = at < 134;
        }
    }
    if (++mu_face.age == 3) {
        HSD_JObj* eyes = mu_face_mesh_head(gobj, head);
        HSD_JObj* j = eyes;
        while (j != NULL && j != head) j = j->parent;
        if (eyes != NULL && j == NULL && eyes->parent != NULL) {   /* not on Melee's head joint: theirs is the head */
            OSReport("online splash: this fighter's head is another joint\n");
            memset(mu_face.bone, 0, sizeof mu_face.bone);
            mu_face.bone[1].jobj = head = eyes;
            mu_face.bone[1].share = 0.7f;
            mu_face.bone[0].jobj = eyes->parent->parent != NULL ? eyes->parent : NULL;
            mu_face.bone[0].share = 0.3f;
            mu_face.scale = mu_face.scale_wrote = eyes->scale;
        }
        mu_face.mesh = mu_face_mesh_start(gobj, head);
    }
    if (mu_face.mesh) {
        for (k = 0; k < 4; k++) {
            mu_face.pull_v[k] = (mu_face.pull_v[k] + (want[k] - mu_face.pull[k]) * 0.26f) * 0.78f;
            mu_face.pull[k] += mu_face.pull_v[k];
        }
        mu_face_mesh_frame(mu_face.pull[0], mu_face.pull[1], mu_face.pull[2], mu_face.pull[3]);
    }
    /* The head's own turn, and (without its mesh) the old stretch of the whole head. */
    want[0] *= mu_face.mesh ? 0.70f : 0.95f; want[1] *= mu_face.mesh ? 0.45f : 0.65f;
    want[2] *= mu_face.mesh ? 0.0f : 0.40f; want[3] *= mu_face.mesh ? 0.0f : 0.40f;
    for (k = 0; k < 4; k++) {
        mu_face.v[k] = (mu_face.v[k] + (want[k] - mu_face.x[k]) * 0.22f) * 0.70f;   /* a little bounce */
        mu_face.x[k] += mu_face.v[k];
    }
    if (mu_face.bone[0].jobj != NULL) mu_face_turn(&mu_face.bone[0], mu_face.x[0], mu_face.x[1]);
    mu_face_turn(&mu_face.bone[1], mu_face.x[0], mu_face.x[1]);
    if (memcmp(&head->scale, &mu_face.scale_wrote, sizeof(Vec3)) != 0) mu_face.scale = head->scale;
    {
        const float wide = 1.0f + mu_face.x[2] - mu_face.x[3] * 0.5f, tall = 1.0f + mu_face.x[3] - mu_face.x[2] * 0.5f;
        Vec3 up;
        /* Taller goes along whichever of the head's own axes points up the screen; the others widen. */
        HSD_JObjSetupMatrix(head);
        mu_face_axis(head, 1, &up);
        head->scale.x = mu_face.scale.x * (wide + (tall - wide) * up.x * up.x);
        head->scale.y = mu_face.scale.y * (wide + (tall - wide) * up.y * up.y);
        head->scale.z = mu_face.scale.z * (wide + (tall - wide) * up.z * up.z);
        mu_face.scale_wrote = head->scale;
        HSD_JObjSetMtxDirty(head);
    }
    {
        Fighter* fp = gobj->user_data;
        if (a != mu_face.eyes) {
            mu_face.eyes = a;
            for (i = 0; i < fp->tobj_list.n_costume_tobjs && i < 2; i++) ftAnim_800704F0(gobj, i, a ? 2.0f : 0.0f);
        }
    }
}

/* Once the intro's fighters stand: this player's is found as splash_prep placed it, left side first. */
static void mu_face_start(void)
{
    const MuMatchState* ms = mu_slippi_match_state();
    const int local = ms->local_index % 6, teams = gi_u8(ms, GI_IS_TEAMS), team = gi_u8(ms, GI_PLAYER(local) + GP_TEAM);
    static const Fighter_Part parts[] = { FtPart_HeadN, FtPart_NeckN, FtPart_BustN, FtPart_WaistN, FtPart_HipN };
    int i, place = 0;
    Fighter* fp;
    memset(&mu_face, 0, sizeof mu_face);
    for (i = 0; i < local; i++) {
        if (gi_u8(ms, GI_PLAYER(i) + GP_SLOT_TYPE) >= 3 || !teams || gi_u8(ms, GI_PLAYER(i) + GP_TEAM) != team) continue;
        if (!MU_AK_CKIND(gi_u8(ms, GI_PLAYER(i) + GP_CKIND))) place++;   /* an added fighter stands as no one */
    }
    if (place >= 3 || MU_AK_CKIND(gi_u8(ms, GI_PLAYER(local) + GP_CKIND))) return;
    mu_face.gobj = Player_GetEntity(place);
    if (mu_face.gobj == NULL || (fp = mu_face.gobj->user_data) == NULL) return;
    for (i = 0; i < 5; i++) {
        const unsigned at = (unsigned) ftParts_GetBoneIndex(fp, parts[i]);
        HSD_JObj* j = at < 0x80 ? fp->parts[at].joint : NULL;
        if (j == NULL || j->parent == NULL || j == mu_face.bone[1].jobj) continue;
        if (mu_face.bone[1].jobj == NULL) {
            mu_face.bone[1].jobj = j;
            mu_face.bone[1].share = 1.0f;
            if (i != 0) break;   /* no head of its own (Kirby, Jigglypuff): the whole body looks */
        } else {
            mu_face.bone[0].jobj = j;
            mu_face.bone[0].share = 0.4f;
            mu_face.bone[1].share = 0.6f;
            break;
        }
    }
    if (mu_face.bone[1].jobj == NULL) return;
    mu_face.scale = mu_face.scale_wrote = mu_face.bone[1].jobj->scale;
    HSD_GObj_SetupProc(mu_face.gobj, mu_face_proc, 0x17);   /* after the motion and the intro's own placing (0x16) */
    OSReport("online splash: the stick moves this player's face (place %d, kind %d, neck %d)\n", place, (int) fp->kind,
             mu_face.bone[0].jobj != NULL);
}

/* InitVsSplash: gm_Scene_IntroEasy_OnEnter, right after fn_80186634. */
static void splash_text(void)
{
    const MuMatchState* ms;
    HSD_Text* t;
    int local, local_team, left = 0, right = 0, p, stage, sel;

    if (!mu_slippi_splash_active()) {
        return;
    }

    HSD_SisLib_803A62A0(0, "SdSlChr.usd", "SIS_SelCharData");
    ms = load_ms();

    t = HSD_SisLib_803A6754(0, 0);
    t->default_kerning = 1;
    t->default_alignment = 0;
    t->pos_z = 0.0f;
    t->font_size.x = 1.0f;
    t->font_size.y = 1.0f;

    /* Six seats in a Friends room (Triples, chiakii 12-05: P5 and P6 had no names here): the same three a side
     * as the fighters (mu_slippi_menu.c splash_prep), drawn highest port first as before. */
    local = ms->local_index % 6;
    local_team = gi_u8(ms, GI_PLAYER(local) + GP_TEAM);
    {
        int shown[6], side[6], n = 0, k;
        for (p = 0; p < 6; p++) {
            int go_left;
            if (gi_u8(ms, GI_PLAYER(p) + GP_SLOT_TYPE) >= 3) {
                continue;
            }
            if (p == local) {
                go_left = 1;
            } else if (gi_u8(ms, GI_IS_TEAMS) == 0) {
                go_left = 0;
            } else {
                go_left = gi_u8(ms, GI_PLAYER(p) + GP_TEAM) == local_team;
            }
            if ((go_left && left >= 3) || (!go_left && right >= 3)) {
                continue;
            }
            if (go_left) left++; else right++;
            shown[n] = p;
            side[n++] = go_left;
        }
        left = right = 0;
        for (k = n - 1; k >= 0; k--) {
            const int count = side[k] ? left++ : right++;
            const float base = side[k] ? 60.0f : 420.0f, fc = (float) count;
            splash_player(t, ms, shown[k], base + fc * -22.0f, 80.0f + fc * -22.0f);
        }
    }

    if (mu_slippi_state()->mode == MU_SLP_MODE_RANKED) {
        char score[64];
        const MuRankedSet* set = mu_ranked_set();
        /* The set's score is by port; the local player is always drawn on the left, so the local
         * count comes first (build 25 read "0:1" under Ada | Bo after Ada won game 1). The line
         * sits in the black band above the names, clear of the character art. The splash follows
         * the setup screen, so there is no "what comes next" line: the game starts. */
        const unsigned me = local == 1;
        if (set->cur_game && set->max_games) {
            sprintf(score, "Game %u - %u:%u", (unsigned) set->cur_game,
                    (unsigned) set->score[me], (unsigned) set->score[!me]);
            create_subtext(t, &splash_colors[4], 0.5f, 250.0f, 45.0f, "%s", score);
        }
    }

#if MU_SQUAD
    /* Based on Squad Strike by Chris (x9x9x9x9x9), https://github.com/x9x9x9x9x9/squad-strike v1.0.0, used with the author's permission (11-03-2026)
     * The squads were trimmed to fit memory: both players see it here, before the first frame,
     * centred in the black band above the names, split after the colon. */
    if (gmSquad_OnlineReady() && gmSquad_OnlineTrimNotice()[0]) {
        char first[80];
        const char* notice = gmSquad_OnlineTrimNotice();
        const char* rest = strchr(notice, ':');
        size_t n = rest ? (size_t) (rest - notice + 1) : strlen(notice);
        if (n >= sizeof first) n = sizeof first - 1;
        memcpy(first, notice, n);
        first[n] = 0;
        t = HSD_SisLib_803A6754(0, 0);
        t->default_kerning = 1;
        t->default_alignment = 1; /* centred on x */
        t->pos_z = 0.0f;
        t->font_size.x = 1.0f;
        t->font_size.y = 1.0f;
        create_subtext(t, &splash_colors[2], 0.45f, 320.0f, 28.0f, "%s", first);
        if (rest) {
            while (*++rest == ' ') {}
            create_subtext(t, &splash_colors[2], 0.45f, 320.0f, 50.0f, "%s", rest);
        }
    }
#endif

    /* Stage name */
    t = HSD_SisLib_803A6754(0, 0);
    t->pos_x = 238.0f;
    t->pos_y = 440.0f;
    t->box_size_x = 160.0f;
    t->box_size_y = 300.0f;
    t->font_size.x = 1.0f;
    t->font_size.y = 1.0f;
    t->default_alignment = 1;
    t->default_kerning = 1;
    t->pos_z = 0.0f;
    stage = (ms->game_info[GI_STAGE] << 8) | ms->game_info[GI_STAGE + 1];
    /* Main Stage snapshots have four entries. Keep the native six-seat splash intact. */
    if (gi_u8(ms, GI_PLAYER(4) + GP_SLOT_TYPE) >= 3 &&
        gi_u8(ms, GI_PLAYER(5) + GP_SLOT_TYPE) >= 3) {
        int rui_present[4] = { 0, 0, 0, 0 };
        int rui_ckinds[4] = { -1, -1, -1, -1 };
        int rui_costumes[4] = { 0, 0, 0, 0 };
        int rui_teams[4] = { -1, -1, -1, -1 };
        const char* rui_names[4] = { NULL, NULL, NULL, NULL };
        const char* rui_codes[4] = { NULL, NULL, NULL, NULL };
        int is_teams_v = gi_u8(ms, GI_IS_TEAMS) != 0 ? 1 : 0;
        int frozen_v = (stage == 3 && ms->alt_stage_mode != 0) ? 1 : 0;
        int game_num_v = 0, best_of_v = 0, sc0 = 0, sc1 = 0;
        if (mu_slippi_state()->mode == MU_SLP_MODE_RANKED) {
            const MuRankedSet* set_v = mu_ranked_set();
            if (set_v != NULL && set_v->cur_game && set_v->max_games) {
                game_num_v = (int) set_v->cur_game;
                best_of_v = (int) set_v->max_games;
                sc0 = (int) set_v->score[0];
                sc1 = (int) set_v->score[1];
            }
        }
        for (p = 0; p < 4; ++p) {
            if (gi_u8(ms, GI_PLAYER(p) + GP_SLOT_TYPE) < 3) {
                rui_present[p] = 1;
                rui_ckinds[p] = gi_u8(ms, GI_PLAYER(p) + GP_CKIND);
                rui_costumes[p] = gi_u8(ms, GI_PLAYER(p) + GP_COSTUME);
                rui_teams[p] = is_teams_v ? gi_u8(ms, GI_PLAYER(p) + GP_TEAM) : -1;
                rui_names[p] = ms->names[p];
                rui_codes[p] = ms->codes[p];
            }
        }
        mu_rui_note_vs_splash(is_teams_v, local, stage, frozen_v, game_num_v, best_of_v, sc0, sc1,
                              rui_present, rui_ckinds, rui_costumes, rui_teams, rui_names, rui_codes);
    }
    if (stage == 3 && ms->alt_stage_mode != 0) { /* CheckAltStageName */
        HSD_SisLib_803A6368(t, 89);              /* Frozen Pokemon Stadium */
        return;
    }
    for (sel = 0; sel < 0x1D; sel++) {
        if ((int) gm_801641CC((u8) sel) == stage) {
            break;
        }
    }
    if (sel >= 0x1D) {
        sel = 0;
    }
    HSD_SisLib_803A6368(t, stage_name_ids[sel]);
}

/* The versus screen is up: its words, then this player's face. */
void mu_slippi_splash_text(void)
{
    mu_face.gobj = NULL;
    if (!mu_slippi_splash_active()) return;
    splash_text();
    mu_face_start();
}

/* A Friends room's P5/P6 seat name without YouGame's "#1234" tag (12-06; P1-P4 come plain in the match state). */
static const char* seat_name_plain(int seat)
{
    static char buf[2][32];
    const char* s = mu_lobby_seat_name(seat);
    char* o = buf[seat & 1];
    int n = 0;
    while (s[n] != 0 && n < 31 && !(s[n] == '#' && n > 0)) {
        o[n] = s[n];
        n++;
    }
    o[n] = 0;
    return o;
}

/* PlayOpponentCharAnnouncer: the announcer names the remote player's character. */
unsigned int mu_slippi_splash_announce_char(unsigned int vanilla)
{
    const MuMatchState* ms;
    if (!mu_slippi_splash_active()) {
        return vanilla;
    }
    ms = load_ms();
    return (unsigned int) gi_u8(ms, GI_PLAYER(ms->remote_index & 3) + GP_CKIND);
}

/* HideLetterJObjs: after HSD_JObjAnimAll in fn_80184AB8, strip the anims of children 9-13. */
void mu_slippi_splash_hide_letters(HSD_JObj* jobj)
{
    int i;
    if (!mu_slippi_splash_active()) {
        return;
    }
    for (i = 9; i < 14; i++) {
        HSD_JObj* child = NULL;
        lb_80011E24(jobj, &child, i, -1);
        if (child != NULL) {
            HSD_JObjRemoveAnimAll(child);
        }
    }
}

/* SkipStageNumberShow (global in Slippi, gated to the online splash here). */
int mu_slippi_splash_skip_stage_number(void)
{
    return mu_slippi_splash_active();
}

/* HideAllJObjs: fn_8018504C hides the 27 stage-preview joints and returns early. */
int mu_slippi_splash_hide_stage(HSD_JObj* jobj)
{
    int i;
    if (!mu_slippi_splash_active() || jobj == NULL) {
        return 0;
    }
    for (i = 0; i < 27; i++) {
        HSD_JObj* child = NULL;
        lb_80011E24(jobj, &child, i, -1);
        if (child != NULL) {
            child->flags |= JOBJ_HIDDEN;
        }
    }
    return 1;
}

/* ---------------------------------------------------------------- in game (8:2) */

static int hud_canvas = -1;
static HSD_Text* hud_text;
static HSD_Text* hud_plate_texts[6];
static HSD_Text* hud_wii_texts[6];   /* the Wii label after a Wii player's name */
static HSD_Text* hud_delay_text;

HSD_Text* mu_slippi_hud_text(void)
{
    return hud_text;
}

int mu_slippi_hud_canvas(void)
{
    return hud_canvas;
}

static void hud_plate_jobj_cb(HSD_GObj* gobj, intptr_t pass)
{
    if (mu_rui_hud_active()) {
        return;
    }
    HSD_GObj_JObjCallback(gobj, pass);
}

static void hud_cobj_cb(HSD_GObj* gobj, intptr_t pass)
{
    /* Hide vanilla bottom nameplates when Redesigned HUD is active while keeping hud_text
     * (disconnect/desync notices) visible. The Delay readout goes too: the Redesigned HUD's net
     * line under the timer carries the delay (owner 2026-12-05). The text is still made, so the
     * game's heap is the same with the HUD on or off. */
    int i;
    u8 hide = (u8) (mu_rui_hud_active() ? 1 : 0);
    for (i = 0; i < 6; i++) {
        if (hud_plate_texts[i] != NULL) {
            hud_plate_texts[i]->hidden = hide;
        }
        if (hud_wii_texts[i] != NULL) {
            hud_wii_texts[i]->hidden = hide;
        }
    }
    if (hud_delay_text != NULL) {
        hud_delay_text->hidden = hide;
    }
    HSD_GObj_803910D8(gobj, pass);
}

/* Tag plate width from the encoded name, as the asm counts it (20 - glyph width per glyph). The asm walks the
 * stream a byte at a time and stops on 0x0F only; this port had also stopped on 0x00, which a space's kerning
 * command carries in its operands (0x0A F4 00 00 00), so a name was measured only up to its first space
 * (player report 11-23, ImpX: "Ocarina Of Time" got the plate of "Ocarina" and spilled out of it; Slippi's
 * fits). Commands are now stepped over by their lengths (HSD_SisLib_803A6478), as the renderer reads them. */
static int tag_cmd_size(unsigned op)
{
    switch (op) {
    case 5: return 3;
    case 6: case 7: case 8: case 9: case 10: case 14: return 5;
    case 12: return 4;
    default: return 1;
    }
}
static int tag_width_raw(HSD_Text* t);
static int tag_width(HSD_Text* t)
{
    int width = tag_width_raw(t);
    if (width < 60) {
        width = 60;
    }
    if (width > 144) {
        width = 144;
    }
    return width;
}
/* The first sub-text's letters' width, unclamped (the Wii label goes after the name's real end). */
static int tag_width_raw(HSD_Text* t)
{
    s32 size = 0;
    int width = 0, guard = 0;
    const u8* widths_ext;
    u8* cur = fn_803A6FEC(t->sis_buffer, 0, &size);
    if (cur == NULL) {
        return 60;
    }
    cur += 15; /* subtext header */
    widths_ext = DP(HSD_SisLib_804D1124[t->font_idx][1]);
    for (; guard < 512; ++guard) {
        u8 op = cur[0];
        if (op == 0x20) {
            width += 20 - HSD_SisLib_8040CB00[cur[1]].left;
            cur += 2;
        } else if (op == 0x40) {
            width += 20 - (widths_ext != NULL ? widths_ext[cur[1] * 2] : 0);
            cur += 2;
        } else if (op >= 0x20) {
            cur += 2;   /* another glyph page: not counted, as the asm */
        } else if (op == 0x0F || op == 0x00) {   /* 0x0F: the asm's end; 0x00: the stream's end */
            break;
        } else {
            cur += tag_cmd_size(op);
        }
    }
    return width;
}

/* InitInGame: end of ifStatus_802F665C. */
void mu_slippi_ingame_hud_init(void)
{
    SceneDesc* sd = NULL;
    HSD_CObj* cobj;
    HSD_GObj* cam;
    HSD_Text* t;
    const MuMatchState* ms;
    DISC_PTR(DynamicModelDesc)* tag_models = NULL;
    HSD_Joint* tag_joint = NULL;
    int i;

    if (!(mu_slippi_menus_enabled() && mu_slippi_in_online_game())) {
        return;
    }

    lbArchive_LoadSections(*ifAll_GetArchive(), (void**) &sd, "ScInfDmg_scene_data", NULL);
    if (sd == NULL) {
        return;
    }
    cobj = HSD_CObjLoadDesc(DP(DP(sd->cameras)[0].desc));
    cam = GObj_Create(19, 20, 0);
    HSD_GObjObject_80390A70(cam, HSD_GObj_CameraKind, cobj);
    GObj_SetupGXLinkMax(cam, hud_cobj_cb, 8);
    cam->gxlink_prios = 1ULL << 12;
    hud_canvas = HSD_SisLib_803A611C(2, cam, 9, 13, 0, 12, 80, 8);

    /* Text struct for the disconnect/desync messages (online core). */
    t = HSD_SisLib_803A6754(2, hud_canvas);
    t->default_kerning = 1;
    t->default_alignment = 1;
    t->pos_z = 0.0f;
    t->font_size.x = 0.1f;
    t->font_size.y = 0.1f;
    hud_text = t;

    ms = load_ms();

    t = HSD_SisLib_803A6754(2, hud_canvas);
    t->default_kerning = 1;
    t->default_alignment = 2;
    t->pos_z = 0.0f;
    t->font_size.x = 0.1f;
    t->font_size.y = 0.1f;
    t->active_color.a = 0x80;
    HSD_SisLib_803A6B98(t, 270.0f, 207.0f, "Delay: %df", (int) ms->delay_frames);
    HSD_SisLib_803A7548(t, 0, 0.33f, 0.33f);
    hud_delay_text = t;

    lbArchive_LoadSections(*ifAll_GetArchive(), (void**) &tag_models, "ScInfPnm_scene_models",
                           NULL);
    if (tag_models != NULL) {
        tag_joint = DP(DP(tag_models[0])->joint);
    }

    for (i = 0; i < 6; i++) {
        hud_plate_texts[i] = NULL;
        hud_wii_texts[i] = NULL;
    }
    for (i = 0; i < 6; i++) {
        float hud_x;
        HSD_GObj* bg_gobj;
        HSD_JObj* bg;
        HSD_JObj* child = NULL;
        if (Player_GetPlayerSlotType(i) == Gm_PKind_NA) {
            continue;
        }
        hud_x = ifAll_GetPlayerHUDPosition(i)->x;

        t = HSD_SisLib_803A6754(2, hud_canvas);
        hud_plate_texts[i] = t;
        t->default_fitting = 1;
        t->default_alignment = 1;
        t->x4C = 1;
        t->default_kerning = 1;
        t->font_size.x = 0.06f;
        t->font_size.y = 0.06f;
        t->pos_x = hud_x + 0.8f;
        t->pos_y = 20.64f;
        t->pos_z = 0.0f;
        t->box_size_x = 150.0f;
        t->box_size_y = 150.0f;
        /* P5 and P6 (Triples, chiakii 12-04: "P5 and P6 names are not visible"): the room's seat names */
        HSD_SisLib_803A6B98(t, 0.0f, 0.0f, "%s", i < 4 ? ms->names[i] : seat_name_plain(i));
        HSD_SisLib_803A7548(t, 0, 0.54f, 0.54f);
        /* Melee for the Wii (owner 12-13: "a Wii badge next to their names, not over their heads"): "Wii" in the
         * Wii menu's blue right after the name, a text of its own (the name's text fits everything in it to its box,
         * so a second line in it was squeezed onto the name's last letters). The name and its plate are centred on
         * pos_x. */
        {
            extern int mu_player_badge(int slot);   /* shim/mu_entry.c: 3 a player on Melee for the Wii */
            hud_wii_texts[i] = NULL;
            if (i < 4 && mu_player_badge(i) == 3) {
                GXColor wii_blue = { 0x34, 0xBE, 0xED, 255 };
                /* Measured on captures (12-13): a name's half width is about 0.44 units a letter-width unit, the plate's
                 * half about 0.61 a clamped unit; the label starts 6 units after whichever ends further right. */
                const float name_half = (float) tag_width_raw(t) * 0.44f, plate_half = (float) tag_width(t) * 0.61f;
                HSD_Text* w;
                w = HSD_SisLib_803A6754(2, hud_canvas);
                hud_wii_texts[i] = w;
                w->default_alignment = 0;
                w->x4C = 1;
                w->default_kerning = 1;
                w->font_size.x = 0.06f;
                w->font_size.y = 0.06f;
                w->pos_x = t->pos_x + ((name_half > plate_half ? name_half : plate_half) + 6.0f) * 0.06f;
                w->pos_y = t->pos_y;
                w->pos_z = 0.0f;
                /* a black shadow under the blue letters, so they read on bright stages (a text box's own background
                 * is not drawn on this canvas) */
                {
                    GXColor shadow = { 0, 0, 0, 255 };
                    HSD_SisLib_803A6B98(w, 2.5f, 2.5f, "Wii");
                    HSD_SisLib_803A7548(w, 0, 0.54f, 0.54f);
                    HSD_SisLib_803A74F0(w, 0, &shadow);
                }
                HSD_SisLib_803A6B98(w, 0.0f, 0.0f, "Wii");
                HSD_SisLib_803A7548(w, 1, 0.54f, 0.54f);
                HSD_SisLib_803A74F0(w, 1, &wii_blue);
            }
        }

        if (tag_joint == NULL) {
            continue;
        }
        bg_gobj = GObj_Create(14, 15, 0);
        bg = HSD_JObjLoadJoint(tag_joint);
        HSD_GObjObject_80390A70(bg_gobj, HSD_GObj_JObjKind, bg);
        GObj_SetupGXLink(bg_gobj, hud_plate_jobj_cb, 12, 0);
        HSD_JObjSetTranslateX(bg, hud_x + 0.775f);
        HSD_JObjSetTranslateY(bg, -24.06f);
        HSD_JObjSetScaleY(bg, 0.62f);
        lb_80011E24(bg, &child, 1, -1);
        if (child != NULL && child->u.dobj != NULL) {
            HSD_DObj* d = child->u.dobj;
            HSD_JObjSetTranslateZ(child, 0.0f);
            d->flags |= DOBJ_HIDDEN;
            if (d->next != NULL) {
                d = d->next;
                d->flags |= DOBJ_HIDDEN;
                if (d->next != NULL && d->next->mobj != NULL && d->next->mobj->mat != NULL) {
                    HSD_Material* mat = d->next->mobj->mat;
                    GXColor black = { 0, 0, 0, 255 };
                    mat->alpha = 0.33f;
                    mat->diffuse = black;
                }
            }
        }
        HSD_JObjSetScaleX(bg, (float) tag_width(t) * 0.0146f);
    }
}

/* ParseNumbersBetter: Slippi 3.7.0 removed it to restore the vanilla monospaced numbers, so digits
 * keep their kerning-start bytes everywhere again. The hook stays for the caller in hsd_3A64.c. */
int mu_slippi_digits_no_kerning(void)
{
    return 0;
}

/* ---------------------------------------------------------------- results (8:3, Party) */

static int results_active(void)
{
    return mu_slippi_menus_enabled() && mu_slippi_on_online_results();
}

/* ControlAllPanels: every port reads the 1P port's pad. */
void mu_slippi_results_control_all_panels(void)
{
    int src, i;
    if (!results_active()) {
        return;
    }
    src = gmMainLib_804D3EE0->vs.unk_530.x6 & 3;
    for (i = 0; i < 4; i++) {
        if (i != src) {
            HSD_PadCopyStatus[i] = HSD_PadCopyStatus[src];
        }
    }
}

/* GrayPanelsForRemotePlayers: remote panels take the CPU (grey) colour. */
u8 mu_slippi_results_slot_type(int port, u8 slot_type)
{
    if (!results_active()) {
        return slot_type;
    }
    if (port == mu_slippi_state()->game_local_index) {
        return slot_type;
    }
    return 1;
}
