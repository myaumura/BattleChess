#ifndef BC_BACKGROUND_RENDERER_H
#define BC_BACKGROUND_RENDERER_H

#include "system/SDLHelpers.h"
#include "system/TextureRenderer.h"

// The board textures are shared by live views, animation playback and GIF recording.
class BackgroundRenderer {
  public:
    BackgroundRenderer(SDL_Renderer *renderer, const fs::path &assets)
        : textures(renderer),
          perspective(
              loadTexture(renderer, assets / "external_graphics/screens/perspective_board.png")),
          flat(loadTexture(renderer, assets / "external_graphics/screens/flat_board.png")) {
    }

    void drawBoard(bool flatView, const char *operation = "Board") const {
        const SDL_FRect source{0, 0, 512, 330};
        const SDL_FRect destination{0, 20, 512, 330};
        textures.draw(flatView ? flat.get() : perspective.get(), destination, &source, operation);
    }

  private:
    TextureRenderer textures;
    Texture perspective, flat;
};

#endif
