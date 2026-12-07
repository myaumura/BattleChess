#include "object/GameTextures.h"
#include "Presentation.h"
#include "assets.hpp"
#include "original.hpp"
#include <fstream>
#include <iterator>
#include <stdexcept>

namespace {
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
                            (bytes[shape.offset + y * stride + x / 4] >> (6 - 2 * (x % 4))) & 3,
                            side);
                        auto *rgba = static_cast<Uint8 *>(image->pixels) + y * image->pitch + 4 * x;
                        rgba[0] = rgba[1] = rgba[2] = pixel == 1 ? 0 : 255;
                        rgba[3] = pixel == 3 ? 0 : 255;
                    }
                textures.push_back(createTexture(renderer, image.get()));
            }
        return textures;
    }
} // namespace

GameTextures::GameTextures(SDL_Renderer *rendererPtr, const fs::path &assets, bool check) {
    perspective =
        loadTexture(rendererPtr, assets / "external_graphics/screens/perspective_board.png");
    flatBoard = loadTexture(rendererPtr, assets / "external_graphics/screens/flat_board.png");
    standing = loadPieceTextures(rendererPtr, assets / "external_graphics/standing/decoded.2bpp",
                                 standing_shapes, int(std::size(standing_shapes)));
    flatPieces = loadPieceTextures(
        rendererPtr, assets / "external_graphics/flat_pieces/decoded.2bpp", flat_piece_shapes, 6);
    for (int i = 400; i <= 403; ++i)
        promote.push_back(
            loadTexture(rendererPtr, assets / "pictures" / ("PICT_" + std::to_string(i) + ".png")));
    if (check)
        for (auto &f : frames) {
            auto t = loadTexture(rendererPtr, assets / f.path);
            float x, y;
            require(SDL_GetTextureSize(t.get(), &x, &y), "Asset size");
            if (x != f.width || y != f.height)
                throw std::runtime_error("Asset dimensions differ");
        }
}
