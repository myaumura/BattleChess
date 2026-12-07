#ifndef BC_BOARD_RENDERER_H
#define BC_BOARD_RENDERER_H

#include "system/SDLHelpers.h"
#include "system/TextureRenderer.h"
#include <functional>

class BackgroundRenderer;
class BoardLayout;

class BoardRenderer {
  public:
    BoardRenderer(SDL_Renderer *renderer, const BackgroundRenderer &background)
        : renderer(renderer), textures(renderer), background(background) {
    }

    // Draw the board backdrops and call drawContents(flat, primary) in each board's viewport.
    void draw(const BoardLayout &layout, bool primaryFlat,
              const std::function<void(bool, bool)> &drawContents);
    void drawSelection(int square, bool flat, bool rotated, unsigned pen = 0) const;
    void drawCoordinates(bool flat, bool rotated) const;

  private:
    SDL_Renderer *renderer;
    TextureRenderer textures;
    const BackgroundRenderer &background;
    Texture perspectiveTarget{nullptr, SDL_DestroyTexture};
};

#endif
