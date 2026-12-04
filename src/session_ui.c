#include "kb_session_internal.h"

#include "kb_ball_texture.h"
#include "kb_font.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

#define VERSION_TEXT "v0.3.0"

/* Palette (display space). */
#define C_TEXT kb_rgb(238, 234, 224)
#define C_DIM kb_rgb(160, 158, 150)
#define C_GOLD kb_rgb(234, 188, 92)
#define C_RED kb_rgb(228, 96, 80)
#define C_GREEN kb_rgb(126, 214, 140)
#define C_CYAN kb_rgb(118, 204, 232)
#define C_PANEL kb_rgba(12, 15, 20, 214)
#define C_PANEL_EDGE kb_rgba(234, 188, 92, 90)
#define C_SHADOW kb_rgba(0, 0, 0, 170)

typedef struct ui {
    kb_session *s;
    kb_canvas *c;
    float w, h, u;
    bool contrast;
    bool no_banner;
} ui;

void kb_ui_add_hit(kb_session *s, float x, float y, float w, float h, int id)
{
    if (s->hit_count >= KB_MAX_HITS) return;
    s->hits[s->hit_count++] = (kb_hit_region){x, y, w, h, id};
}

static kb_text_style style(const ui *g, float size, uint32_t color)
{
    kb_text_style st = kb_text_style_make(size * g->u, color);
    st.shadow = C_SHADOW;
    st.shadow_offset = fmaxf(1.0f, size * g->u * 0.06f);
    return st;
}

static float text(const ui *g, float x, float y, float size, uint32_t color, kb_text_align align, const char *t)
{
    kb_text_style st = style(g, size, color);
    st.align = align;
    return kb_text_draw(g->c, &st, x, y, t);
}

static float text_w(const ui *g, float size, const char *t)
{
    kb_text_style st = style(g, size, 0);
    return kb_text_width(&st, t);
}

static void panel(const ui *g, float x, float y, float w, float h)
{
    kb_canvas_fill_round_rect(g->c, x + 4 * g->u, y + 6 * g->u, w, h, 14 * g->u, kb_rgba(0, 0, 0, 90));
    kb_canvas_gradient_round_rect(g->c, x, y, w, h, 14 * g->u, kb_rgba(22, 26, 34, g->contrast ? 250 : 226),
                                  kb_rgba(10, 12, 16, g->contrast ? 252 : 232));
    kb_canvas_stroke_round_rect(g->c, x, y, w, h, 14 * g->u, fmaxf(1.0f, 1.4f * g->u), C_PANEL_EDGE);
}

static void draw_star(kb_canvas *c, float cx, float cy, float r, uint32_t color)
{
    float px[10], py[10];
    for (int i = 0; i < 10; ++i) {
        float a = -1.5707963f + (float)i * 0.62831853f;
        float rr = i % 2 ? r * 0.45f : r;
        px[i] = cx + cosf(a) * rr;
        py[i] = cy + sinf(a) * rr;
    }
    for (int i = 0; i < 10; ++i) {
        int j = (i + 1) % 10;
        kb_canvas_triangle(c, cx, cy, px[i], py[i], px[j], py[j], color);
    }
}

static void draw_ball_icon(const ui *g, float cx, float cy, float r, uint8_t id, bool dim)
{
    kb_canvas *c = g->c;
    uint32_t base = kb_ball_color(id), white = kb_rgb(246, 243, 232);
    float a = dim ? 0.28f : 1.0f;
    kb_canvas_fill_circle(c, cx + r * 0.08f, cy + r * 0.12f, r, kb_rgba(0, 0, 0, (unsigned)(110 * a)));
    if (id >= 9) {
        kb_canvas_fill_circle(c, cx, cy, r, kb_color_alpha(white, a));
        kb_canvas_set_clip(c, (int)(cx - r - 1), (int)(cy - r * 0.55f), (int)(2 * r + 2), (int)(r * 1.1f + 1));
        kb_canvas_fill_circle(c, cx, cy, r, kb_color_alpha(base, a));
        kb_canvas_reset_clip(c);
    } else {
        kb_canvas_fill_circle(c, cx, cy, r, kb_color_alpha(base, a));
    }
    if (id != 0) {
        kb_canvas_fill_circle(c, cx, cy, r * 0.52f, kb_color_alpha(white, a));
        char num[4];
        (void)snprintf(num, sizeof num, "%u", (unsigned)id);
        kb_text_style st = kb_text_style_make(r * (id >= 10 ? 0.52f : 0.62f), kb_color_alpha(kb_rgb(20, 20, 24), a));
        st.align = KB_ALIGN_CENTER;
        st.weight = 0.16f;
        st.tracking = -0.05f;
        (void)kb_text_draw(c, &st, cx, cy + st.size * 0.5f, num);
    }
    kb_canvas_fill_circle(c, cx - r * 0.35f, cy - r * 0.38f, r * 0.22f, kb_rgba(255, 255, 255, (unsigned)(90 * a)));
}

/* --- menus ------------------------------------------------------------- */

static void menu_list(ui *g, kb_session_screen_id screen, const char **items, int n, float x, float y, float size,
                      float spacing, bool centered, float width)
{
    kb_session *s = g->s;
    int sel = s->sel[screen];
    for (int i = 0; i < n; ++i) {
        float row = y + (float)i * spacing * g->u;
        bool on = i == sel;
        float tw = text_w(g, size, items[i]);
        float left = centered ? x - (width > 0 ? width : tw) * 0.5f : x;
        float bw = width > 0 ? width : tw + 40 * g->u;
        float top = row - size * g->u - spacing * g->u * 0.22f;
        float bh = spacing * g->u * 0.92f;
        if (on) {
            kb_canvas_fill_round_rect(g->c, left - 18 * g->u, top, bw + 36 * g->u, bh, 8 * g->u,
                                      kb_rgba(234, 188, 92, 46));
            kb_canvas_fill_round_rect(g->c, left - 18 * g->u, top + bh * 0.2f, 4 * g->u, bh * 0.6f, 2 * g->u, C_GOLD);
        }
        text(g, centered ? x : left, row, size, on ? C_GOLD : C_TEXT, centered ? KB_ALIGN_CENTER : KB_ALIGN_LEFT,
             items[i]);
        kb_ui_add_hit(s, left - 18 * g->u, top, bw + 36 * g->u, bh, KB_HIT_MENU + i);
    }
}

static void ensure_title(kb_session *s, int w, int h)
{
    if (!s->title_loaded) return;
    if (s->title_scaled.px && s->title_scaled.width == w && s->title_scaled.height == h) return;
    kb_canvas_free(&s->title_scaled);
    if (!kb_canvas_init(&s->title_scaled, w, h)) return;
    kb_canvas_clear(&s->title_scaled, kb_rgb(8, 8, 10));
    kb_canvas_blit_cover(&s->title_scaled, &s->title_art, 1.0f);
    /* Darken the left side so the menu reads cleanly. */
    for (int x = 0; x < w; ++x) {
        float t = (float)x / (float)w;
        float a = t < 0.55f ? 0.78f * (1.0f - t / 0.55f) * (1.0f - t / 0.55f) + 0.05f : 0.05f;
        for (int y = 0; y < h; ++y) {
            uint32_t *p = &s->title_scaled.px[(size_t)y * (size_t)w + (size_t)x];
            *p = kb_color_mix(*p, kb_rgb(4, 5, 8), a) | UINT32_C(0xff000000);
        }
    }
    kb_canvas_vignette(&s->title_scaled, 0.45f);
}

static void backdrop(ui *g)
{
    kb_session *s = g->s;
    if (s->title_loaded) {
        ensure_title(s, g->c->width, g->c->height);
        if (s->title_scaled.px)
            memcpy(g->c->px, s->title_scaled.px, (size_t)g->c->width * (size_t)g->c->height * sizeof(uint32_t));
    } else {
        kb_canvas_fill_rect(g->c, 0, 0, g->w, g->h, kb_rgba(0, 0, 0, 110));
    }
}

static void logo(ui *g, float x, float y, float scale)
{
    kb_session *s = g->s;
    float em = 96 * g->u * scale;
    if (s->emblem_loaded) kb_canvas_blit(g->c, &s->emblem, x, y, em, em, 1.0f);
    float tx = x + (s->emblem_loaded ? em + 18 * g->u * scale : 0);
    kb_text_style st = style(g, 20 * scale, C_DIM);
    st.tracking = 0.42f;
    (void)kb_text_draw(g->c, &st, tx + 2 * g->u, y + em * 0.36f, "KILIX");
    st = style(g, 46 * scale, C_GOLD);
    st.weight = 0.15f;
    st.tracking = 0.08f;
    (void)kb_text_draw(g->c, &st, tx, y + em * 0.36f + 54 * g->u * scale, "BILLIARDS");
}

static void draw_title(ui *g)
{
    kb_session *s = g->s;
    backdrop(g);
    float x = 70 * g->u, y = 60 * g->u;
    logo(g, x, y, 1.0f);
    const char *items[12];
    int n = 0;
    kb_ses_menu_items(s, KB_SCREEN_TITLE, items, &n, 12);
    menu_list(g, KB_SCREEN_TITLE, items, n, x + 18 * g->u, y + 210 * g->u, 24, 44, false, 300 * g->u);
    if (s->have_save && s->sel[KB_SCREEN_TITLE] == 0) {
        char buf[96];
        const kb_game_save *sv = &s->save;
        (void)snprintf(buf, sizeof buf, "%s vs %s, shot %u", kb_pool_game_name(sv->state.type),
                       sv->opponent == KB_OPPONENT_CPU ? kb_ai_level_name((kb_ai_level)sv->level) : "a friend",
                       sv->state.shot_number + 1);
        text(g, x + 18 * g->u, g->h - 70 * g->u, 15, C_DIM, KB_ALIGN_LEFT, buf);
    }
    text(g, x + 18 * g->u, g->h - 40 * g->u, 14, C_DIM, KB_ALIGN_LEFT, "UP/DOWN choose   ENTER select   Q quit");
    text(g, g->w - 30 * g->u, g->h - 40 * g->u, 13, kb_rgba(200, 196, 186, 160), KB_ALIGN_RIGHT, VERSION_TEXT);
}

static void centered_panel(ui *g, float pw, float ph, float *px, float *py, const char *title)
{
    pw = fminf(pw * g->u, g->w - 24 * g->u);
    ph = fminf(ph * g->u, g->h - 24 * g->u);
    *px = (g->w - pw) * 0.5f;
    *py = (g->h - ph) * 0.5f;
    panel(g, *px, *py, pw, ph);
    if (title) {
        kb_text_style st = style(g, 28, C_GOLD);
        st.align = KB_ALIGN_CENTER;
        st.tracking = 0.06f;
        (void)kb_text_draw(g->c, &st, g->w * 0.5f, *py + 54 * g->u, title);
    }
}

static void draw_setup(ui *g)
{
    kb_session *s = g->s;
    backdrop(g);
    float px, py;
    centered_panel(g, 560, 420, &px, &py, s->setup_game ? "9-Ball" : "8-Ball");
    static const char *labels[] = {"Game", "Opponent", "Difficulty"};
    const char *values[3] = {s->setup_game ? "9-Ball" : "8-Ball",
                             s->setup_opponent == KB_OPPONENT_CPU ? "Computer" : "Friend (same screen)",
                             kb_ai_level_name((kb_ai_level)s->setup_level)};
    float y = py + 120 * g->u;
    int sel = s->sel[KB_SCREEN_SETUP];
    for (int i = 0; i < 3; ++i) {
        bool hidden = i == 2 && s->setup_opponent != KB_OPPONENT_CPU;
        bool on = sel == i;
        float top = y - 30 * g->u;
        if (on) kb_canvas_fill_round_rect(g->c, px + 24 * g->u, top, 512 * g->u, 44 * g->u, 8 * g->u, kb_rgba(234, 188, 92, 40));
        text(g, px + 44 * g->u, y, 20, hidden ? C_DIM : C_TEXT, KB_ALIGN_LEFT, labels[i]);
        if (!hidden) {
            char v[64];
            (void)snprintf(v, sizeof v, "<  %s  >", values[i]);
            text(g, px + 516 * g->u, y, 20, on ? C_GOLD : C_TEXT, KB_ALIGN_RIGHT, v);
        } else {
            text(g, px + 516 * g->u, y, 18, C_DIM, KB_ALIGN_RIGHT, "-");
        }
        kb_ui_add_hit(s, px + 24 * g->u, top, 512 * g->u, 44 * g->u, KB_HIT_MENU + i);
        y += 54 * g->u;
    }
    static const char *blurb[KB_AI_LEVEL_COUNT] = {
        "Learning the game. Misses often and never plays safe.",
        "Pots the easy ones and thinks a little about position.",
        "Solid shot-maker who plays safeties when stuck.",
        "Rarely misses and plans the next shot. Good luck."};
    if (s->setup_opponent == KB_OPPONENT_CPU) {
        kb_text_style st = style(g, 15, C_DIM);
        (void)kb_text_draw_wrapped(g->c, &st, px + 44 * g->u, y, 470 * g->u, 22 * g->u, blurb[s->setup_level]);
    } else {
        kb_text_style st = style(g, 15, C_DIM);
        (void)kb_text_draw_wrapped(g->c, &st, px + 44 * g->u, y, 470 * g->u, 22 * g->u,
                                   "Two players take turns at the same keyboard and mouse.");
    }
    const char *items[2] = {"Start", "Back"};
    float by = py + 360 * g->u;
    for (int i = 0; i < 2; ++i) {
        bool on = sel == 3 + i;
        float bx = g->w * 0.5f + (i == 0 ? -170 : 20) * g->u;
        kb_canvas_fill_round_rect(g->c, bx, by - 32 * g->u, 150 * g->u, 46 * g->u, 10 * g->u,
                                  on ? kb_rgba(234, 188, 92, 230) : kb_rgba(255, 255, 255, 30));
        text(g, bx + 75 * g->u, by, 20, on ? kb_rgb(20, 16, 10) : C_TEXT, KB_ALIGN_CENTER, items[i]);
        kb_ui_add_hit(s, bx, by - 32 * g->u, 150 * g->u, 46 * g->u, KB_HIT_MENU + 3 + i);
    }
    text(g, g->w * 0.5f, g->h - 30 * g->u, 14, C_DIM, KB_ALIGN_CENTER, "LEFT/RIGHT change   ENTER start   ESC back");
}

static void draw_settings(ui *g)
{
    kb_session *s = g->s;
    if (!s->play.active) backdrop(g);
    else kb_canvas_fill_rect(g->c, 0, 0, g->w, g->h, kb_rgba(0, 0, 0, 120));
    float px, py;
    int n = kb_ses_setting_count();
    centered_panel(g, 620, 120 + 38 * (float)n, &px, &py, "Settings");
    float y = py + 104 * g->u;
    int sel = s->sel[KB_SCREEN_SETTINGS];
    for (int i = 0; i < n; ++i) {
        char value[48];
        const char *label = kb_ses_setting_label(s, i, value, sizeof value);
        bool on = sel == i;
        float top = y - 27 * g->u;
        if (on) kb_canvas_fill_round_rect(g->c, px + 22 * g->u, top, 576 * g->u, 36 * g->u, 7 * g->u, kb_rgba(234, 188, 92, 40));
        text(g, px + 44 * g->u, y, 18, on ? C_GOLD : C_TEXT, KB_ALIGN_LEFT, label);
        if (value[0]) {
            char v[64];
            (void)snprintf(v, sizeof v, on ? "<  %s  >" : "%s", value);
            text(g, px + 578 * g->u, y, 18, on ? C_GOLD : C_DIM, KB_ALIGN_RIGHT, v);
        }
        kb_ui_add_hit(s, px + 22 * g->u, top, 576 * g->u, 36 * g->u, KB_HIT_MENU + i);
        y += 38 * g->u;
    }
    text(g, g->w * 0.5f, fminf(g->h - 14 * g->u, py + (120 + 38 * (float)n) * g->u + 30 * g->u), 14, C_DIM,
         KB_ALIGN_CENTER, "UP/DOWN choose   LEFT/RIGHT change   ESC back");
}

static const char *help_titles[] = {"Controls", "Mouse and Gamepad", "8-Ball Rules", "9-Ball Rules", "Aiming and Spin"};
static const char *help_text[][14] = {
    {"LEFT / RIGHT or A / D   aim (hold to speed up)", "SHIFT + aim or F   fine aim",
     "UP / DOWN   set power", "SPACE or ENTER   shoot, then fast forward / skip", "I J K L   cue tip (spin), U centres it",
     "[  ]   choose the pocket for the 8", "TAB or O   overhead view", "C V   orbit,  W S   tilt,  - =   zoom",
     "G   aim assist level", "R   instant replay of the last shot", "M   move the cue ball (break, practice)",
     "N   new rack (practice)    BACKSPACE   undo (practice)", "ESC or P   pause menu    H   this help", NULL},
    {"Mouse: drag on the table to aim at the pointer.", "Click or drag the power bar to set power.",
     "Click the cue-ball widget to set spin.", "Click SHOOT to play the shot.",
     "Ball in hand: drag the cue ball and release to place it.", "Right-drag to orbit the camera, wheel to zoom.", "",
     "Gamepad: left stick aims (left/right) and sets power", "(up/down). A shoots, B goes back.",
     "D-pad sets spin, X centres it. Y switches the view,", "the right stick moves the camera, shoulders pick",
     "the pocket for the 8. Start pauses, Select is help.", NULL},
    {"Break: any ball may be hit. Four balls must reach a rail", "or one must drop, or it is a foul.",
     "The table stays open after the break. Pot a solid (1-7) or", "a stripe (9-15) to claim that group.",
     "Hit one of your own balls first, then a ball must reach a", "rail or drop. Otherwise it is a foul.",
     "A foul gives your opponent ball in hand anywhere", "(behind the line after a break scratch).",
     "Clear your group, then pot the 8 in the pocket you call.", "The 8 early, in the wrong pocket or with a foul loses.",
     "The 8 on the break is spotted again.", NULL},
    {"Racked 1 to 9 in a diamond, the 1 at the front.", "Always hit the lowest-numbered ball first.",
     "Any ball potted on a legal shot keeps you at the table.", "Pot the 9 on any legal shot, even the break, to win.",
     "After a foul your opponent has ball in hand anywhere.", "The 9 potted on a foul is spotted again.",
     "Three fouls in a row lose the game.", NULL},
    {"The dashed line runs to the first ball you will hit.", "The ring shows where the cue ball meets it.",
     "The gold line is the object ball's path; the blue line", "is where the cue ball goes after contact.",
     "Strike high (I) for follow: the cue ball rolls on.", "Strike low (K) for draw: it spins back.",
     "Centre-low stops it dead on a straight shot (stun).", "Side spin (J / L) changes the angle off a cushion.",
     "Aim assist shows more for easier CPU levels; set it", "in Settings or cycle it with G.", NULL},
};

int kb_ui_help_pages(void) { return (int)(sizeof help_titles / sizeof help_titles[0]); }

static void draw_help(ui *g)
{
    kb_session *s = g->s;
    if (!s->play.active) backdrop(g);
    else kb_canvas_fill_rect(g->c, 0, 0, g->w, g->h, kb_rgba(0, 0, 0, 130));
    float px, py;
    int page = s->help_page % kb_ui_help_pages();
    centered_panel(g, 760, 560, &px, &py, help_titles[page]);
    float y = py + 108 * g->u;
    for (int i = 0; help_text[page][i]; ++i) {
        text(g, px + 50 * g->u, y, 16, C_TEXT, KB_ALIGN_LEFT, help_text[page][i]);
        y += 30 * g->u;
    }
    char pg[32];
    (void)snprintf(pg, sizeof pg, "Page %d of %d", page + 1, kb_ui_help_pages());
    float by = py + 560 * g->u - 34 * g->u;
    if (by > g->h - 20 * g->u) by = g->h - 20 * g->u;
    text(g, g->w * 0.5f, by, 15, C_DIM, KB_ALIGN_CENTER, pg);
    text(g, px + 40 * g->u, by, 15, C_GOLD, KB_ALIGN_LEFT, "< Prev");
    text(g, px + 720 * g->u, by, 15, C_GOLD, KB_ALIGN_RIGHT, "Next >");
    kb_ui_add_hit(s, px + 30 * g->u, by - 26 * g->u, 110 * g->u, 36 * g->u, KB_HIT_HELP_PREV);
    kb_ui_add_hit(s, px + 620 * g->u, by - 26 * g->u, 110 * g->u, 36 * g->u, KB_HIT_HELP_NEXT);
    text(g, g->w * 0.5f, fminf(g->h - 12 * g->u, by + 34 * g->u), 13, C_DIM, KB_ALIGN_CENTER,
         "LEFT/RIGHT page   ESC back");
}

static void draw_stats(ui *g)
{
    kb_session *s = g->s;
    const kb_stats *st = &s->stats;
    backdrop(g);
    float px, py;
    centered_panel(g, 700, 500, &px, &py, "Statistics");
    float y = py + 110 * g->u;
    float col[3] = {px + 60 * g->u, px + 380 * g->u, px + 560 * g->u};
    text(g, col[0], y, 15, C_DIM, KB_ALIGN_LEFT, "VS COMPUTER");
    text(g, col[1], y, 15, C_DIM, KB_ALIGN_CENTER, "8-BALL");
    text(g, col[2], y, 15, C_DIM, KB_ALIGN_CENTER, "9-BALL");
    y += 34 * g->u;
    for (int l = 0; l < KB_AI_LEVEL_COUNT; ++l) {
        char a[32], b[32];
        (void)snprintf(a, sizeof a, "%u - %u", st->won[0][l], st->played[0][l] - st->won[0][l]);
        (void)snprintf(b, sizeof b, "%u - %u", st->won[1][l], st->played[1][l] - st->won[1][l]);
        text(g, col[0], y, 18, C_TEXT, KB_ALIGN_LEFT, kb_ai_level_name((kb_ai_level)l));
        text(g, col[1], y, 18, C_TEXT, KB_ALIGN_CENTER, a);
        text(g, col[2], y, 18, C_TEXT, KB_ALIGN_CENTER, b);
        y += 32 * g->u;
    }
    y += 16 * g->u;
    unsigned stars = 0;
    for (unsigned i = 0; i < KB_CHALLENGE_SLOTS; ++i) stars += st->stars[i];
    char lines[8][64];
    (void)snprintf(lines[0], 64, "Games with a friend: %u", st->local_games);
    (void)snprintf(lines[1], 64, "Shots: %u    Balls potted: %u", st->shots, st->pots);
    (void)snprintf(lines[2], 64, "Accuracy: %u%%    Fouls: %u", st->shots ? st->pots * 100u / st->shots : 0u, st->fouls);
    (void)snprintf(lines[3], 64, "Best run: %u    Win streak: %u (best %u)", st->best_run, st->win_streak, st->best_streak);
    (void)snprintf(lines[4], 64, "Practice racks cleared: %u    Best: %u shots", st->practice_racks, st->practice_best);
    (void)snprintf(lines[5], 64, "Trick shot stars: %u of %u", stars, kb_challenge_count() * 3u);
    for (int i = 0; i < 6; ++i) {
        text(g, col[0], y, 17, C_TEXT, KB_ALIGN_LEFT, lines[i]);
        y += 30 * g->u;
    }
    text(g, g->w * 0.5f, fminf(g->h - 14 * g->u, py + 500 * g->u + 30 * g->u), 14, C_DIM, KB_ALIGN_CENTER,
         "ESC back");
}

static void draw_challenges(ui *g)
{
    kb_session *s = g->s;
    backdrop(g);
    float px, py;
    unsigned n = kb_challenge_count();
    centered_panel(g, 720, 150 + 34 * (float)(n + 1), &px, &py, "Trick Shots");
    float y = py + 100 * g->u;
    int sel = s->sel[KB_SCREEN_CHALLENGES];
    for (unsigned i = 0; i <= n; ++i) {
        bool on = sel == (int)i;
        float top = y - 25 * g->u;
        if (on) kb_canvas_fill_round_rect(g->c, px + 22 * g->u, top, 676 * g->u, 33 * g->u, 7 * g->u, kb_rgba(234, 188, 92, 40));
        if (i == n) {
            text(g, px + 44 * g->u, y, 17, on ? C_GOLD : C_TEXT, KB_ALIGN_LEFT, "Back");
        } else {
            const kb_challenge *c = kb_challenge_get(i);
            char name[64];
            (void)snprintf(name, sizeof name, "%2u. %s", i + 1, c->name);
            text(g, px + 44 * g->u, y, 17, on ? C_GOLD : C_TEXT, KB_ALIGN_LEFT, name);
            uint8_t stars = i < KB_CHALLENGE_SLOTS ? s->stats.stars[i] : 0;
            for (int k = 0; k < 3; ++k)
                draw_star(g->c, px + (float)(590 + 30 * k) * g->u, y - 8 * g->u, 11 * g->u,
                          k < stars ? C_GOLD : kb_rgba(255, 255, 255, 40));
        }
        kb_ui_add_hit(s, px + 22 * g->u, top, 676 * g->u, 33 * g->u, KB_HIT_MENU + (int)i);
        y += 34 * g->u;
    }
    if (sel >= 0 && sel < (int)n) {
        const kb_challenge *c = kb_challenge_get((unsigned)sel);
        char info[160];
        (void)snprintf(info, sizeof info, "%s  Par %u, %u shots allowed.", c->goal, c->par, c->limit);
        kb_text_style st = style(g, 15, C_DIM);
        (void)kb_text_draw_wrapped(g->c, &st, px + 44 * g->u, y + 12 * g->u, 640 * g->u, 22 * g->u, info);
    }
}

/* --- in-game HUD ------------------------------------------------------- */

static void player_card(ui *g, int player, float x, float y, float w, bool right)
{
    kb_session *s = g->s;
    kb_play *p = &s->play;
    bool active = p->state.player == player && p->state.phase != KB_POOL_GAME_OVER;
    float h = 74 * g->u;
    kb_canvas_fill_round_rect(g->c, x + 3 * g->u, y + 4 * g->u, w, h, 12 * g->u, kb_rgba(0, 0, 0, 80));
    kb_canvas_fill_round_rect(g->c, x, y, w, h, 12 * g->u, active ? kb_rgba(30, 26, 18, 222) : kb_rgba(12, 14, 18, 190));
    if (active) kb_canvas_stroke_round_rect(g->c, x, y, w, h, 12 * g->u, 2 * g->u, C_GOLD);
    float tx = right ? x + w - 16 * g->u : x + 16 * g->u;
    kb_text_align al = right ? KB_ALIGN_RIGHT : KB_ALIGN_LEFT;
    text(g, tx, y + 28 * g->u, 18, active ? C_GOLD : C_TEXT, al, kb_ses_player_name(s, player));
    char sub[64] = "";
    uint16_t balls = 0;
    if (p->type == KB_GAME_EIGHT_BALL) {
        kb_group grp = p->state.group[player];
        if (grp == KB_GROUP_OPEN) {
            if (p->state.phase != KB_POOL_BREAK) (void)snprintf(sub, sizeof sub, "Open table");
            else if (p->state.player == player) (void)snprintf(sub, sizeof sub, "To break");
        } else {
            unsigned left = kb_pool_group_remaining(&p->world, grp);
            if (left == 0) (void)snprintf(sub, sizeof sub, "On the 8");
            balls = grp == KB_GROUP_SOLIDS ? 0x00fe : 0xfe00;
        }
    } else if (p->type == KB_GAME_NINE_BALL) {
        if (p->state.fouls[player]) (void)snprintf(sub, sizeof sub, "Fouls: %u", p->state.fouls[player]);
        else (void)snprintf(sub, sizeof sub, "Pots: %u", p->pots[player]);
    }
    if (balls) {
        float r = 9.5f * g->u, step = r * 2.25f;
        float bx = right ? x + w - 16 * g->u - r : x + 16 * g->u + r;
        for (unsigned i = 1; i < 16; ++i) {
            if (!(balls & (1u << i))) continue;
            bool down = !p->world.balls[i].active || p->world.balls[i].pocketed;
            draw_ball_icon(g, bx, y + 52 * g->u, r, (uint8_t)i, down);
            bx += right ? -step : step;
        }
        if (sub[0]) text(g, right ? x + 16 * g->u : x + w - 16 * g->u, y + 28 * g->u, 14, C_GOLD,
                         right ? KB_ALIGN_LEFT : KB_ALIGN_RIGHT, sub);
    } else {
        text(g, tx, y + 56 * g->u, 14, C_DIM, al, sub);
    }
}

static void nine_ball_rail(ui *g, float cx, float y)
{
    kb_play *p = &g->s->play;
    float r = 11 * g->u, step = r * 2.3f;
    float x = cx - step * 4.0f;
    uint16_t legal = kb_pool_legal_targets(&p->state, &p->world);
    for (uint8_t i = 1; i <= 9; ++i) {
        bool down = !p->world.balls[i].active || p->world.balls[i].pocketed;
        if (legal & (1u << i)) kb_canvas_ring(g->c, x, y, r * 1.35f, 2 * g->u, C_GOLD);
        draw_ball_icon(g, x, y, r, i, down);
        x += step;
    }
}

static void power_and_spin(ui *g)
{
    kb_session *s = g->s;
    kb_play *p = &s->play;
    float u = g->u;
    float x = 26 * u, y = g->h - 96 * u;
    kb_canvas_fill_round_rect(g->c, x - 12 * u, y - 18 * u, 420 * u, 96 * u, 14 * u, kb_rgba(10, 12, 16, 190));
    /* Spin widget: the cue ball seen from behind, with the tip position. */
    float sr = 30 * u, scx = x + sr + 4 * u, scy = y + 30 * u;
    kb_canvas_fill_circle(g->c, scx, scy, sr, kb_rgb(240, 236, 224));
    kb_canvas_ring(g->c, scx, scy, sr, 1.5f * u, kb_rgba(0, 0, 0, 120));
    kb_canvas_line(g->c, scx - sr * 0.8f, scy, scx + sr * 0.8f, scy, 1 * u, kb_rgba(0, 0, 0, 50));
    kb_canvas_line(g->c, scx, scy - sr * 0.8f, scx, scy + sr * 0.8f, 1 * u, kb_rgba(0, 0, 0, 50));
    float tx = scx + (float)p->tip_x * sr, ty = scy - (float)p->tip_y * sr;
    kb_canvas_fill_circle(g->c, tx, ty, 6 * u, C_RED);
    kb_canvas_ring(g->c, tx, ty, 6 * u, 1.2f * u, kb_rgb(255, 255, 255));
    kb_ui_add_hit(s, scx - sr, scy - sr, 2 * sr, 2 * sr, KB_HIT_SPIN);
    /* Power bar. */
    float bx = scx + sr + 22 * u, bw = 230 * u, by = y + 18 * u, bh = 22 * u;
    kb_canvas_fill_round_rect(g->c, bx, by, bw, bh, bh * 0.5f, kb_rgba(255, 255, 255, 30));
    float pw = (float)p->power;
    if (pw > 0.005f) {
        uint32_t col = kb_color_mix(kb_rgb(110, 200, 120), kb_rgb(232, 86, 64), pw);
        kb_canvas_gradient_round_rect(g->c, bx, by, fmaxf(bh, bw * pw), bh, bh * 0.5f, kb_color_mix(col, kb_rgb(255, 255, 255), 0.25f), col);
    }
    for (int i = 1; i < 10; ++i) {
        float tx2 = bx + bw * (float)i / 10.0f;
        kb_canvas_line(g->c, tx2, by + bh * 0.25f, tx2, by + bh * 0.75f, 1 * u, kb_rgba(0, 0, 0, 70));
    }
    kb_ui_add_hit(s, bx, by - 6 * u, bw, bh + 12 * u, KB_HIT_POWER);
    char label[32];
    (void)snprintf(label, sizeof label, "POWER %d%%", (int)(pw * 100.0f + 0.5f));
    text(g, bx, by - 8 * u, 13, C_DIM, KB_ALIGN_LEFT, label);
    if (fabs(p->tip_x) > 0.01 || fabs(p->tip_y) > 0.01) {
        const char *kind = p->tip_y > 0.2 ? "FOLLOW" : (p->tip_y < -0.2 ? "DRAW" : "SIDE");
        text(g, bx + bw, by - 8 * u, 13, C_CYAN, KB_ALIGN_RIGHT, kind);
    }
    /* Shoot button. */
    bool human = kb_ses_human_turn(s);
    bool can = human && (p->phase == KB_TURN_AIM || p->phase == KB_TURN_PLACE);
    float sx = bx + bw + 14 * u, sw = 100 * u, sy = by - 6 * u, sh = 34 * u;
    kb_canvas_fill_round_rect(g->c, sx, sy, sw, sh, 9 * u, can ? kb_rgba(234, 188, 92, 235) : kb_rgba(255, 255, 255, 30));
    text(g, sx + sw * 0.5f, sy + sh * 0.5f + 7 * u, 16, can ? kb_rgb(24, 18, 10) : C_DIM, KB_ALIGN_CENTER,
         p->phase == KB_TURN_PLACE ? "PLACE" : "SHOOT");
    kb_ui_add_hit(s, sx, sy, sw, sh, KB_HIT_SHOOT);
    text(g, bx, by + bh + 26 * u, 13, C_DIM, KB_ALIGN_LEFT, "UP/DOWN power   I J K L spin");
}

static void hints(ui *g)
{
    kb_session *s = g->s;
    kb_play *p = &s->play;
    if (!s->prefs.show_hints || g->w < 760 * g->u) return;
    const char *lines[5];
    int n = 0;
    if (p->phase == KB_TURN_PLACE) {
        lines[n++] = "Ball in hand";
        lines[n++] = "ARROWS / drag   move";
        lines[n++] = "ENTER   place";
    } else {
        lines[n++] = "LEFT/RIGHT  aim   SHIFT fine";
        lines[n++] = "SPACE  shoot   TAB  view";
        if (p->state.phase == KB_POOL_BREAK || (p->type == KB_GAME_PRACTICE && p->challenge < 0))
            lines[n++] = "M  move cue ball";
        if (p->type == KB_GAME_PRACTICE && p->challenge < 0) lines[n++] = "N  new rack   BKSP  undo";
        lines[n++] = "H  help   ESC  menu";
    }
    float y = g->h - 26 * g->u - (float)(n - 1) * 22 * g->u;
    for (int i = 0; i < n; ++i) {
        text(g, g->w - 26 * g->u, y, 13, i == 0 && p->phase == KB_TURN_PLACE ? C_GOLD : kb_rgba(220, 216, 206, 200),
             KB_ALIGN_RIGHT, lines[i]);
        y += 22 * g->u;
    }
}

static void draw_banner(ui *g)
{
    kb_session *s = g->s;
    if (g->no_banner) return;
    if (s->banner_t >= s->banner_len || (!s->banner[0] && !s->banner_sub[0])) return;
    double t = s->banner_t, fade = fmin(fmin(t / 0.18, (s->banner_len - t) / 0.35), 1.0);
    if (fade <= 0) return;
    float a = (float)fade;
    float y = g->h * 0.30f;
    float big = 46, small = 19;
    float w1 = s->banner[0] ? text_w(g, big, s->banner) : 0, w2 = s->banner_sub[0] ? text_w(g, small, s->banner_sub) : 0;
    float bw = fmaxf(w1, w2) + 90 * g->u;
    float bh = (s->banner[0] ? 70 : 0) * g->u + (s->banner_sub[0] ? 42 : 0) * g->u + 20 * g->u;
    float top = y - (s->banner[0] ? 58 : 34) * g->u;
    kb_canvas_fill_round_rect(g->c, (g->w - bw) * 0.5f, top, bw, bh, 16 * g->u, kb_rgba(8, 10, 14, (unsigned)(190 * a)));
    kb_canvas_fill_round_rect(g->c, (g->w - bw) * 0.5f + 20 * g->u, top + 2 * g->u, bw - 40 * g->u, 3 * g->u, 2 * g->u,
                              kb_color_alpha(s->banner_rgb, 0.8f * a));
    if (s->banner[0]) {
        kb_text_style st = style(g, big, kb_color_alpha(s->banner_rgb, a));
        st.align = KB_ALIGN_CENTER;
        st.weight = 0.14f;
        st.shadow = kb_rgba(0, 0, 0, (unsigned)(160 * a));
        (void)kb_text_draw(g->c, &st, g->w * 0.5f, y, s->banner);
        y += 42 * g->u;
    }
    if (s->banner_sub[0]) {
        kb_text_style st = style(g, small, kb_color_alpha(C_TEXT, a));
        st.align = KB_ALIGN_CENTER;
        st.shadow = kb_rgba(0, 0, 0, (unsigned)(160 * a));
        (void)kb_text_draw(g->c, &st, g->w * 0.5f, y, s->banner_sub);
    }
}

static void challenge_card(ui *g)
{
    kb_session *s = g->s;
    kb_play *p = &s->play;
    const kb_challenge *c = kb_challenge_get((unsigned)p->challenge);
    float x = 20 * g->u, y = 18 * g->u, w = fminf(540 * g->u, g->w - 90 * g->u);
    bool hint = p->challenge_shots == 0 && p->phase == KB_TURN_AIM;
    kb_canvas_fill_round_rect(g->c, x, y, w, (hint ? 124 : 96) * g->u, 12 * g->u, kb_rgba(12, 14, 18, 200));
    char t[96];
    (void)snprintf(t, sizeof t, "Trick shot %d: %s", p->challenge + 1, c->name);
    text(g, x + 16 * g->u, y + 28 * g->u, 18, C_GOLD, KB_ALIGN_LEFT, t);
    text(g, x + 16 * g->u, y + 54 * g->u, 14, C_TEXT, KB_ALIGN_LEFT, c->goal);
    (void)snprintf(t, sizeof t, "Shot %u of %u   Par %u   Attempt %u", p->challenge_shots + 1 > c->limit ? c->limit : p->challenge_shots + 1,
                   c->limit, c->par, p->challenge_attempts);
    text(g, x + 16 * g->u, y + 80 * g->u, 13, C_DIM, KB_ALIGN_LEFT, t);
    if (hint) text(g, x + 16 * g->u, y + 106 * g->u, 14, C_CYAN, KB_ALIGN_LEFT, c->hint);
}

static void draw_hud(ui *g)
{
    kb_session *s = g->s;
    kb_play *p = &s->play;
    float u = g->u;
    if (p->attract) {
        kb_canvas_fill_rect(g->c, 0, g->h - 64 * u, g->w, 64 * u, kb_rgba(0, 0, 0, 120));
        logo(g, 22 * u, g->h - 140 * u, 0.55f);
        float pulse = 0.6f + 0.4f * sinf((float)s->time * 3.0f);
        text(g, g->w - 30 * u, g->h - 24 * u, 18, kb_color_alpha(C_GOLD, pulse), KB_ALIGN_RIGHT, "PRESS ANY KEY");
        text(g, g->w * 0.5f, 40 * u, 15, C_DIM, KB_ALIGN_CENTER, "DEMO");
        draw_banner(g);
        return;
    }
    if (p->challenge >= 0) {
        challenge_card(g);
    } else if (p->type == KB_GAME_PRACTICE) {
        float w = 260 * u;
        kb_canvas_fill_round_rect(g->c, 20 * u, 18 * u, w, 70 * u, 12 * u, kb_rgba(12, 14, 18, 190));
        text(g, 36 * u, 46 * u, 18, C_GOLD, KB_ALIGN_LEFT, "Practice");
        char t[64];
        unsigned left = 0;
        for (unsigned i = 1; i < 16; ++i) left += p->world.balls[i].active && !p->world.balls[i].pocketed;
        (void)snprintf(t, sizeof t, "Shots %u   Balls left %u", p->shots[0], left);
        text(g, 36 * u, 72 * u, 14, C_DIM, KB_ALIGN_LEFT, t);
    } else {
        float cw = fminf(330 * u, (g->w - 60 * u) * 0.5f);
        player_card(g, 0, 20 * u, 18 * u, cw, false);
        player_card(g, 1, g->w - 20 * u - cw, 18 * u, cw, true);
        char title[64];
        (void)snprintf(title, sizeof title, "%s", kb_pool_game_name(p->type));
        text(g, g->w * 0.5f, 40 * u, 16, C_DIM, KB_ALIGN_CENTER, title);
        if (p->type == KB_GAME_NINE_BALL && g->w > 2 * cw + 260 * u) nine_ball_rail(g, g->w * 0.5f, 70 * u);
    }
    /* Pause button. */
    if (p->challenge >= 0 || p->type == KB_GAME_PRACTICE) {
        float bx = g->w - 62 * u, by = 22 * u;
        kb_canvas_fill_round_rect(g->c, bx, by, 40 * u, 40 * u, 9 * u, kb_rgba(12, 14, 18, 190));
        kb_canvas_fill_rect(g->c, bx + 13 * u, by + 11 * u, 5 * u, 18 * u, C_TEXT);
        kb_canvas_fill_rect(g->c, bx + 22 * u, by + 11 * u, 5 * u, 18 * u, C_TEXT);
        kb_ui_add_hit(s, bx, by, 40 * u, 40 * u, KB_HIT_PAUSE);
    }
    bool human = kb_ses_human_turn(s);
    if (p->replaying) {
        float pulse = 0.55f + 0.45f * sinf((float)s->time * 5.0f);
        kb_canvas_fill_circle(g->c, g->w * 0.5f - 52 * u, g->h - 46 * u, 7 * u, kb_color_alpha(C_RED, pulse));
        text(g, g->w * 0.5f - 38 * u, g->h - 38 * u, 20, C_TEXT, KB_ALIGN_LEFT, "REPLAY");
    } else if (human && (p->phase == KB_TURN_AIM || p->phase == KB_TURN_PLACE)) {
        power_and_spin(g);
        hints(g);
        if (kb_pool_on_eight(&p->state, &p->world)) {
            const char *msg = p->called_pocket >= 0 ? "Pocket called for the 8.   [ ] to change"
                                                    : "Call a pocket for the 8 with [ or ]";
            text(g, g->w * 0.5f, g->h - 130 * u, 16, C_GOLD, KB_ALIGN_CENTER, msg);
        }
        if (p->phase == KB_TURN_PLACE) {
            const char *msg = p->place_kitchen ? "Place the cue ball behind the head string" : "Ball in hand: place the cue ball";
            text(g, g->w * 0.5f, g->h - 130 * u, 17, C_GOLD, KB_ALIGN_CENTER, msg);
        }
    } else if (p->phase == KB_TURN_THINK || p->phase == KB_TURN_CPU_AIM || p->phase == KB_TURN_CPU_PLACE) {
        int dots = (int)(s->time * 3.0) % 4;
        char msg[48];
        (void)snprintf(msg, sizeof msg, "%s is thinking%.*s", kb_ses_player_name(s, p->state.player), dots, "...");
        if (p->phase != KB_TURN_THINK)
            (void)snprintf(msg, sizeof msg, "%s is lining up", kb_ses_player_name(s, p->state.player));
        float tw = text_w(g, 17, msg) + 40 * u;
        kb_canvas_fill_round_rect(g->c, (g->w - tw) * 0.5f, g->h - 74 * u, tw, 40 * u, 10 * u, kb_rgba(10, 12, 16, 190));
        text(g, g->w * 0.5f - text_w(g, 17, msg) * 0.5f, g->h - 47 * u, 17, C_TEXT, KB_ALIGN_LEFT, msg);
        if (!p->attract && !p->hurry && (!p->cpu[0] || !p->cpu[1]))
            text(g, g->w * 0.5f, g->h - 20 * u, 13, C_DIM, KB_ALIGN_CENTER, "SPACE  hurry up");
    } else if (p->phase == KB_TURN_MOVING && !p->skip && !p->attract) {
        text(g, g->w * 0.5f, g->h - 30 * u, 13, C_DIM, KB_ALIGN_CENTER,
             p->fast ? "SPACE  skip to the end" : "SPACE  fast forward");
    }
    draw_banner(g);
}

static void draw_pause(ui *g)
{
    kb_session *s = g->s;
    kb_canvas_fill_rect(g->c, 0, 0, g->w, g->h, kb_rgba(0, 0, 0, 120));
    float px, py;
    const char *items[12];
    int n = 0;
    kb_ses_menu_items(s, KB_SCREEN_PAUSE, items, &n, 12);
    centered_panel(g, 420, 130 + 46 * (float)n, &px, &py, "Paused");
    menu_list(g, KB_SCREEN_PAUSE, items, n, g->w * 0.5f, py + 120 * g->u, 22, 46, true, 260 * g->u);
}

static void stat_row(ui *g, float y, const char *label, unsigned a, unsigned b, float px, float pw, bool two)
{
    char va[16], vb[16];
    (void)snprintf(va, sizeof va, "%u", a);
    (void)snprintf(vb, sizeof vb, "%u", b);
    text(g, px + pw * 0.5f, y, 16, C_DIM, KB_ALIGN_CENTER, label);
    text(g, px + pw * 0.22f, y, 18, C_TEXT, KB_ALIGN_CENTER, va);
    if (two) text(g, px + pw * 0.78f, y, 18, C_TEXT, KB_ALIGN_CENTER, vb);
}

static void draw_game_over(ui *g)
{
    kb_session *s = g->s;
    kb_play *p = &s->play;
    if (p->replaying) {
        draw_hud(g);
        return;
    }
    kb_canvas_fill_rect(g->c, 0, 0, g->w, g->h, kb_rgba(0, 0, 0, 110));
    const char *items[12];
    int n = 0;
    kb_ses_menu_items(s, KB_SCREEN_GAME_OVER, items, &n, 12);
    float px, py;
    if (p->challenge >= 0) {
        centered_panel(g, 520, 260 + 46 * (float)n, &px, &py, "Challenge Complete");
        const kb_challenge *c = kb_challenge_get((unsigned)p->challenge);
        text(g, g->w * 0.5f, py + 96 * g->u, 18, C_TEXT, KB_ALIGN_CENTER, c->name);
        for (int k = 0; k < 3; ++k)
            draw_star(g->c, g->w * 0.5f + (float)(k - 1) * 56 * g->u, py + 150 * g->u, 24 * g->u,
                      k < p->challenge_stars ? C_GOLD : kb_rgba(255, 255, 255, 40));
        char t[64];
        (void)snprintf(t, sizeof t, "%u shots (par %u)", p->challenge_shots, c->par);
        text(g, g->w * 0.5f, py + 205 * g->u, 16, C_DIM, KB_ALIGN_CENTER, t);
        menu_list(g, KB_SCREEN_GAME_OVER, items, n, g->w * 0.5f, py + 260 * g->u, 20, 44, true, 260 * g->u);
        return;
    }
    uint8_t winner = p->state.winner;
    char title[64];
    if (p->cpu[1]) (void)snprintf(title, sizeof title, "%s", winner == 0 ? "You Win!" : "You Lose");
    else (void)snprintf(title, sizeof title, "%s Wins!", kb_ses_player_name(s, winner));
    centered_panel(g, 560, 360 + 46 * (float)n, &px, &py, title);
    float pw = 560 * g->u;
    if (pw > g->w - 24 * g->u) pw = g->w - 24 * g->u;
    if (s->banner_sub[0]) text(g, g->w * 0.5f, py + 88 * g->u, 16, C_DIM, KB_ALIGN_CENTER, s->banner_sub);
    float y = py + 130 * g->u;
    text(g, px + pw * 0.22f, y, 16, C_GOLD, KB_ALIGN_CENTER, kb_ses_player_name(s, 0));
    text(g, px + pw * 0.78f, y, 16, C_GOLD, KB_ALIGN_CENTER, kb_ses_player_name(s, 1));
    y += 40 * g->u;
    stat_row(g, y, "Shots", p->shots[0], p->shots[1], px, pw, true);
    y += 34 * g->u;
    stat_row(g, y, "Balls potted", p->pots[0], p->pots[1], px, pw, true);
    y += 34 * g->u;
    stat_row(g, y, "Fouls", p->fouls[0], p->fouls[1], px, pw, true);
    y += 34 * g->u;
    stat_row(g, y, "Best run", p->best_run[0], p->best_run[1], px, pw, true);
    menu_list(g, KB_SCREEN_GAME_OVER, items, n, g->w * 0.5f, py + 350 * g->u, 20, 44, true, 260 * g->u);
}

static void draw_notice(ui *g)
{
    const kb_notice *n = &g->s->notice;
    if (!n->active || !n->text[0]) return;
    float tw = text_w(g, 14, n->text) + 36 * g->u;
    float x = (g->w - tw) * 0.5f, y = g->h - 120 * g->u;
    uint32_t edge = n->severity >= KB_NOTICE_ERROR ? C_RED : C_GOLD;
    kb_canvas_fill_round_rect(g->c, x, y, tw, 34 * g->u, 9 * g->u, kb_rgba(10, 12, 16, 220));
    kb_canvas_stroke_round_rect(g->c, x, y, tw, 34 * g->u, 9 * g->u, 1.5f * g->u, edge);
    text(g, g->w * 0.5f, y + 23 * g->u, 14, C_TEXT, KB_ALIGN_CENTER, n->text);
}

void kb_ui_draw(kb_session *s, kb_canvas *c)
{
    ui g = {s, c, (float)c->width, (float)c->height, 1.0f, s->prefs.high_contrast, false};
    g.u = fminf(g.h / 720.0f, g.w / 1180.0f);
    if (g.u < 0.42f) g.u = 0.42f;
    switch (kb_ses_top(s)) {
    case KB_SCREEN_TITLE: draw_title(&g); break;
    case KB_SCREEN_SETUP: draw_setup(&g); break;
    case KB_SCREEN_CHALLENGES: draw_challenges(&g); break;
    case KB_SCREEN_SETTINGS:
        if (s->play.active) draw_hud(&g);
        draw_settings(&g);
        break;
    case KB_SCREEN_HELP:
        if (s->play.active) draw_hud(&g);
        draw_help(&g);
        break;
    case KB_SCREEN_STATS: draw_stats(&g); break;
    case KB_SCREEN_PAUSE:
        draw_hud(&g);
        s->hit_count = 0;
        draw_pause(&g);
        break;
    case KB_SCREEN_GAME_OVER:
        if (!s->play.replaying) {
            g.no_banner = true;
            draw_hud(&g);
            s->hit_count = 0;
        }
        draw_game_over(&g);
        break;
    case KB_SCREEN_ATTRACT:
    case KB_SCREEN_GAME: draw_hud(&g); break;
    case KB_SCREEN_COUNT: break;
    }
    draw_notice(&g);
}
