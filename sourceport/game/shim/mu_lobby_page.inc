/* The online menu's Lobbies page, included at the end of mu_slippi_menu.c (it shares that file's state).
 *
 * Owner 11-29: "lobbies and all the rooms need to be the main focus", on the menu's own plates ("1:1, native").
 * YouGame's Friends row opens it (under the launcher, YouGame signed in). Its rows are the menu's own rows: the
 * lobbies (a friend's first, then the public ones the board lists, at most four), then the Friends row itself,
 * labelled "Create a lobby", which does what the Friends row always did. Each lobby's label is the menu's label
 * image, lettered at run time with the game's font (host CMD_YOUGAME_MENU 0x61); the description line under it
 * is the lobby's mode, seats and players (0x60). A on a lobby: the host opens the YouGame Friends select and its
 * Lobby goes to that one (0x62). B: back to YouGame's page on the Friends row. Z does nothing here. The list is
 * asked again every two seconds; when it changes, the page is shown again with the cursor kept. */

#include "mu_menu_label_art.h"
enum { LOBBY_ROWS = 4 };
static unsigned char lobby_art[LOBBY_ROWS + 1][MU_LABEL_BYTES] __attribute__((aligned(32)));
static int lobby_art_ok[LOBBY_ROWS + 1];
static char lobby_name[LOBBY_ROWS][24], lobby_line[LOBBY_ROWS][48];
static int lobby_frames, lobby_pick_frames;
static unsigned char lobby_kind[LOBBY_ROWS];

const unsigned char* mu_lobby_page_art(int index)   /* mu_menu_label.c: rows 0-3, 4 the Create row */
{
    if (!lobby_page || index < 0 || index > LOBBY_ROWS || !lobby_art_ok[index]) return NULL;
    return lobby_art[index];
}

static void lobby_label(int index, u8 row)
{
    int half;
    lobby_art_ok[index] = 0;
    for (half = 0; half < 2; ++half) {
        u8 ask[3] = { 0x61, row, (u8) half };
        unsigned int got = 0;
        const int result = mu_slippi_cmd(CMD_YOUGAME_MENU, ask, 3, lobby_art[index] + half * (MU_LABEL_BYTES / 2), MU_LABEL_BYTES / 2, &got);
        if (result != 0 || got != MU_LABEL_BYTES / 2) {
            OSReport("online menu: Lobbies page: row %d's label did not come (%d, %u bytes)\n", (int) row, result, got);
            return;
        }
    }
    lobby_art_ok[index] = 1;
}

/* The list again; 1 when what the page shows changed. */
static int lobby_fetch(void)
{
    static unsigned char buf[4 + LOBBY_ROWS * 75];
    char names[LOBBY_ROWS][24];
    u8 op = 0x60;
    unsigned int got = 0;
    int n, i, changed;
    if (mu_slippi_cmd(CMD_YOUGAME_MENU, &op, 1, buf, sizeof buf, &got) != 0 || got < 3) return 0;
    n = buf[0] > LOBBY_ROWS ? LOBBY_ROWS : buf[0];
    if (got < 3u + (unsigned) n * 75u) return 0;
    memset(names, 0, sizeof names);
    for (i = 0; i < n; ++i) {
        const unsigned char* r = buf + 3 + i * 75;
        memcpy(names[i], r + 3, 23);
        lobby_kind[i] = r[2];
        memcpy(lobby_line[i], r + 27, 47);
        lobby_line[i][47] = 0;
    }
    changed = n != lobby_n || memcmp(names, lobby_name, sizeof names) != 0;
    memcpy(lobby_name, names, sizeof names);
    lobby_n = n;
    if (changed) {
        for (i = 0; i < n; ++i) lobby_label(i, (u8) i);
        lobby_label(LOBBY_ROWS, 0xFF);
        OSReport("online menu: Lobbies page: %d lobbies\n", n);
    }
    return changed;
}

static void lobbies_page_close(void)
{
    u8 op = 0x63;
    if (!lobby_page) return;
    lobby_desc_free();
    lobby_page = 0;
    lobby_n = 0;
    memset(lobby_name, 0, sizeof lobby_name);
    mu_slippi_cmd(CMD_YOUGAME_MENU, &op, 1, NULL, 0, NULL);
}

static const char* lobby_row_words(int option)
{
    if (!lobby_page) return NULL;
    if (option >= MU_SLP_OPT_LOBBY0 && option < MU_SLP_OPT_LOBBY0 + lobby_n) return lobby_line[option - MU_SLP_OPT_LOBBY0];
    if (option == MU_SLP_OPT_FRIENDS) return lobby_n ? "Make your own lobby." : "No lobbies yet. Make your own.";
    return NULL;
}

/* From the menu's input, before everything else; 1 when this frame was the page's. */
static int lobby_think(HSD_GObj* gp, u32 buttons)
{
    const int row = mn_804A04F0.hovered_selection;
    (void) gp;
    if (!lobby_page) {
        if ((buttons & MenuInput_Confirm) && mn_804A04F0.cur_menu == MENU_KIND_8 && split_layout() && !slippi_submenu &&
            mu_slippi_menu_option(row) == MU_SLP_OPT_FRIENDS && (yg_flags & YG_ROWS_OPEN) && !split_friends() &&
            mn_804D6BC8.cooldown == 0) {
            lobby_page = 1;
            lobby_n = -1;
            lobby_fetch();
            lobby_frames = 0;
            mu_mnmain_install_online_menu();
            mn_804D6BC8.cooldown = 5;
            sfxForward();
            mn_80229894(MENU_KIND_8, 0, 1);
            slp.force_clear = 1;
            OSReport("online menu: Friends opens the Lobbies page\n");
            return 1;
        }
        return 0;
    }
    if (mn_804A04F0.cur_menu != MENU_KIND_8) { lobbies_page_close(); return 0; }   /* left the menu some other way */
    pages_flip_pending = 0;   /* no page turn here */
    if (buttons & MenuInput_Back) {
        lobbies_page_close();
        mu_mnmain_install_online_menu();
        mn_804D6BC8.cooldown = 5;
        sfxBack();
        mn_80229894(MENU_KIND_8, mu_online_menu_row(pages(), 0, MU_SLP_OPT_FRIENDS), 3);
        slp.force_clear = 1;
        return 1;
    }
    if (buttons & MenuInput_Confirm) {
        const int option = mu_slippi_menu_option(row);
        if (option >= MU_SLP_OPT_LOBBY0 && option < MU_SLP_OPT_LOBBY0 + lobby_n) {
            u8 ask[2] = { 0x62, (u8) row }, ok = 0;
            unsigned int got = 0;
            mu_slippi_cmd(CMD_YOUGAME_MENU, ask, 2, &ok, 1, &got);
            mn_804D6BC8.cooldown = 30;
            if (got == 1 && ok) { sfxForward(); pages_notice_show("Joining the lobby..."); lobby_pick_frames = 1; }
            else sfxBack();
            return 1;
        }
        if (option == MU_SLP_OPT_FRIENDS) {
            /* Create a lobby: YouGame's page is put back (the cursor on Friends) and the Friends row is confirmed there
             * by the menu's own one-shot confirm (auto_slot), so its path runs on its own page's rows as it always did. */
            const int friends = mu_online_menu_row(pages(), 0, MU_SLP_OPT_FRIENDS);
            lobbies_page_close();
            mu_mnmain_install_online_menu();
            mn_804D6BC8.cooldown = 5;
            sfxForward();
            mn_80229894(MENU_KIND_8, friends, 1);
            slp.force_clear = 1;
            auto_slot = friends;
            OSReport("online menu: Lobbies page: Create a lobby (the Friends row on YouGame's page)\n");
            return 1;
        }
        return 0;
    }
    if (++lobby_frames % 120 == 0 && lobby_fetch()) {
        const int keep = row < mu_slippi_menu_count() ? row : mu_slippi_menu_count() - 1;
        mu_mnmain_install_online_menu();
        mn_80229894(MENU_KIND_8, keep, 1);
        slp.force_clear = 1;
    }
    return 0;
}

/* Tests (hidden runs): MELEE_TEST_LOBBY_PAGE=<frames> presses the Friends row that many frames after the menu opens. */
static int lobby_test_press(void)
{
    static int frames, done;
    const char* v = mu_test_getenv("MELEE_TEST_LOBBY_PAGE");
    int at = 0;
    if (done || v == NULL) return 0;
    for (; *v >= '0' && *v <= '9'; ++v) at = at * 10 + (*v - '0');
    if (mn_804A04F0.cur_menu != MENU_KIND_8 || lobby_page) return 0;
    if (++frames < at) return 0;
    done = 1;
    mn_804A04F0.hovered_selection = (u8) mu_online_menu_row(pages(), 0, MU_SLP_OPT_FRIENDS);
    OSReport("online menu: test: Friends pressed for the Lobbies page\n");
    return 1;
}

/* The page's description line, in the bar where the menu's own description is (mnmain.c mn_80229A7C makes that one
 * at -9.5, 9.1, a 364.68 x 38.39 box, letters 0.0521): the same text system and size, centred, the menu's own
 * description hidden while the page shows. A row's native words can't carry it (the first row's stream has none). */
static int lobby_desc_row = -1;
static void card_free(void);
static void card_frame(int row);
static void lobby_desc_free(void)
{
    card_free();
    if (lobby_desc_text != NULL) HSD_SisLib_803A5CC4(lobby_desc_text);
    lobby_desc_text = NULL;
    lobby_desc_row = -1;
}
static void lobby_desc_frame(MainMenuData* data, int row)
{
    const char* words;
    if (!lobby_page) { lobby_desc_free(); return; }
    if (data->description != NULL) data->description->hidden = 1;
    card_frame(row);
    if (lobby_desc_text != NULL && row == lobby_desc_row) return;
    lobby_desc_free();
    words = lobby_row_words(mu_slippi_menu_option(row));
    if (words == NULL) return;
    lobby_desc_text = HSD_SisLib_803A6754(0, mn_804D6BB4);
    if (lobby_desc_text == NULL) return;
    lobby_desc_text->pos_x = -9.5f;
    lobby_desc_text->pos_y = 9.1f;
    lobby_desc_text->pos_z = 17.0f;
    lobby_desc_text->box_size_x = 364.68332f;
    lobby_desc_text->box_size_y = 38.38772f;
    lobby_desc_text->font_size.x = 0.0521f;
    lobby_desc_text->font_size.y = 0.0521f;
    {
        /* The native help stream's 0x0E scale (mnmain.c's rogue description does the same). Tests may move it:
         * MELEE_TEST_LP_DESC=<alignment>,<x>,<y>,<x scale>,<y scale> (hidden runs, to match the native line). */
        float v[5] = { 1.0f, 182.34f, -14.0f, 0.55f, 0.5f };   /* centred in the bar (swept against the native line) */
        const char* s = mu_test_getenv("MELEE_TEST_LP_DESC");
        int k = 0;
        while (s != NULL && *s && k < 5) {
            float sign = 1.0f, whole = 0.0f, frac = 0.0f, div = 1.0f;
            if (*s == '-') { sign = -1.0f; ++s; }
            while (*s >= '0' && *s <= '9') whole = whole * 10.0f + (float) (*s++ - '0');
            if (*s == '.') { ++s; while (*s >= '0' && *s <= '9') { frac = frac * 10.0f + (float) (*s++ - '0'); div *= 10.0f; } }
            v[k++] = sign * (whole + frac / div);
            if (*s == ',') ++s; else break;
        }
        lobby_desc_text->default_kerning = 1;
        lobby_desc_text->default_alignment = (u8) v[0];
        lobby_desc_text->x34.x = v[3];
        lobby_desc_text->x34.y = v[4];
        HSD_SisLib_803A6B98(lobby_desc_text, v[1], v[2], words);
    }
    lobby_desc_row = row;
}

/* ---- the card (owner's pick R8): the hovered lobby on the online menu's own glass card, right of the plates. Its
 * name, mode and seats, the seats' fighters as the game's own stock icons (the disc's HUD file, through the host:
 * CMD_YOUGAME_MENU 0x64 and 0x65), its rules and the party, in the game's text system (the description's letters).
 * The icons are drawn in the text's render callback, as the Pro AI's name tag draws its robot (mu_pro_tag_robot.c). */
#include <dolphin/gx.h>
enum { CARD_SEATS = 8, CARD_PARTY = 8, CARD_ICON = 24 };   /* a party of up to 8 (owner 11-29), as an Arena room */
static unsigned char card_icon[26][CARD_ICON * CARD_ICON * 4] __attribute__((aligned(32)));
static signed char card_icon_state[26];   /* 0 not asked, 1 here, -1 none on this disc */
static struct {
    char name[24], mode[32], rules[32];
    int seats, party;
    u8 seat_char[CARD_SEATS], party_char[CARD_PARTY];
    char seat_name[CARD_SEATS][16], party_name[CARD_PARTY][16];
} card;
static HSD_Text* card_text;
static int card_row = -1;
/* Where things go (MELEE_TEST_LP_CARD overrides in hidden runs): the card's top-left in menu units, the letters' size,
 * the line step and the name indent in letter units, the icon side in menu units, the letters' x and y scale. */
static float card_k[8] = { 7.3f, -5.6f, 0.036f, 25.0f, 1.0f, 36.0f, 0.55f, 0.5f };   /* fitted to the card from captures */

static void card_ask_icon(int c)
{
    u8 ask[3] = { 0x65, (u8) c, 0 };
    unsigned int got = 0;
    if (c < 0 || c > 25 || card_icon_state[c]) return;
    card_icon_state[c] = -1;
    if (mu_slippi_cmd(CMD_YOUGAME_MENU, ask, 3, card_icon[c], sizeof card_icon[c], &got) == 0 && got == sizeof card_icon[c])
        card_icon_state[c] = 1;
}

static void card_fetch(int row)
{
    static unsigned char buf[24 + 32 + 32 + 1 + CARD_SEATS * 17 + 1 + CARD_PARTY * 17];
    u8 ask[2] = { 0x64, (u8) row };
    unsigned int got = 0, at;
    int i, n;
    memset(&card, 0, sizeof card);
    if (mu_slippi_cmd(CMD_YOUGAME_MENU, ask, 2, buf, sizeof buf, &got) != 0 || got < 24 + 32 + 32 + 2) return;
    memcpy(card.name, buf, 23); memcpy(card.mode, buf + 24, 31); memcpy(card.rules, buf + 56, 31);
    at = 88;
    n = buf[at++];
    if (n > CARD_SEATS) n = CARD_SEATS;
    for (i = 0; i < n && at + 17 <= got; ++i, at += 17) {
        card.seat_char[i] = buf[at]; memcpy(card.seat_name[i], buf + at + 1, 15);
        card_ask_icon(card.seat_char[i]);
    }
    card.seats = i;
    if (at < got) {
        n = buf[at++];
        if (n > CARD_PARTY) n = CARD_PARTY;
        for (i = 0; i < n && at + 17 <= got; ++i, at += 17) {
            card.party_char[i] = buf[at]; memcpy(card.party_name[i], buf + at + 1, 15);
            card_ask_icon(card.party_char[i]);
        }
        card.party = i;
    }
}

static void card_quad(int c, float x, float y, float side, float z)
{
    static const float uv[4][2] = { { 0, 0 }, { 1, 0 }, { 1, 1 }, { 0, 1 } };
    const GXColor white = { 255, 255, 255, 255 };
    GXTexObj tex;
    int i;
    if (c < 0 || c > 25 || card_icon_state[c] != 1) return;
    GXInitTexObj(&tex, (void*) card_icon[c], CARD_ICON, CARD_ICON, GX_TF_RGBA8, GX_CLAMP, GX_CLAMP, GX_FALSE);
    GXInitTexObjLOD(&tex, GX_LINEAR, GX_LINEAR, 0, 0, 0, GX_FALSE, GX_FALSE, GX_ANISO_1);
    GXLoadTexObj(&tex, GX_TEXMAP0);
    GXSetTevColor(GX_TEVREG0, white);
    GXSetTevColorIn(GX_TEVSTAGE0, GX_CC_ZERO, GX_CC_TEXC, GX_CC_C0, GX_CC_ZERO);
    GXSetTevAlphaIn(GX_TEVSTAGE0, GX_CA_ZERO, GX_CA_TEXA, GX_CA_A0, GX_CA_ZERO);
    GXSetTevColorOp(GX_TEVSTAGE0, GX_TEV_ADD, GX_TB_ZERO, GX_CS_SCALE_1, GX_FALSE, GX_TEVPREV);
    GXSetTevAlphaOp(GX_TEVSTAGE0, GX_TEV_ADD, GX_TB_ZERO, GX_CS_SCALE_1, GX_FALSE, GX_TEVPREV);
    GXBegin(GX_QUADS, GX_VTXFMT0, 4);
    for (i = 0; i < 4; i++) {
        GXPosition3f32(x + uv[i][0] * side, -(y + uv[i][1] * side), z);
        GXTexCoord2f32(uv[i][0], uv[i][1]);
    }
    GXEnd();
}

/* A text line's top in menu units: the card's top plus `line` steps (letter units times the letter size). */
static float card_line_y(float line) { return card_k[1] + line * card_k[3] * card_k[2]; }

/* The text's render callback: the seats' and the party's icons, beside the text's own lines. */
static void card_icons_draw(void* object)
{
    HSD_GObj* gobj = object;
    HSD_Text* text = gobj != NULL ? gobj->user_data : NULL;
    const float side = card_k[4];
    int i;
    if (text == NULL || !lobby_page) return;
    for (i = 0; i < card.seats; ++i)
        card_quad(card.seat_char[i], card_k[0], card_line_y(2.6f + i * 1.35f) - side * 0.05f, side, text->pos_z);
    for (i = 0; i < card.party; ++i)
        card_quad(card.party_char[i], card_k[0] + i * (side + 0.2f), card_line_y(2.6f + 4 * 1.35f + 2.15f), side, text->pos_z);
}

static void card_free(void)
{
    if (card_text != NULL) HSD_SisLib_803A5CC4(card_text);
    card_text = NULL;
    card_row = -1;
}

static void card_frame(int row)
{
    const int option = mu_slippi_menu_option(row);
    static GXColor title_ink = { 255, 255, 255, 255 }, dim = { 200, 232, 240, 255 }, open_ink = { 150, 190, 200, 255 };
    float step, indent, y;
    int i, id;
    if (!lobby_page || option < MU_SLP_OPT_LOBBY0 || option >= MU_SLP_OPT_LOBBY0 + lobby_n) { card_free(); return; }
    if (card_text != NULL && row == card_row) return;
    card_free();
    card_fetch(row);
    {   /* MELEE_TEST_LP_CARD=<x>,<y>,<size>,<step>,<icon>,<indent>,<sx>,<sy> (hidden runs: to fit the card) */
        const char* s = mu_test_getenv("MELEE_TEST_LP_CARD");
        int k = 0;
        while (s != NULL && *s && k < 8) {
            float sign = 1.0f, whole = 0.0f, frac = 0.0f, div = 1.0f;
            if (*s == '-') { sign = -1.0f; ++s; }
            while (*s >= '0' && *s <= '9') whole = whole * 10.0f + (float) (*s++ - '0');
            if (*s == '.') { ++s; while (*s >= '0' && *s <= '9') { frac = frac * 10.0f + (float) (*s++ - '0'); div *= 10.0f; } }
            card_k[k++] = sign * (whole + frac / div);
            if (*s == ',') ++s; else break;
        }
    }
    card_text = HSD_SisLib_803A6754(0, mn_804D6BB4);
    if (card_text == NULL) return;
    card_text->pos_x = card_k[0];
    card_text->pos_y = card_k[1];
    card_text->pos_z = 17.0f;
    card_text->font_size.x = card_k[2];
    card_text->font_size.y = card_k[2];
    card_text->default_kerning = 1;
    card_text->default_alignment = 0;
    card_text->x34.x = card_k[6];
    card_text->x34.y = card_k[7];
    card_text->render_callback = card_icons_draw;
    step = card_k[3];
    indent = card_k[5];
    y = 0.0f;
    id = HSD_SisLib_803A6B98(card_text, 0.0f, y, card.name);
    HSD_SisLib_803A7548(card_text, id, card_k[6] * 1.3f, card_k[7] * 1.3f);   /* a sub-text's scale replaces the text's own */
    HSD_SisLib_803A74F0(card_text, id, &title_ink);
    y += step * 1.25f;
    id = HSD_SisLib_803A6B98(card_text, 0.0f, y, card.mode);
    HSD_SisLib_803A74F0(card_text, id, &dim);
    y = step * 2.6f;
    for (i = 0; i < card.seats; ++i, y += step * 1.35f) {
        id = HSD_SisLib_803A6B98(card_text, indent, y, card.seat_name[i]);
        if (card.seat_char[i] == 0xFF) HSD_SisLib_803A74F0(card_text, id, &open_ink);
    }
    y = step * (2.6f + 4 * 1.35f);
    if (card.rules[0]) {
        id = HSD_SisLib_803A6B98(card_text, 0.0f, y, card.rules);
        HSD_SisLib_803A74F0(card_text, id, &dim);
    }
    {   /* "Party 2/8": its size out of eight (owner 11-29), the slash as the font's own full-width one (the text
         * encoder drops a plain "/"), left of the icons' row. */
        char count[32];
        int n = 0;
        const char* w = "Party ";
        while (*w) count[n++] = *w++;
        count[n++] = (char) ('0' + (card.party % 10));
        count[n++] = (char) 0x81; count[n++] = (char) 0x5E;
        count[n++] = (char) ('0' + CARD_PARTY);
        count[n] = 0;
        id = HSD_SisLib_803A6B98(card_text, 0.0f, step * (2.6f + 4 * 1.35f + 0.85f), count);
        HSD_SisLib_803A74F0(card_text, id, &dim);
    }
    {   /* The party's open places: two "+" after its members at most (owner 11-29: not all eight, no clutter). */
        const float icon_units = (card_k[4] + 0.2f) / card_k[2];   /* one icon's step, in letter units */
        const int open = card.party < CARD_PARTY ? (CARD_PARTY - card.party < 2 ? CARD_PARTY - card.party : 2) : 0;
        for (i = 0; i < open; ++i) {
            static const char plus[] = { (char) 0x81, (char) 0x7B, 0 };   /* the font's own full-width plus */
            id = HSD_SisLib_803A6B98(card_text, (card.party + i) * icon_units + icon_units * 0.25f, step * (2.6f + 4 * 1.35f + 2.25f), plus);
            HSD_SisLib_803A74F0(card_text, id, &open_ink);
        }
    }
    card_row = row;
}
