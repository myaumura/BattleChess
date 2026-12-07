#include "core/ApplicationInternal.h"
#include "ui/components/MacBitmapFont.h"
#include "drawing/hint_outline.h"
#include "Presentation.h"
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <iterator>
#include <stdexcept>

/* Original: DRAWSQUA, file offset 0xb62e. Outline the selected board square
 * using the original perspective/flat polygon and doubled edge path. */
static void drawSelection(SDL_Renderer *renderer, int square, bool flat, unsigned pen = 0,
                          bool rotated = false) {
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
                setGrayscale(renderer, original_outline_gray(pen, x));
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

/* Set Up Board edits on the single flat view with palettes at both content edges. */
bool Application::dualView() const {
    return ui.bothBoards && !ui.editing;
}

int Application::viewWidth() const {
    return dualView() ? dualCanvasWidth(boardZoom) + fillWidth : logicalWidth;
}

int Application::dualCanvasWidth(int zoom) const {
    return logicalWidth * zoom + kFlatViewWidth;
}

/* Zoom 1: both boards over the full-width panel. From zoom 2 the right column beside the
 * 3D board holds the 2D board and the panel, so the canvas is as tall as the 3D board;
 * the captured strip runs under everything. */
int Application::dualCanvasHeight(int zoom) const {
    if (zoom == 1)
        return 20 + original_content_height + kPanelHeight + (ui.showCaptured ? kCapturedHeight : 0);
    return 20 + original_content_height * zoom + (ui.showCaptured ? kCapturedHeight : 0);
}

int Application::columnLeft() const {
    return logicalWidth * (dualView() ? boardZoom : 1);
}

SDL_Rect Application::perspectiveRect() const {
    const int zoom = dualView() ? boardZoom : 1;
    return {0, 20, logicalWidth * zoom, original_content_height * zoom};
}

bool Application::overBoard(int x, int y) const {
    if (x < 0 || x >= viewWidth() || y < 20)
        return false;
    if (dualView() && x < columnLeft())
        return y < 20 + perspectiveRect().h;
    return y < 20 + original_content_height;
}

int Application::flatViewOrigin() const {
    return columnLeft() + fillWidth / 2;
}

/* Native presentation adapter; no original entry point. Widen the logical canvas for
 * the side-by-side view and, when requested, resize the window to fit the display.
 * Whole-pixel scaling keeps the 1-bit artwork crisp. The dual canvas is anchored
 * to the top so its menu stays there even when there is spare vertical space. */
void Application::applyLayout(bool resizeWindow) {
    fillWidth = fillHeight = 0;
    int outputWidth, outputHeight;
    require(SDL_GetRenderOutputSize(rendererPtr, &outputWidth, &outputHeight), "Output size");
    /* Both boards: try each 3D zoom and keep the one that shows the 3D board largest on
     * screen (zoom times whole-pixel scale); on a tie the smaller zoom wins, since it
     * shows everything else larger too. A window being sized for the canvas measures the
     * display instead, at most twice the canvas as before. */
    auto bestZoom = [&](double width, double height, double maxScale, int &scale) {
        int best = 1;
        scale = 0;
        for (int zoom = 1; zoom <= kMaxBoardZoom; ++zoom) {
            int fit = int(std::min(
                {maxScale, width / dualCanvasWidth(zoom), height / dualCanvasHeight(zoom)}));
            if (fit >= 1 && zoom * fit > best * scale) {
                best = zoom;
                scale = fit;
            }
        }
        return best;
    };
    if (dualView()) {
        int scale = 0;
        SDL_Rect usable;
        if (!resizeWindow)
            boardZoom = bestZoom(outputWidth, outputHeight, 1e9, scale);
        else if (SDL_DisplayID display = SDL_GetDisplayForWindow(window);
                 !fullscreen() && display && SDL_GetDisplayUsableBounds(display, &usable))
            boardZoom = bestZoom(usable.w, usable.h, 2, scale);
        if (!scale)
            boardZoom = 1;
    }
    const int baseWidth = viewWidth(), baseHeight = viewHeight();
    if (resizeWindow && !fullscreen()) {
        double scale = 2;
        SDL_Rect usable;
        if (SDL_DisplayID display = SDL_GetDisplayForWindow(window);
            display && SDL_GetDisplayUsableBounds(display, &usable))
            scale = std::min({scale, double(usable.w) / baseWidth, double(usable.h) / baseHeight});
        if (scale >= 1)
            scale = std::floor(scale);
        SDL_SetWindowSize(window, int(baseWidth * scale), int(baseHeight * scale));
        require(SDL_GetRenderOutputSize(rendererPtr, &outputWidth, &outputHeight), "Output size");
    }
    if (outputWidth <= 0 || outputHeight <= 0)
        return;
    if (dualView() && !resizeWindow && outputWidth >= baseWidth && outputHeight >= baseHeight) {
        const int scale = std::min(outputWidth / baseWidth, outputHeight / baseHeight);
        fillWidth = outputWidth / scale - baseWidth;
        fillHeight = outputHeight / scale - baseHeight;
    }
    const int width = viewWidth(), height = viewHeight();
    if (width == presentedWidth && height == presentedHeight &&
        outputWidth == presentedOutputWidth && outputHeight == presentedOutputHeight)
        return;

    float scale = std::min(float(outputWidth) / width, float(outputHeight) / height);
    if (scale >= 1)
        scale = std::floor(scale);
    const SDL_Rect canvas{int((outputWidth / scale - width) / 2),
                          dualView() ? 0 : int((outputHeight / scale - height) / 2), width, height};
    require(SDL_SetRenderScale(rendererPtr, scale, scale) &&
                SDL_SetRenderViewport(rendererPtr, &canvas),
            "Set application canvas");
    presentedWidth = width;
    presentedHeight = height;
    presentedOutputWidth = outputWidth;
    presentedOutputHeight = outputHeight;
}

/* While a move animates on the perspective board, keep the flat view on the
 * pre-move position so both boards agree; afterwards show the committed position. */
const recoveredCore::Position &Application::flatViewPosition() const {
    // Online the flat board shows the committed position while the 3D view animates.
    if (lichess.game.active && !gameState.session.promotionWalk)
        return gameState.session.game.position;
    if (animation.busy() || gameState.session.pending || gameState.session.promotionWalk)
        return gameState.session.animationBefore;
    return gameState.session.game.position;
}

/* Native side-by-side adapter; no original entry point. The primary view keeps
 * the original single-board path; the flat view is drawn into a second viewport. */
void Application::renderBoard() {
    setGrayscale(rendererPtr, 255);
    require(SDL_RenderClear(rendererPtr), "Clear");
    if (largeLayout()) {
        // Draw the 3D board at its original size, then scale it up by whole pixels.
        if (!perspectiveTarget) {
            perspectiveTarget.reset(SDL_CreateTexture(rendererPtr, SDL_PIXELFORMAT_RGBA32,
                                                      SDL_TEXTUREACCESS_TARGET, logicalWidth,
                                                      20 + original_content_height));
            require(bool(perspectiveTarget), "3D board target");
            require(SDL_SetTextureScaleMode(perspectiveTarget.get(), SDL_SCALEMODE_NEAREST),
                    "3D board scale mode");
        }
        SDL_Texture *previous = SDL_GetRenderTarget(rendererPtr);
        require(SDL_SetRenderTarget(rendererPtr, perspectiveTarget.get()), "3D board target");
        setGrayscale(rendererPtr, 255);
        require(SDL_RenderClear(rendererPtr), "3D board clear");
        renderBoardView(false, true);
        require(SDL_SetRenderTarget(rendererPtr, previous), "Restore target");
        const SDL_Rect area = perspectiveRect();
        SDL_FRect src{0, 20, float(logicalWidth), float(original_content_height)};
        SDL_FRect dst{float(area.x), float(area.y), float(area.w), float(area.h)};
        require(SDL_RenderTexture(rendererPtr, perspectiveTarget.get(), &src, &dst), "3D board");
    } else
        renderBoardView(ui.flat, true);
    if (!dualView())
        return;
    // Shift the flat port so its board grid starts at the seam, and clip away its
    // left margin so it cannot paint over the perspective board.
    const int height = 20 + original_content_height;
    SDL_Rect canvas;
    const bool hasViewport = SDL_RenderViewportSet(rendererPtr);
    require(SDL_GetRenderViewport(rendererPtr, &canvas), "Canvas viewport");
    SDL_Rect port{canvas.x + flatViewOrigin() - kFlatViewLeft, canvas.y,
                  kFlatViewLeft + kFlatViewWidth, height};
    SDL_Rect clip{kFlatViewLeft, 0, kFlatViewWidth, height};
    require(SDL_SetRenderViewport(rendererPtr, &port), "Flat view");
    require(SDL_SetRenderClipRect(rendererPtr, &clip), "Flat view clip");
    renderBoardView(true, false);
    require(SDL_SetRenderClipRect(rendererPtr, nullptr), "Reset clip");
    require(SDL_SetRenderViewport(rendererPtr, hasViewport ? &canvas : nullptr), "Reset view");
}

void Application::renderBoardView(bool viewFlat, bool primary) {
    const bool rotated = viewFlat && ui.rotateFlat && !ui.editing;
    SDL_FRect src{0, 0, 512, 330}, dst{0, 20, 512, 330};
    require(SDL_RenderTexture(rendererPtr,
                              viewFlat ? textures.flatBoard.get() : textures.perspective.get(),
                              &src, &dst),
            "Board");
    const bool rotatedView = viewFlat ? rotated : rotated3D();
    if (gameState.session.selected >= 0)
        drawSelection(rendererPtr, gameState.session.selected, viewFlat, 0, rotatedView);
    /* Original PRINTHIN (0x66d0): source-first, twenty two-tick phases;
     * destination retains the previous pen until its next scheduled draw. */
    if (gameState.hint) {
        Uint64 ticks = (SDL_GetTicks() - gameState.hintStarted) * 60 / 1000;
        auto pens = original_hint_pens(uint32_t(ticks));
        if (!pens.from)
            gameState.hint.reset();
        else {
            drawSelection(rendererPtr, gameState.hint->from, viewFlat, pens.from, rotatedView);
            if (pens.to)
                drawSelection(rendererPtr, gameState.hint->to, viewFlat, pens.to, rotatedView);
        }
    }
    animation.mirror3D = rotated3D();
    bool originalScene = primary && (animation.busy() || gameState.session.promotionWalk ||
                                     gameState.session.mateAnimationDone ||
                                     animation.displays(gameState.session.game.position, viewFlat));
    // Replace the resting bishop at its current depth, including in the cached move scene.
    auto idleFrame = primary && !viewFlat && !rotatedView && !ui.editing && !animation.busy()
                         ? idle.current()
                         : std::nullopt;
    if (originalScene) {
        animation.mirrorFlat = rotated;
        if (idleFrame)
            animation.draw(false, idleFrame->square, idleFrame->frame);
        else
            animation.draw(false);
    }
    const recoveredCore::Position &shown = ui.editing ? ui.setup.position
                                           : primary  ? gameState.session.game.position
                                                      : flatViewPosition();
    const bool mirror3D = !viewFlat && rotatedView;
    const auto drawn = mirror3D ? AnimationHost::mirroredPosition(shown) : shown;
    uint8_t display[64];
    recoveredCore::setupDisplayBoard(&drawn, display);
    // PLACE / INSERTFO: back ranks first, equal-y sprites newest first.
    if (!originalScene)
        for (int row = 0; row < 8; ++row)
            for (int col = 7; col >= 0; --col) {
                int i = row * 8 + col;
                const int source = rotated ? 63 - i : i;
                if (!display[source])
                    continue;
                if (idleFrame && idleFrame->square == i) {
                    animation.drawFrame(idleFrame->frame, idleFrame->white, perspective_x[i],
                                        perspective_y[row]);
                    continue;
                }
                int shape =
                    (viewFlat ? flat_shapes : perspective_shapes)[display[source] & 63] - 17;
                int count =
                    viewFlat ? int(std::size(flat_piece_shapes)) : int(std::size(standing_shapes));
                if (shape < 0 || shape >= count)
                    throw std::runtime_error("Invalid original shape selector");
                auto s = (viewFlat ? flat_piece_shapes : standing_shapes)[shape];
                int side = drawn.board[presentation::displayToEngine(source)].side ^ int(mirror3D);
                auto &pieces = viewFlat ? textures.flatPieces : textures.standing;
                auto &t = pieces[side * count + shape];
                drawTexture(rendererPtr, t.get(), (viewFlat ? flat_x : perspective_x)[i] - s.hx,
                            20 + (viewFlat ? flat_y : perspective_y)[row] - s.hy, s.width,
                            s.height);
            }
    if (primary && ui.editing)
        for (int side = 0; side < 2; ++side)
            for (int piece = 1; piece <= 6; ++piece) {
                recoveredCore::Position sample{};
                recoveredCore::insertPiece(&sample, piece, side, 0);
                uint8_t codes[64];
                recoveredCore::setupDisplayBoard(&sample, codes);
                int shape = flat_shapes[codes[56] & 63] - 17;
                auto g = flat_piece_shapes[shape];
                drawTexture(rendererPtr, textures.flatPieces[side * 6 + shape].get(),
                            (side == 1 ? 30 : 474) - g.hx, 20 + 30 + (piece - 1) * 40 - g.hy,
                            g.width, g.height);
            }
    if (primary && ui.editing && ui.setup.heldPiece) {
        recoveredCore::Position sample{};
        recoveredCore::insertPiece(&sample, ui.setup.heldPiece, ui.setup.heldSide, 0);
        uint8_t codes[64];
        recoveredCore::setupDisplayBoard(&sample, codes);
        int shape = flat_shapes[codes[56] & 63] - 17;
        auto g = flat_piece_shapes[shape];
        drawTexture(rendererPtr, textures.flatPieces[ui.setup.heldSide * 6 + shape].get(),
                    ui.mouseX - g.hx, ui.mouseY - g.hy, g.width, g.height);
    }
    if (ui.showCoordinates && !ui.editing)
        renderCoordinates(viewFlat, rotatedView);
}

/* Native board coordinates; no original entry point. Small white tags keep the letters
 * readable on dithered squares. The board is drawn from White's side, so the top row is
 * rank 8 and the left column the a-file. The 2D board labels the inside corners of its
 * edge squares; the 3D board puts ranks on the floor to the left and files in the
 * near corners of the first rank (the far edge is hidden behind the back-rank pieces).
 * Tags stay inside the 320-point content area. */
void Application::renderCoordinates(bool viewFlat, bool rotated) {
    const int height = chicago_available ? chicago_ascent + chicago_descent : 8;
    const int lowest = 20 + original_content_height - height - 1;
    auto tag = [&](int x, int y, char character) {
        y = std::min(y, lowest);
        const char text[2] = {character, 0};
        int width = systemTextWidth(text);
        setGrayscale(rendererPtr, 255);
        drawRectangle(rendererPtr, x - 1, y, width + 2, height);
        setGrayscale(rendererPtr, 0);
        drawSystemText(rendererPtr, x, y, text);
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

void Application::renderMenus() {
    setGrayscale(rendererPtr, 255);
    drawRectangle(rendererPtr, 0, 0, viewWidth(), 20);
    setGrayscale(rendererPtr, 0);
    drawRectangle(rendererPtr, 0, 19, viewWidth(), 1);
    // Native MenuSelect highlight adapter (original call 0x103f6).
    for (int i = 0; i < int(std::size(ui.menuX)); ++i)
        if (menuVisible(i)) {
            const int heading = menuHeadingX(i);
            if (i == ui.menu) {
                setGrayscale(rendererPtr, 0);
                drawRectangle(rendererPtr, heading, 0, ui.menuWidth[i], 19);
            }
            setGrayscale(rendererPtr, i == ui.menu ? 255 : 0);
            drawSystemText(rendererPtr, heading, chicago_available ? 1 : 6, menuResource(i).title);
        }
    renderLichessClocks();
    if (ui.menu >= 0) {
        const auto &m = menuResource(ui.menu);
        const int left = menuLeft(ui.menu);
        setGrayscale(rendererPtr, 255);
        drawRectangle(rendererPtr, left, 20, kMenuWidth, m.count * 18 + 4);
        setGrayscale(rendererPtr, 0);
        drawRectangle(rendererPtr, left, 20, kMenuWidth, m.count * 18 + 4, false);
        for (int i = 0; i < m.count; ++i) {
            bool selected = i == ui.menuItem && menuItemEnabled(ui.menu, i);
            if (selected) {
                setGrayscale(rendererPtr, 0);
                drawRectangle(rendererPtr, left + 1, 22 + i * 18, kMenuWidth - 2, 18);
            }
            setGrayscale(rendererPtr, selected ? 255 : menuItemEnabled(ui.menu, i) ? 0 : 150);
            const char *label = m.items[i].label;
            if (std::string(label) == "-") {
                drawRectangle(rendererPtr, left + 3, 34 + i * 18, kMenuWidth - 6, 1);
                continue;
            }
            if (ui.menu == 2 && i == 0)
                label = animation.soundEnabled ? "Turn Sound Off" : "Turn Sound On";
            if (ui.menu == 2 && i == 1)
                label = ui.flat ? "Switch to 3D Board" : "Switch to 2D Board";
            if (ui.menu == kLichessMenu)
                label = lichessMenuLabel(i);
            if (ui.menu == kViewMenu && i == kFullScreenItem)
                label = fullscreen() ? "Exit Full Screen" : "Enter Full Screen";
            if ((ui.menu == 2 && (i == 2 + gameState.settings.whitePlayer ||
                                  i == 5 + gameState.settings.blackPlayer)) ||
                (ui.menu == 3 && i == gameState.settings.level) ||
                (ui.menu == 6 && i == 2 && gameState.autoAnswer) ||
                (ui.menu == kViewMenu && i == kBothBoardsItem && ui.bothBoards) ||
                (ui.menu == kViewMenu && i == kRotateItem && ui.rotateFlat) ||
                (ui.menu == kViewMenu && i == kAutoRotateItem && ui.autoRotate) ||
                (ui.menu == kViewMenu && i == kRotate3DItem && ui.rotate3D) ||
                (ui.menu == kViewMenu && i == kCoordinatesItem && ui.showCoordinates) ||
                (ui.menu == kViewMenu && i == kCapturedItem && ui.showCaptured) ||
                (ui.menu == kViewMenu && i == kIdleAnimationsItem && idle.enabled()))
                drawSystemText(rendererPtr, left + 4, (chicago_available ? 22 : 26) + i * 18, "+");
            drawSystemText(rendererPtr, left + 16, (chicago_available ? 22 : 26) + i * 18, label);
            if (ui.menu == kViewMenu && i == kAnimationSpeedItem) {
                const bool opensLeft = speedMenuBounds().x < left;
                drawSystemText(rendererPtr, left + (opensLeft ? 4 : kMenuWidth - 16),
                               (chicago_available ? 22 : 26) + i * 18, opensLeft ? "<" : ">");
            }
            if (m.items[i].shortcut) {
                char key[] = {char(m.items[i].shortcut), 0};
                drawSystemText(rendererPtr, left + kMenuWidth - 16,
                               (chicago_available ? 22 : 26) + i * 18, key);
            }
        }
        if (ui.menu == kViewMenu && ui.menuItem == kAnimationSpeedItem &&
            menuItemEnabled(kViewMenu, kAnimationSpeedItem)) {
            auto bounds = speedMenuBounds();
            setGrayscale(rendererPtr, 255);
            drawRectangle(rendererPtr, bounds.x, bounds.y, bounds.w, bounds.h);
            setGrayscale(rendererPtr, 0);
            drawRectangle(rendererPtr, bounds.x, bounds.y, bounds.w, bounds.h, false);
            constexpr const char *labels[] = {"1x", "1.25x", "1.5x", "1.75x", "2x"};
            for (int i = 0; i < 5; ++i) {
                int y = bounds.y + 2 + i * 18;
                bool selected = ui.speedMenuItem == i;
                if (selected) {
                    setGrayscale(rendererPtr, 0);
                    drawRectangle(rendererPtr, bounds.x + 1, y, bounds.w - 2, 18);
                }
                setGrayscale(rendererPtr, selected ? 255 : 0);
                int textY = y + (chicago_available ? 0 : 4);
                if (animation.speed == 1 + i * 0.25)
                    drawSystemText(rendererPtr, bounds.x + 4, textY, "+");
                drawSystemText(rendererPtr, bounds.x + 16, textY, labels[i]);
            }
        }
    }
}

/* Native resource adapter; no original entry point. Resolve PICT 400..403 for
 * the PAWNSELE dialog (original file offset 0x3d1c). */
static SDL_Texture *promotionPicture(void *context, int id) {
    auto &pictures = *static_cast<std::vector<Texture> *>(context);
    return id >= 400 && id <= 403 ? pictures[id - 400].get() : nullptr;
}

void Application::renderDialogs() {
    if (!gameState.session.promotion.empty() && !animation.busy() && !gameState.session.pending) {
        require(drawResourceDialog(rendererPtr,
                                   *findResourceDialog(408, ResourceDialogKind::dialog), nullptr,
                                   promotionPicture, &textures.promote),
                "Promotion dialog");
    }
    if (lichess.lobby.open)
        renderLichessLobby();
    if (ui.textDialog.open && ui.textDialog.resourceId >= kTokenPrompt) {
        renderLichessPrompt();
    } else if (ui.textDialog.open) {
        const auto &dialog =
            *findResourceDialog(ui.textDialog.resourceId, ResourceDialogKind::dialog);
        require(drawResourceDialog(rendererPtr, dialog), "Time dialog");
        const auto &field =
            original_dialog_items[dialog.first + (ui.textDialog.resourceId == 404 ? 3 : 1)];
        int x = dialog.left + field.left + 4;
        int y = dialog.top + field.top + (chicago_available ? 1 : 4);
        setGrayscale(rendererPtr, 0);
        drawSystemText(rendererPtr, x, y, ui.textDialog.text.c_str());
        size_t first = std::min(ui.textDialog.cursor, ui.textDialog.anchor);
        size_t count = std::max(ui.textDialog.cursor, ui.textDialog.anchor) - first;
        const int prefixWidth =
            systemTextWidth(std::string_view(ui.textDialog.text).substr(0, first));
        const int textHeight = chicago_available ? chicago_ascent + chicago_descent : 8;
        if (count) {
            const int selectedWidth =
                systemTextWidth(std::string_view(ui.textDialog.text).substr(first, count));
            drawRectangle(rendererPtr, x + prefixWidth, y, selectedWidth, textHeight);
            setGrayscale(rendererPtr, 255);
            drawSystemText(rendererPtr, x + prefixWidth, y,
                           ui.textDialog.text.substr(first, count).c_str());
        } else {
            drawRectangle(rendererPtr, x + prefixWidth, y, 1, textHeight);
        }
    }
    if (ui.alertId == kGifSideAlert) {
        renderGifSidePrompt();
    } else if (ui.alertId) {
        const char *params[] = {ui.message.c_str(), "", "", ""};
        require(drawResourceDialog(rendererPtr,
                                   *findResourceDialog(ui.alertId, ResourceDialogKind::alert),
                                   params),
                "Alert dialog");
    }
}

void Application::captureScreenshot() {
    if (!options.screenshotPath.empty() && (rendered == 0 || (options.smoke && rendered >= 2))) {
        Surface s(SDL_RenderReadPixels(rendererPtr, nullptr), SDL_DestroySurface);
        require(bool(s), "Screenshot");
        auto output = rendered == 0 ? options.screenshotPath
                                    : options.screenshotPath.parent_path() /
                                          (options.screenshotPath.stem().string() + "-" +
                                           std::to_string(rendered) + ".png");
        require(SDL_SavePNG(s.get(), output.string().c_str()), "Save screenshot");
    }
}

void Application::render(bool saveScreenshot) {
    if (drawingFrame)
        return;
    drawingFrame = true;
    struct EndFrame {
        bool &drawing;
        ~EndFrame() {
            drawing = false;
        }
    } endFrame{drawingFrame};
    // GETCOMMA 0x2744 / CHANGECU 0x10cd6: System CURS4 while input is blocked,
    // CURS400 during search, CURS401 in check. Native dialogs retain the arrow.
    SDL_Cursor *cursor = SDL_GetDefaultCursor();
    if (overBoard(int(ui.mouseX), int(ui.mouseY)) && ui.menu < 0 && !ui.alertId && !ui.textDialog.open &&
        !ui.fileWaiting && !ui.editing && gameState.session.promotion.empty()) {
        if (computer.busy())
            cursor = thinkingCursor.get();
        else if (animation.busy() || gameState.session.pending || modem.busy() ||
                 playerForSide(gameState.settings, gameState.session.game.position.side) == 2)
            cursor = blockedCursor.get();
        else if (game::inCheck(&gameState.session.game))
            cursor = checkedCursor.get();
    }
    if (SDL_GetCursor() != cursor)
        require(SDL_SetCursor(cursor), "Set cursor");
    applyLayout(false);
    renderBoard();
    renderBelowBoard();
    renderMenus();
    renderDialogs();
    if (saveScreenshot)
        captureScreenshot();
    require(SDL_RenderPresent(rendererPtr), "Present");
}
