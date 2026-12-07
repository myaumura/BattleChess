#ifndef BC_TEXTURE_RENDERER_H
#define BC_TEXTURE_RENDERER_H

#include <SDL3/SDL.h>

class TextureRenderer {
  public:
    explicit TextureRenderer(SDL_Renderer *renderer) : renderer(renderer) {
    }

    void draw(SDL_Texture *image, const SDL_FRect &destination, const SDL_FRect *source = nullptr,
              const char *operation = "Image") const;

  private:
    SDL_Renderer *renderer;
};

#endif
