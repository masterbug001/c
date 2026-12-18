// sim.c - game simulation: movement, bouncing and the rules of every object
#include "game.h"
#include <limits.h>
#include <math.h>
#include <string.h>

#define SQ SQUARE_SIZE
#define EPS 0.001f

static const SDL_Color BLOOD = { 200, 0, 0, 255 };
static const SDL_Color WOOD_COLOR = { 168, 100, 84, 255 };
static const SDL_Color COUNTER_COLOR = { 205, 205, 210, 255 };
static const SDL_Color STONE_COLOR = { 98, 112, 168, 255 };

// What a collision query looks for
enum { M_TILES = 1, M_BODY_SQ = 2, M_BODY_BODY = 4, M_SQUARES = 8, M_FINISH = 16 };
enum { HIT_TILE, HIT_BODY, HIT_SQUARE };

typedef struct { int kind, idx; float x, y, w, h; } Hit;

// ---------- Small helpers ----------

// Rectangles overlap by more than a tiny margin (touching does not count)
static bool overlap(float ax, float ay, float aw, float ah, float bx, float by, float bw, float bh)
{
    return ax < bx + bw - EPS && bx < ax + aw - EPS && ay < by + bh - EPS && by < ay + ah - EPS;
}

// Walls and everything outside the grid are solid
static bool tile_solid(const Sim* s, int tx, int ty)
{
    const Level* L = s->L;
    if (tx < 0 || ty < 0 || tx >= L->cols || ty >= L->rows) return true;
    return L->tiles[ty][tx] == TILE_WALL;
}

// Finished squares are kept inside the finish area
static bool tile_is_finish(const Sim* s, int tx, int ty)
{
    const Level* L = s->L;
    return tx >= 0 && ty >= 0 && tx < L->cols && ty < L->rows && L->tiles[ty][tx] == TILE_FINISH;
}

// The deadly part of a spike tile (the half the spikes point to)
void spike_hazard(const Body* b, float* x, float* y, float* w, float* h)
{
    switch (b->dir) {
    case DIR_UP:    *x = b->x + 0.05f; *y = b->y + 0.45f; *w = 0.9f; *h = 0.55f; break;
    case DIR_DOWN:  *x = b->x + 0.05f; *y = b->y;         *w = 0.9f; *h = 0.55f; break;
    case DIR_RIGHT: *x = b->x;         *y = b->y + 0.05f; *w = 0.55f; *h = 0.9f; break;
    default:        *x = b->x + 0.45f; *y = b->y + 0.05f; *w = 0.55f; *h = 0.9f; break;
    }
}

// Does this body stop squares (for_bodies = false) or stones and closers (for_bodies = true)?
static bool body_blocks(const Body* b, bool for_bodies)
{
    if (!b->active) return false;
    switch (b->type) {
    case ENT_GATE: case ENT_STONE: case ENT_WOOD: case ENT_COUNTER: case ENT_CLOSER: return true;
    case ENT_SPIKE: return for_bodies;
    default: return false;
    }
}

static void body_solid_rect(const Body* b, float* x, float* y, float* w, float* h)
{
    if (b->type == ENT_SPIKE) {
        spike_hazard(b, x, y, w, h);
    } else {
        *x = b->x; *y = b->y; *w = b->w; *h = b->h;
    }
}

static SDL_Color body_color(const Body* b)
{
    switch (b->type) {
    case ENT_GATE: case ENT_CLOSER: return g_palette[b->color];
    case ENT_WOOD: return WOOD_COLOR;
    case ENT_COUNTER: return COUNTER_COLOR;
    case ENT_STONE: return STONE_COLOR;
    case ENT_APPLE: return (SDL_Color){ 190, 20, 30, 255 };
    default: return (SDL_Color){ 150, 150, 150, 255 };
    }
}

// Clone pairs ignore each other for a moment
static bool ghosted(const Square* a, int ia, const Square* b, int ib)
{
    return (a->ghost == ib && a->ghost_time > 0) || (b->ghost == ia && b->ghost_time > 0);
}

// Collect everything solid that overlaps the rect
static int gather(const Sim* s, float x, float y, float w, float h, int mask,
                  int self_sq, int self_body, Hit* out, int max)
{
    int n = 0;
    if (mask & M_TILES) {
        int x0 = (int)floorf(x + EPS), x1 = (int)floorf(x + w - EPS);
        int y0 = (int)floorf(y + EPS), y1 = (int)floorf(y + h - EPS);
        for (int ty = y0; ty <= y1; ty++)
            for (int tx = x0; tx <= x1; tx++)
                if (((mask & M_FINISH) ? !tile_is_finish(s, tx, ty) : tile_solid(s, tx, ty)) && n < max)
                    out[n++] = (Hit){ HIT_TILE, 0, (float)tx, (float)ty, 1, 1 };
    }
    if (mask & (M_BODY_SQ | M_BODY_BODY)) {
        bool for_bodies = (mask & M_BODY_BODY) != 0;
        for (int i = 0; i < s->b_count; i++) {
            if (i == self_body || !body_blocks(&s->b[i], for_bodies)) continue;
            float bx, by, bw, bh;
            body_solid_rect(&s->b[i], &bx, &by, &bw, &bh);
            if (overlap(x, y, w, h, bx, by, bw, bh) && n < max)
                out[n++] = (Hit){ HIT_BODY, i, bx, by, bw, bh };
        }
    }
    if (mask & M_SQUARES) {
        const Square* me = self_sq >= 0 ? &s->sq[self_sq] : NULL;
        for (int i = 0; i < s->sq_count; i++) {
            const Square* o = &s->sq[i];
            if (i == self_sq || !o->alive || o->finished) continue;
            if (me && ghosted(me, self_sq, o, i)) continue;
            if (overlap(x, y, w, h, o->x, o->y, SQ, SQ) && n < max)
                out[n++] = (Hit){ HIT_SQUARE, i, o->x, o->y, SQ, SQ };
        }
    }
    return n;
}

// ---------- Particles and blood stains ----------

static void spawn_particles(Sim* s, float x, float y, float w, float h, int count,
                            SDL_Color c, float speed, bool blood)
{
    for (int i = 0; i < count && s->p_count < MAX_PARTICLES; i++) {
        Particle* p = &s->p[s->p_count++];
        float a = SDL_randf() * 6.2831853f;
        float sp = speed * (0.3f + SDL_randf());
        p->x = x + SDL_randf() * w;
        p->y = y + SDL_randf() * h;
        p->vx = cosf(a) * sp;
        p->vy = sinf(a) * sp;
        p->max_life = p->life = 0.5f + SDL_randf() * 0.8f;
        p->size = 0.05f + SDL_randf() * 0.11f;
        if (blood) p->color = rgba(130 + SDL_rand(120), SDL_rand(25), SDL_rand(25), 255);
        else p->color = shade(c, 0.75f + SDL_randf() * 0.45f);
    }
}

// Red pixels that stay on a spike after somebody dies on it
static void add_spike_stains(Sim* s, const Body* b, int count)
{
    for (int i = 0; i < count && s->st_count < MAX_STAINS; i++) {
        // random point inside one of the two spike triangles (u across, v toward the tip)
        float u0 = SDL_rand(2) * 0.5f;
        float r1 = SDL_randf(), r2 = SDL_randf();
        if (r1 + r2 > 1) { r1 = 1 - r1; r2 = 1 - r2; }
        float u = u0 + r1 * 0.5f + r2 * 0.25f;
        float v = r2 * 0.6f;
        float x, y;
        switch (b->dir) {
        case DIR_UP:    x = b->x + u;     y = b->y + 1 - v; break;
        case DIR_DOWN:  x = b->x + u;     y = b->y + v;     break;
        case DIR_RIGHT: x = b->x + v;     y = b->y + u;     break;
        default:        x = b->x + 1 - v; y = b->y + u;     break;
        }
        Stain* st = &s->st[s->st_count++];
        st->size = 0.05f + SDL_randf() * 0.06f;
        st->x = x - st->size / 2;
        st->y = y - st->size / 2;
    }
}

// ---------- Square events ----------

static void drop_sword(Sim* s, int sword, float cx, float cy, int dropper)
{
    Body* w = &s->b[sword];
    w->holder = -1;
    w->x = SDL_clamp(cx - w->w / 2, 0.0f, s->L->cols - w->w);
    w->y = SDL_clamp(cy - w->h / 2, 0.0f, s->L->rows - w->h);
    w->dropper = dropper;
    w->cooldown = dropper >= 0 ? SWORD_DELAY : 0;
}

// spike = body index of the spike that killed it, or -1
static void kill_square(Sim* s, int i, int spike)
{
    Square* q = &s->sq[i];
    if (!q->alive) return;
    q->alive = false;
    s->dead_count++;
    spawn_particles(s, q->x, q->y, SQ, SQ, 50, BLOOD, 4.5f, true);
    spawn_particles(s, q->x, q->y, SQ, SQ, 12, g_palette[q->color], 3.0f, false);
    if (spike >= 0) add_spike_stains(s, &s->b[spike], 12);
    if (q->sword >= 0) {
        drop_sword(s, q->sword, q->x + SQ / 2, q->y + SQ / 2, -1);
        q->sword = -1;
    }
}

// The sword holder killed someone: the sword stays where the victim was
static void sword_kill(Sim* s, int killer, int victim)
{
    Square* k = &s->sq[killer];
    Square* v = &s->sq[victim];
    int sword = k->sword;
    kill_square(s, victim, -1);
    k->sword = -1;
    drop_sword(s, sword, v->x + SQ / 2, v->y + SQ / 2, killer);
}

static void break_body(Sim* s, int bi)
{
    Body* b = &s->b[bi];
    b->active = false;
    int count = SDL_clamp((int)(b->w * b->h * 14), 12, 120);
    spawn_particles(s, b->x, b->y, b->w, b->h, count, body_color(b), 2.5f, false);
}

// A square bounced off a body
static void body_hit(Sim* s, int bi, int qi, int axis, float dir)
{
    Body* b = &s->b[bi];
    Square* q = &s->sq[qi];
    bool fresh = !(b->last_sq == qi && s->time - b->last_t < 0.12f);
    b->last_sq = qi;
    b->last_t = s->time;
    switch (b->type) {
    case ENT_GATE:
        if (b->color == q->color) break_body(s, bi);
        break;
    case ENT_WOOD:
    case ENT_COUNTER:
        if (!fresh) break;
        b->value--;
        b->flash = 0.12f;
        spawn_particles(s, q->x, q->y, SQ, SQ, 4, body_color(b), 1.5f, false);
        if (b->value <= 0) break_body(s, bi);
        break;
    case ENT_STONE: {
        float v = s->speed * STONE_PUSH * (dir > 0 ? 1.0f : -1.0f);
        if (axis == 0) b->vx = v;
        else b->vy = v;
        break;
    }
    default:
        break;
    }
}

// Apple: the square splits in two
static void clone_square(Sim* s, int i)
{
    if (s->sq_count >= MAX_SQUARES) return;
    int ci = s->sq_count++;
    Square* q = &s->sq[i];
    Square* c = &s->sq[ci];
    *c = *q;
    c->sword = -1;
    c->rank = 0;
    // the clone leaves mirrored on the smaller axis (or turned 45 degrees if moving straight)
    float ax = fabsf(q->vx), ay = fabsf(q->vy), sp = sqrtf(q->vx * q->vx + q->vy * q->vy);
    if (SDL_min(ax, ay) > sp * 0.2f) {
        if (ax < ay) c->vx = -q->vx;
        else c->vy = -q->vy;
    } else {
        float a = atan2f(q->vy, q->vx) + 0.785398f;
        c->vx = cosf(a) * sp;
        c->vy = sinf(a) * sp;
    }
    c->ghost = i;
    c->ghost_time = CLONE_GHOST_TIME;
    q->ghost = ci;
    q->ghost_time = CLONE_GHOST_TIME;
}

// Something pushed a square; if it ends up inside something solid it is crushed
static void push_square(Sim* s, int i, float dx, float dy, int pusher)
{
    Square* q = &s->sq[i];
    q->x += dx;
    q->y += dy;
    if ((dx > 0 && q->vx < 0) || (dx < 0 && q->vx > 0)) q->vx = -q->vx;
    if ((dy > 0 && q->vy < 0) || (dy < 0 && q->vy > 0)) q->vy = -q->vy;
    Hit hits[8];
    if (gather(s, q->x, q->y, SQ, SQ, M_TILES | M_BODY_SQ, -1, pusher, hits, 8) > 0)
        kill_square(s, i, -1);
}

// Push every square overlapping body bi out of its front side
static void push_squares_from(Sim* s, int bi, int axis, int sign)
{
    Body* b = &s->b[bi];
    for (int i = 0; i < s->sq_count; i++) {
        Square* q = &s->sq[i];
        if (!q->alive || q->finished) continue;
        if (!overlap(q->x, q->y, SQ, SQ, b->x, b->y, b->w, b->h)) continue;
        float dx = 0, dy = 0;
        if (axis == 0) dx = sign > 0 ? (b->x + b->w) - q->x : b->x - (q->x + SQ);
        else dy = sign > 0 ? (b->y + b->h) - q->y : b->y - (q->y + SQ);
        push_square(s, i, dx, dy, bi);
    }
}

// ---------- Movement ----------

// Move a square along one axis and bounce off whatever it hits
static void square_move_axis(Sim* s, int i, int axis)
{
    Square* q = &s->sq[i];
    float* pos = axis ? &q->y : &q->x;
    float* vel = axis ? &q->vy : &q->vx;
    float d = *vel * SIM_DT;
    if (d == 0) return;
    float old = *pos;
    *pos += d;
    float ox = axis ? q->x : old, oy = axis ? old : q->y;

    int mask = q->finished ? (M_TILES | M_FINISH) : (M_TILES | M_BODY_SQ | M_SQUARES);
    Hit hits[48];
    int n = gather(s, q->x, q->y, SQ, SQ, mask, i, -1, hits, 48);
    bool bounce = false;
    float limit = *pos;
    int body_hits[8], nb = 0;

    for (int k = 0; k < n; k++) {
        Hit* h = &hits[k];
        // already overlapping before this move (was pushed into it): ignore
        if (overlap(ox, oy, SQ, SQ, h->x, h->y, h->w, h->h)) continue;
        if (h->kind == HIT_SQUARE) {
            Square* o = &s->sq[h->idx];
            if (q->sword >= 0 && o->sword < 0) { sword_kill(s, i, h->idx); continue; }
            if (o->sword >= 0 && q->sword < 0) { sword_kill(s, h->idx, i); return; }
            // the other square bounces too if it was moving toward us
            float* ov = axis ? &o->vy : &o->vx;
            if ((d > 0 && *ov < 0) || (d < 0 && *ov > 0)) *ov = -*ov;
        }
        float lo = axis ? h->y : h->x, size = axis ? h->h : h->w;
        if (d > 0) limit = SDL_min(limit, lo - SQ);
        else limit = SDL_max(limit, lo + size);
        bounce = true;
        if (h->kind == HIT_BODY && nb < 8) body_hits[nb++] = h->idx;
    }
    if (!bounce) return;
    *pos = d > 0 ? SDL_clamp(limit, old, old + d) : SDL_clamp(limit, old + d, old);
    *vel = -*vel;
    for (int k = 0; k < nb; k++) {
        bool dup = false;
        for (int j = 0; j < k; j++) dup |= body_hits[j] == body_hits[k];
        if (!dup && q->alive) body_hit(s, body_hits[k], i, axis, d);
    }
}

// Pushed stones slide, slow down and stop at walls; they can crush squares
static void update_stone(Sim* s, int bi)
{
    Body* b = &s->b[bi];
    float f = STONE_FRICTION * SIM_DT;
    b->vx = b->vx > 0 ? SDL_max(0.0f, b->vx - f) : SDL_min(0.0f, b->vx + f);
    b->vy = b->vy > 0 ? SDL_max(0.0f, b->vy - f) : SDL_min(0.0f, b->vy + f);
    for (int axis = 0; axis < 2; axis++) {
        float* pos = axis ? &b->y : &b->x;
        float* vel = axis ? &b->vy : &b->vx;
        float d = *vel * SIM_DT;
        if (d == 0) continue;
        float old = *pos;
        *pos += d;
        float ox = axis ? b->x : old, oy = axis ? old : b->y;
        Hit hits[48];
        int n = gather(s, b->x, b->y, b->w, b->h, M_TILES | M_BODY_BODY, -1, bi, hits, 48);
        bool blocked = false;
        float limit = *pos;
        for (int k = 0; k < n; k++) {
            Hit* h = &hits[k];
            if (overlap(ox, oy, b->w, b->h, h->x, h->y, h->w, h->h)) continue;
            float lo = axis ? h->y : h->x, size = axis ? h->h : h->w, me = axis ? b->h : b->w;
            if (d > 0) limit = SDL_min(limit, lo - me);
            else limit = SDL_max(limit, lo + size);
            blocked = true;
        }
        if (blocked) {
            *pos = d > 0 ? SDL_clamp(limit, old, old + d) : SDL_clamp(limit, old + d, old);
            *vel = 0;
        }
        push_squares_from(s, bi, axis, d > 0 ? 1 : -1);
    }
}

// Current rect of a closer from its start rect and how much it has grown
static void closer_rect(Body* b)
{
    b->x = b->bx; b->y = b->by; b->w = b->bw; b->h = b->bh;
    switch (b->dir) {
    case DIR_RIGHT: b->w += b->ext; break;
    case DIR_LEFT:  b->x -= b->ext; b->w += b->ext; break;
    case DIR_DOWN:  b->h += b->ext; break;
    default:        b->y -= b->ext; b->h += b->ext; break;
    }
}

// Closers grow one group at a time, in order; each stops at the first wall in front
static void update_closers(Sim* s)
{
    bool growing = false;
    int next = INT_MAX;
    for (int i = 0; i < s->b_count; i++) {
        Body* b = &s->b[i];
        if (b->type != ENT_CLOSER) continue;
        if (b->state == 1) growing = true;
        if (b->state == 0 && b->value < next) next = b->value;
    }
    if (!growing && next != INT_MAX) {
        for (int i = 0; i < s->b_count; i++)
            if (s->b[i].type == ENT_CLOSER && s->b[i].state == 0 && s->b[i].value == next) s->b[i].state = 1;
    }

    for (int i = 0; i < s->b_count; i++) {
        Body* b = &s->b[i];
        if (b->type != ENT_CLOSER || b->state != 1) continue;
        float grow = b->speed * SIM_DT;
        float probe = SDL_max(grow, 0.02f);
        float fx, fy, fw, fh;  // strip right in front of the closer
        switch (b->dir) {
        case DIR_RIGHT: fx = b->x + b->w;     fy = b->y; fw = probe; fh = b->h; break;
        case DIR_LEFT:  fx = b->x - probe;    fy = b->y; fw = probe; fh = b->h; break;
        case DIR_DOWN:  fx = b->x; fy = b->y + b->h;     fw = b->w; fh = probe; break;
        default:        fx = b->x; fy = b->y - probe;    fw = b->w; fh = probe; break;
        }
        Hit hits[48];
        int n = gather(s, fx, fy, fw, fh, M_TILES | M_BODY_BODY, -1, i, hits, 48);
        if (n > 0) {
            float dist = probe;
            for (int k = 0; k < n; k++) {
                Hit* h = &hits[k];
                float gap;
                switch (b->dir) {
                case DIR_RIGHT: gap = h->x - (b->x + b->w); break;
                case DIR_LEFT:  gap = b->x - (h->x + h->w); break;
                case DIR_DOWN:  gap = h->y - (b->y + b->h); break;
                default:        gap = b->y - (h->y + h->h); break;
                }
                dist = SDL_min(dist, SDL_max(gap, 0.0f));
            }
            if (dist < grow) {
                grow = dist;
                b->state = 2;
            }
        }
        b->ext += grow;
        closer_rect(b);
        int axis = (b->dir == DIR_RIGHT || b->dir == DIR_LEFT) ? 0 : 1;
        int sign = (b->dir == DIR_RIGHT || b->dir == DIR_DOWN) ? 1 : -1;
        push_squares_from(s, i, axis, sign);
    }
}

// Spikes, apples, swords and the finish line
static void square_checks(Sim* s, int i)
{
    Square* q = &s->sq[i];
    for (int bi = 0; bi < s->b_count; bi++) {
        Body* b = &s->b[bi];
        if (!b->active) continue;
        if (b->type == ENT_SPIKE) {
            float hx, hy, hw, hh;
            spike_hazard(b, &hx, &hy, &hw, &hh);
            if (overlap(q->x, q->y, SQ, SQ, hx, hy, hw, hh)) {
                kill_square(s, i, bi);
                return;
            }
        } else if (b->type == ENT_APPLE) {
            if (overlap(q->x, q->y, SQ, SQ, b->x + 0.15f, b->y + 0.15f, b->w - 0.3f, b->h - 0.3f)) {
                b->active = false;
                spawn_particles(s, b->x, b->y, b->w, b->h, 20, body_color(b), 2.0f, false);
                clone_square(s, i);
                q = &s->sq[i];
            }
        } else if (b->type == ENT_SWORD) {
            if (b->holder < 0 && q->sword < 0 && !(b->dropper == i && b->cooldown > 0) &&
                overlap(q->x, q->y, SQ, SQ, b->x, b->y, b->w, b->h)) {
                b->holder = i;
                q->sword = bi;
            }
        }
    }
    int tx = (int)floorf(q->x + SQ / 2), ty = (int)floorf(q->y + SQ / 2);
    if (tx >= 0 && ty >= 0 && tx < s->L->cols && ty < s->L->rows && s->L->tiles[ty][tx] == TILE_FINISH) {
        q->finished = true;
        q->rank = ++s->finish_count;
    }
}

static void record_tail(Square* q)
{
    int n = q->hcount < TAIL_LEN ? q->hcount + 1 : TAIL_LEN;
    memmove(q->hx + 1, q->hx, (size_t)(n - 1) * sizeof(float));
    memmove(q->hy + 1, q->hy, (size_t)(n - 1) * sizeof(float));
    q->hx[0] = q->x + SQ / 2;
    q->hy[0] = q->y + SQ / 2;
    q->hcount = n;
}

// ---------- Public ----------

void body_from_entity(const Entity* e, Body* b)
{
    memset(b, 0, sizeof *b);
    b->type = e->type;
    b->active = true;
    b->x = b->bx = (float)e->x;
    b->y = b->by = (float)e->y;
    b->w = b->bw = (float)e->w;
    b->h = b->bh = (float)e->h;
    b->color = e->color;
    b->dir = e->dir;
    b->value = e->type == ENT_WOOD ? WOOD_HITS : e->value;
    b->speed = e->speed;
    b->holder = -1;
    b->dropper = -1;
    b->last_sq = -1;
    b->last_t = -10;
}

void sim_init(Sim* s, const Level* L)
{
    s->L = L;
    s->speed = L->speed;
    s->sq_count = s->b_count = s->p_count = s->st_count = 0;
    s->finish_count = s->dead_count = 0;
    s->time = 0;
    s->done = false;
    s->done_time = 0;

    for (int i = 0; i < L->ent_count; i++) {
        const Entity* e = &L->ents[i];
        if (e->type == ENT_SQUARE) {
            if (s->sq_count >= MAX_SQUARES) continue;
            Square* q = &s->sq[s->sq_count++];
            memset(q, 0, sizeof *q);
            q->alive = true;
            q->x = e->x + (1 - SQ) / 2;
            q->y = e->y + (1 - SQ) / 2;
            float a = e->angle * 3.14159265f / 180.0f;
            q->vx = cosf(a) * s->speed;
            q->vy = -sinf(a) * s->speed;
            q->color = e->color;
            q->tail = e->tail;
            q->sword = -1;
            q->ghost = -1;
            // start with a tail already trailing behind (stops at walls)
            for (int k = 0; k < TAIL_LEN; k++) {
                float px = q->x + SQ / 2 - q->vx * SIM_DT * k;
                float py = q->y + SQ / 2 - q->vy * SIM_DT * k;
                if (tile_solid(s, (int)floorf(px), (int)floorf(py))) break;
                q->hx[k] = px;
                q->hy[k] = py;
                q->hcount = k + 1;
            }
        } else {
            body_from_entity(e, &s->b[s->b_count++]);
        }
    }
}

void sim_step(Sim* s)
{
    const float dt = SIM_DT;
    s->time += dt;
    for (int i = 0; i < s->sq_count; i++)
        if (s->sq[i].ghost_time > 0) s->sq[i].ghost_time -= dt;
    for (int i = 0; i < s->b_count; i++) {
        if (s->b[i].cooldown > 0) s->b[i].cooldown -= dt;
        if (s->b[i].flash > 0) s->b[i].flash -= dt;
    }

    update_closers(s);
    for (int i = 0; i < s->b_count; i++)
        if (s->b[i].type == ENT_STONE && s->b[i].active) update_stone(s, i);

    int n = s->sq_count;  // clones made this step start moving next step
    for (int i = 0; i < n; i++) {
        Square* q = &s->sq[i];
        if (!q->alive) continue;
        if (q->finished) {
            // finished squares glide to a stop and no longer touch anybody
            float k = 1.0f - 3.0f * dt;
            q->vx *= k;
            q->vy *= k;
        }
        square_move_axis(s, i, 0);
        if (q->alive) square_move_axis(s, i, 1);
        if (q->alive && !q->finished) square_checks(s, i);
        if (q->alive) record_tail(q);
    }

    // particles fly out and slow down
    for (int i = 0; i < s->p_count;) {
        Particle* p = &s->p[i];
        p->life -= dt;
        if (p->life <= 0) {
            *p = s->p[--s->p_count];
            continue;
        }
        p->x += p->vx * dt;
        p->y += p->vy * dt;
        float k = 1.0f - 2.5f * dt;
        p->vx *= k;
        p->vy *= k;
        i++;
    }

    // the race is over when nobody is still running
    if (!s->done && s->sq_count > 0) {
        int racing = 0;
        for (int i = 0; i < s->sq_count; i++)
            if (s->sq[i].alive && !s->sq[i].finished) racing++;
        if (racing == 0) {
            s->done = true;
            s->done_time = s->time;
        }
    }
}
