// menu.c - title screen (with a demo race behind it) and the 12 level slots
#include "game.h"
#include <stdio.h>

// ---------- Title ----------

static Level s_demo;
static Sim s_demo_sim;
static float s_demo_acc;
static float s_title_time;

static void demo_wall_row(int y, int x0, int x1)
{
    for (int x = x0; x <= x1; x++) s_demo.tiles[y][x] = TILE_WALL;
}

static void demo_add(int type, int x, int y, int w, int h, int color, int dir, int value)
{
    Entity e = entity_default(type);
    e.x = x; e.y = y; e.w = w; e.h = h;
    e.color = color;
    e.dir = dir;
    if (type == ENT_COUNTER || type == ENT_CLOSER) e.value = value;
    if (type == ENT_SQUARE) e.angle = value;
    if (type == ENT_CLOSER) e.speed = 0.35f;
    level_add(&s_demo, e);
}

// A small race that plays behind the title
static void build_demo(void)
{
    level_init(&s_demo, 14, 22);
    s_demo.floor_theme = s_demo.wall_theme = s_demo.back_theme = 2;
    demo_wall_row(0, 0, 13);
    demo_wall_row(1, 0, 13);
    for (int x = 4; x <= 9; x++) s_demo.tiles[0][x] = s_demo.tiles[1][x] = TILE_FINISH;
    demo_wall_row(6, 0, 13);
    s_demo.tiles[6][1] = s_demo.tiles[6][2] = TILE_FLOOR;
    s_demo.tiles[6][6] = s_demo.tiles[6][7] = TILE_FLOOR;
    s_demo.tiles[6][11] = s_demo.tiles[6][12] = TILE_FLOOR;
    demo_wall_row(11, 0, 13);
    s_demo.tiles[11][3] = s_demo.tiles[11][4] = TILE_FLOOR;
    s_demo.tiles[11][9] = s_demo.tiles[11][10] = TILE_FLOOR;

    demo_add(ENT_GATE, 1, 6, 2, 1, COLOR_RED, 0, 0);
    demo_add(ENT_COUNTER, 6, 6, 2, 1, 0, 0, 6);
    demo_add(ENT_WOOD, 11, 6, 2, 1, 0, 0, 0);
    demo_add(ENT_GATE, 3, 11, 2, 1, COLOR_BLUE, 0, 0);
    demo_add(ENT_STONE, 2, 8, 2, 2, 0, 0, 0);
    demo_add(ENT_SWORD, 9, 8, 2, 1, 0, DIR_RIGHT, 0);
    demo_add(ENT_SPIKE, 0, 8, 1, 1, 0, DIR_RIGHT, 0);
    demo_add(ENT_SPIKE, 0, 9, 1, 1, 0, DIR_RIGHT, 0);
    demo_add(ENT_SPIKE, 13, 14, 1, 1, 0, DIR_LEFT, 0);
    demo_add(ENT_SPIKE, 13, 15, 1, 1, 0, DIR_LEFT, 0);
    demo_add(ENT_APPLE, 6, 14, 1, 1, 0, 0, 0);
    static const int angles[6] = { 70, 115, 50, 135, 80, 30 };
    for (int i = 0; i < 6; i++) demo_add(ENT_SQUARE, 1 + i * 2, 18, 1, 1, i, 0, angles[i]);
    demo_add(ENT_CLOSER, 0, 21, 14, 1, COLOR_PURPLE, DIR_UP, 1);
}

void title_enter(void)
{
    build_demo();
    sim_init(&s_demo_sim, &s_demo);
    s_demo_acc = 0;
}

void title_frame(float dt)
{
    s_title_time += dt;
    // run the demo race, restart it when it is over
    s_demo_acc += dt;
    while (s_demo_acc >= SIM_DT) {
        sim_step(&s_demo_sim);
        s_demo_acc -= SIM_DT;
    }
    if ((s_demo_sim.done && s_demo_sim.time - s_demo_sim.done_time > 2.5f) || s_demo_sim.time > 60)
        sim_init(&s_demo_sim, &s_demo);

    render_backdrop(&s_demo);
    BoardView v;
    board_layout(s_demo.cols, s_demo.rows, (SDL_FRect){ 20, 20, SCREEN_W - 40, SCREEN_H - 40 }, &v);
    render_board(&s_demo_sim, &v, false);
    fill_rect(0, 0, SCREEN_W, SCREEN_H, rgba(0, 0, 0, 120));

    // title, one color per letter
    const char* words[2] = { "SQUARE", "RACE" };
    for (int w = 0; w < 2; w++) {
        float size = 96;
        float x = SCREEN_W / 2 - text_width(words[w], size) / 2;
        float y = 270 + w * 120 + SDL_sinf(s_title_time * 2 + w) * 6;
        for (int i = 0; words[w][i]; i++) {
            char ch[2] = { words[w][i], 0 };
            SDL_Color c = g_palette[(i + w * 3) % 6];
            draw_text(x + i * size + 7, y + 7, size, rgba(0, 0, 0, 200), ch);
            draw_text(x + i * size, y, size, c, ch);
            draw_text(x + i * size + 4, y, size, c, ch);
        }
    }

    if (ui_button((SDL_FRect){ 210, 700, 300, 110 }, "PLAY", rgba(40, 180, 60, 255), false)) set_scene(SCENE_SELECT);
    if (ui_button((SDL_FRect){ 260, 850, 200, 80 }, "QUIT", rgba(200, 50, 50, 255), false)) g_quit = true;
    draw_text_center(SCREEN_W / 2, SCREEN_H - 40, 16, rgba(220, 220, 230, 200), "BUILD A LEVEL, PRESS PLAY, WATCH THEM RACE");
}

// ---------- Level select ----------

static Level s_slots[LEVEL_SLOTS];
static bool s_saved[LEVEL_SLOTS];
static Sim s_preview;

void select_enter(void)
{
    for (int i = 0; i < LEVEL_SLOTS; i++) s_saved[i] = level_load(&s_slots[i], i);
}

void select_frame(float dt)
{
    (void)dt;
    static Level bg;
    level_init(&bg, MIN_COLS, MIN_ROWS);
    bg.back_theme = 7;
    render_backdrop(&bg);

    draw_text_shadow(SCREEN_W / 2 + 60, 62, 36, rgba(255, 255, 255, 255), "CHOOSE A LEVEL");
    if (ui_button((SDL_FRect){ 16, 20, 130, 70 }, "BACK", rgba(90, 95, 115, 255), false)) {
        set_scene(SCENE_TITLE);
        return;
    }

    const float top = 120, gap = 18;
    const float cw = (SCREEN_W - 2 * 20 - 2 * gap) / 3, ch = (SCREEN_H - top - 20 - 3 * gap) / 4;
    for (int i = 0; i < LEVEL_SLOTS; i++) {
        SDL_FRect r = { 20 + (i % 3) * (cw + gap), top + (i / 3) * (ch + gap), cw, ch };
        bool hover = ui_hover(r);
        fill_rect(r.x + 5, r.y + 7, r.w, r.h, rgba(0, 0, 0, 90));
        fill_rect(r.x, r.y, r.w, r.h, hover ? rgba(70, 76, 100, 255) : rgba(48, 52, 70, 255));
        outline_rect(r.x, r.y, r.w, r.h, 3, hover ? rgba(255, 220, 40, 255) : rgba(0, 0, 0, 255));

        SDL_FRect inner = { r.x + 12, r.y + 12, r.w - 24, r.h - 66 };
        if (s_saved[i]) {
            sim_init(&s_preview, &s_slots[i]);
            BoardView v;
            board_layout(s_slots[i].cols, s_slots[i].rows, inner, &v);
            render_board(&s_preview, &v, false);
        } else {
            outline_rect(inner.x + 20, inner.y + 10, inner.w - 40, inner.h - 20, 3, rgba(110, 115, 140, 255));
            draw_text_center(inner.x + inner.w / 2, inner.y + inner.h / 2 - 14, 54, rgba(140, 145, 170, 255), "+");
            draw_text_center(inner.x + inner.w / 2, inner.y + inner.h / 2 + 40, 16, rgba(140, 145, 170, 255), "EMPTY");
        }
        char label[32];
        SDL_snprintf(label, sizeof label, "LEVEL %d", i + 1);
        draw_text_shadow(r.x + r.w / 2, r.y + r.h - 28, 22, rgba(255, 255, 255, 255), label);

        if (ui_click(r)) {
            editor_open(i);
            set_scene(SCENE_EDITOR);
            return;
        }
    }
}
