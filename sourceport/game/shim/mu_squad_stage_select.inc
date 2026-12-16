/* Based on Squad Strike by Chris (x9x9x9x9x9), used with permission. Layout and
 * ACE icons from the original selector at 58f338e7. Included by mnstagesel.c. */
#if MU_SQUAD
#include <mu_squad.h>
#include <mu_stageexp.h>
#include <sysdolphin/baselib/sislib.h>
#include <sysdolphin/baselib/tobj.h>

#include "mu_squad_ace_icon_art.inc"

enum { SquadSSS_Frozen, SquadSSS_Metal, SquadSSS_Wario, SquadSSS_Count };
static struct {
    HSD_JObj* root;
    HSD_JObj* tile;
    HSD_Text* tag;
    int stage;
} squad_sss[SquadSSS_Count];
static bool squad_sss_active;
static int squad_sss_hover = -1, squad_sss_picked = -1;

static void make_stage_icon(HSD_JObj** out);

static void squad_sss_begin(void)
{
    memset(squad_sss, 0, sizeof squad_sss);
    squad_sss_hover = squad_sss_picked = -1;
    grStageExp_SetFrozenPick(false);
    squad_sss_active = gm_GetCurrentGameMode() == GM_VS && gmSquad_ModeAllowed() && gmSquad_Any() &&
        !sss_data->vs.start.rules.is_teams && !mu_online_active() && !mu_online_pending() &&
        !mu_slippi_on_online_sss() &&
        (mu_game_options2() & MU_TE2_SQUAD_STAGE_EXP) != 0;
}

static int squad_sss_ace_stage(const char* wanted)
{
    int ext, count = mu_mex_stage_ext_count();
    if (!mu_mex_active()) return -1;
    if (count > MU_MEX_STAGE_EXT_MAX) count = MU_MEX_STAGE_EXT_MAX;
    for (ext = MU_MEX_STAGE_EXT_RETAIL; ext < count; ++ext) {
        unsigned int words[13];
        const char* file = NULL;
        const int internal = mu_mex_stage_internal_of_external(ext);
        if (internal < MU_MEX_STAGE_RETAIL || !mu_mex_stage_usable(internal) ||
            !mu_mex_stage_desc(internal, words, &file) || file == NULL) continue;
        if (file[0] == '/') ++file;
        if (strcmp(file, wanted) == 0) return ext;
    }
    return -1;
}

unsigned gmSquad_AceRandomSwitches(void)
{
    if (!(mu_game_options2() & MU_TE2_SQUAD_STAGE_EXP) || !mu_mex_active()) return 0;
    return (squad_sss_ace_stage("GrOMc.dat") >= 0 ? 1u : 0u) |
           (squad_sss_ace_stage("GrWw.dat") >= 0 ? 2u : 0u);
}

static void squad_sss_texture(HSD_JObj* j, HSD_ImageDesc* image, HSD_Tlut* palette, bool siblings)
{
    for (; j != NULL; j = siblings ? j->next : NULL) {
        HSD_DObj* d;
        for (d = HSD_JObjGetDObj(j); d != NULL; d = d->next) {
            HSD_TObj* t;
            for (t = d->mobj != NULL ? d->mobj->tobj : NULL; t != NULL; t = t->next) {
                if (t->imagetbl != NULL) {
                    t->imagedesc = image;
                    t->tlut = palette;
                    t->tlut_no = -1;
                }
            }
        }
        squad_sss_texture(HSD_JObjGetChild(j), image, palette, true);
    }
}

static void squad_sss_icon(int k, HSD_JObj* tile)
{
    static HSD_ImageDesc image[2];
    static HSD_Tlut palette[2];
    const bool metal = k == SquadSSS_Metal;
    const int i = k - 1;
    DISC_SET(image[i].image_ptr, metal ? squad_metal_image : squad_wario_image);
    image[i].width = metal ? squad_metal_width : squad_wario_width;
    image[i].height = metal ? squad_metal_height : squad_wario_height;
    image[i].format = metal ? squad_metal_gx : squad_wario_gx;
    palette[i].lut = metal ? squad_metal_palette : squad_wario_palette;
    palette[i].fmt = metal ? squad_metal_tlut : squad_wario_tlut;
    palette[i].n_entries = metal ? sizeof squad_metal_palette / 2 : sizeof squad_wario_palette / 2;
    squad_sss_texture(tile, &image[i], &palette[i], false);
}

static void squad_sss_place(HSD_GObj* unused)
{
    const struct StageListInfo* src = &mnStageSel_803F06D0[MNSTAGESEL_ID_GRPS];
    Vec3 root, at, p;
    f32 lowest = 1e9F, right = -1e9F, step, dir;
    int i, count = 0, slot = 0;
    (void) unused;
    if (squad_sss[SquadSSS_Frozen].root == NULL) return;
    for (i = 0; i < 0x1E; ++i) {
        const struct StageListInfo* cell = &mnStageSel_803F06D0[i];
        if (cell->x8 == 0 || cell->x0 == NULL) continue;
        lb_8000B1CC(cell->x0, NULL, &p);
        if (p.y - cell->x10 < lowest) lowest = p.y - cell->x10;
        if (p.x + cell->xC > right) right = p.x + cell->xC;
    }
    lb_8000B1CC(src->x0->parent, NULL, &root);
    lb_8000B1CC(src->x0, NULL, &at);
    root.y += lowest - 0.6F - src->x10 - at.y;
    step = 2.0F * src->xC + 0.6F;
    dir = (at.x + 3.0F * step + src->xC <= right + 0.5F) ? 1.0F : -1.0F;
    for (i = 1; i < SquadSSS_Count; ++i) count += squad_sss[i].root != NULL;
    for (i = 0; i < SquadSSS_Count; ++i) {
        Vec3 pos = root;
        HSD_Text* tag = squad_sss[i].tag;
        if (squad_sss[i].root == NULL) continue;
        if (i != SquadSSS_Frozen) {
            ++slot;
            pos.x += (dir > 0.0F ? slot : -(count + 1 - slot)) * step;
        }
        HSD_JObjSetTranslate(squad_sss[i].root, &pos);
        if (tag != NULL) {
            lb_8000B1CC(squad_sss[i].tile, NULL, &p);
            tag->pos_x = p.x - src->xC;
            tag->pos_y = -(p.y - src->x10) + 0.2F;
            tag->pos_z = p.z + 0.5F;
        }
    }
}

static void squad_sss_create(void)
{
    const struct StageListInfo* src = &mnStageSel_803F06D0[MNSTAGESEL_ID_GRPS];
    const char* const labels[] = { "FROZEN", "METAL CAVERN", "WARIOWARE" };
    int i, stages[SquadSSS_Count];
    if (!squad_sss_active || mu_hp_page_art || src->x8 < 2 || src->x0 == NULL || src->x0->parent == NULL) return;
    stages[0] = src->stkind;
    stages[1] = squad_sss_ace_stage("GrOMc.dat");
    stages[2] = squad_sss_ace_stage("GrWw.dat");
    HSD_SisLib_803A62A0(0, lbLang_IsSavedLanguageUS() ? "SdMenu.usd" : "SdMenu.dat", "SIS_MenuData");
    for (i = 0; i < SquadSSS_Count; ++i) {
        HSD_JObj* pair;
        HSD_Text* tag;
        int canvas;
        const f32 scale = 0.035F;
        if (stages[i] < 0) continue;
        make_stage_icon(&pair);
        squad_sss[i].root = pair;
        squad_sss[i].tile = pair->child->next;
        squad_sss[i].stage = stages[i];
        HSD_JObjSetFlags(pair->child, JOBJ_HIDDEN);
        HSD_JObjReqAnimAllByFlags(squad_sss[i].tile, 0x10, src->x9 / 2 + 2);
        HSD_JObjAnimAll(pair);
        HSD_ForeachAnim(pair, JOBJ_TYPE, TOBJ_MASK, HSD_AObjStopAnim, AOBJ_ARG_AOV, NULL);
        if (i != SquadSSS_Frozen) squad_sss_icon(i, squad_sss[i].tile);
        HSD_JObjSetTranslateX(pair, 100.0F);
        canvas = HSD_SisLib_803A611C(0, mnStageSel_804D6C9C, 7, 8, 0x80, 4, 0x84, 0);
        squad_sss[i].tag = tag = HSD_SisLib_803A6754(0, canvas);
        if (tag != NULL) {
            tag->pos_x = 100.0F;
            tag->box_size_x = 2.0F * src->xC / scale;
            tag->box_size_y = 30.0F;
            tag->font_size.x = tag->font_size.y = scale;
            tag->default_fitting = tag->default_alignment = tag->default_kerning = tag->x4C = 1;
            tag->bg_color = (GXColor) { 0x10, 0x30, 0x60, 0xC0 };
            HSD_SisLib_803A6B98(tag, src->xC / scale, 0.0F, labels[i]);
        }
        OSReport("squad stage select: %s tile (stage %d)\n", labels[i], stages[i]);
    }
    HSD_GObj_SetupProc(GObj_Create(4, 5, 0x80), squad_sss_place, 3);
}

static bool squad_sss_hit(const Vec3* cursor)
{
    const struct StageListInfo* src = &mnStageSel_803F06D0[MNSTAGESEL_ID_GRPS];
    int i;
    squad_sss_hover = -1;
    if (!squad_sss_active || src->x8 < 2) return false;
    for (i = 0; i < SquadSSS_Count; ++i) {
        Vec3 p;
        if (squad_sss[i].tile == NULL) continue;
        lb_8000B1CC(squad_sss[i].tile, NULL, &p);
        if (cursor->x > p.x - src->xC && cursor->x < p.x + src->xC &&
            cursor->y > p.y - src->x10 && cursor->y < p.y + src->x10) {
            squad_sss_hover = i;
            mnStageSel_804D6CAE = MNSTAGESEL_ID_GRPS;
            return true;
        }
    }
    return false;
}

static int squad_sss_random(void)
{
    int extra[SquadSSS_Count - 1], m = 0, n = 0, i;
    if (!squad_sss_active) return -1;
    for (i = 1; i < SquadSSS_Count; ++i) {
        /* The retail random-stage switches occupy bits 0..28. The two
         * ACE stages use bits 29 and 30 in x9's saved stage_mask. */
        if (squad_sss[i].root != NULL && gm_IsStageUnlocked(28 + i)) {
            extra[m++] = i;
        }
    }
    if (m == 0) return -1;
    for (i = 0; i < NUM_STAGES; ++i) {
        if (mnStageSel_803F06D0[i].stkind != 0 && gm_80164330(mnStageSel_803F06D0[i].xA)) ++n;
    }
    i = HSD_Randi(n + m);
    return i >= n ? extra[i - n] : -1;
}
#endif
