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
static void lobby_desc_free(void)
{
    if (lobby_desc_text != NULL) HSD_SisLib_803A5CC4(lobby_desc_text);
    lobby_desc_text = NULL;
    lobby_desc_row = -1;
}
static void lobby_desc_frame(MainMenuData* data, int row)
{
    const char* words;
    if (!lobby_page) { lobby_desc_free(); return; }
    if (data->description != NULL) data->description->hidden = 1;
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
