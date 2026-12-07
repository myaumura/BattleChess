#ifndef BC_FIGURE_RENDERER_H
#define BC_FIGURE_RENDERER_H

#include "features/idle/IdleAnimator.h"
#include "system/TextureRenderer.h"

namespace recoveredCore {
    struct Position;
}

class AnimationHost;
struct GameTextures;
struct SetupUI;

class FigureRenderer {
  public:
    FigureRenderer(SDL_Renderer *renderer, const GameTextures &textures, AnimationHost &animation)
        : images(renderer), textures(textures), animation(animation) {
    }

    void drawPosition(const recoveredCore::Position &position, bool flat, bool rotated,
                      const std::optional<IdleAnimator::Frame> &idle) const;
    void drawAnimated(const std::optional<IdleAnimator::Frame> &idle) const;
    void drawSetup(const SetupUI &setup, SDL_FPoint mouse) const;
    // Draw the half-size sprite and return its width in whole pixels.
    int drawCapturedPiece(int piece, unsigned side, int left, int bottom) const;

  private:
    void drawFlatPiece(int piece, unsigned side, SDL_FPoint anchor) const;

    TextureRenderer images;
    const GameTextures &textures;
    AnimationHost &animation;
};

#endif
