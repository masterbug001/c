// draw.c - basic drawing helpers: rectangles, triangles, circles, lines and text
#include "game.h"
#include <math.h>
#include <string.h>

SDL_Renderer* g_ren = NULL;

// Text uses SDL's built in 8x8 debug font, baked once into a big texture
// so it can be scaled smoothly to any size.
#define GLYPH_PX 32
static SDL_Texture* s_font = NULL;

void draw_init(void)
{
    s_font = SDL_CreateTexture(g_ren, SDL_PIXELFORMAT_RGBA8888, SDL_TEXTUREACCESS_TARGET,
                               16 * GLYPH_PX, 6 * GLYPH_PX);
    if (!s_font) return;
    SDL_SetTextureBlendMode(s_font, SDL_BLENDMODE_BLEND);
    SDL_SetRenderTarget(g_ren, s_font);
    SDL_SetRenderDrawColor(g_ren, 255, 255, 255, 0);
    SDL_RenderClear(g_ren);
    SDL_SetRenderScale(g_ren, GLYPH_PX / 8.0f, GLYPH_PX / 8.0f);
    SDL_SetRenderDrawColor(g_ren, 255, 255, 255, 255);
    char str[2] = { 0, 0 };
    for (int i = 0; i < 96; i++) {
        str[0] = (char)(32 + i);
        SDL_RenderDebugText(g_ren, (float)(i % 16) * 8.0f, (float)(i / 16) * 8.0f, str);
    }
    SDL_SetRenderScale(g_ren, 1.0f, 1.0f);
    SDL_SetRenderTarget(g_ren, NULL);
    SDL_SetTextureScaleMode(s_font, SDL_SCALEMODE_LINEAR);
}

// ---------- Colors ----------

SDL_FColor fcolor(SDL_Color c)
{
    return (SDL_FColor){ c.r / 255.0f, c.g / 255.0f, c.b / 255.0f, c.a / 255.0f };
}

SDL_Color rgba(int r, int g, int b, int a)
{
    return (SDL_Color){ (Uint8)r, (Uint8)g, (Uint8)b, (Uint8)a };
}

static Uint8 clamp_byte(float v)
{
    if (v < 0) return 0;
    if (v > 255) return 255;
    return (Uint8)v;
}

// Multiply the color by f (f < 1 darker, f > 1 brighter)
SDL_Color shade(SDL_Color c, float f)
{
    return (SDL_Color){ clamp_byte(c.r * f), clamp_byte(c.g * f), clamp_byte(c.b * f), c.a };
}

SDL_Color with_alpha(SDL_Color c, int a)
{
    c.a = (Uint8)a;
    return c;
}

static void set_color(SDL_Color c)
{
    SDL_SetRenderDrawColor(g_ren, c.r, c.g, c.b, c.a);
}

// ---------- Shapes ----------

void fill_rect(float x, float y, float w, float h, SDL_Color c)
{
    if (w <= 0 || h <= 0) return;
    SDL_FRect r = { x, y, w, h };
    set_color(c);
    SDL_RenderFillRect(g_ren, &r);
}

// Outline drawn inside the rect with thickness t
void outline_rect(float x, float y, float w, float h, float t, SDL_Color c)
{
    fill_rect(x, y, w, t, c);
    fill_rect(x, y + h - t, w, t, c);
    fill_rect(x, y + t, t, h - 2 * t, c);
    fill_rect(x + w - t, y + t, t, h - 2 * t, c);
}

void fill_tri(float x0, float y0, float x1, float y1, float x2, float y2, SDL_Color c)
{
    SDL_FColor fc = fcolor(c);
    SDL_Vertex v[3] = {
        { { x0, y0 }, fc, { 0, 0 } },
        { { x1, y1 }, fc, { 0, 0 } },
        { { x2, y2 }, fc, { 0, 0 } },
    };
    SDL_RenderGeometry(g_ren, NULL, v, 3, NULL, 0);
}

void fill_quad(float x0, float y0, float x1, float y1, float x2, float y2, float x3, float y3, SDL_Color c)
{
    SDL_FColor fc = fcolor(c);
    SDL_Vertex v[4] = {
        { { x0, y0 }, fc, { 0, 0 } },
        { { x1, y1 }, fc, { 0, 0 } },
        { { x2, y2 }, fc, { 0, 0 } },
        { { x3, y3 }, fc, { 0, 0 } },
    };
    static const int idx[6] = { 0, 1, 2, 0, 2, 3 };
    SDL_RenderGeometry(g_ren, NULL, v, 4, idx, 6);
}

void fill_circle(float cx, float cy, float r, SDL_Color c)
{
    enum { SEG = 32 };
    SDL_Vertex v[SEG + 1];
    int idx[SEG * 3];
    SDL_FColor fc = fcolor(c);
    v[0] = (SDL_Vertex){ { cx, cy }, fc, { 0, 0 } };
    for (int i = 0; i < SEG; i++) {
        float a = (float)i / SEG * 6.2831853f;
        v[i + 1] = (SDL_Vertex){ { cx + cosf(a) * r, cy + sinf(a) * r }, fc, { 0, 0 } };
        idx[i * 3 + 0] = 0;
        idx[i * 3 + 1] = i + 1;
        idx[i * 3 + 2] = (i + 1) % SEG + 1;
    }
    SDL_RenderGeometry(g_ren, NULL, v, SEG + 1, idx, SEG * 3);
}

// Thick line as a quad
void draw_line(float x0, float y0, float x1, float y1, float t, SDL_Color c)
{
    float dx = x1 - x0, dy = y1 - y0;
    float len = sqrtf(dx * dx + dy * dy);
    if (len < 0.001f) return;
    float nx = -dy / len * t * 0.5f, ny = dx / len * t * 0.5f;
    fill_quad(x0 + nx, y0 + ny, x1 + nx, y1 + ny, x1 - nx, y1 - ny, x0 - nx, y0 - ny, c);
}

// Line with a triangle head at (x1, y1)
void draw_arrow(float x0, float y0, float x1, float y1, float t, SDL_Color c)
{
    float dx = x1 - x0, dy = y1 - y0;
    float len = sqrtf(dx * dx + dy * dy);
    if (len < 0.001f) return;
    float ux = dx / len, uy = dy / len;
    float head = t * 3.0f;
    float bx = x1 - ux * head, by = y1 - uy * head;
    draw_line(x0, y0, bx, by, t, c);
    fill_tri(x1, y1, bx - uy * head * 0.7f, by + ux * head * 0.7f, bx + uy * head * 0.7f, by - ux * head * 0.7f, c);
}

void fill_vgradient(float x, float y, float w, float h, SDL_Color top, SDL_Color bottom)
{
    SDL_FColor a = fcolor(top), b = fcolor(bottom);
    SDL_Vertex v[4] = {
        { { x, y }, a, { 0, 0 } },
        { { x + w, y }, a, { 0, 0 } },
        { { x + w, y + h }, b, { 0, 0 } },
        { { x, y + h }, b, { 0, 0 } },
    };
    static const int idx[6] = { 0, 1, 2, 0, 2, 3 };
    SDL_RenderGeometry(g_ren, NULL, v, 4, idx, 6);
}

// ---------- Text ----------
// "size" is the height (and width) of one character cell in pixels.

float text_width(const char* s, float size)
{
    return (float)strlen(s) * size;
}

// Shrink the size so the text fits in max_w
float fit_text(const char* s, float size, float max_w)
{
    float w = text_width(s, size);
    if (w > max_w && w > 0) size *= max_w / w;
    return size;
}

void draw_text(float x, float y, float size, SDL_Color c, const char* s)
{
    if (!s_font) {
        set_color(c);
        SDL_RenderDebugText(g_ren, x, y, s);
        return;
    }
    SDL_SetTextureColorMod(s_font, c.r, c.g, c.b);
    SDL_SetTextureAlphaMod(s_font, c.a);
    for (int i = 0; s[i]; i++) {
        int ch = (unsigned char)s[i];
        if (ch < 32 || ch > 127) ch = '?';
        if (ch == ' ') continue;
        int g = ch - 32;
        SDL_FRect src = { (float)(g % 16) * GLYPH_PX, (float)(g / 16) * GLYPH_PX, GLYPH_PX, GLYPH_PX };
        SDL_FRect dst = { x + i * size, y, size, size };
        SDL_RenderTexture(g_ren, s_font, &src, &dst);
    }
}

void draw_text_center(float cx, float cy, float size, SDL_Color c, const char* s)
{
    draw_text(cx - text_width(s, size) * 0.5f, cy - size * 0.5f, size, c, s);
}

// Centered text with a dark drop shadow, drawn twice for a bolder look
void draw_text_shadow(float cx, float cy, float size, SDL_Color c, const char* s)
{
    float o = size * 0.1f;
    SDL_Color sh = rgba(0, 0, 0, (int)(c.a * 0.7f));
    draw_text_center(cx + o, cy + o, size, sh, s);
    draw_text_center(cx, cy, size, c, s);
    draw_text_center(cx + size * 0.06f, cy, size, c, s);
}
