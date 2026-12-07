#include "drawing/BoardLayout.h"
#include "ui/UIState.h"
#include "Presentation.h"
#include <algorithm>
#include <cmath>

/* Set Up Board edits on the single flat view with palettes at both content edges. */
bool BoardLayout::dualView() const {
    return ui.bothBoards && !ui.editing;
}

bool BoardLayout::rotated3D() const {
    return ui.rotate3D && rotatedFlat();
}

bool BoardLayout::rotatedFlat() const {
    return ui.rotateFlat && !ui.editing;
}

int BoardLayout::viewWidth() const {
    return dualView() ? dualCanvasWidth(boardZoom) + fillWidth : original_content_width;
}

int BoardLayout::dualCanvasWidth(int zoom) const {
    return original_content_width * zoom + kFlatViewWidth;
}

/* Zoom 1: both boards over the full-width panel. From zoom 2 the right column beside the
 * 3D board holds the 2D board and the panel, so the canvas is as tall as the 3D board;
 * the captured strip runs under everything. */
int BoardLayout::dualCanvasHeight(int zoom) const {
    if (zoom == 1)
        return 20 + original_content_height + kPanelHeight +
               (ui.showCaptured ? kCapturedHeight : 0);
    return 20 + original_content_height * zoom + (ui.showCaptured ? kCapturedHeight : 0);
}

int BoardLayout::columnLeft() const {
    return original_content_width * (dualView() ? boardZoom : 1);
}

SDL_Rect BoardLayout::perspectiveRect() const {
    const int zoom = dualView() ? boardZoom : 1;
    return {0, 20, original_content_width * zoom, original_content_height * zoom};
}

bool BoardLayout::overBoard(int x, int y) const {
    if (x < 0 || x >= viewWidth() || y < 20)
        return false;
    if (dualView() && x < columnLeft())
        return y < 20 + perspectiveRect().h;
    return y < 20 + original_content_height;
}

int BoardLayout::flatViewOrigin() const {
    return columnLeft() + fillWidth / 2;
}

int BoardLayout::viewHeight() const {
    if (dualView())
        return dualCanvasHeight(boardZoom) + fillHeight;
    return 20 + original_content_height + (ui.showCaptured ? kCapturedHeight : 0);
}

BoardLayout::PanelGeometry BoardLayout::panelGeometry() const {
    PanelGeometry g{};
    const int boardsBottom = 20 + original_content_height;
    if (!largeLayout()) {
        g.left = 0;
        g.top = boardsBottom;
        g.width = viewWidth();
        g.height = kPanelHeight + fillHeight;
        g.movesLeft = kStatusWidth + kPanelPadding;
        g.movesTop = g.top + kPanelPadding;
        g.capturedTop = g.top + g.height;
    } else {
        g.stacked = true;
        g.left = columnLeft();
        g.top = boardsBottom;
        g.width = viewWidth() - g.left;
        g.capturedTop = 20 + perspectiveRect().h + fillHeight;
        g.height = g.capturedTop - g.top;
        g.movesLeft = g.left + kPanelPadding;
        // Five status rows, then a divider, then the moves.
        g.movesTop = g.top + 2 * kPanelPadding + 5 * kRowHeight + kPanelPadding;
    }
    g.movesRight = g.left + g.width - kPanelPadding;
    g.movesRows = std::max(0, (g.top + g.height - kPanelPadding - g.movesTop) / kRowHeight);
    return g;
}

/* Native side-by-side hit test; no original entry point. The cropped right view
 * maps back to flat-board content coordinates. */
int BoardLayout::boardSquareAt(int x, int y) const {
    // A rotated 2D board shows display square 63 - i where square i would be.
    auto flatSquare = [&](int square) {
        return square >= 0 && rotatedFlat() ? 63 - square : square;
    };
    if (!overBoard(x, y))
        return -1;
    if (dualView() && x >= columnLeft())
        return x >= flatViewOrigin() && x < flatViewOrigin() + kFlatViewWidth
                   ? flatSquare(presentation::hitSquare(x - flatViewOrigin() + kFlatViewLeft,
                                                        y - 20, true))
                   : -1;
    const int zoom = dualView() ? boardZoom : 1;
    int square = presentation::hitSquare(x / zoom, (y - 20) / zoom, ui.flat);
    if (!ui.flat && rotated3D() && square >= 0)
        return 63 - square;
    return ui.flat ? flatSquare(square) : square;
}

void BoardLayout::resetFill() {
    fillWidth = fillHeight = 0;
}

void BoardLayout::fitZoom(double width, double height, double maxScale) {
    if (!dualView())
        return;

    /* Both boards: try each 3D zoom and keep the one that shows the 3D board largest on
     * screen (zoom times whole-pixel scale); on a tie the smaller zoom wins, since it
     * shows everything else larger too. A window being sized for the canvas measures the
     * display instead, at most twice the canvas as before. */
    boardZoom = 1;
    int bestScale = 0;
    for (int zoom = 1; zoom <= kMaxBoardZoom; ++zoom) {
        const int fit = int(
            std::min({maxScale, width / dualCanvasWidth(zoom), height / dualCanvasHeight(zoom)}));
        if (fit >= 1 && zoom * fit > boardZoom * bestScale) {
            boardZoom = zoom;
            bestScale = fit;
        }
    }
}

SDL_Point BoardLayout::windowSize(const SDL_Rect *usable) const {
    const int width = viewWidth(), height = viewHeight();
    double scale = 2;
    if (usable)
        scale = std::min({scale, double(usable->w) / width, double(usable->h) / height});
    if (scale >= 1)
        scale = std::floor(scale);
    return {int(width * scale), int(height * scale)};
}

void BoardLayout::fillAvailableSpace(int outputWidth, int outputHeight) {
    const int width = viewWidth(), height = viewHeight();
    if (dualView() && outputWidth >= width && outputHeight >= height) {
        const int scale = std::min(outputWidth / width, outputHeight / height);
        fillWidth = outputWidth / scale - width;
        fillHeight = outputHeight / scale - height;
    }
}

/* Native presentation adapter; no original entry point. Widen the logical canvas for
 * the side-by-side view and, when requested, resize the window to fit the display.
 * Whole-pixel scaling keeps the 1-bit artwork crisp. The dual canvas is anchored
 * to the top so its menu stays there even when there is spare vertical space. */
BoardLayout::Canvas BoardLayout::canvas(int outputWidth, int outputHeight) const {
    const int width = viewWidth(), height = viewHeight();
    float scale = std::min(float(outputWidth) / width, float(outputHeight) / height);
    if (scale >= 1)
        scale = std::floor(scale);
    return {{int((outputWidth / scale - width) / 2),
             dualView() ? 0 : int((outputHeight / scale - height) / 2), width, height},
            scale};
}
