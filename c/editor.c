// editor.c - level editor (grid + bottom menus) and play mode
#include "game.h"
#include <math.h>
#include <stdio.h>
#include <string.h>

// ---------- Layout ----------
#define TOP_H 90
#define PANEL_Y 900
#define TAB_Y (PANEL_Y + 6)
#define TAB_H 50
#define CONTENT_Y (PANEL_Y + 64)
#define ROW_H 56
static const SDL_FRect BOARD_AREA = { 10, TOP_H + 6, SCREEN_W - 20, PANEL_Y - TOP_H - 12 };
static const SDL_FRect PLAY_AREA = { 8, 8, SCREEN_W - 16, SCREEN_H - 16 };

static const SDL_Color BTN = { 70, 76, 98, 255 };
static const SDL_Color BTN_RED = { 200, 55, 55, 255 };
static const SDL_Color BTN_GREEN = { 40, 175, 60, 255 };
static const SDL_Color BTN_BLUE = { 40, 110, 210, 255 };
static const SDL_Color TEXT = { 235, 235, 240, 255 };
static const SDL_Color TEXT_DIM = { 150, 155, 175, 255 };

// ---------- Bottom menu tabs ----------
enum { TAB_PLACE, TAB_OBJECT, TAB_GLOBAL, TAB_LEVEL, TAB_COUNT };
static const char* const TAB_NAMES[TAB_COUNT] = { "PLACE", "OBJECT", "GLOBAL", "LEVEL" };

// ---------- Tools in the PLACE menu ----------
enum { TK_TILE, TK_ENTITY, TK_ERASER };
typedef struct { const char* name; int kind; int value; } ToolDef;
static const ToolDef TOOLS[] = {
    { "WALL", TK_TILE, TILE_WALL },       { "FINISH", TK_TILE, TILE_FINISH }, { "ERASER", TK_ERASER, 0 },
    { "SQUARE", TK_ENTITY, ENT_SQUARE },  { "GATE", TK_ENTITY, ENT_GATE },     { "STONE", TK_ENTITY, ENT_STONE },
    { "WOOD", TK_ENTITY, ENT_WOOD },      { "COUNTER", TK_ENTITY, ENT_COUNTER }, { "APPLE", TK_ENTITY, ENT_APPLE },
    { "SWORD", TK_ENTITY, ENT_SWORD },    { "SPIKE", TK_ENTITY, ENT_SPIKE },   { "CLOSER", TK_ENTITY, ENT_CLOSER },
};
#define TOOL_COUNT ((int)(sizeof TOOLS / sizeof TOOLS[0]))

// Fields an object can have (used by the OBJECT and GLOBAL menus)
typedef enum { F_COLOR, F_TAIL, F_ANGLE, F_VALUE, F_SPEED, F_W, F_H } Field;

// Mouse drag modes on the grid
enum { DRAG_NONE, DRAG_MOVE, DRAG_PAINT, DRAG_ERASE, DRAG_PLACE };

// ---------- Editor state ----------
static Level ed;                       // the level being edited
static int ed_slot;
static bool ed_dirty;                  // changed since the last save
static int ed_tab = TAB_PLACE;
static int ed_tool = 0;
static int ed_sel = -1;                // selected object, or -1
static int ed_global_type = ENT_SQUARE;
static Entity ed_templates[ENT_COUNT]; // new objects copy these (remember the last settings)
static float ed_time;

static int drag_mode = DRAG_NONE;
static int drag_dx, drag_dy, last_tx = -1, last_ty = -1;

static char toast_text[96];
static float toast_time;
static float back_confirm, clear_confirm;

// play mode
static bool ed_playing;
static bool ed_fast;
static Sim ed_sim;
static Sim ed_view;                    // the level drawn while editing
static float ed_acc;

static void toast(const char* msg)
{
    SDL_strlcpy(toast_text, msg, sizeof toast_text);
    toast_time = 2.2f;
}

void editor_open(int slot)
{
    ed_slot = slot;
    if (!level_load(&ed, slot)) level_init(&ed, DEFAULT_COLS, DEFAULT_ROWS);
    for (int t = 0; t < ENT_COUNT; t++) ed_templates[t] = entity_default(t);
    ed_dirty = false;
    ed_sel = -1;
    ed_playing = false;
    ed_tab = TAB_PLACE;
    drag_mode = DRAG_NONE;
    back_confirm = clear_confirm = toast_time = 0;
}

// ---------- Editing actions ----------

static bool rotatable(int type)
{
    return type == ENT_GATE || type == ENT_STONE || type == ENT_WOOD || type == ENT_COUNTER ||
           type == ENT_SWORD || type == ENT_SPIKE || type == ENT_CLOSER;
}

static void select_entity(int i)
{
    ed_sel = i;
    if (i >= 0) ed_global_type = ed.ents[i].type;
}

static void remove_entity(int i)
{
    level_remove(&ed, i);
    if (ed_sel == i) ed_sel = -1;
    else if (ed_sel > i) ed_sel--;
    ed_dirty = true;
}

// Eraser: remove the object on the tile, or turn the tile back into floor
static void erase_at(int tx, int ty)
{
    int hit = level_entity_at(&ed, tx, ty);
    if (hit >= 0) remove_entity(hit);
    else if (ed.tiles[ty][tx] != TILE_FLOOR) {
        ed.tiles[ty][tx] = TILE_FLOOR;
        ed_dirty = true;
    }
}

static void paint_tile(int tx, int ty, int value)
{
    if (level_entity_at(&ed, tx, ty) >= 0) return;  // walls never cover objects
    if (ed.tiles[ty][tx] != value) {
        ed.tiles[ty][tx] = (Uint8)value;
        ed_dirty = true;
    }
}

static void place_entity(int type, int tx, int ty, bool quiet)
{
    Entity e = ed_templates[type];
    e.type = type;
    e.x = SDL_min(tx, ed.cols - e.w);
    e.y = SDL_min(ty, ed.rows - e.h);
    if (type == ENT_SQUARE) {
        // every new square gets its own color and a random diagonal launch angle
        static const int ANGLES[8] = { 30, 45, 60, 120, 135, 150, 210, 330 };
        e.color = level_next_color(&ed);
        e.angle = ANGLES[SDL_rand(8)];
    }
    if (type == ENT_CLOSER) e.value = level_next_order(&ed);
    if (e.x < 0 || e.y < 0 || !level_area_free(&ed, e.x, e.y, e.w, e.h, -1)) {
        if (!quiet) toast("NO SPACE HERE");
        return;
    }
    int i = level_add(&ed, e);
    if (i < 0) {
        toast("TOO MANY OBJECTS");
        return;
    }
    select_entity(i);
    ed_dirty = true;
}

// Set one field of one object; returns false if it does not fit
static bool apply_field(int i, Field f, int iv, float fv)
{
    Entity e = ed.ents[i];
    switch (f) {
    case F_COLOR: e.color = iv; break;
    case F_TAIL:  e.tail = iv != 0; break;
    case F_ANGLE: e.angle = ((iv % 360) + 360) % 360; break;
    case F_VALUE: e.value = iv; break;
    case F_SPEED: e.speed = fv; break;
    case F_W:     e.w = iv; break;
    case F_H:     e.h = iv; break;
    }
    if ((f == F_W || f == F_H) && !level_area_free(&ed, e.x, e.y, e.w, e.h, i)) return false;
    ed.ents[i] = e;
    return true;
}

// Change a field on the reference object, or on every object of its type (GLOBAL menu)
static void change(int ref, Field f, int iv, float fv, bool all)
{
    int type = ed.ents[ref].type;
    bool ok = true;
    if (all) {
        for (int i = 0; i < ed.ent_count; i++)
            if (ed.ents[i].type == type) ok &= apply_field(i, f, iv, fv);
    } else {
        ok = apply_field(ref, f, iv, fv);
    }
    if (!ok) toast(all ? "SOME DID NOT FIT" : "NO SPACE TO GROW");
    // new objects of this type start with the same settings
    Entity t = ed.ents[ref];
    if (type == ENT_SQUARE) t.color = ed_templates[type].color;
    ed_templates[type] = t;
    ed_dirty = true;
}

// Rotate: swap width and height and turn the direction clockwise.
// Tries the same corner, then around the same center, then pushed back inside the grid.
static bool rotate_one(int i)
{
    Entity e = ed.ents[i];
    int w = e.w;
    e.w = e.h;
    e.h = w;
    e.dir = (e.dir + 1) % 4;
    int cx = ed.ents[i].x + (ed.ents[i].w - e.w) / 2, cy = ed.ents[i].y + (ed.ents[i].h - e.h) / 2;
    int tries[3][2] = {
        { e.x, e.y },
        { SDL_clamp(cx, 0, ed.cols - e.w), SDL_clamp(cy, 0, ed.rows - e.h) },
        { SDL_clamp(e.x, 0, ed.cols - e.w), SDL_clamp(e.y, 0, ed.rows - e.h) },
    };
    for (int k = 0; k < 3; k++) {
        if (level_area_free(&ed, tries[k][0], tries[k][1], e.w, e.h, i)) {
            e.x = tries[k][0];
            e.y = tries[k][1];
            ed.ents[i] = e;
            return true;
        }
    }
    return false;
}

static void rotate(int ref, bool all)
{
    int type = ed.ents[ref].type;
    bool ok = true;
    if (all) {
        for (int i = 0; i < ed.ent_count; i++)
            if (ed.ents[i].type == type) ok &= rotate_one(i);
    } else {
        ok = rotate_one(ref);
    }
    if (!ok) toast("NO SPACE TO ROTATE");
    ed_templates[type] = ed.ents[ref];
    ed_dirty = true;
}

static int count_squares(void)
{
    return level_count_type(&ed, ENT_SQUARE);
}

static void start_play(void)
{
    if (count_squares() == 0) {
        toast("PLACE AT LEAST ONE SQUARE");
        return;
    }
    sim_init(&ed_sim, &ed);
    ed_acc = 0;
    ed_playing = true;
    drag_mode = DRAG_NONE;
}

static void save_level(void)
{
    if (level_save(&ed, ed_slot)) {
        ed_dirty = false;
        toast("SAVED!");
    } else {
        toast("COULD NOT SAVE");
    }
}

static void go_back(void)
{
    if (ed_dirty && back_confirm <= 0) {
        toast("NOT SAVED! PRESS BACK AGAIN TO LEAVE");
        back_confirm = 3.0f;
        return;
    }
    set_scene(SCENE_SELECT);
}

// ---------- Grid input ----------

static void board_input(const BoardView* v)
{
    if (!g_in.down && !g_in.rdown) drag_mode = DRAG_NONE;
    int tx = (int)floorf((g_in.mx - v->ox) / v->cs);
    int ty = (int)floorf((g_in.my - v->oy) / v->cs);
    bool in_grid = point_in(BOARD_AREA, g_in.mx, g_in.my) && tx >= 0 && ty >= 0 && tx < ed.cols && ty < ed.rows;
    if (!in_grid) return;
    const ToolDef* tool = &TOOLS[ed_tool];

    if (g_in.rpressed) {
        drag_mode = DRAG_ERASE;
        erase_at(tx, ty);
    } else if (g_in.pressed && !g_in.consumed) {
        g_in.consumed = true;
        int hit = level_entity_at(&ed, tx, ty);
        if (tool->kind == TK_ERASER) {
            drag_mode = DRAG_ERASE;
            erase_at(tx, ty);
        } else if (hit >= 0) {
            // clicking an object selects it (and lets you drag it around)
            select_entity(hit);
            drag_mode = DRAG_MOVE;
            drag_dx = tx - ed.ents[hit].x;
            drag_dy = ty - ed.ents[hit].y;
            if (ed_tab == TAB_PLACE) ed_tab = TAB_OBJECT;
        } else if (tool->kind == TK_TILE) {
            drag_mode = DRAG_PAINT;
            paint_tile(tx, ty, tool->value);
        } else {
            place_entity(tool->value, tx, ty, false);
            if (tool->value == ENT_SPIKE) drag_mode = DRAG_PLACE;
        }
    } else if (drag_mode != DRAG_NONE && (tx != last_tx || ty != last_ty)) {
        switch (drag_mode) {
        case DRAG_ERASE: erase_at(tx, ty); break;
        case DRAG_PAINT: paint_tile(tx, ty, tool->value); break;
        case DRAG_PLACE:
            if (level_entity_at(&ed, tx, ty) < 0) place_entity(tool->value, tx, ty, true);
            break;
        case DRAG_MOVE:
            if (ed_sel >= 0) {
                Entity* e = &ed.ents[ed_sel];
                int nx = SDL_clamp(tx - drag_dx, 0, ed.cols - e->w);
                int ny = SDL_clamp(ty - drag_dy, 0, ed.rows - e->h);
                if ((nx != e->x || ny != e->y) && level_area_free(&ed, nx, ny, e->w, e->h, ed_sel)) {
                    e->x = nx;
                    e->y = ny;
                    ed_dirty = true;
                }
            }
            break;
        default: break;
        }
    }
    last_tx = tx;
    last_ty = ty;
}

// ---------- Overlays drawn on the grid ----------

static void draw_overlays(const BoardView* v)
{
    float cs = v->cs;
    // launch direction of every square, direction and order of every closer
    for (int i = 0; i < ed.ent_count; i++) {
        const Entity* e = &ed.ents[i];
        float cx = v->ox + (e->x + e->w * 0.5f) * cs, cy = v->oy + (e->y + e->h * 0.5f) * cs;
        if (e->type == ENT_SQUARE) {
            float a = e->angle * 3.14159265f / 180.0f;
            float ex = cx + cosf(a) * cs * 1.2f, ey = cy - sinf(a) * cs * 1.2f;
            draw_arrow(cx, cy, ex, ey, SDL_max(3.0f, cs * 0.12f), rgba(0, 0, 0, 200));
            draw_arrow(cx, cy, ex, ey, SDL_max(1.5f, cs * 0.06f), rgba(255, 255, 255, 230));
        } else if (e->type == ENT_CLOSER) {
            static const float DX[4] = { 1, 0, -1, 0 }, DY[4] = { 0, 1, 0, -1 };
            float len = cs * 0.8f;
            draw_arrow(cx - DX[e->dir] * len * 0.3f, cy - DY[e->dir] * len * 0.3f,
                       cx + DX[e->dir] * len, cy + DY[e->dir] * len, SDL_max(2.0f, cs * 0.08f), rgba(255, 255, 255, 220));
            char txt[16];
            SDL_snprintf(txt, sizeof txt, "%d", e->value);
            draw_text_shadow(v->ox + (e->x + 0.3f) * cs, v->oy + (e->y + 0.3f) * cs, cs * 0.38f, rgba(255, 255, 255, 255), txt);
        }
    }
    // selection
    if (ed_sel >= 0) {
        const Entity* e = &ed.ents[ed_sel];
        float pulse = 0.5f + 0.5f * sinf(ed_time * 8);
        float x = v->ox + e->x * cs - 4, y = v->oy + e->y * cs - 4;
        outline_rect(x, y, e->w * cs + 8, e->h * cs + 8, 4, rgba(255, (int)(180 + 70 * pulse), 0, 255));
    }
    // hover preview of the current tool
    int tx = (int)floorf((g_in.mx - v->ox) / cs), ty = (int)floorf((g_in.my - v->oy) / cs);
    if (drag_mode == DRAG_NONE && point_in(BOARD_AREA, g_in.mx, g_in.my) &&
        tx >= 0 && ty >= 0 && tx < ed.cols && ty < ed.rows) {
        const ToolDef* tool = &TOOLS[ed_tool];
        int w = 1, h = 1;
        int hit = level_entity_at(&ed, tx, ty);
        if (hit >= 0) {
            const Entity* e = &ed.ents[hit];
            tx = e->x; ty = e->y; w = e->w; h = e->h;
        } else if (tool->kind == TK_ENTITY) {
            w = ed_templates[tool->value].w;
            h = ed_templates[tool->value].h;
            tx = SDL_min(tx, ed.cols - w);
            ty = SDL_min(ty, ed.rows - h);
        }
        SDL_Color c = tool->kind == TK_ERASER ? rgba(255, 60, 60, 255) : rgba(255, 255, 255, 255);
        fill_rect(v->ox + tx * cs, v->oy + ty * cs, w * cs, h * cs, with_alpha(c, 45));
        outline_rect(v->ox + tx * cs, v->oy + ty * cs, w * cs, h * cs, 2, with_alpha(c, 200));
    }
}

// ---------- Panel widgets ----------

static void row_label(float y, const char* label)
{
    draw_text(18, y + 14, fit_text(label, 18, 134), TEXT, label);
}

// [-] value [+] ; returns -1, 0 or +1 (big steps with the outer buttons if big > 0)
static int stepper(float x, float y, const char* value, int big)
{
    int r = 0;
    float bw = 52, vw = 92;
    if (big) {
        char lbl[8];
        SDL_snprintf(lbl, sizeof lbl, "-%d", big);
        if (ui_button_rep((SDL_FRect){ x, y, bw + 8, 46 }, lbl, BTN, false)) r = -big;
        x += bw + 14;
    }
    if (ui_button_rep((SDL_FRect){ x, y, bw, 46 }, "-", BTN, false)) r = -1;
    fill_rect(x + bw + 4, y, vw, 40, rgba(15, 17, 25, 255));
    draw_text_center(x + bw + 4 + vw / 2, y + 20, fit_text(value, 20, vw - 8), TEXT, value);
    if (ui_button_rep((SDL_FRect){ x + bw + vw + 8, y, bw, 46 }, "+", BTN, false)) r = 1;
    if (big) {
        char lbl[8];
        SDL_snprintf(lbl, sizeof lbl, "+%d", big);
        if (ui_button_rep((SDL_FRect){ x + 2 * bw + vw + 22, y, bw + 8, 46 }, lbl, BTN, false)) r = big;
    }
    return r;
}

// Row of palette swatches; returns the clicked color or -1
static int color_row(float y, int current)
{
    row_label(y, "COLOR");
    int picked = -1;
    for (int c = 0; c < COLOR_COUNT; c++) {
        if (ui_swatch((SDL_FRect){ 160 + c * 54.0f, y + 2, 44, 44 }, g_palette[c], c == current)) picked = c;
    }
    return picked;
}

static void size_row(float y, int ref, bool all)
{
    const Entity* e = &ed.ents[ref];
    char txt[16];
    row_label(y, "SIZE");
    draw_text(160, y + 14, 18, TEXT_DIM, "W");
    SDL_snprintf(txt, sizeof txt, "%d", e->w);
    int dw = stepper(186, y, txt, 0);
    draw_text(450, y + 14, 18, TEXT_DIM, "H");
    SDL_snprintf(txt, sizeof txt, "%d", e->h);
    int dh = stepper(476, y, txt, 0);
    if (dw) change(ref, F_W, SDL_clamp(e->w + dw, 1, MAX_OBJECT_SIZE), 0, all);
    if (dh) change(ref, F_H, SDL_clamp(e->h + dh, 1, MAX_OBJECT_SIZE), 0, all);
}

static void info_row(float y, const char* text)
{
    draw_text(18, y + 16, 16, TEXT_DIM, text);
}

// Properties of an object. all = true edits every object of the same type (GLOBAL menu)
static void props_panel(int ref, bool all, float y)
{
    const Entity* e = &ed.ents[ref];
    char txt[32];
    switch (e->type) {
    case ENT_SQUARE: {
        int c = color_row(y, e->color);
        if (c >= 0) change(ref, F_COLOR, c, 0, all);
        y += ROW_H;
        row_label(y, "TAIL");
        if (ui_button((SDL_FRect){ 160, y, 120, 46 }, "ON", e->tail ? BTN_GREEN : BTN, e->tail)) change(ref, F_TAIL, 1, 0, all);
        if (ui_button((SDL_FRect){ 296, y, 120, 46 }, "OFF", !e->tail ? BTN_RED : BTN, !e->tail)) change(ref, F_TAIL, 0, 0, all);
        y += ROW_H;
        row_label(y, "ANGLE");
        SDL_snprintf(txt, sizeof txt, "%d", e->angle);
        int d = stepper(160, y, txt, 15);
        if (d) change(ref, F_ANGLE, e->angle + d, 0, all);
        if (ui_button((SDL_FRect){ 590, y, 112, 46 }, "RANDOM", BTN_BLUE, false)) {
            if (all) {
                // every square gets its own random angle
                for (int i = 0; i < ed.ent_count; i++)
                    if (ed.ents[i].type == ENT_SQUARE) ed.ents[i].angle = SDL_rand(24) * 15;
                ed_dirty = true;
            } else {
                change(ref, F_ANGLE, SDL_rand(24) * 15, 0, false);
            }
        }
        y += ROW_H;
        info_row(y, "ARROW = LAUNCH DIRECTION (0 RIGHT, 90 UP)");
        break;
    }
    case ENT_GATE: {
        int c = color_row(y, e->color);
        if (c >= 0) change(ref, F_COLOR, c, 0, all);
        y += ROW_H;
        size_row(y, ref, all);
        y += ROW_H;
        info_row(y, "ONLY THE SQUARE OF THE SAME COLOR BREAKS IT");
        break;
    }
    case ENT_STONE:
        size_row(y, ref, all);
        y += ROW_H;
        info_row(y, "SQUARES PUSH IT. IT CAN CRUSH THEM");
        break;
    case ENT_WOOD:
        size_row(y, ref, all);
        y += ROW_H;
        info_row(y, "BREAKS AFTER 3 HITS");
        break;
    case ENT_COUNTER: {
        row_label(y, "HITS");
        SDL_snprintf(txt, sizeof txt, "%d", e->value);
        int d = stepper(160, y, txt, 10);
        if (d) change(ref, F_VALUE, SDL_clamp(e->value + d, 1, 999), 0, all);
        y += ROW_H;
        size_row(y, ref, all);
        y += ROW_H;
        info_row(y, "EVERY TOUCH COUNTS DOWN, BREAKS AT 0");
        break;
    }
    case ENT_APPLE:
        info_row(y, "CLONES THE SQUARE THAT TOUCHES IT");
        break;
    case ENT_SWORD:
        info_row(y, "THE HOLDER KILLS THE NEXT SQUARE IT TOUCHES");
        info_row(y + 30, "AND DROPS IT THERE");
        break;
    case ENT_SPIKE:
        info_row(y, "KILLS ON TOUCH. ROTATE TO AIM IT");
        break;
    case ENT_CLOSER: {
        int c = color_row(y, e->color);
        if (c >= 0) change(ref, F_COLOR, c, 0, all);
        y += ROW_H;
        row_label(y, "SPEED");
        SDL_snprintf(txt, sizeof txt, "%.1f", e->speed);
        int d = stepper(160, y, txt, 0);
        if (d) change(ref, F_SPEED, 0, SDL_clamp(roundf(e->speed * 10 + d) / 10.0f, 0.1f, 10.0f), all);
        // closers with the same order grow together; higher orders wait for the lower ones
        draw_text(392, y + 14, 18, TEXT, "ORDER");
        SDL_snprintf(txt, sizeof txt, "%d", e->value);
        int o = stepper(494, y, txt, 0);
        if (o) change(ref, F_VALUE, SDL_clamp(e->value + o, 1, 99), 0, all);
        y += ROW_H;
        size_row(y, ref, all);
        break;
    }
    default:
        break;
    }
}

// Header of the OBJECT / GLOBAL menus: name, rotate and delete buttons
static void object_tab(void)
{
    float y = CONTENT_Y;
    if (ed_sel < 0) {
        draw_text_center(SCREEN_W / 2, y + 100, 20, TEXT_DIM, "CLICK AN OBJECT ON THE GRID");
        draw_text_center(SCREEN_W / 2, y + 135, 20, TEXT_DIM, "TO EDIT IT");
        return;
    }
    const Entity* e = &ed.ents[ed_sel];
    draw_text(18, y + 12, 26, rgba(255, 220, 40, 255), g_entity_names[e->type]);
    if (rotatable(e->type) && ui_button((SDL_FRect){ 420, y, 136, 50 }, "ROTATE", BTN_BLUE, false)) rotate(ed_sel, false);
    if (ui_button((SDL_FRect){ 566, y, 136, 50 }, "DELETE", BTN_RED, false)) {
        remove_entity(ed_sel);
        return;
    }
    props_panel(ed_sel, false, y + 62);
}

static void global_tab(void)
{
    float y = CONTENT_Y;
    if (ui_button((SDL_FRect){ 16, y, 50, 50 }, "<", BTN, false)) ed_global_type = (ed_global_type + ENT_COUNT - 1) % ENT_COUNT;
    char title[48];
    SDL_snprintf(title, sizeof title, "ALL %sS", g_entity_names[ed_global_type]);
    draw_text_center(220, y + 25, fit_text(title, 24, 290), rgba(255, 220, 40, 255), title);
    if (ui_button((SDL_FRect){ 374, y, 50, 50 }, ">", BTN, false)) ed_global_type = (ed_global_type + 1) % ENT_COUNT;

    // the selected object (or the first one of the type) shows the current values
    int ref = -1;
    if (ed_sel >= 0 && ed.ents[ed_sel].type == ed_global_type) ref = ed_sel;
    for (int i = 0; i < ed.ent_count && ref < 0; i++)
        if (ed.ents[i].type == ed_global_type) ref = i;
    if (ref < 0) {
        draw_text_center(SCREEN_W / 2, y + 140, 18, TEXT_DIM, "NONE OF THESE IN THE LEVEL");
        return;
    }
    if (rotatable(ed_global_type) && ui_button((SDL_FRect){ 440, y, 262, 50 }, "ROTATE ALL", BTN_BLUE, false)) rotate(ref, true);
    props_panel(ref, true, y + 62);
}

static void place_tab(void)
{
    const float cw = 113, ch = 128, gap = 5;
    for (int i = 0; i < TOOL_COUNT; i++) {
        SDL_FRect r = { 9 + (i % 6) * (cw + gap), CONTENT_Y + (i / 6) * (ch + gap), cw, ch };
        bool sel = i == ed_tool;
        bool hover = ui_hover(r);
        fill_rect(r.x, r.y, r.w, r.h, sel ? rgba(80, 88, 120, 255) : hover ? rgba(60, 66, 88, 255) : rgba(44, 48, 64, 255));
        outline_rect(r.x, r.y, r.w, r.h, sel ? 4 : 2, sel ? rgba(255, 220, 40, 255) : rgba(0, 0, 0, 255));
        SDL_FRect icon = { r.x + 18, r.y + 10, r.w - 36, r.h - 48 };
        const ToolDef* t = &TOOLS[i];
        if (t->kind == TK_TILE) {
            SDL_Color c = t->value == TILE_WALL ? g_themes[ed.wall_theme].wall : rgba(0, 228, 0, 255);
            fill_rect(icon.x, icon.y, icon.w, icon.h, c);
            if (t->value == TILE_FINISH) {
                float s = icon.w / 6;
                for (int k = 0; k < 6; k++)
                    for (int j = 0; j < 2; j++)
                        fill_rect(icon.x + k * s, icon.y + icon.h - (j + 1) * s, s, s,
                                  ((k + j) & 1) ? rgba(20, 20, 20, 255) : rgba(245, 245, 245, 255));
            }
            outline_rect(icon.x, icon.y, icon.w, icon.h, 2, rgba(0, 0, 0, 255));
        } else if (t->kind == TK_ERASER) {
            fill_rect(icon.x, icon.y, icon.w, icon.h, rgba(235, 235, 240, 255));
            outline_rect(icon.x, icon.y, icon.w, icon.h, 2, rgba(0, 0, 0, 255));
            draw_line(icon.x + 12, icon.y + 12, icon.x + icon.w - 12, icon.y + icon.h - 12, 7, rgba(220, 40, 40, 255));
            draw_line(icon.x + icon.w - 12, icon.y + 12, icon.x + 12, icon.y + icon.h - 12, 7, rgba(220, 40, 40, 255));
        } else {
            Entity e = ed_templates[t->value];
            if (t->value == ENT_SQUARE) e.color = level_next_color(&ed);
            render_entity_icon(&e, icon, ed_time);
        }
        draw_text_center(r.x + r.w / 2, r.y + r.h - 20, fit_text(t->name, 16, r.w - 8), TEXT, t->name);
        if (ui_click(r)) ed_tool = i;
    }
    const char* hint1 = "CLICK: PLACE / SELECT   DRAG: MOVE   RIGHT CLICK: ERASE";
    const char* hint2 = "R: ROTATE   DEL: DELETE   SPACE: PLAY   CTRL+S: SAVE";
    draw_text_center(SCREEN_W / 2, CONTENT_Y + 2 * (ch + gap) + 14, fit_text(hint1, 14, SCREEN_W - 20), TEXT_DIM, hint1);
    draw_text_center(SCREEN_W / 2, CONTENT_Y + 2 * (ch + gap) + 36, fit_text(hint2, 14, SCREEN_W - 20), TEXT_DIM, hint2);
}

// Row of 12 theme swatches; part 0 = whole theme, 1 = floor, 2 = walls, 3 = backdrop
static void theme_row(float y, const char* label, int part)
{
    row_label(y, label);
    for (int t = 0; t < THEME_COUNT; t++) {
        SDL_FRect r = { 160 + t * 46.0f, y + 2, 38, 38 };
        const Theme* th = &g_themes[t];
        bool sel;
        SDL_Color c;
        switch (part) {
        case 0: c = th->wall; sel = ed.floor_theme == t && ed.wall_theme == t && ed.back_theme == t; break;
        case 1: c = th->floor; sel = ed.floor_theme == t; break;
        case 2: c = th->wall; sel = ed.wall_theme == t; break;
        default: c = th->back_a; sel = ed.back_theme == t; break;
        }
        bool clicked = ui_swatch(r, c, sel);
        if (part == 0) fill_rect(r.x + 10, r.y + 10, r.w - 20, r.h - 20, th->floor);
        if (part == 3) {
            fill_rect(r.x + 2, r.y + 2, r.w / 2 - 2, r.h / 2 - 2, th->back_b);
            fill_rect(r.x + r.w / 2, r.y + r.h / 2, r.w / 2 - 2, r.h / 2 - 2, th->back_b);
        }
        if (clicked) {
            if (part == 0 || part == 1) ed.floor_theme = t;
            if (part == 0 || part == 2) ed.wall_theme = t;
            if (part == 0 || part == 3) ed.back_theme = t;
            ed_dirty = true;
        }
    }
}

static void level_tab(void)
{
    float y = CONTENT_Y;
    char txt[32];
    row_label(y, "GRID");
    draw_text(160, y + 14, 18, TEXT_DIM, "W");
    SDL_snprintf(txt, sizeof txt, "%d", ed.cols);
    int dw = stepper(186, y, txt, 0);
    draw_text(450, y + 14, 18, TEXT_DIM, "H");
    SDL_snprintf(txt, sizeof txt, "%d", ed.rows);
    int dh = stepper(476, y, txt, 0);
    if (dw || dh) {
        level_resize(&ed, ed.cols + dw, ed.rows + dh);
        if (ed_sel >= ed.ent_count) ed_sel = -1;
        ed_dirty = true;
    }
    y += 52;
    row_label(y, "SPEED");
    SDL_snprintf(txt, sizeof txt, "%.1f", ed.speed);
    int ds = stepper(160, y, txt, 0);
    if (ds) {
        ed.speed = SDL_clamp(ed.speed + ds * 0.5f, 1.0f, 15.0f);
        ed_dirty = true;
    }
    if (ui_button((SDL_FRect){ 480, y, 222, 46 }, clear_confirm > 0 ? "SURE? CLICK" : "CLEAR LEVEL", BTN_RED, false)) {
        if (clear_confirm > 0) {
            level_init(&ed, ed.cols, ed.rows);
            ed_sel = -1;
            ed_dirty = true;
            clear_confirm = 0;
            toast("LEVEL CLEARED");
        } else {
            clear_confirm = 2.5f;
        }
    }
    y += 54;
    theme_row(y, "THEME", 0);
    y += 46;
    theme_row(y, "FLOOR", 1);
    y += 46;
    theme_row(y, "WALLS", 2);
    y += 46;
    theme_row(y, "BACKDROP", 3);
}

static void draw_panel(void)
{
    fill_rect(0, PANEL_Y, SCREEN_W, SCREEN_H - PANEL_Y, rgba(26, 28, 40, 245));
    fill_rect(0, PANEL_Y, SCREEN_W, 3, rgba(0, 0, 0, 255));
    for (int t = 0; t < TAB_COUNT; t++) {
        SDL_FRect r = { 8 + t * 178.0f, TAB_Y, 172, TAB_H };
        if (ui_button(r, TAB_NAMES[t], t == ed_tab ? rgba(220, 170, 30, 255) : BTN, false)) ed_tab = t;
    }
    switch (ed_tab) {
    case TAB_PLACE:  place_tab(); break;
    case TAB_OBJECT: object_tab(); break;
    case TAB_GLOBAL: global_tab(); break;
    default:         level_tab(); break;
    }
}

static void draw_top_bar(void)
{
    fill_rect(0, 0, SCREEN_W, TOP_H, rgba(20, 22, 32, 200));
    if (ui_button((SDL_FRect){ 10, 12, 130, 66 }, "BACK", BTN, false)) go_back();
    char title[32];
    SDL_snprintf(title, sizeof title, "LEVEL %d%s", ed_slot + 1, ed_dirty ? "*" : "");
    draw_text_shadow(282, 45, 26, TEXT, title);
    if (ui_button((SDL_FRect){ 430, 12, 130, 66 }, "SAVE", BTN_BLUE, ed_dirty)) save_level();
    if (ui_button((SDL_FRect){ 570, 12, 140, 66 }, "PLAY", BTN_GREEN, false)) start_play();
}

static void draw_toast(float y)
{
    if (toast_time <= 0) return;
    int a = (int)(255 * SDL_min(1.0f, toast_time * 3));
    float size = 20, w = text_width(toast_text, size) + 40;
    fill_rect(SCREEN_W / 2 - w / 2, y, w, 48, rgba(0, 0, 0, (int)(a * 0.8f)));
    draw_text_center(SCREEN_W / 2, y + 24, size, rgba(255, 230, 80, a), toast_text);
}

// ---------- Play mode ----------

static void play_frame(float dt)
{
    ed_acc += dt * (ed_fast ? 2.0f : 1.0f);
    if (ed_acc > 0.25f) ed_acc = 0.25f;
    while (ed_acc >= SIM_DT) {
        sim_step(&ed_sim);
        ed_acc -= SIM_DT;
    }
    render_backdrop(&ed);
    BoardView v;
    board_layout(ed.cols, ed.rows, PLAY_AREA, &v);
    render_board(&ed_sim, &v, false);
    if (ed_sim.done && ed_sim.time - ed_sim.done_time > 0.7f) render_results(&ed_sim);
    if (ed_sim.time < 2.5f) {
        int a = (int)(255 * SDL_min(1.0f, (2.5f - ed_sim.time) * 2));
        draw_text_shadow(SCREEN_W / 2, SCREEN_H - 40, 18, rgba(255, 255, 255, a), "CLICK ANYWHERE TO EDIT   F: 2X SPEED");
    }
    if (ed_fast) draw_text_shadow(SCREEN_W - 50, 30, 24, rgba(255, 255, 255, 200), "2X");
    // any click goes back to the editor, buttons come back
    if (g_in.pressed || g_in.rpressed) {
        g_in.consumed = true;
        ed_playing = false;
    }
}

// ---------- Frame and keys ----------

void editor_frame(float dt)
{
    ed_time += dt;
    if (toast_time > 0) toast_time -= dt;
    if (back_confirm > 0) back_confirm -= dt;
    if (clear_confirm > 0) clear_confirm -= dt;
    if (ed_sel >= ed.ent_count) ed_sel = -1;

    if (ed_playing) {
        play_frame(dt);
        draw_toast(SCREEN_H / 2);
        return;
    }

    render_backdrop(&ed);
    sim_init(&ed_view, &ed);
    ed_view.time = ed_time;
    BoardView v;
    board_layout(ed.cols, ed.rows, BOARD_AREA, &v);
    render_board(&ed_view, &v, true);
    draw_overlays(&v);
    board_input(&v);
    draw_top_bar();
    draw_panel();
    draw_toast(PANEL_Y - 70);
}

void editor_key(SDL_Keycode key, SDL_Keymod mod)
{
    if (ed_playing) {
        if (key == SDLK_ESCAPE || key == SDLK_SPACE) ed_playing = false;
        if (key == SDLK_F) ed_fast = !ed_fast;
        return;
    }
    if (key == SDLK_S && (mod & SDL_KMOD_CTRL)) save_level();
    else if (key == SDLK_SPACE) start_play();
    else if (key == SDLK_ESCAPE) ed_sel = -1;
    else if ((key == SDLK_DELETE || key == SDLK_BACKSPACE) && ed_sel >= 0) remove_entity(ed_sel);
    else if (key == SDLK_R && ed_sel >= 0 && rotatable(ed.ents[ed_sel].type)) rotate(ed_sel, false);
}
