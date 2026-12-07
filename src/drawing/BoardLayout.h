#ifndef BC_BOARD_LAYOUT_H
#define BC_BOARD_LAYOUT_H

#include <SDL3/SDL_rect.h>
#include "original.hpp"

struct UIState;

class BoardLayout {
  public:
    explicit BoardLayout(const UIState &ui) : ui(ui) {
    }

    static constexpr int kFlatViewMargin = 8;
    static constexpr int kFlatViewLeft = flat_hit_x[0] - kFlatViewMargin;
    static constexpr int kFlatViewWidth = flat_hit_x[8] + kFlatViewMargin - kFlatViewLeft;
    static constexpr int kMaxBoardZoom = 4;
    static constexpr int kCapturedHeight = 26;
    static constexpr int kPanelPadding = 8, kStatusWidth = 200, kRowHeight = 18;

    // The panel spans the boards at 1x and sits under the flat board at larger zooms.
    struct PanelGeometry {
        int left, top, width, height;
        int movesLeft, movesRight, movesTop, movesRows;
        int capturedTop;
        bool stacked;

        SDL_Rect moveArea() const {
            return {movesLeft, movesTop, movesRight - movesLeft, movesRows * kRowHeight};
        }
    };

    struct Canvas {
        SDL_Rect bounds;
        float scale;
    };

    bool dualView() const;
    // The 3D board is drawn from Black's side (View → Rotate 3D Board Too).
    bool rotated3D() const;
    bool rotatedFlat() const;
    bool largeLayout() const {
        return dualView() && boardZoom > 1;
    }

    int zoom() const {
        return boardZoom;
    }

    int extraWidth() const {
        return fillWidth;
    }

    int extraHeight() const {
        return fillHeight;
    }

    int viewWidth() const;
    int viewHeight() const;
    int dualCanvasWidth(int zoom) const;
    int dualCanvasHeight(int zoom) const;
    int columnLeft() const;
    int flatViewOrigin() const;
    SDL_Rect perspectiveRect() const;
    PanelGeometry panelGeometry() const;
    bool overBoard(int x, int y) const;
    int boardSquareAt(int x, int y) const;

    void resetFill();
    void fitZoom(double width, double height, double maxScale);
    SDL_Point windowSize(const SDL_Rect *usable) const;
    void fillAvailableSpace(int outputWidth, int outputHeight);
    Canvas canvas(int outputWidth, int outputHeight) const;

  private:
    static constexpr int kPanelHeight = 112;
    const UIState &ui;
    // In the dual view, enlarge the perspective board by a whole number of pixels.
    int boardZoom = 1;
    int fillWidth = 0, fillHeight = 0;
};

#endif
