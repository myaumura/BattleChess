#include "core/SDLHelpers.h"
#include "core/MacBitmapFont.h"
#include "Presentation.h"
#include <array>
#include <fstream>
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

/* Native asset loader; no original entry point. Load an extracted PNG and
 * transfer its pixels to a renderer-owned texture. */
Texture loadTexture(SDL_Renderer *renderer, const fs::path &path) {
    Surface image(SDL_LoadPNG(path.string().c_str()), SDL_DestroySurface);
    require(bool(image), "Load " + path.string());
    return createTexture(renderer, image.get());
}

/* LOADSCRE(3) at file 0x2634: present the recovered title before game initialization. */
bool showLaunchScreen(SDL_Renderer *renderer, const fs::path &assets) {
    auto title = loadTexture(renderer, assets / "external_graphics/screens/title.png");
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
        drawTexture(renderer, title.get(), 0, 20, 512, 340);
        require(SDL_RenderPresent(renderer), "Title");
        SDL_Delay(16);
        // Native minimum; the original uses a CPU-dependent 20,000-iteration delay.
    } while (SDL_GetTicks() - started < 1500);
    return true;
}

/* Native adapter for CURS resources loaded at 0x1012a..0x10142. SDL accepts
 * the original MSB-first data/mask; Macintosh stores the hotspot in y,x order. */
Cursor loadCursor(const fs::path &path) {
    std::ifstream in(path, std::ios::binary);
    if (!in)
        throw std::runtime_error("Missing " + path.string());
    std::array<Uint8, 68> bytes{};
    in.read(reinterpret_cast<char *>(bytes.data()), bytes.size());
    if (in.gcount() != int(bytes.size()) || in.peek() != std::char_traits<char>::eof())
        throw std::runtime_error("Invalid Macintosh cursor size: " + path.string());
    int hotY = bytes[64] * 256 + bytes[65], hotX = bytes[66] * 256 + bytes[67];
    if (hotX >= 16 || hotY >= 16)
        throw std::runtime_error("Invalid Macintosh cursor hotspot: " + path.string());
    // shortcut: SDL may draw invert pixels black; use a software cursor for exact inversion.
    Cursor result(SDL_CreateCursor(bytes.data(), bytes.data() + 32, 16, 16, hotX, hotY),
                  SDL_DestroyCursor);
    require(bool(result), "Create cursor " + path.string());
    return result;
}

/* Native asset conversion; no direct original entry point. Expand packed
 * two-bit shapes with CHANGECO coloring (file offset 0xa450), keeping transparency. */
std::vector<Texture> loadPieceTextures(SDL_Renderer *renderer, const fs::path &path,
                                       const OriginalShape *table, int count) {
    std::ifstream in(path, std::ios::binary);
    if (!in)
        throw std::runtime_error("Missing " + path.string());
    std::vector<unsigned char> bytes((std::istreambuf_iterator<char>(in)), {});
    std::vector<Texture> textures;
    for (int side = 0; side < 2; ++side)
        for (int shapeIndex = 0; shapeIndex < count; ++shapeIndex) {
            auto shape = table[shapeIndex];
            int stride = (shape.width + 3) / 4;
            if (shape.offset + stride * shape.height > bytes.size())
                throw std::runtime_error("Truncated shape data");
            Surface image(SDL_CreateSurface(shape.width, shape.height, SDL_PIXELFORMAT_RGBA32),
                          SDL_DestroySurface);
            require(bool(image), "Shape surface");
            for (int y = 0; y < shape.height; ++y)
                for (int x = 0; x < shape.width; ++x) {
                    auto pixel = presentation::pixel(
                        (bytes[shape.offset + y * stride + x / 4] >> (6 - 2 * (x % 4))) & 3, side);
                    auto *rgba = static_cast<Uint8 *>(image->pixels) + y * image->pitch + 4 * x;
                    rgba[0] = rgba[1] = rgba[2] = pixel == 1 ? 0 : 255;
                    rgba[3] = pixel == 3 ? 0 : 255;
                }
            textures.push_back(createTexture(renderer, image.get()));
        }
    return textures;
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

/* Native font adapter; System7 Chicago12 pixels/advances replace Toolbox text output. */
void drawSystemText(SDL_Renderer *renderer, int x, int y, const char *label) {
    require(chicago_available ? macBitmapDraw(renderer, chicago_glyphs, chicago_pixels, x,
                                              y + chicago_ascent, label)
                              : SDL_RenderDebugText(renderer, x, y, label),
            "Text");
}

/* Native text-layout adapter; measure the same advances used for glyph rendering. */
int systemTextWidth(std::string_view label) {
    int width = chicago_available ? macBitmapWidth(chicago_glyphs, label) : int(label.size() * 8);
    require(width >= 0, "Unrepresentable Macintosh text");
    return width;
}

/* Native SDL adapter; no original entry point. Place an image in logical
 * Macintosh coordinates without changing its recovered pixel data. */
void drawTexture(SDL_Renderer *renderer, SDL_Texture *image, float x, float y, float width,
                 float height) {
    SDL_FRect bounds{x, y, width, height};
    require(SDL_RenderTexture(renderer, image, nullptr, &bounds), "Image");
}
