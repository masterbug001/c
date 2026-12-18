// level.c - level data: colors, themes, editing helpers and save / load
#include "game.h"
#include <stdio.h>
#include <string.h>

const SDL_Color g_palette[COLOR_COUNT] = {
    { 235, 25, 25, 255 },   // red
    { 20, 100, 240, 255 },  // blue
    { 30, 220, 30, 255 },   // green
    { 250, 228, 10, 255 },  // yellow
    { 135, 25, 225, 255 },  // purple
    { 245, 140, 0, 255 },   // orange
    { 22, 22, 24, 255 },    // black
    { 225, 225, 228, 255 }, // white
    { 40, 215, 235, 255 },  // cyan
    { 250, 110, 190, 255 }, // pink
};

const char* const g_color_names[COLOR_COUNT] = {
    "RED", "BLUE", "GREEN", "YELLOW", "PURPLE", "ORANGE", "BLACK", "WHITE", "CYAN", "PINK"
};

const char* const g_entity_names[ENT_COUNT] = {
    "SQUARE", "GATE", "STONE", "WOOD", "COUNTER", "APPLE", "SWORD", "SPIKE", "CLOSER"
};

// name, floor, wall, backdrop checker A, backdrop checker B
const Theme g_themes[THEME_COUNT] = {
    { "SLATE",     { 170, 184, 198, 255 }, { 38, 42, 56, 255 },   { 78, 90, 96, 255 },    { 48, 56, 62, 255 } },
    { "CRIMSON",   { 242, 208, 204, 255 }, { 176, 52, 68, 255 },  { 205, 35, 45, 255 },   { 125, 12, 22, 255 } },
    { "VIOLET",    { 232, 212, 250, 255 }, { 138, 58, 208, 255 }, { 176, 118, 226, 255 }, { 92, 30, 152, 255 } },
    { "GOLD",      { 255, 246, 206, 255 }, { 250, 206, 18, 255 }, { 226, 178, 76, 255 },  { 112, 86, 30, 255 } },
    { "TANGERINE", { 255, 228, 200, 255 }, { 245, 116, 8, 255 },  { 190, 118, 76, 255 },  { 92, 52, 30, 255 } },
    { "OCEAN",     { 176, 212, 232, 255 }, { 44, 70, 100, 255 },  { 128, 180, 200, 255 }, { 58, 98, 118, 255 } },
    { "FOREST",    { 255, 248, 226, 255 }, { 20, 145, 20, 255 },  { 200, 236, 200, 255 }, { 30, 92, 30, 255 } },
    { "NIGHT",     { 176, 182, 206, 255 }, { 44, 50, 72, 255 },   { 62, 72, 112, 255 },   { 30, 36, 62, 255 } },
    { "ROSE",      { 255, 198, 210, 255 }, { 182, 52, 70, 255 },  { 228, 62, 80, 255 },   { 120, 20, 30, 255 } },
    { "RUST",      { 255, 230, 214, 255 }, { 176, 60, 10, 255 },  { 232, 132, 132, 255 }, { 110, 40, 40, 255 } },
    { "MOSS",      { 196, 214, 166, 255 }, { 44, 54, 40, 255 },   { 132, 162, 102, 255 }, { 80, 102, 60, 255 } },
    { "MONO",      { 236, 236, 236, 255 }, { 64, 64, 64, 255 },   { 150, 150, 150, 255 }, { 92, 92, 92, 255 } },
};

// Folder where the 12 level slots are saved (next to the executable)
static char s_level_dir[1024];

void level_paths_init(void)
{
    const char* base = SDL_GetBasePath();
    SDL_snprintf(s_level_dir, sizeof s_level_dir, "%slevels", base ? base : "");
    SDL_CreateDirectory(s_level_dir);
}

static void slot_path(int slot, char* out, size_t n)
{
    SDL_snprintf(out, n, "%s/slot%02d.txt", s_level_dir, slot + 1);
}

// ---------- Editing helpers ----------

void level_init(Level* L, int cols, int rows)
{
    memset(L, 0, sizeof *L);
    L->cols = SDL_clamp(cols, MIN_COLS, MAX_COLS);
    L->rows = SDL_clamp(rows, MIN_ROWS, MAX_ROWS);
    L->floor_theme = L->wall_theme = L->back_theme = 0;
    L->speed = 5.0f;
}

// Default properties of a newly placed object
Entity entity_default(int type)
{
    Entity e;
    memset(&e, 0, sizeof e);
    e.type = type;
    e.w = 1;
    e.h = 1;
    e.angle = 60;
    e.speed = 0.6f;
    switch (type) {
    case ENT_SQUARE:  e.tail = true; break;
    case ENT_GATE:    e.w = 2; e.color = COLOR_RED; break;
    case ENT_STONE:   e.w = 2; e.h = 2; break;
    case ENT_WOOD:    e.h = 2; break;
    case ENT_COUNTER: e.w = 2; e.h = 2; e.value = 10; break;
    case ENT_SWORD:   e.w = 2; e.dir = DIR_RIGHT; break;
    case ENT_SPIKE:   e.dir = DIR_UP; break;
    case ENT_CLOSER:  e.w = 2; e.dir = DIR_DOWN; e.color = COLOR_ORANGE; e.value = 1; break;
    default: break;
    }
    return e;
}

// Index of the object covering tile (tx, ty), or -1
int level_entity_at(const Level* L, int tx, int ty)
{
    for (int i = L->ent_count - 1; i >= 0; i--) {
        const Entity* e = &L->ents[i];
        if (tx >= e->x && ty >= e->y && tx < e->x + e->w && ty < e->y + e->h) return i;
    }
    return -1;
}

// True if the area is inside the grid, has no walls and no other object (except "ignore")
bool level_area_free(const Level* L, int x, int y, int w, int h, int ignore)
{
    if (x < 0 || y < 0 || x + w > L->cols || y + h > L->rows) return false;
    for (int ty = y; ty < y + h; ty++)
        for (int tx = x; tx < x + w; tx++)
            if (L->tiles[ty][tx] == TILE_WALL) return false;
    for (int i = 0; i < L->ent_count; i++) {
        if (i == ignore) continue;
        const Entity* e = &L->ents[i];
        if (x < e->x + e->w && e->x < x + w && y < e->y + e->h && e->y < y + h) return false;
    }
    return true;
}

int level_add(Level* L, Entity e)
{
    if (L->ent_count >= MAX_ENTITIES) return -1;
    L->ents[L->ent_count] = e;
    return L->ent_count++;
}

// Removing keeps the order of the others (closers expand in placement order)
void level_remove(Level* L, int index)
{
    if (index < 0 || index >= L->ent_count) return;
    memmove(&L->ents[index], &L->ents[index + 1], (size_t)(L->ent_count - index - 1) * sizeof(Entity));
    L->ent_count--;
}

// Change the grid size; objects that no longer fit are removed
void level_resize(Level* L, int cols, int rows)
{
    cols = SDL_clamp(cols, MIN_COLS, MAX_COLS);
    rows = SDL_clamp(rows, MIN_ROWS, MAX_ROWS);
    for (int ty = 0; ty < MAX_ROWS; ty++)
        for (int tx = 0; tx < MAX_COLS; tx++)
            if (tx >= cols || ty >= rows) L->tiles[ty][tx] = TILE_FLOOR;
    L->cols = cols;
    L->rows = rows;
    for (int i = L->ent_count - 1; i >= 0; i--) {
        const Entity* e = &L->ents[i];
        if (e->x + e->w > cols || e->y + e->h > rows) level_remove(L, i);
    }
}

int level_count_type(const Level* L, int type)
{
    int n = 0;
    for (int i = 0; i < L->ent_count; i++)
        if (L->ents[i].type == type) n++;
    return n;
}

// First palette color not used by any square yet
int level_next_color(const Level* L)
{
    bool used[COLOR_COUNT] = { 0 };
    for (int i = 0; i < L->ent_count; i++)
        if (L->ents[i].type == ENT_SQUARE) used[L->ents[i].color] = true;
    for (int c = 0; c < COLOR_COUNT; c++)
        if (!used[c]) return c;
    return level_count_type(L, ENT_SQUARE) % COLOR_COUNT;
}

// Next closer order number (closers expand in placement order)
int level_next_order(const Level* L)
{
    int best = 0;
    for (int i = 0; i < L->ent_count; i++)
        if (L->ents[i].type == ENT_CLOSER && L->ents[i].value > best) best = L->ents[i].value;
    return best + 1;
}

// ---------- Save / load (simple text format) ----------

bool level_save(const Level* L, int slot)
{
    char path[1100];
    slot_path(slot, path, sizeof path);
    FILE* f = fopen(path, "w");
    if (!f) return false;
    fprintf(f, "SQUARERACE 1\n");
    fprintf(f, "grid %d %d\n", L->cols, L->rows);
    fprintf(f, "theme %d %d %d\n", L->floor_theme, L->wall_theme, L->back_theme);
    fprintf(f, "speed %.2f\n", L->speed);
    fprintf(f, "tiles\n");
    for (int ty = 0; ty < L->rows; ty++) {
        for (int tx = 0; tx < L->cols; tx++) {
            int t = L->tiles[ty][tx];
            fputc(t == TILE_WALL ? '#' : t == TILE_FINISH ? 'F' : '.', f);
        }
        fputc('\n', f);
    }
    fprintf(f, "entities %d\n", L->ent_count);
    for (int i = 0; i < L->ent_count; i++) {
        const Entity* e = &L->ents[i];
        fprintf(f, "%d %d %d %d %d %d %d %d %d %d %.2f\n", e->type, e->x, e->y, e->w, e->h,
                e->color, e->dir, e->value, e->tail ? 1 : 0, e->angle, e->speed);
    }
    fclose(f);
    return true;
}

bool level_load(Level* L, int slot)
{
    char path[1100];
    slot_path(slot, path, sizeof path);
    FILE* f = fopen(path, "r");
    if (!f) return false;

    char line[256];
    int version = 0, cols = 0, rows = 0;
    bool ok = fgets(line, sizeof line, f) && sscanf(line, "SQUARERACE %d", &version) == 1;
    ok = ok && fgets(line, sizeof line, f) && sscanf(line, "grid %d %d", &cols, &rows) == 2;
    if (!ok) {
        fclose(f);
        return false;
    }
    level_init(L, cols, rows);

    if (fgets(line, sizeof line, f))
        sscanf(line, "theme %d %d %d", &L->floor_theme, &L->wall_theme, &L->back_theme);
    if (fgets(line, sizeof line, f)) sscanf(line, "speed %f", &L->speed);
    L->floor_theme = SDL_clamp(L->floor_theme, 0, THEME_COUNT - 1);
    L->wall_theme = SDL_clamp(L->wall_theme, 0, THEME_COUNT - 1);
    L->back_theme = SDL_clamp(L->back_theme, 0, THEME_COUNT - 1);
    L->speed = SDL_clamp(L->speed, 1.0f, 15.0f);

    if (!fgets(line, sizeof line, f)) { fclose(f); return true; }  // "tiles"
    for (int ty = 0; ty < rows && ty < L->rows; ty++) {
        if (!fgets(line, sizeof line, f)) break;
        for (int tx = 0; tx < L->cols && line[tx] && line[tx] != '\n'; tx++)
            L->tiles[ty][tx] = line[tx] == '#' ? TILE_WALL : line[tx] == 'F' ? TILE_FINISH : TILE_FLOOR;
    }

    int count = 0;
    if (fgets(line, sizeof line, f)) sscanf(line, "entities %d", &count);
    for (int i = 0; i < count && fgets(line, sizeof line, f); i++) {
        Entity e;
        memset(&e, 0, sizeof e);
        int tail = 0;
        if (sscanf(line, "%d %d %d %d %d %d %d %d %d %d %f", &e.type, &e.x, &e.y, &e.w, &e.h,
                   &e.color, &e.dir, &e.value, &tail, &e.angle, &e.speed) != 11) continue;
        if (e.type < 0 || e.type >= ENT_COUNT) continue;
        e.tail = tail != 0;
        e.w = SDL_clamp(e.w, 1, MAX_OBJECT_SIZE);
        e.h = SDL_clamp(e.h, 1, MAX_OBJECT_SIZE);
        e.color = SDL_clamp(e.color, 0, COLOR_COUNT - 1);
        e.dir &= 3;
        if (e.x < 0 || e.y < 0 || e.x + e.w > L->cols || e.y + e.h > L->rows) continue;
        level_add(L, e);
    }
    fclose(f);
    return true;
}
