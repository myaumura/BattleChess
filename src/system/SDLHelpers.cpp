#include "system/SDLHelpers.h"
#include <stdexcept>

/* Native error boundary; no original entry point. Stop on failed platform
 * operations instead of drawing or saving incomplete results. */
void require(bool ok, const std::string &what) {
    if (!ok)
        throw std::runtime_error(what + ": " + SDL_GetError());
}

/* Native SDL adapter; no original entry point. Own a texture and retain
 * nearest-neighbor scaling for the original pixel artwork. */
Texture createTexture(SDL_Renderer *renderer, SDL_Surface *surface) {
    Texture result(SDL_CreateTextureFromSurface(renderer, surface), SDL_DestroyTexture);
    require(bool(result), "Create texture");
    require(SDL_SetTextureScaleMode(result.get(), SDL_SCALEMODE_NEAREST), "Nearest scaling");
    return result;
}

/* Native asset loader; no original entry point. Load a PNG and
 * transfer its pixels to a renderer-owned texture. */
Texture loadTexture(SDL_Renderer *renderer, const fs::path &path) {
    Surface image(SDL_LoadPNG(path.string().c_str()), SDL_DestroySurface);
    require(bool(image), "Load " + path.string());
    return createTexture(renderer, image.get());
}

/* Native SDL adapter; no original entry point. Set the monochrome drawing color. */
void setGrayscale(SDL_Renderer *renderer, int gray) {
    require(SDL_SetRenderDrawColor(renderer, gray, gray, gray, 255), "Color");
}

/* Native SDL adapter; no original entry point. Draw filled panels or control borders. */
void drawRectangle(SDL_Renderer *renderer, float x, float y, float width, float height, bool fill) {
    SDL_FRect bounds{x, y, width, height};
    require(fill ? SDL_RenderFillRect(renderer, &bounds) : SDL_RenderRect(renderer, &bounds),
            "Rectangle");
}

/* Native SDL adapter; no original entry point. Place an image in the
 * renderer's logical coordinates. */
void drawTexture(SDL_Renderer *renderer, SDL_Texture *image, float x, float y, float width,
                 float height) {
    SDL_FRect bounds{x, y, width, height};
    require(SDL_RenderTexture(renderer, image, nullptr, &bounds), "Image");
}
