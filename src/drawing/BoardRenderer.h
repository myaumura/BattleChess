#ifndef BC_BOARD_RENDERER_H
#define BC_BOARD_RENDERER_H

#include "drawing/AnimationRenderer.h"
#include "system/SDLHelpers.h"
#include "system/TextureRenderer.h"
#include <array>
#include <cstdint>
#include <functional>
#include <optional>

class BackgroundRenderer;
class BoardLayout;

class BoardRenderer {
  public:
    BoardRenderer(SDL_Renderer *renderer, const BackgroundRenderer &background)
        : renderer(renderer), textures(renderer), background(background) {
    }

    enum class MoveMarker : uint8_t {
        none,
        quiet,
        capture,
    };
    using MoveMarkers = std::array<MoveMarker, 64>;

    struct PerspectiveContent {
        std::array<uint8_t, 64> pieces;
        MoveMarkers moveMarkers;
        uint64_t sceneRevision;
        int selected;
        bool rotated;
        bool coordinates;
        std::optional<AnimationRenderer::PerspectiveFrame> moving;
    };

    // Reuse the perspective texture across frames and repaint only damaged areas when possible.
    void draw(const BoardLayout &layout, bool primaryFlat,
              const std::optional<PerspectiveContent> &perspective,
              const std::function<void(bool, bool)> &drawContents);
    void resetPerspectiveTarget();
    void drawSelection(int square, bool flat, bool rotated, unsigned pen = 0) const;
    void drawMoveMarkers(const MoveMarkers &markers, bool flat, bool rotated) const;
    void drawCoordinates(bool flat, bool rotated) const;

  private:
    // A missing rectangle requests a full repaint. An empty rectangle keeps the cached pixels.
    std::optional<SDL_Rect> perspectiveDamage(const std::optional<PerspectiveContent> &next) const;

    SDL_Renderer *renderer;
    TextureRenderer textures;
    const BackgroundRenderer &background;
    Texture perspectiveTarget{nullptr, SDL_DestroyTexture};
    std::optional<PerspectiveContent> cachedPerspective;
};

#endif
