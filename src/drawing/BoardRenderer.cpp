#include "drawing/BoardRenderer.h"
#include "drawing/BoardLayout.h"
#include "drawing/BackgroundRenderer.h"
#include "drawing/HintOutline.h"
#include "ui/components/MacBitmapFont.h"
#include "Presentation.h"
#include <algorithm>
#include <cstdlib>

void BoardRenderer::draw(const BoardLayout &layout, bool primaryFlat,
                         const std::optional<PerspectiveContent> &perspective,
                         const std::function<void(bool, bool)> &drawContents) {
    auto drawView = [&](bool flat, bool primary) {
        background.drawBoard(flat);
        drawContents(flat, primary);
    };

    setGrayscale(renderer, 255);
    require(SDL_RenderClear(renderer), "Clear");
    float scaleX = 1, scaleY = 1;
    if (!primaryFlat && !layout.largeLayout())
        require(SDL_GetRenderScale(renderer, &scaleX, &scaleY), "Board scale");
    if (layout.largeLayout() || (!primaryFlat && scaleX >= 1 && scaleY >= 1)) {
        // Draw the 3D board at its original size, then scale it up by whole pixels.
        if (!perspectiveTarget) {
            perspectiveTarget.reset(SDL_CreateTexture(renderer, SDL_PIXELFORMAT_RGBA32,
                                                      SDL_TEXTUREACCESS_TARGET,
                                                      original_content_width,
                                                      20 + original_content_height));
            require(bool(perspectiveTarget), "3D board target");
            require(SDL_SetTextureScaleMode(perspectiveTarget.get(), SDL_SCALEMODE_NEAREST),
                    "3D board scale mode");
        }
        const auto dirty = perspectiveDamage(perspective);
        if (!dirty || !SDL_RectEmpty(&*dirty)) {
            cachedPerspective.reset();
            SDL_Texture *previous = SDL_GetRenderTarget(renderer);
            require(SDL_SetRenderTarget(renderer, perspectiveTarget.get()), "3D board target");
            require(SDL_SetRenderClipRect(renderer, dirty ? &*dirty : nullptr), "3D board clip");
            setGrayscale(renderer, 255);
            if (dirty)
                drawRectangle(renderer, dirty->x, dirty->y, dirty->w, dirty->h);
            else
                require(SDL_RenderClear(renderer), "3D board clear");
            drawView(false, true);
            require(SDL_SetRenderTarget(renderer, previous), "Restore target");
        }
        cachedPerspective = perspective;
        const SDL_Rect area = layout.perspectiveRect();
        const SDL_FRect source{0, 20, float(original_content_width),
                               float(original_content_height)};
        const SDL_FRect destination{float(area.x), float(area.y), float(area.w), float(area.h)};
        textures.draw(perspectiveTarget.get(), destination, &source, "3D board");
    } else {
        drawView(primaryFlat, true);
    }
    if (!layout.dualView())
        return;

    // Clip the flat view's left margin so it cannot paint over the perspective board.
    const int height = 20 + original_content_height;
    SDL_Rect canvas;
    const bool hasViewport = SDL_RenderViewportSet(renderer);
    require(SDL_GetRenderViewport(renderer, &canvas), "Canvas viewport");
    SDL_Rect port{canvas.x + layout.flatViewOrigin() - BoardLayout::kFlatViewLeft, canvas.y,
                  BoardLayout::kFlatViewLeft + BoardLayout::kFlatViewWidth, height};
    SDL_Rect clip{BoardLayout::kFlatViewLeft, 0, BoardLayout::kFlatViewWidth, height};
    require(SDL_SetRenderViewport(renderer, &port), "Flat view");
    require(SDL_SetRenderClipRect(renderer, &clip), "Flat view clip");
    drawView(true, false);
    require(SDL_SetRenderClipRect(renderer, nullptr), "Reset clip");
    require(SDL_SetRenderViewport(renderer, hasViewport ? &canvas : nullptr), "Reset view");
}

std::optional<SDL_Rect> BoardRenderer::perspectiveDamage(
    const std::optional<PerspectiveContent> &next) const {
    const auto &last = cachedPerspective;
    if (!next || !last || next->selected != last->selected || next->rotated != last->rotated ||
        next->coordinates != last->coordinates || next->sceneRevision != last->sceneRevision ||
        next->moveMarkers != last->moveMarkers)
        return std::nullopt;
    if (next->moving && last->moving)
        return next->moving->damageSince(*last->moving);
    if (!next->moving && !last->moving && next->pieces == last->pieces)
        return SDL_Rect{};
    return std::nullopt;
}

void BoardRenderer::resetPerspectiveTarget() {
    perspectiveTarget.reset();
    cachedPerspective.reset();
}

/* Original: DRAWSQUA, file offset 0xb62e. Outline the selected board square
 * using the original perspective/flat polygon and doubled edge path. */
void BoardRenderer::drawSelection(int square, bool flat, bool rotated, unsigned pen) const {
    int displaySquare = rotated ? 63 - presentation::engineToDisplay(square)
                                : presentation::engineToDisplay(square),
        row = displaySquare / 8, column = displaySquare % 8;
    const int *xCoordinates = flat ? flat_hit_x : perspective_hit_x;
    const int *yCoordinates = flat ? flat_hit_y : perspective_hit_y;
    int topLeftX = xCoordinates[row * 9 + column] - 1,
        topRightX = xCoordinates[row * 9 + column + 1],
        bottomLeftX = xCoordinates[(row + 1) * 9 + column] - 1,
        bottomRightX = xCoordinates[(row + 1) * 9 + column + 1];
    int top = 20 + yCoordinates[row], bottom = 21 + yCoordinates[row + 1];
    /* Original: DRAW, file offset 0xbf0e. Keep the original >= tie decisions
     * so diagonal selection borders rasterize on the same pixels. */
    auto line = [&](int x, int y, int endx, int endy) {
        int dx = std::abs(endx - x), dy = std::abs(endy - y), sx = x < endx ? 1 : -1,
            sy = y < endy ? 1 : -1, err = dx - dy;
        for (;;) {
            if (pen)
                setGrayscale(renderer, hintOutline::pixelGray(pen, x));
            require(SDL_RenderPoint(renderer, x, y), "Selection");
            if (x == endx && y == endy)
                break;
            int twice = 2 * err;
            if (twice >= -dy) {
                err -= dy;
                x += sx;
            }
            if (twice <= dx) {
                err += dx;
                y += sy;
            }
        }
    };
    setGrayscale(renderer, 255);
    line(topLeftX, top, topRightX, top);
    line(topRightX, top, bottomRightX, bottom);
    line(bottomRightX, bottom, bottomLeftX, bottom);
    line(bottomLeftX, bottom, topLeftX, top);
    line(topLeftX + 1, top + 1, topRightX - 1, top + 1);
    line(topRightX - 1, top + 1, topRightX - 1, top);
    line(topRightX - 1, top, bottomRightX - 1, bottom);
    line(bottomRightX - 1, bottom, bottomRightX - 1, bottom - 1);
    line(bottomRightX - 1, bottom - 1, bottomLeftX + 1, bottom - 1);
    line(bottomLeftX + 1, bottom - 1, bottomLeftX + 1, bottom);
    line(bottomLeftX + 1, bottom, topLeftX + 1, top);
}

void BoardRenderer::drawMoveMarkers(const MoveMarkers &markers, bool flat, bool rotated) const {
    constexpr int kDotRadius = 5;
    constexpr int kRingRadius = 8;
    constexpr int kRingHoleRadius = 4;
    constexpr int kMaxPixels = (2 * kRingRadius + 1) * (2 * kRingRadius + 1);
    const int *xs = flat ? flat_hit_x : perspective_hit_x;
    const int *ys = flat ? flat_hit_y : perspective_hit_y;
    for (int square = 0; square < 64; ++square) {
        if (markers[square] == MoveMarker::none)
            continue;
        const int display = rotated ? 63 - square : square;
        const int row = display / 8, column = display % 8;
        const int top = row * 9 + column;
        const int centerX = (xs[top] + xs[top + 1] + xs[top + 9] + xs[top + 10]) / 4;
        const int centerY = 20 + (ys[row] + ys[row + 1]) / 2;
        const bool capture = markers[square] == MoveMarker::capture;
        const int radius = capture ? kRingRadius : kDotRadius;
        const int hole = capture ? kRingHoleRadius : 0;
        SDL_FPoint border[kMaxPixels], fill[kMaxPixels];
        int borderCount = 0, fillCount = 0;
        for (int dy = -radius; dy <= radius; ++dy) {
            for (int dx = -radius; dx <= radius; ++dx) {
                const int distanceSquared = dx * dx + dy * dy;
                if (distanceSquared > radius * radius || distanceSquared < hole * hole)
                    continue;
                const SDL_FPoint pixel{float(centerX + dx), float(centerY + dy)};
                if (distanceSquared > (radius - 1) * (radius - 1) ||
                    (capture && distanceSquared < (hole + 1) * (hole + 1)))
                    border[borderCount++] = pixel;
                else
                    fill[fillCount++] = pixel;
            }
        }
        setGrayscale(renderer, 255);
        require(SDL_RenderPoints(renderer, border, borderCount), "Move marker border");
        setGrayscale(renderer, 0);
        require(SDL_RenderPoints(renderer, fill, fillCount), "Move marker fill");
    }
}

/* Native board coordinates; no original entry point. Small white tags keep the letters
 * readable on dithered squares. The board is drawn from White's side, so the top row is
 * rank 8 and the left column the a-file. The 2D board labels the inside corners of its
 * edge squares; the 3D board puts ranks on the floor to the left and files in the
 * near corners of the first rank (the far edge is hidden behind the back-rank pieces).
 * Tags stay inside the 320-point content area. */
void BoardRenderer::drawCoordinates(bool viewFlat, bool rotated) const {
    const int height = chicago_available ? chicago_ascent + chicago_descent : 8;
    const int lowest = 20 + original_content_height - height - 1;
    auto tag = [&](int x, int y, char character) {
        y = std::min(y, lowest);
        const char text[2] = {character, 0};
        int width = systemTextWidth(text);
        setGrayscale(renderer, 255);
        drawRectangle(renderer, x - 1, y, width + 2, height);
        setGrayscale(renderer, 0);
        drawSystemText(renderer, x, y, text);
        return width;
    };
    auto width = [](char character) {
        const char text[2] = {character, 0};
        return systemTextWidth(text);
    };
    if (viewFlat) {
        for (int column = 0; column < 8; ++column) {
            char file = char(rotated ? 'h' - column : 'a' + column);
            tag(flat_hit_x[7 * 9 + column + 1] - width(file) - 2, 20 + flat_hit_y[8] - height - 1,
                file);
        }
        for (int row = 0; row < 8; ++row)
            tag(flat_hit_x[row * 9] + 2, 20 + flat_hit_y[row] + 1,
                char(rotated ? '1' + row : '8' - row));
        return;
    }
    for (int row = 0; row < 8; ++row) {
        char rank = char(rotated ? '1' + row : '8' - row);
        // Beside the row's upper-left corner; the near rows widen towards the screen edge.
        int middle = 20 + (perspective_hit_y[row] + perspective_hit_y[row + 1]) / 2;
        tag(std::max(2, perspective_hit_x[row * 9] - width(rank) - 5), middle - height / 2, rank);
    }
    for (int column = 0; column < 8; ++column) {
        char file = char(rotated ? 'h' - column : 'a' + column);
        tag(perspective_hit_x[8 * 9 + column + 1] - width(file) - 6, lowest, file);
    }
}
