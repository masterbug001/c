// main.c - Square Race: window setup, main loop and scene switching
#include "game.h"
#include <SDL3/SDL_main.h>

bool g_quit = false;
static Scene s_scene = SCENE_TITLE;

void set_scene(Scene scene)
{
    s_scene = scene;
    if (scene == SCENE_TITLE) title_enter();
    if (scene == SCENE_SELECT) select_enter();
    // the editor is opened with editor_open() before switching to it
}

static void handle_key(SDL_Keycode key, SDL_Keymod mod)
{
    switch (s_scene) {
    case SCENE_TITLE:
        if (key == SDLK_ESCAPE) g_quit = true;
        if (key == SDLK_RETURN || key == SDLK_SPACE) set_scene(SCENE_SELECT);
        break;
    case SCENE_SELECT:
        if (key == SDLK_ESCAPE) set_scene(SCENE_TITLE);
        break;
    case SCENE_EDITOR:
        editor_key(key, mod);
        break;
    }
}

int main(int argc, char* argv[])
{
    (void)argc;
    (void)argv;
    if (!SDL_Init(SDL_INIT_VIDEO)) {
        SDL_Log("SDL_Init failed: %s", SDL_GetError());
        return 1;
    }
    SDL_Window* window = NULL;
    if (!SDL_CreateWindowAndRenderer("Square Race", 540, 960, SDL_WINDOW_RESIZABLE, &window, &g_ren)) {
        SDL_Log("Could not create the window: %s", SDL_GetError());
        SDL_Quit();
        return 1;
    }
    SDL_SetRenderVSync(g_ren, 1);
    draw_init();  // bakes the font texture
    // fixed portrait canvas, scaled to fit the window
    SDL_SetRenderLogicalPresentation(g_ren, SCREEN_W, SCREEN_H, SDL_LOGICAL_PRESENTATION_LETTERBOX);
    SDL_SetRenderDrawBlendMode(g_ren, SDL_BLENDMODE_BLEND);
    level_paths_init();
    set_scene(SCENE_TITLE);

    Uint64 last = SDL_GetTicksNS();
    while (!g_quit) {
        SDL_Event e;
        while (SDL_PollEvent(&e)) {
            if (e.type == SDL_EVENT_QUIT) g_quit = true;
            SDL_ConvertEventToRenderCoordinates(g_ren, &e);  // mouse in logical pixels
            ui_event(&e);
            if (e.type == SDL_EVENT_KEY_DOWN && !e.key.repeat) handle_key(e.key.key, e.key.mod);
        }
        Uint64 now = SDL_GetTicksNS();
        float dt = (float)((now - last) / 1e9);
        last = now;
        if (dt > 0.1f) dt = 0.1f;

        ui_begin_frame(dt);
        SDL_SetRenderDrawColor(g_ren, 0, 0, 0, 255);
        SDL_RenderClear(g_ren);
        switch (s_scene) {
        case SCENE_TITLE:  title_frame(dt); break;
        case SCENE_SELECT: select_frame(dt); break;
        case SCENE_EDITOR: editor_frame(dt); break;
        }
        ui_end_frame();
        SDL_RenderPresent(g_ren);
    }

    SDL_DestroyRenderer(g_ren);
    SDL_DestroyWindow(window);
    SDL_Quit();
    return 0;
}
