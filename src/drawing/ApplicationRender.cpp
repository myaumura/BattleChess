#include "core/ApplicationInternal.h"
#include "drawing/HintOutline.h"
#include "Presentation.h"
#include "ui/components/MacBitmapFont.h"
#include <string>

void Application::toggleFullscreen() {
    bool on = !window.fullscreen();
    if (!window.setFullscreen(on)) {
        showAlert("Unable to change full screen mode.");
        return;
    }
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
        else if (!window.fullscreen() && window.usableDisplayBounds(usable))
            boardLayout.fitZoom(usable.w, usable.h, 2);
        else
            boardLayout.fitZoom(0, 0, 2);
    }
    if (resizeWindow && !window.fullscreen()) {
        SDL_Rect usable;
        const auto size = boardLayout.windowSize(
            window.usableDisplayBounds(usable) ? &usable : nullptr);
        window.resize(size.x, size.y);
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
    std::optional<BoardRenderer::PerspectiveContent> perspective;
    const auto &session = gameState.session;
    BoardRenderer::MoveMarkers moveMarkers{};
    if (ui.showLegalMoves && session.selected >= 0 && !session.endingAnnounced && !ui.editing) {
        game::BCMove moves[game::kMoveCapacity];
        const size_t count = game::legalMoves(&session.game, moves);
        for (size_t i = 0; i < count; ++i) {
            const auto &move = moves[i];
            if (move.from == session.selected) {
                const bool capture = move.captured || move.isEnPassant();
                const int square = presentation::engineToDisplay(move.to);
                moveMarkers[square] = capture ? BoardRenderer::MoveMarker::capture
                                              : BoardRenderer::MoveMarker::quiet;
            }
        }
    }
    const bool animatedScene =
        animation.busy() || session.promotionWalk || session.mateAnimationDone;
    if (!ui.flat && !ui.editing && !gameState.hint && !idle.current() &&
        (animatedScene ? !animation.scene.flat : !session.pending)) {
        auto &content = perspective.emplace();
        if (animatedScene)
            content.moving = animation.perspectiveFrame();
        else
            recoveredCore::setupDisplayBoard(&session.game.position, content.pieces.data());
        content.sceneRevision = animation.sceneRevision();
        content.selected = session.selected;
        content.moveMarkers = moveMarkers;
        content.rotated = boardLayout.rotated3D();
        content.coordinates = ui.showCoordinates;
    }
    boardRenderer.draw(boardLayout, ui.flat, perspective, [&](bool flat, bool primary) {
        renderBoardView(flat, primary, moveMarkers);
    });
}

void Application::renderBoardView(bool viewFlat, bool primary,
                                  const BoardRenderer::MoveMarkers &moveMarkers) {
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
    if (ui.showLegalMoves)
        boardRenderer.drawMoveMarkers(moveMarkers, viewFlat, rotatedView);
    if (ui.showCoordinates && !ui.editing)
        boardRenderer.drawCoordinates(viewFlat, rotatedView);
}

void Application::captureScreenshot() {
    if (!options.screenshotPath.empty() && (rendered == 0 || (options.smoke && rendered >= 2))) {
        Surface s(SDL_RenderReadPixels(rendererPtr, nullptr), SDL_DestroySurface);
        require(bool(s), "Screenshot");
        auto output = options.screenshotPath;
        if (rendered != 0) {
            output.replace_extension();
            output += "-" + std::to_string(rendered) + ".png";
        }
        require(SDL_SavePNG(s.get(), output.u8string().c_str()), "Save screenshot");
    }
}

void Application::renderFps() {
    if (!fps)
        return;
    const std::string label = fps->rate >= 0 ? std::to_string(fps->rate) + " FPS" : "-- FPS";
    const int height = chicago_available ? chicago_ascent + chicago_descent : 8;
    setGrayscale(rendererPtr, 255);
    drawRectangle(rendererPtr, 4, 24, systemTextWidth(label) + 8, height + 4);
    setGrayscale(rendererPtr, 0);
    drawSystemText(rendererPtr, 8, 26, label.c_str());
}

void Application::recordPresentedFrame(Uint64 now) {
    ++fps->presents;
    const Uint64 elapsed = now - fps->startedAt;
    if (elapsed >= 500) {
        fps->rate = int((1000ULL * fps->presents + elapsed / 2) / elapsed);
        fps->presents = 0;
        fps->startedAt = now;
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
    renderFps();
    renderMenus();
    renderDialogs();
    if (saveScreenshot)
        captureScreenshot();
    require(SDL_RenderPresent(rendererPtr), "Present");
    if (fps)
        recordPresentedFrame(SDL_GetTicks());
}
