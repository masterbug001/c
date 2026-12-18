// game.h - shared types, constants and function prototypes for Square Race
#ifndef GAME_H
#define GAME_H

#include <SDL3/SDL.h>
#include <stdbool.h>

// ---------- Screen (logical pixels, the window is scaled to fit) ----------
#define SCREEN_W 720
#define SCREEN_H 1280

// ---------- Grid limits ----------
#define MIN_COLS 6
#define MIN_ROWS 6
#define MAX_COLS 40
#define MAX_ROWS 60
#define DEFAULT_COLS 16
#define DEFAULT_ROWS 24

// ---------- Capacity limits ----------
#define MAX_ENTITIES 600
#define MAX_SQUARES 300
#define MAX_PARTICLES 5000
#define MAX_STAINS 2000
#define LEVEL_SLOTS 12
#define MAX_OBJECT_SIZE 12

// ---------- Gameplay tuning ----------
#define SQUARE_SIZE 0.8f          // square size in tiles
#define SIM_DT (1.0f / 120.0f)    // fixed physics step in seconds
#define TAIL_LEN 40               // tail samples (one per physics step)
#define WOOD_HITS 3               // hits needed to break wood
#define SWORD_DELAY 1.0f          // seconds before the dropper can pick the sword again
#define CLONE_GHOST_TIME 0.5f     // clone and original ignore each other this long
#define STONE_PUSH 0.6f           // stone speed = square speed * this when hit
#define STONE_FRICTION 4.0f       // how fast a pushed stone slows down (tiles/s^2)

// ---------- Enums ----------
typedef enum { TILE_FLOOR, TILE_WALL, TILE_FINISH } TileType;

typedef enum { DIR_RIGHT, DIR_DOWN, DIR_LEFT, DIR_UP } Direction;

typedef enum {
    COLOR_RED, COLOR_BLUE, COLOR_GREEN, COLOR_YELLOW, COLOR_PURPLE,
    COLOR_ORANGE, COLOR_BLACK, COLOR_WHITE, COLOR_CYAN, COLOR_PINK,
    COLOR_COUNT
} PaletteColor;

typedef enum {
    ENT_SQUARE,   // racer with optional tail
    ENT_GATE,     // colored barrier, only the same color square breaks it
    ENT_STONE,    // pushable block
    ENT_WOOD,     // breaks after 3 hits
    ENT_COUNTER,  // gray block with a number, breaks when the number reaches 0
    ENT_APPLE,    // clones the square that touches it
    ENT_SWORD,    // pickup, the holder kills the next square it touches
    ENT_SPIKE,    // kills on touch
    ENT_CLOSER,   // barrier that grows and closes the path behind the squares
    ENT_COUNT
} EntityType;

typedef enum { SCENE_TITLE, SCENE_SELECT, SCENE_EDITOR } Scene;

// ---------- Level data (what the editor edits and the save file stores) ----------
typedef struct {
    int type;        // EntityType
    int x, y, w, h;  // footprint in tiles
    int color;       // PaletteColor (square, gate, closer)
    int dir;         // Direction (spike, sword, closer)
    int value;       // counter: hits to break, closer: expand order
    bool tail;       // square: has a tail
    int angle;       // square: launch angle in degrees (0 = right, 90 = up)
    float speed;     // closer: growth speed in tiles per second
} Entity;

typedef struct {
    int cols, rows;
    Uint8 tiles[MAX_ROWS][MAX_COLS];  // TileType
    Entity ents[MAX_ENTITIES];
    int ent_count;
    int floor_theme, wall_theme, back_theme;  // indexes into g_themes
    float speed;                              // square speed in tiles per second
} Level;

typedef struct {
    const char* name;
    SDL_Color floor, wall, back_a, back_b;
} Theme;

// ---------- Simulation data (runtime copy of a level while playing) ----------
typedef struct {
    bool alive, finished;
    float x, y;           // top-left in tiles
    float vx, vy;         // tiles per second
    int color;
    bool tail;
    float hx[TAIL_LEN], hy[TAIL_LEN];  // past centers, newest first
    int hcount;
    int sword;            // index of the held sword body, or -1
    int ghost;            // square ignored for collisions (clone pair), or -1
    float ghost_time;
    int rank;             // finish position, 1 = first
} Square;

typedef struct {
    int type;             // EntityType (never ENT_SQUARE)
    bool active;
    float x, y, w, h;     // current rect in tiles
    float vx, vy;         // stone velocity
    int color, dir, value;
    float speed;
    float bx, by, bw, bh; // closer: starting rect
    float ext;            // closer: how far it has grown
    int state;            // closer: 0 waiting, 1 growing, 2 done
    int holder;           // sword: square holding it, or -1
    int dropper;          // sword: square that dropped it last
    float cooldown;       // sword: time until the dropper may pick it again
    int last_sq;          // last square that hit this body (hit debounce)
    float last_t;
    float flash;          // hit flash timer for drawing
} Body;

typedef struct {
    float x, y, vx, vy, life, max_life, size;
    SDL_Color color;
} Particle;

typedef struct { float x, y, size; } Stain;

typedef struct {
    const Level* L;
    float speed;
    Square sq[MAX_SQUARES];
    int sq_count;
    Body b[MAX_ENTITIES];
    int b_count;
    Particle p[MAX_PARTICLES];
    int p_count;
    Stain st[MAX_STAINS];
    int st_count;
    int finish_count, dead_count;
    float time;
    bool done;
    float done_time;
} Sim;

// Where a board is drawn: screen position of tile (0,0) and cell size in pixels
typedef struct { float ox, oy, cs; } BoardView;

// ---------- Input state for the immediate mode UI ----------
typedef struct {
    float mx, my;               // mouse position in logical pixels
    bool down, pressed, released;
    bool rdown, rpressed;
    float press_x, press_y;     // where the left button went down
    float hold;                 // how long the left button is held
    float repeat_timer;
    bool repeat;                // true on frames where a held button repeats
    bool consumed;              // a click was already used this frame
    float dt;
} Input;

// ---------- Globals ----------
extern SDL_Renderer* g_ren;
extern Input g_in;
extern bool g_quit;
extern const SDL_Color g_palette[COLOR_COUNT];
extern const char* const g_color_names[COLOR_COUNT];
#define THEME_COUNT 12
extern const Theme g_themes[THEME_COUNT];
extern const char* const g_entity_names[ENT_COUNT];

// ---------- main.c ----------
void set_scene(Scene scene);

// ---------- draw.c ----------
void draw_init(void);
SDL_FColor fcolor(SDL_Color c);
SDL_Color rgba(int r, int g, int b, int a);
SDL_Color shade(SDL_Color c, float f);
SDL_Color with_alpha(SDL_Color c, int a);
void fill_rect(float x, float y, float w, float h, SDL_Color c);
void outline_rect(float x, float y, float w, float h, float t, SDL_Color c);
void fill_tri(float x0, float y0, float x1, float y1, float x2, float y2, SDL_Color c);
void fill_quad(float x0, float y0, float x1, float y1, float x2, float y2, float x3, float y3, SDL_Color c);
void fill_circle(float cx, float cy, float r, SDL_Color c);
void draw_line(float x0, float y0, float x1, float y1, float t, SDL_Color c);
void draw_arrow(float x0, float y0, float x1, float y1, float t, SDL_Color c);
void fill_vgradient(float x, float y, float w, float h, SDL_Color top, SDL_Color bottom);
float text_width(const char* s, float size);
float fit_text(const char* s, float size, float max_w);
void draw_text(float x, float y, float size, SDL_Color c, const char* s);
void draw_text_center(float cx, float cy, float size, SDL_Color c, const char* s);
void draw_text_shadow(float cx, float cy, float size, SDL_Color c, const char* s);

// ---------- ui.c ----------
void ui_event(const SDL_Event* e);
void ui_begin_frame(float dt);
void ui_end_frame(void);
bool point_in(SDL_FRect r, float x, float y);
bool ui_hover(SDL_FRect r);
bool ui_click(SDL_FRect r);
bool ui_button(SDL_FRect r, const char* label, SDL_Color bg, bool selected);
bool ui_button_rep(SDL_FRect r, const char* label, SDL_Color bg, bool selected);
bool ui_swatch(SDL_FRect r, SDL_Color c, bool selected);
void draw_button(SDL_FRect r, const char* label, SDL_Color bg, bool selected, bool hover, bool held);

// ---------- level.c ----------
void level_paths_init(void);
void level_init(Level* L, int cols, int rows);
Entity entity_default(int type);
int level_entity_at(const Level* L, int tx, int ty);
bool level_area_free(const Level* L, int x, int y, int w, int h, int ignore);
int level_add(Level* L, Entity e);
void level_remove(Level* L, int index);
void level_resize(Level* L, int cols, int rows);
int level_next_color(const Level* L);
int level_next_order(const Level* L);
int level_count_type(const Level* L, int type);
bool level_save(const Level* L, int slot);
bool level_load(Level* L, int slot);

// ---------- sim.c ----------
void sim_init(Sim* s, const Level* L);
void sim_step(Sim* s);
void body_from_entity(const Entity* e, Body* b);
void spike_hazard(const Body* b, float* x, float* y, float* w, float* h);

// ---------- render.c ----------
void board_layout(int cols, int rows, SDL_FRect area, BoardView* v);
void render_backdrop(const Level* L);
void render_board(const Sim* s, const BoardView* v, bool editor);
void render_body(const Body* b, const BoardView* v, float time);
void render_entity_icon(const Entity* e, SDL_FRect r, float time);
void render_results(const Sim* s);
void draw_sword(float cx, float cy, float len, int dir);

// ---------- menu.c ----------
void title_enter(void);
void title_frame(float dt);
void select_enter(void);
void select_frame(float dt);

// ---------- editor.c ----------
void editor_open(int slot);
void editor_frame(float dt);
void editor_key(SDL_Keycode key, SDL_Keymod mod);

#endif
