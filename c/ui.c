// ui.c - mouse input and immediate mode buttons
#include "game.h"

Input g_in;

void ui_event(const SDL_Event* e)
{
    switch (e->type) {
    case SDL_EVENT_MOUSE_MOTION:
        g_in.mx = e->motion.x;
        g_in.my = e->motion.y;
        break;
    case SDL_EVENT_MOUSE_BUTTON_DOWN:
        g_in.mx = e->button.x;
        g_in.my = e->button.y;
        if (e->button.button == SDL_BUTTON_LEFT) {
            g_in.down = true;
            g_in.pressed = true;
            g_in.press_x = g_in.mx;
            g_in.press_y = g_in.my;
            g_in.hold = 0;
            g_in.repeat_timer = 0;
        } else if (e->button.button == SDL_BUTTON_RIGHT) {
            g_in.rdown = true;
            g_in.rpressed = true;
        }
        break;
    case SDL_EVENT_MOUSE_BUTTON_UP:
        g_in.mx = e->button.x;
        g_in.my = e->button.y;
        if (e->button.button == SDL_BUTTON_LEFT) {
            g_in.down = false;
            g_in.released = true;
        } else if (e->button.button == SDL_BUTTON_RIGHT) {
            g_in.rdown = false;
        }
        break;
    default:
        break;
    }
}

// Called once per frame before any UI code. Handles auto repeat of held buttons.
void ui_begin_frame(float dt)
{
    g_in.dt = dt;
    g_in.repeat = false;
    if (g_in.down) {
        g_in.hold += dt;
        if (g_in.hold > 0.4f) {
            g_in.repeat_timer -= dt;
            if (g_in.repeat_timer <= 0) {
                g_in.repeat = true;
                g_in.repeat_timer = 0.06f;
            }
        }
    }
}

// Called once per frame after all UI code: one-frame flags are cleared
void ui_end_frame(void)
{
    g_in.pressed = false;
    g_in.released = false;
    g_in.rpressed = false;
    g_in.consumed = false;
}

bool point_in(SDL_FRect r, float x, float y)
{
    return x >= r.x && y >= r.y && x < r.x + r.w && y < r.y + r.h;
}

bool ui_hover(SDL_FRect r)
{
    return point_in(r, g_in.mx, g_in.my);
}

// True once when the left button is pressed inside r (and nobody used the click yet)
bool ui_click(SDL_FRect r)
{
    if (g_in.pressed && !g_in.consumed && ui_hover(r)) {
        g_in.consumed = true;
        return true;
    }
    return false;
}

void draw_button(SDL_FRect r, const char* label, SDL_Color bg, bool selected, bool hover, bool held)
{
    float lip = 6;
    float off = held ? lip - 2 : 0;
    if (selected) outline_rect(r.x - 4, r.y - 4, r.w + 8, r.h + 8, 4, rgba(255, 220, 40, 255));
    fill_rect(r.x, r.y, r.w, r.h, shade(bg, 0.55f));
    SDL_Color face = hover ? shade(bg, 1.15f) : bg;
    fill_rect(r.x, r.y + off, r.w, r.h - lip, face);
    fill_rect(r.x, r.y + off, r.w, 3, shade(face, 1.25f));
    outline_rect(r.x, r.y, r.w, r.h, 2, rgba(0, 0, 0, 255));
    if (label && label[0]) {
        int lum = (bg.r * 3 + bg.g * 6 + bg.b) / 10;
        SDL_Color tc = lum > 170 ? rgba(30, 30, 30, 255) : rgba(255, 255, 255, 255);
        float size = fit_text(label, SDL_min(22.0f, r.h * 0.42f), r.w - 14);
        if (lum > 170) draw_text_center(r.x + r.w / 2, r.y + off + (r.h - lip) / 2, size, tc, label);
        else draw_text_shadow(r.x + r.w / 2, r.y + off + (r.h - lip) / 2, size, tc, label);
    }
}

bool ui_button(SDL_FRect r, const char* label, SDL_Color bg, bool selected)
{
    bool hover = ui_hover(r);
    bool held = hover && g_in.down && point_in(r, g_in.press_x, g_in.press_y);
    draw_button(r, label, bg, selected, hover, held);
    return ui_click(r);
}

// Like ui_button but keeps firing while held down (for + and - buttons)
bool ui_button_rep(SDL_FRect r, const char* label, SDL_Color bg, bool selected)
{
    if (ui_button(r, label, bg, selected)) return true;
    return g_in.repeat && g_in.down && ui_hover(r) && point_in(r, g_in.press_x, g_in.press_y);
}

// A color swatch button
bool ui_swatch(SDL_FRect r, SDL_Color c, bool selected)
{
    bool hover = ui_hover(r);
    if (selected) {
        outline_rect(r.x - 5, r.y - 5, r.w + 10, r.h + 10, 4, rgba(255, 255, 255, 255));
    }
    fill_rect(r.x, r.y, r.w, r.h, hover ? shade(c, 1.15f) : c);
    outline_rect(r.x, r.y, r.w, r.h, 2, rgba(0, 0, 0, 255));
    return ui_click(r);
}
