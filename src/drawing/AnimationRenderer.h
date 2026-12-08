#ifndef BC_ANIMATION_RENDERER_H
#define BC_ANIMATION_RENDERER_H

#include "drawing/Animation.h"
#include "system/SDLHelpers.h"
#include "system/TextureRenderer.h"
#include <cstddef>
#include <list>
#include <optional>
#include <vector>

class BackgroundRenderer;

class AnimationRenderer {
  public:
    struct View {
        bool backdrop, mirrorFlat, sceneMirrored;
        int idleSquare;
        unsigned idleFrame;
    };

    struct Fade {
        int sprite, phase;
        const uint16_t *masks;
    };

    AnimationRenderer(SDL_Renderer *renderer, const BackgroundRenderer &background,
                      std::vector<uint8_t> pixels);

    void draw(const animation::BCAnimation &scene, const View &view, const Fade &fade);
    void drawFrame(unsigned frame, bool white, int x, int y);
    /* Map a flat-board coordinate to the rotated board, piecewise between the original
     * anchors so every square's anchor lands exactly on its opposite square's anchor. */
    static int mirrorFlatAxis(int value, bool vertical);

  private:
    struct CachedTexture {
        std::size_t key;
        Texture texture;
    };
    using TextureCache = std::list<CachedTexture>;

    SDL_Texture *frameTexture(unsigned frame, unsigned color);
    Texture makeTexture(unsigned frame, unsigned color, const Fade *fade) const;
    void fillFrameSurface(SDL_Surface *surface, unsigned frame, unsigned color,
                          const Fade *fade) const;
    void drawSprite(const animation::BCAnimSprite &sprite, const View &view, bool flat,
                    const Fade *fade);

    SDL_Renderer *renderer;
    const BackgroundRenderer &background;
    TextureRenderer images;
    std::vector<uint8_t> pixels;
    TextureCache textures;
    std::vector<std::optional<TextureCache::iterator>> textureByKey;
};

#endif
