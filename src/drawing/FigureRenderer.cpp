#include "drawing/FigureRenderer.h"
#include "drawing/AnimationHost.h"
#include "object/GameTextures.h"
#include "ui/SetupUI.h"
#include "Presentation.h"
#include "original.hpp"
#include <iterator>
#include <stdexcept>

namespace {
    constexpr int kFlatShapeCount = int(std::size(flat_piece_shapes));

    int flatShapeForPiece(int piece, unsigned side) {
        recoveredCore::Position sample{};
        recoveredCore::insertPiece(&sample, piece, side, 0);
        uint8_t codes[64];
        recoveredCore::setupDisplayBoard(&sample, codes);
        return flat_shapes[codes[56] & 63] - 17;
    }
} // namespace

void FigureRenderer::drawPosition(const recoveredCore::Position &position, bool flat, bool rotated,
                                  const std::optional<IdleAnimator::Frame> &idle) const {
    const bool mirror3D = !flat && rotated;
    const auto drawn = mirror3D ? AnimationHost::mirroredPosition(position) : position;
    uint8_t display[64];
    recoveredCore::setupDisplayBoard(&drawn, display);
    const auto &pieces = flat ? textures.flatPieces : textures.standing;
    const auto *shapes = flat ? flat_piece_shapes : standing_shapes;
    const int count = flat ? kFlatShapeCount : int(std::size(standing_shapes));

    // PLACE / INSERTFO: back ranks first, equal-y sprites newest first.
    for (int row = 0; row < 8; ++row)
        for (int col = 7; col >= 0; --col) {
            const int i = row * 8 + col;
            const int source = flat && rotated ? 63 - i : i;
            if (!display[source])
                continue;
            if (idle && idle->square == i) {
                animation.drawFrame(idle->frame, idle->white, perspective_x[i], perspective_y[row]);
                continue;
            }
            const int shape = (flat ? flat_shapes : perspective_shapes)[display[source] & 63] - 17;
            if (shape < 0 || shape >= count)
                throw std::runtime_error("Invalid original shape selector");
            const auto &geometry = shapes[shape];
            const int side = drawn.board[presentation::displayToEngine(source)].side ^ int(mirror3D);
            images.draw(pieces[side * count + shape].get(),
                        {float((flat ? flat_x : perspective_x)[i] - geometry.hx),
                         float(20 + (flat ? flat_y : perspective_y)[row] - geometry.hy),
                         float(geometry.width), float(geometry.height)});
        }
}

void FigureRenderer::drawAnimated(const std::optional<IdleAnimator::Frame> &idle) const {
    if (idle)
        animation.draw(false, idle->square, idle->frame);
    else
        animation.draw(false);
}

void FigureRenderer::drawFlatPiece(int piece, unsigned side, SDL_FPoint anchor) const {
    const int shape = flatShapeForPiece(piece, side);
    const auto &geometry = flat_piece_shapes[shape];
    images.draw(textures.flatPieces[side * kFlatShapeCount + shape].get(),
                {anchor.x - geometry.hx, anchor.y - geometry.hy, float(geometry.width),
                 float(geometry.height)});
}

void FigureRenderer::drawSetup(const SetupUI &setup, SDL_FPoint mouse) const {
    for (int side = 0; side < 2; ++side)
        for (int piece = 1; piece <= 6; ++piece)
            drawFlatPiece(piece, side,
                          {side == 1 ? 30.0f : 474.0f, float(20 + 30 + (piece - 1) * 40)});
    if (setup.heldPiece)
        drawFlatPiece(setup.heldPiece, setup.heldSide, mouse);
}

int FigureRenderer::drawCapturedPiece(int piece, unsigned side, int left, int bottom) const {
    const int shape = flatShapeForPiece(piece, side);
    const auto &geometry = flat_piece_shapes[shape];
    images.draw(textures.flatPieces[side * kFlatShapeCount + shape].get(),
                {float(left), float(bottom) - geometry.height / 2.0f, geometry.width / 2.0f,
                 geometry.height / 2.0f});
    return geometry.width / 2;
}
