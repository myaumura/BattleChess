#include "drawing/LaunchScreen.h"
#ifdef _WIN32
#include <SDL3/SDL_main.h>
#endif
#include <cassert>
#include <cstring>

int main(int argc, char **argv) {
    assert(argc == 3);
    assert(SDL_Init(SDL_INIT_VIDEO));
    {
        Surface frame(SDL_CreateSurface(1022, 680, SDL_PIXELFORMAT_RGBA32), SDL_DestroySurface);
        assert(frame);
        Handle<SDL_Renderer, SDL_DestroyRenderer> renderer(SDL_CreateSoftwareRenderer(frame.get()),
                                                           SDL_DestroyRenderer);
        assert(renderer);
        assert(SDL_SetRenderLogicalPresentation(renderer.get(), 511, 340,
                                                SDL_LOGICAL_PRESENTATION_LETTERBOX));
        SDL_FlushEvents(SDL_EVENT_FIRST, SDL_EVENT_LAST);

        const Uint64 started = SDL_GetTicks();
        assert(showLaunchScreen(renderer.get(), fs::u8path(argv[1]) / "assets"));
        assert(SDL_GetTicks() - started >= 1500);

        Surface source(
            SDL_LoadPNG((fs::u8path(argv[1]) / "assets/external_graphics/screens/title.png")
                            .u8string()
                            .c_str()),
            SDL_DestroySurface);
        assert(source);
        Surface pixels(SDL_ConvertSurface(source.get(), SDL_PIXELFORMAT_RGBA32),
                       SDL_DestroySurface);
        assert(pixels);
        assert(pixels->w == 512 && pixels->h == 340);
        for (int y = 0; y < 320; ++y)
            for (int x = 0; x < 511; ++x)
                for (int dy = 0; dy < 2; ++dy)
                    for (int dx = 0; dx < 2; ++dx) {
                        auto *expected =
                            static_cast<Uint8 *>(pixels->pixels) + y * pixels->pitch + x * 4;
                        auto *actual = static_cast<Uint8 *>(frame->pixels) +
                                       (40 + 2 * y + dy) * frame->pitch + (2 * x + dx) * 4;
                        assert(std::memcmp(actual, expected, 4) == 0);
                    }
        assert(SDL_SavePNG(frame.get(), argv[2]));

        for (Uint32 type : {SDL_EVENT_QUIT, SDL_EVENT_WINDOW_CLOSE_REQUESTED}) {
            SDL_Event close{};
            close.type = type;
            assert(SDL_PushEvent(&close));
            const Uint64 closing = SDL_GetTicks();
            assert(!showLaunchScreen(renderer.get(), fs::u8path(argv[1]) / "assets"));
            assert(SDL_GetTicks() - closing < 500);
        }
        for (SDL_Keymod modifier : {SDL_KMOD_CTRL, SDL_KMOD_GUI}) {
            SDL_Event close{};
            close.type = SDL_EVENT_KEY_DOWN;
            close.key.key = SDLK_Q;
            close.key.mod = modifier;
            assert(SDL_PushEvent(&close));
            const Uint64 closing = SDL_GetTicks();
            assert(!showLaunchScreen(renderer.get(), fs::u8path(argv[1]) / "assets"));
            assert(SDL_GetTicks() - closing < 500);
        }
    }
    SDL_Quit();
    return 0;
}
