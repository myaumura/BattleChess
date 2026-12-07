#include "core/ApplicationInternal.h"
#include "drawing/HintOutline.h"

bool Application::fullscreen() const {
    return SDL_GetWindowFlags(window) & SDL_WINDOW_FULLSCREEN;
}

/* Native window adapter; no original entry point. Toggle borderless desktop full screen. */
void Application::toggleFullscreen() {
    bool on = !fullscreen();
    if (!SDL_SetWindowFullscreen(window, on)) {
        showAlert("Unable to change full screen mode.");
        return;
    }
    SDL_SyncWindow(window);
    applyLayout(!on);
}

void Application::applyLayout(bool resizeWindow) {
    boardLayout.resetFill();
    int outputWidth, outputHeight;
    require(SDL_GetRenderOutputSize(rendererPtr, &outputWidth, &outputHeight), "Output size");
    if (boardLayout.dualView()) {
        SDL_Rect usable;
        if (!resizeWindow)
            boardLayout.fitZoom(outputWidth, outputHeight, 1e9);
        else if (SDL_DisplayID display = SDL_GetDisplayForWindow(window);
                 !fullscreen() && display && SDL_GetDisplayUsableBounds(display, &usable))
            boardLayout.fitZoom(usable.w, usable.h, 2);
        else
            boardLayout.fitZoom(0, 0, 2);
    }
    if (resizeWindow && !fullscreen()) {
        SDL_Rect usable;
        SDL_DisplayID display = SDL_GetDisplayForWindow(window);
        const auto size = boardLayout.windowSize(
            display && SDL_GetDisplayUsableBounds(display, &usable) ? &usable : nullptr);
        SDL_SetWindowSize(window, size.x, size.y);
        require(SDL_GetRenderOutputSize(rendererPtr, &outputWidth, &outputHeight), "Output size");
    }
    if (outputWidth <= 0 || outputHeight <= 0)
        return;
    if (!resizeWindow)
        boardLayout.fillAvailableSpace(outputWidth, outputHeight);

    const int width = boardLayout.viewWidth(), height = boardLayout.viewHeight();
    if (width == presentedWidth && height == presentedHeight &&
        outputWidth == presentedOutputWidth && outputHeight == presentedOutputHeight)
        return;

    const auto canvas = boardLayout.canvas(outputWidth, outputHeight);
    require(SDL_SetRenderScale(rendererPtr, canvas.scale, canvas.scale) &&
                SDL_SetRenderViewport(rendererPtr, &canvas.bounds),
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

void Application::renderBoard() {
    boardRenderer.draw(boardLayout, ui.flat,
                       [this](bool flat, bool primary) { renderBoardView(flat, primary); });
}

void Application::renderBoardView(bool viewFlat, bool primary) {
    const bool rotated = viewFlat && boardLayout.rotatedFlat();
    const bool rotatedView = viewFlat ? rotated : boardLayout.rotated3D();
    if (gameState.session.selected >= 0)
        boardRenderer.drawSelection(gameState.session.selected, viewFlat, rotatedView);
    /* Original PRINTHIN (0x66d0): source-first, twenty two-tick phases;
     * destination retains the previous pen until its next scheduled draw. */
    if (gameState.hint) {
        Uint64 ticks = (SDL_GetTicks() - gameState.hintStarted) * 60 / 1000;
        const auto pens = hintOutline::pensAtTick(uint32_t(ticks));
        if (!pens.from)
            gameState.hint.reset();
        else {
            boardRenderer.drawSelection(gameState.hint->from, viewFlat, rotatedView, pens.from);
            if (pens.to)
                boardRenderer.drawSelection(gameState.hint->to, viewFlat, rotatedView, pens.to);
        }
    }

    animation.mirror3D = boardLayout.rotated3D();
    const bool originalScene = primary && (animation.busy() || gameState.session.promotionWalk ||
                                           gameState.session.mateAnimationDone ||
                                           animation.displays(gameState.session.game.position,
                                                              viewFlat));
    // Replace the resting bishop at its current depth, including in the cached move scene.
    const auto idleFrame = primary && !viewFlat && !rotatedView && !ui.editing && !animation.busy()
                               ? idle.current()
                               : std::nullopt;
    if (originalScene) {
        animation.mirrorFlat = rotated;
        figureRenderer.drawAnimated(idleFrame);
    } else {
        const auto &shown = ui.editing ? ui.setup.position
                            : primary  ? gameState.session.game.position
                                       : flatViewPosition();
        figureRenderer.drawPosition(shown, viewFlat, rotatedView, idleFrame);
    }
    if (primary && ui.editing)
        figureRenderer.drawSetup(ui.setup, {ui.mouseX, ui.mouseY});
    if (ui.showCoordinates && !ui.editing)
        boardRenderer.drawCoordinates(viewFlat, rotatedView);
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
    if (boardLayout.overBoard(int(ui.mouseX), int(ui.mouseY)) && !menuBar.isOpen() && !ui.alertId &&
        !ui.textDialog.open && !ui.fileWaiting && !ui.editing &&
        gameState.session.promotion.empty()) {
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
