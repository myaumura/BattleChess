#include "drawing/LaunchScreen.h"
#include "system/TextureRenderer.h"

/* LOADSCRE(3) at file 0x2634: present the recovered title before game initialization. */
bool showLaunchScreen(SDL_Renderer *renderer, const fs::path &assets) {
    auto title = loadTexture(renderer, assets / "external_graphics/screens/title.png");
    const TextureRenderer textures(renderer);
    const Uint64 started = SDL_GetTicks();
    do {
        SDL_Event event;
        while (SDL_PollEvent(&event))
            if (event.type == SDL_EVENT_QUIT || event.type == SDL_EVENT_WINDOW_CLOSE_REQUESTED ||
                (event.type == SDL_EVENT_KEY_DOWN && event.key.key == SDLK_Q &&
                 (event.key.mod & (SDL_KMOD_CTRL | SDL_KMOD_GUI))))
                return false;
        setGrayscale(renderer, 255);
        require(SDL_RenderClear(renderer), "Title clear");
        textures.draw(title.get(), {0, 20, 512, 340});
        require(SDL_RenderPresent(renderer), "Title");
        SDL_Delay(16);
        // Native minimum; the original uses a CPU-dependent 20,000-iteration delay.
    } while (SDL_GetTicks() - started < 1500);
    return true;
}
