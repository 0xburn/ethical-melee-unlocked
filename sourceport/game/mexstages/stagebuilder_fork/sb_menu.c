/* The Stage Builder row in the VS Mode menu (MENU_KIND_VS, SEL_VS_STAGEBUILDER), in this fork only. The menu's
 * tables, wrap and confirm are edited in mnmain.c (sourceport/patches/stagebuilder-native.patch); this file gives
 * the row its label picture and its words, the way meleevs/mu_meleevs_menu.c does for MeleeVS's row. Picking the
 * row starts a Stage Builder session (mexstages/stagebuilder/mu_gr_stagebuilder.c, sb_session_begin). The picture
 * is baked art (tools/bake_stagebuilder_label.py). */
#include <mu_native.h>
#include <melee/mn/forward.h>
#include <melee/mn/types.h>
#include <sysdolphin/baselib/dobj.h>
#include <sysdolphin/baselib/jobj.h>
#include <sysdolphin/baselib/mobj.h>
#include <sysdolphin/baselib/sislib.h>
#include <sysdolphin/baselib/tobj.h>
#include "sb_menu_label_art.h"

/* The row's label jobj has the label picture of whatever the menu's texture animation holds at this row's frame.
 * Every row's picture is one 176x30 IA4 image; point this row's at ours. */
void sb_menu_vs_label(HSD_JObj* label, int menu_kind, int selection)
{
    static HSD_ImageDesc image;
    HSD_DObj* dobj;
    if (label == NULL || menu_kind != MENU_KIND_VS || selection != SEL_VS_STAGEBUILDER) {
        return;
    }
    for (dobj = label->u.dobj; dobj != NULL; dobj = dobj->next) {
        HSD_TObj* texture;
        if (dobj->mobj == NULL) {
            continue;
        }
        for (texture = dobj->mobj->tobj; texture != NULL; texture = texture->next) {
            HSD_ImageDesc* original = texture->imagedesc;
            if (original != NULL && original->width == MU_LABEL_W && original->height == MU_LABEL_H &&
                original->format == GX_TF_IA4) {
                image = *original;
                DISC_SET(image.image_ptr, sb_baked_label);
                texture->imagedesc = &image;
            }
        }
    }
}

/* The hovered row's words under the menu, in the game's own text object (mn_80229A7C). */
void sb_menu_vs_describe(HSD_Text* text, int menu_kind, int selection)
{
    if (menu_kind == MENU_KIND_VS && selection == SEL_VS_STAGEBUILDER) {
        mu_slippi_menu_description(text, "Pick fighters, then build your stage in a match.");
    }
}

/* The menu model lays out VS Mode's five rows (frame = the row count); MeleeVS's sixth row already sits closer, and
 * a seventh landed on top of it, half hiding MeleeVS's label. With seven rows, draw the model's first five a little
 * closer together (scaled about the first row, which keeps the model's own uneven gaps) and put the last two below
 * them at the model's last gap, so all seven fit above the description box. The cursor is a child of each row, so
 * it follows. */
void sb_menu_vs_layout(HSD_JObj** rows, int count, int menu_kind)
{
    const float squeeze = 0.88f;
    float y[SEL_VS_STAGEBUILDER + 1];
    float gap;
    int i;
    if (menu_kind != MENU_KIND_VS || count != SEL_VS_STAGEBUILDER + 1 || count < 6) {
        return;
    }
    for (i = 0; i < count; i++) {
        if (rows[i] == NULL) {
            return;
        }
        y[i] = HSD_JObjGetTranslationY(rows[i]);
    }
    gap = (y[4] - y[3]) * squeeze;
    for (i = 1; i < count; i++) {
        const float to = i <= 4 ? y[0] + (y[i] - y[0]) * squeeze : y[0] + (y[4] - y[0]) * squeeze + gap * (float) (i - 4);
        HSD_JObjSetTranslateY(rows[i], to);
    }
}
