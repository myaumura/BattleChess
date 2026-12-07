#include "system/TextureRenderer.h"
#include "system/SDLHelpers.h"

void TextureRenderer::draw(SDL_Texture *image, const SDL_FRect &destination, const SDL_FRect *source,
                           const char *operation) const {
    require(SDL_RenderTexture(renderer, image, source, &destination), operation);
}
