// render.c - drawing the board, every object, the squares with their tails and particles
#include "game.h"
#include <math.h>
#include <stdio.h>

#define SQ SQUARE_SIZE

static const SDL_Color BLACK = { 0, 0, 0, 255 };
static const SDL_Color FINISH_GREEN = { 0, 228, 0, 255 };

// ---------- Layout ----------

// Fit a cols x rows grid (plus its half tile border) into an area
void board_layout(int cols, int rows, SDL_FRect a, BoardView* v)
{
    float cs = SDL_min(a.w / (cols + 1.0f), a.h / (rows + 1.0f));
    v->cs = cs;
    v->ox = a.x + (a.w - cols * cs) / 2;
    v->oy = a.y + (a.h - rows * cs) / 2;
}

static float sx(const BoardView* v, float x) { return v->ox + x * v->cs; }
static float sy(const BoardView* v, float y) { return v->oy + y * v->cs; }

static float line_w(const BoardView* v)
{
    return SDL_max(1.5f, v->cs * 0.06f);
}

// ---------- Backdrop ----------

// Checkerboard behind the board with darker top and bottom
void render_backdrop(const Level* L)
{
    const Theme* t = &g_themes[L->back_theme];
    const float size = 60;
    for (int y = 0; y * size < SCREEN_H; y++)
        for (int x = 0; x * size < SCREEN_W; x++)
            fill_rect(x * size, y * size, size, size, ((x + y) & 1) ? t->back_b : t->back_a);
    fill_vgradient(0, 0, SCREEN_W, 260, rgba(0, 0, 0, 110), rgba(0, 0, 0, 0));
    fill_vgradient(0, SCREEN_H - 260, SCREEN_W, 260, rgba(0, 0, 0, 0), rgba(0, 0, 0, 110));
}

// ---------- Board base ----------

// Floor with a soft light spot in the middle (3 x 3 vertex grid)
static void draw_floor(float x, float y, float w, float h, SDL_Color floor)
{
    SDL_Vertex v[9];
    for (int j = 0; j < 3; j++) {
        for (int i = 0; i < 3; i++) {
            bool center = i == 1 && j == 1;
            float f = center ? 1.05f : (j == 2 ? 0.86f : 0.93f);
            v[j * 3 + i] = (SDL_Vertex){ { x + w * i / 2, y + h * j / 2 }, fcolor(shade(floor, f)), { 0, 0 } };
        }
    }
    int idx[24], n = 0;
    for (int j = 0; j < 2; j++) {
        for (int i = 0; i < 2; i++) {
            int a = j * 3 + i, b = a + 1, c = a + 4, d = a + 3;
            idx[n++] = a; idx[n++] = b; idx[n++] = c;
            idx[n++] = a; idx[n++] = c; idx[n++] = d;
        }
    }
    SDL_RenderGeometry(g_ren, NULL, v, 9, idx, n);
}

static int tile_at(const Level* L, int tx, int ty)
{
    if (tx < 0 || ty < 0 || tx >= L->cols || ty >= L->rows) return -1;
    return L->tiles[ty][tx];
}

// Black and white checker band on the side of a finish tile that faces the floor
static void draw_finish_band(const BoardView* v, int tx, int ty, int side)
{
    const int n = 6;            // checks along one tile
    float c = v->cs / n;        // check size
    for (int a = 0; a < n; a++) {
        for (int b = 0; b < 2; b++) {
            float x, y;
            int gx, gy;
            switch (side) {
            case DIR_LEFT:  x = sx(v, tx) + b * c;              y = sy(v, ty) + a * c; gx = b;      gy = ty * n + a; break;
            case DIR_RIGHT: x = sx(v, tx + 1) - (b + 1) * c;    y = sy(v, ty) + a * c; gx = b;      gy = ty * n + a; break;
            case DIR_UP:    x = sx(v, tx) + a * c; y = sy(v, ty) + b * c;              gx = tx * n + a; gy = b; break;
            default:        x = sx(v, tx) + a * c; y = sy(v, ty + 1) - (b + 1) * c;    gx = tx * n + a; gy = b; break;
            }
            SDL_Color col = ((gx + gy) & 1) ? rgba(20, 20, 20, 255) : rgba(245, 245, 245, 255);
            fill_rect(x, y, c + 0.5f, c + 0.5f, col);
        }
    }
}

static void render_tiles(const Level* L, const BoardView* v, bool editor)
{
    float cs = v->cs, t = line_w(v);
    SDL_Color floor = g_themes[L->floor_theme].floor;
    SDL_Color wall = g_themes[L->wall_theme].wall;
    float W = L->cols * cs, H = L->rows * cs;

    // drop shadow, border frame (half a tile thick) and floor
    float bx = v->ox - cs / 2, by = v->oy - cs / 2, bw = W + cs, bh = H + cs;
    for (int k = 1; k <= 5; k++)
        fill_rect(bx - k * 3 + 6, by - k * 3 + 10, bw + k * 6, bh + k * 6, rgba(0, 0, 0, 22));
    fill_rect(bx, by, bw, bh, shade(wall, 0.92f));
    outline_rect(bx - 2, by - 2, bw + 4, bh + 4, 3, BLACK);
    draw_floor(v->ox, v->oy, W, H, floor);

    // faint grid lines help placing things in the editor
    if (editor) {
        SDL_Color gl = rgba(0, 0, 0, 30);
        for (int x = 1; x < L->cols; x++) fill_rect(sx(v, x) - 0.5f, v->oy, 1, H, gl);
        for (int y = 1; y < L->rows; y++) fill_rect(v->ox, sy(v, y) - 0.5f, W, 1, gl);
    }

    // walls and finish, merged into horizontal runs so there are no seams
    for (int ty = 0; ty < L->rows; ty++) {
        for (int tx = 0; tx < L->cols;) {
            int type = L->tiles[ty][tx];
            int end = tx + 1;
            while (end < L->cols && L->tiles[ty][end] == type) end++;
            if (type == TILE_WALL) fill_rect(sx(v, tx), sy(v, ty), (end - tx) * cs, cs, wall);
            if (type == TILE_FINISH) fill_rect(sx(v, tx), sy(v, ty), (end - tx) * cs, cs, FINISH_GREEN);
            tx = end;
        }
    }
    for (int ty = 0; ty < L->rows; ty++)
        for (int tx = 0; tx < L->cols; tx++) {
            if (L->tiles[ty][tx] != TILE_FINISH) continue;
            if (tile_at(L, tx - 1, ty) == TILE_FLOOR) draw_finish_band(v, tx, ty, DIR_LEFT);
            if (tile_at(L, tx + 1, ty) == TILE_FLOOR) draw_finish_band(v, tx, ty, DIR_RIGHT);
            if (tile_at(L, tx, ty - 1) == TILE_FLOOR) draw_finish_band(v, tx, ty, DIR_UP);
            if (tile_at(L, tx, ty + 1) == TILE_FLOOR) draw_finish_band(v, tx, ty, DIR_DOWN);
        }

    // straight black outlines wherever a wall (or the border) meets open space
    for (int ty = 0; ty < L->rows; ty++) {
        for (int tx = 0; tx < L->cols; tx++) {
            bool wall_here = L->tiles[ty][tx] == TILE_WALL;
            float x = sx(v, tx), y = sy(v, ty);
            int nb[4] = { tile_at(L, tx + 1, ty), tile_at(L, tx, ty + 1), tile_at(L, tx - 1, ty), tile_at(L, tx, ty - 1) };
            for (int d = 0; d < 4; d++) {
                bool edge = wall_here ? (nb[d] >= 0 && nb[d] != TILE_WALL) : (nb[d] < 0);
                if (!edge) continue;
                switch (d) {
                case DIR_RIGHT: fill_rect(x + cs - t / 2, y - t / 2, t, cs + t, BLACK); break;
                case DIR_DOWN:  fill_rect(x - t / 2, y + cs - t / 2, cs + t, t, BLACK); break;
                case DIR_LEFT:  fill_rect(x - t / 2, y - t / 2, t, cs + t, BLACK); break;
                default:        fill_rect(x - t / 2, y - t / 2, cs + t, t, BLACK); break;
                }
            }
        }
    }
}

// ---------- Objects ----------

// Sword pixel art, blade pointing right
static const char* const SWORD_PIX[9] = {
    ".....kk...........",
    ".....kgk..........",
    ".....kgkkkkkkkkk..",
    "kk...kgwwwwwwwwwk.",
    "kdbbbgglllllllllwk",
    "kk...kgwwwwwwwwwk.",
    ".....kgkkkkkkkkk..",
    ".....kgk..........",
    ".....kk...........",
};

void draw_sword(float cx, float cy, float len, int dir)
{
    const int W = 18, H = 9;
    float p = len / W;
    bool vertical = dir == DIR_DOWN || dir == DIR_UP;
    float x0 = cx - (vertical ? H : W) * p / 2;
    float y0 = cy - (vertical ? W : H) * p / 2;
    for (int r = 0; r < H; r++) {
        for (int c = 0; c < W; c++) {
            SDL_Color col;
            switch (SWORD_PIX[r][c]) {
            case 'k': col = rgba(25, 25, 30, 255); break;
            case 'g': col = rgba(95, 95, 100, 255); break;
            case 'w': col = rgba(238, 238, 242, 255); break;
            case 'l': col = rgba(185, 185, 195, 255); break;
            case 'b': col = rgba(125, 78, 36, 255); break;
            case 'd': col = rgba(70, 70, 75, 255); break;
            default: continue;
            }
            int px, py;
            switch (dir) {
            case DIR_RIGHT: px = c;         py = r;         break;
            case DIR_LEFT:  px = W - 1 - c; py = r;         break;
            case DIR_DOWN:  px = H - 1 - r; py = c;         break;
            default:        px = r;         py = W - 1 - c; break;
            }
            fill_rect(x0 + px * p, y0 + py * p, p + 0.3f, p + 0.3f, col);
        }
    }
}

// Colored barrier: light, dark and light stripes along its length
static void draw_gate(const Body* b, const BoardView* v)
{
    SDL_Color c = g_palette[b->color];
    float x = sx(v, b->x), y = sy(v, b->y), w = b->w * v->cs, h = b->h * v->cs;
    fill_rect(x, y, w, h, c);
    if (w >= h) fill_rect(x, y + h * 0.36f, w, h * 0.28f, shade(c, 0.6f));
    else fill_rect(x + w * 0.36f, y, w * 0.28f, h, shade(c, 0.6f));
    outline_rect(x, y, w, h, line_w(v), BLACK);
}

// Pushable stone: blue gray block with an inset square
static void draw_stone(const Body* b, const BoardView* v)
{
    float x = sx(v, b->x), y = sy(v, b->y), w = b->w * v->cs, h = b->h * v->cs;
    float m = SDL_min(w, h), t = line_w(v);
    fill_rect(x, y, w, h, rgba(98, 112, 168, 255));
    outline_rect(x + t, y + t, w - 2 * t, h - 2 * t, m * 0.07f, rgba(52, 60, 100, 255));
    float ix = x + w * 0.25f, iy = y + h * 0.25f, iw = w * 0.5f, ih = h * 0.5f;
    fill_rect(ix, iy, iw, ih, rgba(112, 128, 186, 255));
    outline_rect(ix, iy, iw, ih, m * 0.06f, rgba(60, 70, 112, 255));
    float chip = m * 0.07f;
    fill_rect(x + t + chip, y + t + chip, chip, chip, rgba(40, 46, 80, 255));
    fill_rect(x + w - t - 2 * chip, y + h - t - 2 * chip, chip, chip, rgba(40, 46, 80, 255));
    fill_rect(x + w - t - 2 * chip, y + t + chip, chip, chip * 1.5f, rgba(40, 46, 80, 255));
    outline_rect(x, y, w, h, t, BLACK);
}

// One wooden plank; "len" runs along the plank. hp 3 = intact, 2 and 1 = cracked
static void draw_plank(float x, float y, float w, float h, bool vertical, int hp, int seed, float t)
{
    SDL_Color base = hp <= 1 ? rgba(150, 88, 74, 255) : rgba(170, 102, 86, 255);
    SDL_Color dark = rgba(118, 64, 52, 255);
    fill_rect(x, y, w, h, base);
    float across = vertical ? w : h, along = vertical ? h : w;
    // darker strips on the long sides
    if (vertical) {
        fill_rect(x, y, across * 0.14f, h, dark);
        fill_rect(x + w - across * 0.14f, y, across * 0.14f, h, dark);
    } else {
        fill_rect(x, y, w, across * 0.14f, dark);
        fill_rect(x, y + h - across * 0.14f, w, across * 0.14f, dark);
    }
    // grain marks and nails
    float g = across * 0.12f;
    for (int k = 0; k < 2; k++) {
        float a = along * (0.3f + 0.35f * k + 0.05f * ((seed + k) % 3));
        float u = across * (0.35f + 0.15f * ((seed + k) & 1));
        if (vertical) fill_rect(x + u, y + a, g, g * 2.5f, rgba(210, 148, 118, 255));
        else fill_rect(x + a, y + u, g * 2.5f, g, rgba(210, 148, 118, 255));
    }
    float nail = across * 0.13f;
    for (int k = 0; k < 2; k++) {
        float a = k == 0 ? along * 0.06f : along - along * 0.06f - nail;
        if (vertical) fill_rect(x + across / 2 - nail / 2, y + a, nail, nail, rgba(25, 20, 20, 255));
        else fill_rect(x + a, y + across / 2 - nail / 2, nail, nail, rgba(25, 20, 20, 255));
    }
    // cracks: zig zag lines across the plank
    int cracks = hp >= 3 ? 0 : (hp == 2 ? 1 : 2);
    for (int c = 0; c < cracks; c++) {
        float a0 = along * (c == 0 ? 0.38f : 0.68f);
        float px = 0, py = 0;
        for (int k = 0; k <= 4; k++) {
            float u = across * (k / 4.0f);
            float a = a0 + along * 0.06f * ((k + seed + c) % 2 ? 1.0f : -1.0f);
            float qx = vertical ? x + u : x + a;
            float qy = vertical ? y + a : y + u;
            if (k > 0) draw_line(px, py, qx, qy, t * 0.9f, rgba(45, 22, 18, 255));
            px = qx;
            py = qy;
        }
    }
    outline_rect(x, y, w, h, t, BLACK);
}

static void draw_wood(const Body* b, const BoardView* v)
{
    float cs = v->cs, t = line_w(v);
    bool vertical = b->h >= b->w;
    int planks = (int)(vertical ? b->w : b->h);
    for (int i = 0; i < planks; i++) {
        if (vertical) draw_plank(sx(v, b->x + i + 0.1f), sy(v, b->y) + 1, cs * 0.8f, b->h * cs - 2, true, b->value, i, t);
        else draw_plank(sx(v, b->x) + 1, sy(v, b->y + i + 0.1f), b->w * cs - 2, cs * 0.8f, false, b->value, i, t);
    }
}

// Gray beveled block with the number of hits left
static void draw_counter(const Body* b, const BoardView* v)
{
    float x = sx(v, b->x), y = sy(v, b->y), w = b->w * v->cs, h = b->h * v->cs;
    float bv = SDL_min(w, h) * 0.12f;
    float ix = x + bv, iy = y + bv, iw = w - 2 * bv, ih = h - 2 * bv;
    fill_rect(ix, iy, iw, ih, b->flash > 0 ? rgba(255, 255, 255, 255) : rgba(226, 226, 230, 255));
    fill_quad(x, y, x + w, y, ix + iw, iy, ix, iy, rgba(186, 186, 192, 255));                    // top
    fill_quad(x + w, y, x + w, y + h, ix + iw, iy + ih, ix + iw, iy, rgba(152, 152, 158, 255));  // right
    fill_quad(x, y + h, ix, iy + ih, ix + iw, iy + ih, x + w, y + h, rgba(45, 45, 50, 255));     // bottom
    fill_quad(x, y, ix, iy, ix, iy + ih, x, y + h, rgba(78, 78, 84, 255));                       // left
    outline_rect(x, y, w, h, line_w(v), BLACK);
    char num[16];
    SDL_snprintf(num, sizeof num, "%d", b->value);
    float size = SDL_min(ih * 0.55f, iw * 0.85f / SDL_max(1, (int)SDL_strlen(num)));
    SDL_Color c = rgba(45, 45, 50, 255);
    draw_text_center(x + w / 2, y + h / 2, size, c, num);
    draw_text_center(x + w / 2 + size * 0.07f, y + h / 2, size, c, num);
}

// Red apple with a bite
static void draw_apple(const Body* b, const BoardView* v)
{
    float cx = sx(v, b->x + b->w / 2), cy = sy(v, b->y + b->h / 2);
    float r = SDL_min(b->w, b->h) * v->cs * 0.42f;
    SDL_Color dark = rgba(120, 8, 18, 255), red = rgba(175, 18, 30, 255);
    fill_circle(cx - r * 0.3f, cy + r * 0.08f, r * 0.82f + 2, BLACK);
    fill_circle(cx + r * 0.3f, cy + r * 0.08f, r * 0.82f + 2, BLACK);
    fill_circle(cx - r * 0.3f, cy + r * 0.08f, r * 0.82f, dark);
    fill_circle(cx + r * 0.3f, cy + r * 0.08f, r * 0.82f, dark);
    fill_circle(cx - r * 0.22f, cy, r * 0.72f, red);
    fill_circle(cx - r * 0.42f, cy - r * 0.3f, r * 0.2f, rgba(235, 110, 110, 255));
    // bite: cream flesh on the right side
    fill_circle(cx + r * 0.62f, cy + r * 0.05f, r * 0.42f, rgba(245, 236, 190, 255));
    fill_circle(cx + r * 0.78f, cy - r * 0.2f, r * 0.12f, rgba(230, 215, 160, 255));
    fill_circle(cx + r * 0.7f, cy + r * 0.3f, r * 0.1f, rgba(230, 215, 160, 255));
    // stem and leaf
    draw_line(cx, cy - r * 0.6f, cx + r * 0.15f, cy - r * 1.1f, r * 0.12f, rgba(90, 50, 20, 255));
    fill_tri(cx + r * 0.12f, cy - r * 0.9f, cx + r * 0.6f, cy - r * 1.1f, cx + r * 0.35f, cy - r * 0.75f,
             rgba(40, 150, 40, 255));
}

// Two metal spikes pointing in b->dir. Local u runs along the base, v toward the tips.
static void spike_point(const Body* b, float u, float vv, const BoardView* v, float* px, float* py)
{
    float x, y;
    switch (b->dir) {
    case DIR_UP:    x = b->x + u;      y = b->y + 1 - vv; break;
    case DIR_DOWN:  x = b->x + u;      y = b->y + vv;     break;
    case DIR_RIGHT: x = b->x + vv;     y = b->y + u;      break;
    default:        x = b->x + 1 - vv; y = b->y + u;      break;
    }
    *px = sx(v, x);
    *py = sy(v, y);
}

static void draw_spike(const Body* b, const BoardView* v)
{
    float t = line_w(v);
    for (int k = 0; k < 2; k++) {
        float u0 = k * 0.5f, um = u0 + 0.25f, u1 = u0 + 0.5f;
        float ax, ay, mx, my, bx, by, tx, ty;
        spike_point(b, u0, 0, v, &ax, &ay);
        spike_point(b, um, 0, v, &mx, &my);
        spike_point(b, u1, 0, v, &bx, &by);
        spike_point(b, um, 0.62f, v, &tx, &ty);
        fill_tri(ax, ay, mx, my, tx, ty, rgba(205, 205, 212, 255));
        fill_tri(mx, my, bx, by, tx, ty, rgba(95, 95, 102, 255));
        draw_line(ax, ay, tx, ty, t, BLACK);
        draw_line(bx, by, tx, ty, t, BLACK);
        draw_line(ax, ay, bx, by, t, BLACK);
    }
}

static void draw_closer(const Body* b, const BoardView* v)
{
    SDL_Color c = g_palette[b->color];
    float x = sx(v, b->x), y = sy(v, b->y), w = b->w * v->cs, h = b->h * v->cs;
    fill_rect(x, y, w, h, c);
    fill_vgradient(x, y, w, h, rgba(255, 255, 255, 25), rgba(0, 0, 0, 35));
    outline_rect(x, y, w, h, line_w(v), BLACK);
}

void render_body(const Body* b, const BoardView* v, float time)
{
    if (!b->active) return;
    switch (b->type) {
    case ENT_GATE:    draw_gate(b, v); break;
    case ENT_STONE:   draw_stone(b, v); break;
    case ENT_WOOD:    draw_wood(b, v); break;
    case ENT_COUNTER: draw_counter(b, v); break;
    case ENT_APPLE:   draw_apple(b, v); break;
    case ENT_SPIKE:   draw_spike(b, v); break;
    case ENT_CLOSER:  draw_closer(b, v); break;
    case ENT_SWORD:
        if (b->holder < 0) {
            float bob = sinf(time * 4.0f) * v->cs * 0.04f;
            // blink while the dropper still cannot take it back
            if (b->cooldown > 0 && fmodf(time, 0.2f) < 0.1f) break;
            draw_sword(sx(v, b->x + b->w / 2), sy(v, b->y + b->h / 2) + bob,
                       SDL_max(b->w, b->h) * v->cs * 0.95f, b->dir);
        }
        break;
    default: break;
    }
}

// ---------- Squares ----------

// Fluttering tail: a ribbon along the past positions that gets thinner toward the end
static void render_tail(const Square* q, const BoardView* v, float time, int idx)
{
    enum { MAXV = TAIL_LEN * 2 };
    int n = q->hcount;
    if (n < 3) return;
    SDL_Vertex vert[MAXV];
    int ind[(TAIL_LEN - 1) * 6];
    float base = SQ * v->cs * 0.45f;
    float nx = 0, ny = 1;
    SDL_Color col = shade(g_palette[q->color], 0.92f);
    for (int k = 0; k < n; k++) {
        float px = sx(v, q->hx[k]), py = sy(v, q->hy[k]);
        int a = k > 0 ? k - 1 : 0, b = k < n - 1 ? k + 1 : n - 1;
        float dx = q->hx[a] - q->hx[b], dy = q->hy[a] - q->hy[b];
        float len = sqrtf(dx * dx + dy * dy);
        if (len > 0.0001f) { nx = -dy / len; ny = dx / len; }
        float f = (float)k / (n - 1);
        float width = base * powf(1.0f - f, 0.7f);
        float wave = sinf(time * 16.0f + k * 0.35f + idx * 1.7f) * base * 0.45f * f;
        SDL_FColor fc = fcolor(with_alpha(col, (int)(255 - 90 * f)));
        vert[k * 2 + 0] = (SDL_Vertex){ { px + nx * (width + wave), py + ny * (width + wave) }, fc, { 0, 0 } };
        vert[k * 2 + 1] = (SDL_Vertex){ { px - nx * (width - wave), py - ny * (width - wave) }, fc, { 0, 0 } };
    }
    int m = 0;
    for (int k = 0; k < n - 1; k++) {
        int l0 = k * 2, r0 = l0 + 1, l1 = l0 + 2, r1 = l0 + 3;
        ind[m++] = l0; ind[m++] = r0; ind[m++] = l1;
        ind[m++] = r0; ind[m++] = r1; ind[m++] = l1;
    }
    SDL_RenderGeometry(g_ren, NULL, vert, n * 2, ind, m);
}

static void render_square(const Square* q, const BoardView* v)
{
    float x = sx(v, q->x), y = sy(v, q->y), s = SQ * v->cs;
    fill_rect(x, y, s, s, g_palette[q->color]);
    outline_rect(x, y, s, s, line_w(v), BLACK);
}

// Direction a held sword points: the way the square is going
static int velocity_dir(const Square* q)
{
    if (fabsf(q->vx) >= fabsf(q->vy)) return q->vx >= 0 ? DIR_RIGHT : DIR_LEFT;
    return q->vy >= 0 ? DIR_DOWN : DIR_UP;
}

void render_board(const Sim* s, const BoardView* v, bool editor)
{
    const Level* L = s->L;
    render_tiles(L, v, editor);

    // closers go first so everything else is drawn on top
    for (int i = 0; i < s->b_count; i++)
        if (s->b[i].type == ENT_CLOSER) render_body(&s->b[i], v, s->time);
    for (int i = 0; i < s->b_count; i++)
        if (s->b[i].type != ENT_CLOSER && s->b[i].type != ENT_SWORD) render_body(&s->b[i], v, s->time);

    // blood on spikes
    for (int i = 0; i < s->st_count; i++) {
        const Stain* st = &s->st[i];
        fill_rect(sx(v, st->x), sy(v, st->y), st->size * v->cs, st->size * v->cs, rgba(185, 0, 0, 255));
    }
    for (int i = 0; i < s->b_count; i++)
        if (s->b[i].type == ENT_SWORD) render_body(&s->b[i], v, s->time);

    for (int i = 0; i < s->sq_count; i++)
        if (s->sq[i].alive && s->sq[i].tail) render_tail(&s->sq[i], v, s->time, i);
    for (int i = 0; i < s->sq_count; i++)
        if (s->sq[i].alive) render_square(&s->sq[i], v);

    // swords held by squares
    for (int i = 0; i < s->sq_count; i++) {
        const Square* q = &s->sq[i];
        if (!q->alive || q->sword < 0) continue;
        int dir = velocity_dir(q);
        float cx = sx(v, q->x + SQ / 2), cy = sy(v, q->y + SQ / 2);
        float off = v->cs * 0.75f;
        if (dir == DIR_RIGHT) cx += off;
        if (dir == DIR_LEFT) cx -= off;
        if (dir == DIR_DOWN) cy += off;
        if (dir == DIR_UP) cy -= off;
        draw_sword(cx, cy, v->cs * 1.4f, dir);
    }

    for (int i = 0; i < s->p_count; i++) {
        const Particle* p = &s->p[i];
        float a = SDL_min(1.0f, p->life / p->max_life * 2.0f);
        float size = p->size * v->cs;
        fill_rect(sx(v, p->x) - size / 2, sy(v, p->y) - size / 2, size, size, with_alpha(p->color, (int)(255 * a)));
    }

    // finish position above finished squares
    for (int i = 0; i < s->sq_count; i++) {
        const Square* q = &s->sq[i];
        if (!q->alive || !q->finished) continue;
        char txt[8];
        SDL_snprintf(txt, sizeof txt, "%d", q->rank);
        draw_text_shadow(sx(v, q->x + SQ / 2), sy(v, q->y) - v->cs * 0.35f, v->cs * 0.5f, rgba(255, 255, 255, 255), txt);
    }
}

// Small picture of an object for the editor palette
void render_entity_icon(const Entity* e, SDL_FRect r, float time)
{
    float cs = SDL_min(r.w / e->w, r.h / e->h);
    BoardView v = { r.x + (r.w - e->w * cs) / 2, r.y + (r.h - e->h * cs) / 2, cs };
    if (e->type == ENT_SQUARE) {
        Square q;
        SDL_memset(&q, 0, sizeof q);
        q.alive = true;
        q.tail = true;
        q.color = e->color;
        q.x = 0.35f;
        q.y = 0.05f;
        for (int k = 0; k < 14; k++) {
            q.hx[k] = q.x + SQ / 2 - k * 0.045f;
            q.hy[k] = q.y + SQ / 2 + k * 0.045f;
        }
        q.hcount = 14;
        BoardView sv = { r.x + r.w * 0.05f, r.y + r.h * 0.05f, r.w * 0.7f };
        render_tail(&q, &sv, time, 0);
        render_square(&q, &sv);
        return;
    }
    Body b;
    body_from_entity(e, &b);
    b.x = b.y = 0;
    render_body(&b, &v, time);
}

// ---------- Results ----------

static const char* ordinal(int n)
{
    switch (n) {
    case 1: return "ST";
    case 2: return "ND";
    case 3: return "RD";
    default: return "TH";
    }
}

void render_results(const Sim* s)
{
    int order[MAX_SQUARES], n = 0;
    for (int rank = 1; rank <= s->finish_count && n < 8; rank++)
        for (int i = 0; i < s->sq_count; i++)
            if (s->sq[i].finished && s->sq[i].alive && s->sq[i].rank == rank) order[n++] = i;

    float h = 210 + (n > 0 ? n : 1) * 56.0f;
    float x = 110, y = (SCREEN_H - h) / 2, w = 500;
    fill_rect(x + 8, y + 10, w, h, rgba(0, 0, 0, 90));
    fill_rect(x, y, w, h, rgba(30, 32, 44, 235));
    outline_rect(x, y, w, h, 4, rgba(0, 0, 0, 255));
    draw_text_shadow(x + w / 2, y + 50, 40, rgba(255, 220, 40, 255), "RACE OVER");
    float ly = y + 110;
    if (n == 0) {
        draw_text_shadow(x + w / 2, ly + 20, 24, rgba(255, 90, 90, 255), "NOBODY FINISHED");
        ly += 56;
    }
    for (int k = 0; k < n; k++) {
        const Square* q = &s->sq[order[k]];
        char txt[48];
        SDL_snprintf(txt, sizeof txt, "%d%s", q->rank, ordinal(q->rank));
        draw_text(x + 50, ly + 6, 28, rgba(255, 255, 255, 255), txt);
        fill_rect(x + 170, ly, 40, 40, g_palette[q->color]);
        outline_rect(x + 170, ly, 40, 40, 2, BLACK);
        draw_text(x + 230, ly + 8, 24, rgba(230, 230, 230, 255), g_color_names[q->color]);
        ly += 56;
    }
    char dead[48];
    SDL_snprintf(dead, sizeof dead, "DEAD: %d", s->dead_count);
    draw_text_center(x + w / 2, ly + 20, 20, rgba(255, 120, 120, 255), dead);
    draw_text_center(x + w / 2, y + h - 30, 16, rgba(180, 180, 190, 255), "CLICK TO EDIT");
}
