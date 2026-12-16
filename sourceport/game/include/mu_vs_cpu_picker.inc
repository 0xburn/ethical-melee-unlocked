/* Native VS CPU selector, included after the CSS helpers and private door types. */
const char* mu_test_getenv(const char* name);   /* mu_test_env.h */
int mu_online_abi_command(unsigned int, const unsigned char*, unsigned int,
                          unsigned char*, unsigned int, unsigned int*);
static struct {
    HSD_Text* menu;
    HSD_Text* names[4];
    int drawn[4];
    int door, owner, choice, repeat;
    float box[4];
} mu_vs_cpu = { .door = -1 };

/* "CPU" is the game's own CPU (11-29 report: the list had no way back to it). It holds per port even while
 * "20XX CPU" is on for others: shim/mu_20xx_ai.c leaves a port in mu_vs_cpu_plain to the game's CPU. */
#define MU_VS_CPU_ROWS 11   /* therajah 12-11: Wizzrobe, RapMonster and Jmook were missing from VS */
#define MU_VS_CPU_ROW_CPU 1
#define MU_VS_CPU_ROW_20XX 2
#define MU_VS_CPU_ROW_CLOSED 10
static const char* mu_vs_cpu_names[MU_VS_CPU_ROWS] = {
    "Human", "CPU", "20XX CPU", "Mang0", "Cody Schwab", "Zain", "aMSa", "Wizzrobe", "RapMonster", "Jmook", "Closed"
};
static const int mu_vs_cpu_pros[MU_VS_CPU_ROWS] = { -1, -1, -1, 0, 3, 1, 4, 5, 6, 7, -1 };
/* The select's fighter is a CharacterKind (CKind_*), not the internal fighter number: 22, 1, 18, 14 had given Mang0
 * Dr. Mario, Cody Donkey Kong, Zain Zelda and aMSa Ice Climbers (owner 12-07). */
static const int mu_vs_cpu_characters[MU_VS_CPU_ROWS] = {
    -1, -1, -1, CKind_Falco, CKind_Fox, CKind_Mars, CKind_Yoshi, CKind_Captain, CKind_Luigi,
    CKind_Zelda,   /* Jmook: the select has no Sheik; his CPU starts as Sheik (mu_cpu_pro_plays_sheik) */
    -1
};
unsigned char mu_vs_cpu_plain = 0;   /* bit per port: "CPU" picked, the game's own CPU (read by shim/mu_20xx_ai.c) */
int mu_20xx_ai_enabled(void);

static int mu_vs_cpu_read(unsigned char* pros)
{
    unsigned int size = 0;
    unsigned char reply[4096];
    if (mu_online_abi_command(0xC8, NULL, 0, reply, sizeof reply, &size) != 0 || size != 4) return 0;
    memcpy(pros, reply, 4);
    return 1;
}

static void mu_vs_cpu_reset(void)
{
    int port;
    mu_vs_cpu.menu = NULL;
    mu_vs_cpu.door = -1;
    mu_vs_cpu.repeat = 0;
    mu_rui_note_css_type_menu(-1, 0, 0, 0, NULL);   /* the Redesigned UI draws this list too */
    for (port = 0; port < 4; ++port) {
        mu_vs_cpu.names[port] = NULL;
        mu_vs_cpu.drawn[port] = -99;
        mu_rui_note_css_type_name(port, NULL);
    }
}

static void mu_vs_cpu_quad(const float* b, float in, GXColor c)
{
    GXSetTevColor(GX_TEVREG0, c);
    GXBegin(GX_QUADS, GX_VTXFMT0, 4);
    GXPosition3f32(b[0] + in, b[1] - in, 0.0f);
    GXTexCoord2f32(0.0f, 0.0f);
    GXPosition3f32(b[2] - in, b[1] - in, 0.0f);
    GXTexCoord2f32(1.0f, 0.0f);
    GXPosition3f32(b[2] - in, b[3] + in, 0.0f);
    GXTexCoord2f32(1.0f, 1.0f);
    GXPosition3f32(b[0] + in, b[3] + in, 0.0f);
    GXTexCoord2f32(0.0f, 1.0f);
    GXEnd();
}

static HSD_Text* mu_vs_cpu_text(void)
{
    HSD_Text* t = HSD_SisLib_803A6754(0, 0);
    if (t == NULL) return NULL;
    t->x4C = 0;                 /* no depth test: over the menu model, as the art */
    t->default_fitting = 1;
    t->default_alignment = 1;
    t->default_kerning = 1;
    t->pos_z = 0.0f;
    t->bg_color.a = 0;
    return t;
}

static void mu_vs_cpu_backdrop(void* object)
{
    GXColor edge = { 222, 198, 108, 255 };
    GXColor panel = { 18, 24, 34, 255 };
    GXColor selected = { 112, 88, 24, 255 };
    float row[4];
    (void) object;
    GXSetTevColorIn(GX_TEVSTAGE0, GX_CC_ZERO, GX_CC_ZERO, GX_CC_ZERO, GX_CC_C0);
    GXSetTevAlphaIn(GX_TEVSTAGE0, GX_CA_ZERO, GX_CA_ZERO, GX_CA_ZERO, GX_CA_A0);
    GXSetTevColorOp(GX_TEVSTAGE0, GX_TEV_ADD, GX_TB_ZERO, GX_CS_SCALE_1, GX_FALSE, GX_TEVPREV);
    GXSetTevAlphaOp(GX_TEVSTAGE0, GX_TEV_ADD, GX_TB_ZERO, GX_CS_SCALE_1, GX_FALSE, GX_TEVPREV);
    mu_vs_cpu_quad(mu_vs_cpu.box, 0.0f, edge);
    mu_vs_cpu_quad(mu_vs_cpu.box, 0.15f, panel);
    memcpy(row, mu_vs_cpu.box, sizeof row);
    row[1] -= 1.7f + 1.65f * mu_vs_cpu.choice;
    row[3] = row[1] - 1.6f;
    mu_vs_cpu_quad(row, 0.2f, selected);
}

static void mu_vs_cpu_menu(void)
{
    int row;
    HSD_Text* text = mu_vs_cpu.menu;
    const float left = mu_vs_cpu.box[0] + 0.6f;
    const float top = mu_vs_cpu.box[1] - 0.6f;
    GXColor white = { 244, 244, 244, 255 };
    GXColor gold = { 255, 222, 84, 255 };
    if (text == NULL) {
        text = HSD_SisLib_803A6754(0, 0);
        if (!text) return;
        mu_vs_cpu.menu = text;
        text->default_kerning = 1;
        text->default_alignment = 0;
        text->font_size.x = text->font_size.y = 0.045f;
        text->render_callback = mu_vs_cpu_backdrop;
        HSD_SisLib_803A6B98(text, 0, 0, "PLAYER TYPE");
        for (row = 0; row < MU_VS_CPU_ROWS; ++row)
            HSD_SisLib_803A6B98(text, 0, 38.0f + row * 36.7f, "%s", mu_vs_cpu_names[row]);
    }
    text->pos_x = left;
    text->pos_y = -top;
    text->hidden = 0;
    for (row = 0; row < MU_VS_CPU_ROWS; ++row)
        HSD_SisLib_803A74F0(text, row + 1, row == mu_vs_cpu.choice ? &gold : &white);
    {   /* the Redesigned UI's list holds 8 rows: the 8 around the choice */
        int first = mu_vs_cpu.choice - 4;
        if (first > MU_VS_CPU_ROWS - 8) first = MU_VS_CPU_ROWS - 8;
        if (first < 0) first = 0;
        mu_rui_note_css_type_menu(mu_vs_cpu.door, mu_vs_cpu.owner, mu_vs_cpu.choice - first, 8, mu_vs_cpu_names + first);
    }
}

static void mu_vs_cpu_labels(void)
{
    unsigned char pros[4];
    int port, choice;
    if (!mu_vs_cpu_read(pros)) return;
    for (port = 0; port < 4; ++port) {
        HSD_Text* text = mu_vs_cpu.names[port];
        const int pro = mnCharSel_803F0DFC.doors[port].p_kind == 1 ? pros[port] : 255;
        const char* name = NULL;
        for (choice = MU_VS_CPU_ROW_20XX + 1; choice < MU_VS_CPU_ROW_CLOSED; ++choice)
            if (pro == mu_vs_cpu_pros[choice]) name = mu_vs_cpu_names[choice];
        mu_rui_note_css_type_name(port, name);
        if (text != NULL && name == NULL) { text->hidden = 1; continue; }
        if (name == NULL || mnCharSel_803F0E8C[port].data == NULL) continue;
        if (text == NULL) {
            HSD_Text* original = mnCharSel_803F0E8C[port].data->text;
            text = mu_vs_cpu_text();
            if (!text || !original) continue;
            text->font_size = original->font_size;
            text->box_size_x = original->box_size_x;
            text->box_size_y = original->box_size_y;
            text->pos_x = original->pos_x;
            text->pos_y = original->pos_y;
            mu_vs_cpu.names[port] = text;
        }
        if (mu_vs_cpu.drawn[port] != pro) {
            GXColor gold = { 255, 222, 84, 255 };
            HSD_SisLib_803A70A0(text, 0, "%s", name);
            HSD_SisLib_803A74F0(text, 0, &gold);
            mu_vs_cpu.drawn[port] = pro;
        }
        text->hidden = 0;
    }
}

static void mu_vs_cpu_choose(void)
{
    const int port = mu_vs_cpu.door;
    const int choice = mu_vs_cpu.choice;
    unsigned char request[2], reply[4096];
    unsigned int size = 0;
    request[0] = (unsigned char) port;
    request[1] = choice == MU_VS_CPU_ROW_20XX ? 0xFE :
        mu_vs_cpu_pros[choice] < 0 ? 0xFF : (unsigned char) mu_vs_cpu_pros[choice];
    mu_online_abi_command(0xC8, request, sizeof request, reply, sizeof reply, &size);
    if (choice == MU_VS_CPU_ROW_CPU) mu_vs_cpu_plain |= (unsigned char) (1u << port);
    else mu_vs_cpu_plain &= (unsigned char) ~(1u << port);
    mnCharSel_803F0DFC.doors[port].p_kind = choice == 0 ? 0 : choice == MU_VS_CPU_ROW_CLOSED ? 3 : 1;
    mnCharSel_804D6CB0->vs.start.players[port].slot_type = mnCharSel_803F0DFC.doors[port].p_kind;
    if (mu_vs_cpu_characters[choice] >= 0) {
        mnCharSel_804D6CB0->vs.start.players[port].ckind = mu_vs_cpu_characters[choice];
        mnCharSel_803F0DFC.doors[port].costume = 0;
        mnCharSel_8025FDEC((u8) port);
        mnCharSel_803F0DFC.doors[port].selected_since_load = 1;
    } else if (mnCharSel_803F0DFC.doors[port].p_kind == 1) {
        /* GH-147: a plain CPU got no coin (only the pros, who come with their fighter, had one). As Melee's own door
         * switch: no name tag, and its coin, which the select places, unless this door already picked a fighter. */
        if (!mu_general_codes()) {   /* General Codes, "Closing CSS Door Preserves Nametag" */
            mnCharSel_804D6CB0->vs.start.players[port].nametag = 0x78;
            mnCharSel_803F0E8C[port].data->use_tag = 0;
        }
        if (mnCharSel_803F0DFC.doors[port].selected_since_load == 0 && mu_vs_cpu.owner != port)
            mnCharSel_8025FB50((u8) port, 1);
    }
    mnCharSel_8025DB34((u8) port);
    OSReport("vs cpu: P%d selected %s\n", port + 1, mu_vs_cpu_names[choice]);
    mu_vs_cpu.door = -1;
    mu_vs_cpu.menu->hidden = 1;
    mu_rui_note_css_type_menu(-1, 0, 0, 0, NULL);
    mu_vs_cpu_labels();
}

static int mu_vs_cpu_hand(struct CSSCursorData* cursor)
{
    int port, row, direction = 0;
    u32 trigger;
    float dx, dy;
    if (mnCharSel_804D6CB0->match_type != VS_MELEE || mnCharSel_804D6CF5 != 4 ||
        mu_slippi_css_online()) return 0;
    if (cursor->x4 == 0) mu_vs_cpu_labels();
    if (cursor->x4 == 0 && mu_vs_cpu.door < 0) {   /* MELEE_TEST_VS_CPU_PICK=<door>,<row> (tests only): once, 30 frames in */
        static int test_frames;
        const char* v = mu_test_getenv("MELEE_TEST_VS_CPU_PICK");
        if (v && v[0] >= '0' && v[0] <= '3' && v[1] == ',' && ++test_frames == 30) {
            mu_vs_cpu.door = v[0] - '0';
            mu_vs_cpu.owner = 0;
            mu_vs_cpu.choice = v[2] - '0';
            mu_vs_cpu_menu();
            mu_vs_cpu_choose();
        }
    }
    if (mu_vs_cpu.door < 0) {
        trigger = HSD_PadCopyStatus[cursor->x4].trigger;
        if (!(trigger & HSD_PAD_A) || cursor->x5 == 1 ||
            cursor->x10 >= 0.2f || cursor->x10 <= -4.6f) return 0;
        for (port = 0; port < 4; ++port) {
            CSSDoor* door = &mnCharSel_803F0DFC.doors[port];
            if (cursor->xC <= door->togglebtn_left || cursor->xC >= door->togglebtn_right) continue;
            mu_vs_cpu.door = port;
            mu_vs_cpu.owner = cursor->x4;
            {   /* the row the slot is on now: its pro, else CPU or 20XX CPU as that port plays */
                unsigned char pros[4];
                int r;
                mu_vs_cpu.choice = door->p_kind == 3 ? MU_VS_CPU_ROW_CLOSED : 0;
                if (door->p_kind == 1) {
                    mu_vs_cpu.choice = (mu_vs_cpu_plain >> port & 1) || !mu_20xx_ai_enabled() ? MU_VS_CPU_ROW_CPU
                                                                                              : MU_VS_CPU_ROW_20XX;
                    if (mu_vs_cpu_read(pros))
                        for (r = MU_VS_CPU_ROW_20XX + 1; r < MU_VS_CPU_ROW_CLOSED; ++r)
                            if (pros[port] == mu_vs_cpu_pros[r]) mu_vs_cpu.choice = r;
                }
            }
            mu_vs_cpu.repeat = 0;
            mu_vs_cpu.box[0] = (door->togglebtn_left + door->togglebtn_right) / 2.0f - 7.0f;
            if (mu_vs_cpu.box[0] > 17.0f) mu_vs_cpu.box[0] = 17.0f;
            if (mu_vs_cpu.box[0] < -31.5f) mu_vs_cpu.box[0] = -31.5f;   /* door 1: keep it on a 4:3 screen */
            mu_vs_cpu.box[1] = 12.0f;
            mu_vs_cpu.box[2] = mu_vs_cpu.box[0] + 14.5f;
            mu_vs_cpu.box[3] = -2.1f - 1.65f * 4;   /* CPU, and the three later pros */
            mu_vs_cpu_menu();
            return 1;
        }
        return 0;
    }
    if (cursor->x4 != mu_vs_cpu.owner) return 1;
    port = mu_vs_cpu.owner;
    trigger = HSD_PadCopyStatus[port].trigger;
    if (trigger & HSD_PAD_B) {
        mu_vs_cpu.door = -1;
        mu_vs_cpu.menu->hidden = 1;
        mu_rui_note_css_type_menu(-1, 0, 0, 0, NULL);
        return 1;
    }
    getStickDelta(port, &dx, &dy);
    if (trigger & HSD_PAD_DPADUP) direction = -1;
    else if (trigger & HSD_PAD_DPADDOWN) direction = 1;
    else if (dy > 0.2f) direction = -1;
    else if (dy < -0.2f) direction = 1;
    if (!direction) mu_vs_cpu.repeat = 0;
    else if (mu_vs_cpu.repeat == 0 || ++mu_vs_cpu.repeat >= 12) {
        mu_vs_cpu.choice = (mu_vs_cpu.choice + direction + MU_VS_CPU_ROWS) % MU_VS_CPU_ROWS;
        mu_vs_cpu.repeat = 1;
        mu_vs_cpu_menu();
        sfxMove();
    }
    if (trigger & HSD_PAD_A) mu_vs_cpu_choose();
    for (row = 0; row < 4; ++row)
        HSD_PadCopyStatus[row].trigger &= ~(HSD_PAD_A | HSD_PAD_B | HSD_PAD_START);
    return 1;
}
