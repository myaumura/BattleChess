#include "core/ApplicationInternal.h"
#include "util/PGNImport.h"
#include <algorithm>
#include <array>
#include <cstring>
#include <stdexcept>
#include <utility>

class Application::BoardChecks {
  public:
    explicit BoardChecks(Application &app) : app(app) {}
    void run();

  private:
    Application &app;
    [[noreturn]] static void fail(const std::string &what) {
        throw std::runtime_error("Board aids: " + what);
    }

    void checkBoardInteraction();
    void checkBothBoards();
    void checkResizeRedraw(int dualWidth, int dualHeight);
    void checkLegalMoveMarkers();
    void checkMoveAcrossBoards();
    void checkAnimatedPerspectivePixels();
    void checkSetupRestoresBothBoards();
    void checkMovePanel();
    void loadPanelGame(const std::string &text);
    void checkPanelScrolling();
    void checkPanelNotation();
    static bool showsPly(const std::vector<MoveList::Token> &tokens, int ply);
    void clickPanelMove(int ply);
    void checkPanelHistory();
    void checkPanelFullscreen();
    void checkBoardAids();
    void loadBoardAidsGame(const std::string &text);
    void saveBoardAidsFrame(const char *name);
    void checkCapturedPieces();
    void checkBoardAidToggles();
    void captureReadmeFrames();
    void checkManualRotation();
    void captureRotatedMove();
    void checkPerspectiveRotation();
    void checkAutomaticRotation();
    void checkDualCapturedStrip();
    void checkWideDualLayout();
    void checkZoomedDualLayout();
    void checkZoomedPerspectiveHitTests();
    void checkPerspectiveCache();
};

void Application::BoardChecks::run() {
    checkBoardInteraction();
    checkBothBoards();
    checkMovePanel();
    checkBoardAids();
}

void Application::BoardChecks::checkBoardInteraction() {
    // Exercise the actual click path in both projections.
    for (bool mode : {false, true}) {
        app.animation.cancel();
        app.ui.flat = mode;
        app.gameState.session = GameSession();
        const int *xs = app.ui.flat ? flat_hit_x : perspective_hit_x;
        const int *ys = app.ui.flat ? flat_hit_y : perspective_hit_y;
        for (int d : {52, 36}) {
            int row = d / 8, col = d % 8;
            app.handlePointerPress((xs[row * 9 + col] + xs[row * 9 + col + 1]) / 2,
                                   20 + (ys[row] + ys[row + 1]) / 2);
        }
        app.syncAnimation();
        app.animation.finishImmediately();
        if (app.gameState.session.game.position.board[0x34].piece != 6 ||
            app.gameState.session.game.position.side != 1)
            throw std::runtime_error("Click-path e4 failed");
        app.performMenuAction(1, 1);
        if (app.gameState.session.game.position.board[0x14].piece != 6)
            throw std::runtime_error("Take Back failed");
        app.performMenuAction(1, 2);
        if (app.gameState.session.game.position.board[0x34].piece != 6)
            throw std::runtime_error("Replay failed");
    }
}

void Application::BoardChecks::checkBothBoards() {
    app.animation.cancel();
    app.ui.flat = true;
    app.gameState.session = GameSession();
    const int heading = MenuBar::headingX(kViewMenu);
    app.handlePointerPress(heading, 6);
    app.handlePointerRelease(heading, 6);
    const int bothBoardsX = MenuBar::popupLeft(kViewMenu, app.boardLayout.viewWidth()) + 20;
    const int bothBoardsY = 26 + kBothBoardsItem * 18;
    app.handlePointerPress(bothBoardsX, bothBoardsY);
    app.handlePointerRelease(bothBoardsX, bothBoardsY);
    const int dualWidth =
        app.boardLayout.dualCanvasWidth(app.boardLayout.zoom()) + app.boardLayout.extraWidth();
    const int dualHeight =
        app.boardLayout.dualCanvasHeight(app.boardLayout.zoom()) + app.boardLayout.extraHeight();
    if (!app.ui.bothBoards || app.ui.flat || !app.boardLayout.dualView() ||
        app.boardLayout.viewWidth() != dualWidth || app.presentedWidth != dualWidth ||
        app.boardLayout.zoom() < 1 || app.boardLayout.zoom() > BoardLayout::kMaxBoardZoom ||
        app.boardLayout.viewHeight() != dualHeight || app.presentedHeight != dualHeight)
        throw std::runtime_error("Both-boards layout failed");
    checkResizeRedraw(dualWidth, dualHeight);
    checkMoveAcrossBoards();
    checkLegalMoveMarkers();
    checkSetupRestoresBothBoards();
}

void Application::BoardChecks::checkResizeRedraw(int dualWidth, int dualHeight) {
    require(app.window.resize(dualWidth + 120, dualHeight + 300) && app.window.sync(),
            "Resize dual-view window");
    SDL_Event expose{};
    expose.type = SDL_EVENT_WINDOW_EXPOSED;
    expose.window.windowID = app.window.id();
    expose.window.data1 = 1;
    require(SDL_PushEvent(&expose), "Send live-resize expose event");
    int outputWidth, outputHeight;
    require(SDL_GetRenderOutputSize(app.rendererPtr, &outputWidth, &outputHeight), "Resize output");
    if (app.presentedOutputWidth != outputWidth || app.presentedOutputHeight != outputHeight)
        throw std::runtime_error("Live resize did not redraw before returning to the event loop");

    app.renderBoard();
    float windowX, windowY;
    require(SDL_RenderCoordinatesToWindow(app.rendererPtr, 0, 0, &windowX, &windowY),
            "Convert dual-view origin");
    if (windowX != 0 || windowY != 0)
        throw std::runtime_error("Both-boards menu bar is not at the top of the window");
    SDL_Rect viewport;
    require(SDL_GetRenderViewport(app.rendererPtr, &viewport) &&
                SDL_SetRenderViewport(app.rendererPtr, nullptr),
            "Read resized window margin");
    const SDL_Rect corner{0, outputHeight - 1, 1, 1};
    Surface margin(SDL_RenderReadPixels(app.rendererPtr, &corner), SDL_DestroySurface);
    require(SDL_SetRenderViewport(app.rendererPtr, &viewport), "Restore resized viewport");
    Uint8 red = 0, green = 0, blue = 0;
    require(bool(margin) && SDL_ReadSurfacePixel(margin.get(), 0, 0, &red, &green, &blue, nullptr),
            "Read margin pixel");
    if (red != 255 || green != 255 || blue != 255)
        throw std::runtime_error("Resized window has a black margin");
}

void Application::BoardChecks::checkLegalMoveMarkers() {
    auto point = [&](bool flat, int square, int offset = 0) {
        const bool rotated = flat ? app.boardLayout.rotatedFlat() : app.boardLayout.rotated3D();
        const int display = rotated ? 63 - square : square;
        const int row = display / 8, col = display % 8;
        const int *xs = flat ? flat_hit_x : perspective_hit_x;
        const int *ys = flat ? flat_hit_y : perspective_hit_y;
        const int zoom = flat ? 1 : app.boardLayout.zoom();
        const int left = flat ? app.boardLayout.flatViewOrigin() - BoardLayout::kFlatViewLeft : 0;
        const int centerX = (xs[row * 9 + col] + xs[row * 9 + col + 1] +
                             xs[(row + 1) * 9 + col] + xs[(row + 1) * 9 + col + 1]) / 4;
        return SDL_Point{left + zoom * (centerX + offset),
                         20 + zoom * ((ys[row] + ys[row + 1]) / 2)};
    };
    auto select = [&](int square) {
        const auto p = point(false, square);
        app.handlePointerPress(p.x, p.y);
    };
    auto readBoard = [&]() {
        app.renderBoard();
        Surface pixels(SDL_RenderReadPixels(app.rendererPtr, nullptr), SDL_DestroySurface);
        require(bool(pixels), "Read legal move markers");
        return pixels;
    };
    loadBoardAidsGame("1. e4 a6 2. e5 d5 *");
    auto reference = readBoard();
    auto check = [&](int quiet, int capture, int illegal) {
        const auto pixels = readBoard();
        float sx, sy;
        require(SDL_GetRenderScale(app.rendererPtr, &sx, &sy), "Read board scale");
        auto pixel = [&](SDL_Surface *surface, bool flat, int square, int offset) {
            const auto p = point(flat, square, offset);
            std::array<Uint8, 3> rgb;
            require(SDL_ReadSurfacePixel(surface, int(p.x * sx), int(p.y * sy),
                                         &rgb[0], &rgb[1], &rgb[2], nullptr),
                    "Read legal move marker pixel");
            return rgb;
        };
        constexpr std::array<Uint8, 3> black{0, 0, 0}, white{255, 255, 255};
        for (bool flat : {false, true}) {
            auto color = [&](int square, int offset) {
                return pixel(pixels.get(), flat, square, offset);
            };
            auto pixelChanged = [&](int square, int offset) {
                return color(square, offset) != pixel(reference.get(), flat, square, offset);
            };
            auto changed = [&](int square) {
                for (int offset = -8; offset <= 8; ++offset)
                    if (pixelChanged(square, offset))
                        return true;
                return false;
            };
            if (quiet >= 0 && (!changed(quiet) || color(quiet, 0) != black ||
                               color(quiet, 5) != white))
                fail("legal move is missing its monochrome dot");
            if (capture >= 0 && (!changed(capture) || pixelChanged(capture, 0) ||
                                 color(capture, 6) != black || color(capture, 8) != white))
                fail("legal capture is missing its monochrome ring");
            if (changed(illegal))
                fail("a stale or illegal destination is marked");
        }
    };

    const int viewHeading = MenuBar::headingX(kViewMenu);
    const int legalMovesX = MenuBar::popupLeft(kViewMenu, app.boardLayout.viewWidth()) + 20;
    const int legalMovesY = 26 + kLegalMovesItem * 18;
    auto toggle = [&](bool enabled) {
        app.handlePointerPress(viewHeading, 6);
        app.handlePointerRelease(viewHeading, 6);
        app.handlePointerPress(legalMovesX, legalMovesY);
        app.handlePointerRelease(legalMovesX, legalMovesY);
        if (app.menuChecked(kViewMenu, kLegalMovesItem) != enabled)
            fail("Show Legal Moves menu checkmark");
    };

    select(28); // e5: e6 is quiet, d6 is en passant, and e7 is illegal.
    check(-1, -1, 20); // The move aid starts disabled, even with a piece selected.
    toggle(true);
    check(20, 19, 12);
    toggle(false);
    check(-1, -1, 20);
    check(-1, -1, 19);
    toggle(true);
    check(20, 19, 12);
    select(51); // Switch to d2 and clear e5's indicators.
    check(43, -1, 20);
    SDL_Event escape{};
    escape.type = SDL_EVENT_KEY_DOWN;
    escape.key.key = SDLK_ESCAPE;
    app.handleEvent(escape);
    check(-1, -1, 43);

    app.performMenuAction(kViewMenu, kRotateItem);
    app.performMenuAction(kViewMenu, kRotate3DItem);
    reference = readBoard();
    select(28);
    check(20, 19, 12);
    app.performMenuAction(kViewMenu, kRotateItem);
    app.performMenuAction(kViewMenu, kRotate3DItem);

    loadBoardAidsGame("[FEN \"k3r3/8/8/8/8/8/4R3/4K3 w - - 0 1\"]\n\n*");
    reference = readBoard();
    select(52); // The pinned rook can play e3 or capture on e8, but cannot play f2.
    check(44, 4, 53);
    toggle(false);
    app.resetGame();
}

void Application::BoardChecks::checkMoveAcrossBoards() {
    // Select e2 on the perspective board (left) and choose e4 on the flat board (right).
    // The perspective board may be zoomed; its squares scale with it.
    auto centre = [&](bool viewFlat, int display, int offset) {
        const int *xs = viewFlat ? flat_hit_x : perspective_hit_x;
        const int *ys = viewFlat ? flat_hit_y : perspective_hit_y;
        const int zoom = viewFlat ? 1 : app.boardLayout.zoom();
        int row = display / 8, col = display % 8;
        return std::pair<int, int>{offset + zoom * (xs[row * 9 + col] + xs[row * 9 + col + 1]) / 2,
                                   20 + zoom * (ys[row] + ys[row + 1]) / 2};
    };
    auto [fromX, fromY] = centre(false, 52, 0);
    auto [toX, toY] =
        centre(true, 36, app.boardLayout.flatViewOrigin() - BoardLayout::kFlatViewLeft);
    if (app.boardLayout.boardSquareAt(fromX, fromY) != 52 ||
        app.boardLayout.boardSquareAt(toX, toY) != 36)
        throw std::runtime_error("Both-boards hit test failed");
    app.handlePointerPress(fromX, fromY);
    app.handlePointerPress(toX, toY);
    if (app.gameState.session.game.position.board[0x34].piece != 6)
        throw std::runtime_error("Both-boards move failed");
    app.syncAnimation();
    const recoveredCore::Position &during = app.flatViewPosition();
    if (!app.animation.busy() || during.board[0x14].piece != 6 || during.board[0x34].piece)
        throw std::runtime_error("Flat view advanced before the animation finished");
    checkAnimatedPerspectivePixels();
    app.animation.finishImmediately();
    const recoveredCore::Position &after = app.flatViewPosition();
    if (after.board[0x14].piece || after.board[0x34].piece != 6)
        throw std::runtime_error("Flat view did not follow the finished move");
    app.renderBoard();
}

void Application::BoardChecks::checkAnimatedPerspectivePixels() {
    auto read = [&] {
        Surface pixels(SDL_RenderReadPixels(app.rendererPtr, nullptr), SDL_DestroySurface);
        require(bool(pixels), "Read animated board");
        Surface rgba(SDL_ConvertSurface(pixels.get(), SDL_PIXELFORMAT_RGBA32), SDL_DestroySurface);
        require(bool(rgba), "Convert animated board pixels");
        return rgba;
    };
    app.renderBoard();
    for (int step = 0; step < 3; ++step) {
        app.animation.tick(app.animation.scene.previousTicks + 6);
        app.renderBoard();
    }
    const auto partial = read();
    app.boardRenderer.resetPerspectiveTarget();
    app.renderBoard();
    const auto full = read();
    if (partial->w != full->w || partial->h != full->h)
        fail("animated board dimensions changed after repainting");
    for (int y = 0; y < full->h; ++y) {
        const auto *updated = static_cast<const uint8_t *>(partial->pixels) + y * partial->pitch;
        const auto *reference = static_cast<const uint8_t *>(full->pixels) + y * full->pitch;
        if (std::memcmp(updated, reference, size_t(full->w) * 4) != 0)
            fail("partial repaint changed animated board pixels");
    }
}

void Application::BoardChecks::checkSetupRestoresBothBoards() {
    app.performMenuAction(0, 4);
    if (!app.ui.editing || app.boardLayout.dualView() || !app.ui.flat ||
        app.boardLayout.viewWidth() != app.logicalWidth)
        throw std::runtime_error("Board setup did not use the single flat view");
    app.performMenuAction(5, 2);
    if (app.ui.editing || !app.boardLayout.dualView() || app.ui.flat)
        throw std::runtime_error("Both-boards view not restored after setup");
    app.performMenuAction(kViewMenu, kBothBoardsItem);
    app.applyLayout(false);
    if (app.ui.bothBoards || !app.ui.flat || app.boardLayout.viewWidth() != app.logicalWidth ||
        app.presentedWidth != app.logicalWidth ||
        app.presentedHeight !=
            20 + original_content_height + (app.ui.showCaptured ? BoardLayout::kCapturedHeight : 0))
        throw std::runtime_error("Both-boards view did not restore the single board");
    // Leave the flat single view and a fresh game, as the following checks expect.
    app.animation.cancel();
    app.gameState.session = GameSession();
}

void Application::BoardChecks::checkMovePanel() {
    checkPanelScrolling();
    checkPanelNotation();
    checkPanelHistory();
    checkPanelFullscreen();

    app.setBothBoards(false);
    app.applyLayout(false);
    app.animation.cancel();
    app.gameState.session = GameSession();
}

void Application::BoardChecks::loadPanelGame(const std::string &text) {
    PgnImport imported = importPgn(text);
    if (!imported.error.empty())
        throw std::runtime_error("Panel check PGN: " + imported.error);
    app.resetGame();
    app.gameState.session.game = imported.start;
    for (const game::BCMove &move : imported.moves)
        if (!app.gameState.session.apply(move, false))
            throw std::runtime_error("Panel check move rejected");
}

void Application::BoardChecks::checkPanelScrolling() {
    // A game too long for the panel scrolls to keep the latest move in view.
    std::string shuffle;
    for (int i = 0; i < 30; ++i)
        shuffle += "Nf3 Nf6 Ng1 Ng8 ";
    loadPanelGame(shuffle + "*");
    app.setBothBoards(true);
    app.applyLayout(false);
    const auto tokens =
        app.moveList.tokens(app.gameState.session, app.boardLayout.panelGeometry().moveArea());
    if (app.moveList.moves(app.gameState.session).size() != 120 || !showsPly(tokens, 119) ||
        showsPly(tokens, 0))
        throw std::runtime_error("Panel did not scroll to the latest move");
}

void Application::BoardChecks::checkPanelNotation() {
    // A realistic game that fits: numbering, castling and captures in SAN.
    loadPanelGame(
        "1. e4 e5 2. Nf3 Nc6 3. Bb5 a6 4. Ba4 Nf6 5. O-O Be7 6. Re1 b5 7. Bb3 d6 8. c3 O-O "
        "9. h3 Nb8 10. d4 Nbd7 11. c4 c6 12. cxb5 axb5 13. Nc3 Bb7 14. Bg5 b4 15. Nb1 h6 "
        "16. Bh4 c5 17. dxe5 Nxe4 18. Bxe7 Qxe7 19. exd6 Qf6 20. Nbd2 Nxd6 *");
    const auto &moves = app.moveList.moves(app.gameState.session);
    const auto tokens =
        app.moveList.tokens(app.gameState.session, app.boardLayout.panelGeometry().moveArea());
    if (moves.size() != 40 || moves.front() != "e4" || moves[8] != "O-O" ||
        moves.back() != "Nxd6" || !showsPly(tokens, 0) || !showsPly(tokens, 39) ||
        tokens.front().text != "1.")
        throw std::runtime_error("Panel move list is wrong");
    app.render();
    if (!app.options.screenshotPath.empty()) {
        Surface image(SDL_RenderReadPixels(app.rendererPtr, nullptr), SDL_DestroySurface);
        require(bool(image), "Panel screenshot");
        auto path = app.options.screenshotPath.parent_path() / "both-boards-panel.png";
        require(SDL_SavePNG(image.get(), path.u8string().c_str()), "Panel screenshot save");
    }
}

bool Application::BoardChecks::showsPly(const std::vector<MoveList::Token> &tokens, int ply) {
    return std::any_of(tokens.begin(), tokens.end(),
                       [ply](const MoveList::Token &token) { return token.ply == ply; });
}

void Application::BoardChecks::clickPanelMove(int ply) {
    for (const auto &token :
         app.moveList.tokens(app.gameState.session, app.boardLayout.panelGeometry().moveArea()))
        if (token.ply == ply) {
            int y = app.boardLayout.panelGeometry().movesTop + token.row * 18 + 4;
            app.handlePointerPress(token.x + 1, y);
            app.handlePointerRelease(token.x + 1, y);
            return;
        }
    throw std::runtime_error("Panel move not shown");
}

void Application::BoardChecks::checkPanelHistory() {
    // Clicking a move jumps there through the ordinary history, and back again.
    clickPanelMove(9); // 5... Be7
    if (app.gameState.session.past.size() != 10 || app.gameState.session.future.size() != 30 ||
        app.moveList.moves(app.gameState.session).size() != 40)
        throw std::runtime_error("Panel click did not take back");
    clickPanelMove(39);
    if (app.gameState.session.past.size() != 40 || !app.gameState.session.future.empty())
        throw std::runtime_error("Panel click did not replay");
    // Number labels are not moves.
    auto number =
        app.moveList.tokens(app.gameState.session, app.boardLayout.panelGeometry().moveArea())
            .front();
    app.handlePointerPress(number.x + 1, app.boardLayout.panelGeometry().movesTop + 4);
    if (app.gameState.session.past.size() != 40)
        throw std::runtime_error("Panel number label changed the game");
}

void Application::BoardChecks::checkPanelFullscreen() {
    // Full screen toggles from View and keeps the layout consistent.
    bool wasFullscreen = app.window.fullscreen();
    app.performMenuAction(kViewMenu, kFullScreenItem);
    app.performMenuAction(kViewMenu, kFullScreenItem);
    app.applyLayout(false);
    if (app.window.fullscreen() != wasFullscreen || app.ui.alertId ||
        app.presentedHeight != app.boardLayout.viewHeight())
        throw std::runtime_error("Full screen toggle failed");
}

void Application::BoardChecks::checkBoardAids() {
    const bool savedFlat = app.ui.flat;
    if (!app.ui.showCoordinates || !app.ui.showCaptured)
        fail("aids should be on by default");

    checkCapturedPieces();
    checkBoardAidToggles();
    captureReadmeFrames();
    checkManualRotation();
    checkAutomaticRotation();
    checkDualCapturedStrip();
    checkWideDualLayout();
    checkZoomedDualLayout();

    app.applyLayout(true);
    app.window.sync();
    app.applyLayout(false);
    app.setBothBoards(false);
    app.applyLayout(false);
    app.ui.flat = savedFlat;
    app.animation.cancel();
    app.gameState.session = GameSession();
}

void Application::BoardChecks::loadBoardAidsGame(const std::string &text) {
    PgnImport game = importPgn(text);
    if (!game.error.empty())
        fail("PGN " + game.error);
    app.resetGame();
    app.gameState.session.game = game.start;
    for (const game::BCMove &move : game.moves)
        if (!app.gameState.session.apply(move, false))
            fail("move rejected");
}

void Application::BoardChecks::saveBoardAidsFrame(const char *name) {
    app.applyLayout(false);
    app.render();
    if (app.options.screenshotPath.empty())
        return;
    Surface image(SDL_RenderReadPixels(app.rendererPtr, nullptr), SDL_DestroySurface);
    require(bool(image), "Board aids screenshot");
    auto path = app.options.screenshotPath.parent_path() / name;
    require(SDL_SavePNG(image.get(), path.u8string().c_str()), "Board aids screenshot save");
}

void Application::BoardChecks::checkCapturedPieces() {
    // A pawn exchange, a queen trade and an additional White pawn lost on d2.
    loadBoardAidsGame("1. e4 d5 2. exd5 Qxd5 3. Nc3 Qxd2+ 4. Qxd2 Nf6 5. Qd8+ Kxd8 *");
    auto captured = app.capturedPieces();
    if (captured[0] != std::vector<uint8_t>{2, 6, 6} || captured[1] != std::vector<uint8_t>{2, 6})
        fail("captured lists");
    app.ui.flat = false;
    saveBoardAidsFrame("board-aids-3d.png");
    app.ui.flat = true;
    saveBoardAidsFrame("board-aids-2d.png");

    // En passant counts; promotion does not.
    loadBoardAidsGame("1. e4 a6 2. e5 d5 3. exd6 *");
    captured = app.capturedPieces();
    if (!captured[0].empty() || captured[1] != std::vector<uint8_t>{6})
        fail("en passant capture");
    loadBoardAidsGame("[FEN \"k7/7P/8/8/8/8/8/K7 w - - 0 1\"]\n\n1. h8=Q *");
    captured = app.capturedPieces();
    if (!captured[0].empty() || !captured[1].empty())
        fail("promotion counted as a capture");
}

void Application::BoardChecks::checkBoardAidToggles() {
    // Toggles: the strip changes the single view's height; coordinates only drawing.
    const int withStrip = app.boardLayout.viewHeight();
    app.performMenuAction(kViewMenu, kCapturedItem);
    app.applyLayout(false);
    if (app.ui.showCaptured ||
        app.boardLayout.viewHeight() != withStrip - BoardLayout::kCapturedHeight ||
        app.presentedHeight != app.boardLayout.viewHeight())
        fail("captured strip toggle");
    app.performMenuAction(kViewMenu, kCapturedItem);
    app.performMenuAction(kViewMenu, kCoordinatesItem);
    if (app.ui.showCoordinates)
        fail("coordinates toggle");
    app.render();
    app.performMenuAction(kViewMenu, kCoordinatesItem);
    if (!app.ui.showCaptured || !app.ui.showCoordinates ||
        app.boardLayout.viewHeight() != withStrip)
        fail("aids restored");
}

void Application::BoardChecks::captureReadmeFrames() {
    // README screenshots: opening position in both views, and a pawn combat mid-fight.
    if (!app.options.screenshotPath.empty()) {
        app.resetGame();
        app.ui.flat = false;
        saveBoardAidsFrame("readme-perspective.png");
        app.performMenuAction(kViewMenu, kCapturedItem);
        app.performMenuAction(kViewMenu, kCoordinatesItem);
        saveBoardAidsFrame("original-comparison.png");
        app.performMenuAction(kViewMenu, kCoordinatesItem);
        app.performMenuAction(kViewMenu, kCapturedItem);
        app.ui.flat = true;
        saveBoardAidsFrame("readme-flat.png");
        app.ui.flat = false;
        loadBoardAidsGame("1. e4 d5 *");
        const PgnImport fight = importPgn("1. e4 d5 2. exd5 *");
        if (!fight.error.empty() || fight.moves.size() != 3)
            fail("combat move");
        const auto capture = fight.moves.back();
        recoveredCore::Position before = app.gameState.session.game.position;
        app.gameState.session.apply(capture, false);
        unsigned steps = 0;
        app.animation.begin(before, capture, false);
        while (app.animation.busy() && steps < 20000) {
            app.animation.tick(app.animation.scene.previousTicks + 6);
            ++steps;
        }
        for (int percent : {45, 60, 75}) {
            app.animation.cancel();
            app.animation.begin(before, capture, false);
            for (unsigned step = 0; step < steps * unsigned(percent) / 100; ++step)
                app.animation.tick(app.animation.scene.previousTicks + 6);
            std::string name = "readme-combat-" + std::to_string(percent) + ".png";
            saveBoardAidsFrame(name.c_str());
        }
        app.animation.cancel();
    }
}

void Application::BoardChecks::checkManualRotation() {
    // Rotated 2D board: Black's side at the bottom, for over-the-board play.
    for (int k = 0; k < 8; ++k)
        if (AnimationRenderer::mirrorFlatAxis(flat_x[k], false) != flat_x[7 - k] ||
            AnimationRenderer::mirrorFlatAxis(flat_y[k], true) != flat_y[7 - k])
            fail("flat mirror anchors");
    app.resetGame();
    app.ui.flat = true;
    auto centre = [](int screenSquare) {
        int row = screenSquare / 8, col = screenSquare % 8;
        return std::pair<int, int>{(flat_hit_x[row * 9 + col] + flat_hit_x[row * 9 + col + 1]) / 2,
                                   20 + (flat_hit_y[row] + flat_hit_y[row + 1]) / 2};
    };
    auto [topLeftX, topLeftY] = centre(0);
    if (app.boardLayout.boardSquareAt(topLeftX, topLeftY) != 0)
        fail("unrotated top-left is a8");
    app.performMenuAction(kViewMenu, kRotateItem);
    if (!app.ui.rotateFlat || app.boardLayout.boardSquareAt(topLeftX, topLeftY) != 63)
        fail("rotated top-left is h1");
    // e2 (display 52) now sits at screen square 11.
    auto [e2X, e2Y] = centre(63 - 52);
    app.handlePointerPress(e2X, e2Y);
    app.handlePointerRelease(e2X, e2Y);
    if (app.gameState.session.selected != 0x14)
        fail("click on the rotated board");
    saveBoardAidsFrame("board-rotated.png");
    app.gameState.session.selected = -1;
    captureRotatedMove();
    checkPerspectiveRotation();
    app.performMenuAction(kViewMenu, kRotateItem);
    if (app.ui.rotateFlat || app.boardLayout.boardSquareAt(topLeftX, topLeftY) != 0)
        fail("rotation off");
}

void Application::BoardChecks::captureRotatedMove() {
    // A move animating on the rotated board, caught halfway.
    game::BCMove moves[game::kMoveCapacity];
    size_t count = game::legalMoves(&app.gameState.session.game, moves);
    game::BCMove knight{};
    for (size_t i = 0; i < count; ++i)
        if (moves[i].from == 0x06 && moves[i].to == 0x25)
            knight = moves[i];
    recoveredCore::Position before = app.gameState.session.game.position;
    app.gameState.session.apply(knight, false);
    app.animation.begin(before, knight, true);
    for (int step = 0; step < 6; ++step)
        app.animation.tick(app.animation.scene.previousTicks + 6);
    saveBoardAidsFrame("board-rotated-move.png");
    app.animation.cancel();
}

void Application::BoardChecks::checkPerspectiveRotation() {
    // Rotate 3D Board Too: the 3D board follows the same orientation, and only then.
    app.ui.flat = false;
    auto centre3D = [](int screenSquare) {
        int row = screenSquare / 8, col = screenSquare % 8;
        return std::pair<int, int>{
            (perspective_hit_x[row * 9 + col] + perspective_hit_x[row * 9 + col + 1] +
             perspective_hit_x[(row + 1) * 9 + col] + perspective_hit_x[(row + 1) * 9 + col + 1]) /
                4,
            20 + (perspective_hit_y[row] + perspective_hit_y[row + 1]) / 2};
    };
    auto [x3, y3] = centre3D(0);
    const bool startRotate3D = app.ui.rotate3D;
    app.ui.rotate3D = false;
    if (app.boardLayout.boardSquareAt(x3, y3) != 0)
        fail("3D board stays White's side with 3D rotation off");
    app.performMenuAction(kViewMenu, kRotate3DItem);
    if (!app.ui.rotate3D || !app.boardLayout.rotated3D() ||
        app.boardLayout.boardSquareAt(x3, y3) != 63)
        fail("rotated 3D top-left is h1");
    saveBoardAidsFrame("board-rotated-3d.png");
    app.performMenuAction(kViewMenu, kRotateItem);
    if (app.boardLayout.rotated3D() || app.boardLayout.boardSquareAt(x3, y3) != 0)
        fail("3D board follows Rotate Board");
    app.performMenuAction(kViewMenu, kRotateItem);
    app.performMenuAction(kViewMenu, kRotate3DItem);
    if (app.ui.rotate3D || app.boardLayout.boardSquareAt(x3, y3) != 0)
        fail("Rotate 3D Board Too off");
    app.ui.rotate3D = startRotate3D;
    app.ui.flat = true;
}

void Application::BoardChecks::checkAutomaticRotation() {
    // Rotate for Player to Move: two humans see their own side, turn by turn.
    const saveGame::BCSaveSettings savedPlayers = app.gameState.settings;
    app.gameState.settings.whitePlayer = app.gameState.settings.blackPlayer = 0;
    app.resetGame();
    app.performMenuAction(kViewMenu, kAutoRotateItem);
    if (!app.ui.autoRotate || app.menuItemEnabled(kViewMenu, kRotateItem))
        fail("auto-rotate on, manual rotation disabled");
    app.updateAutoRotate();
    if (app.ui.rotateFlat)
        fail("White to move faces White");
    {
        game::BCMove moves[game::kMoveCapacity];
        game::legalMoves(&app.gameState.session.game, moves);
        app.gameState.session.apply(moves[0], true); // Animation pending: no turn yet.
        app.updateAutoRotate();
        if (app.ui.rotateFlat)
            fail("board turned during the move");
        app.gameState.session.pending.reset();
        app.updateAutoRotate();
        if (!app.ui.rotateFlat)
            fail("Black to move faces Black");
        game::legalMoves(&app.gameState.session.game, moves);
        app.gameState.session.apply(moves[0], false);
        app.updateAutoRotate();
        if (app.ui.rotateFlat)
            fail("White to move again faces White");
    }
    // Against the Mac the board faces the human side.
    app.gameState.settings.whitePlayer = 1;
    app.gameState.settings.blackPlayer = 0;
    app.updateAutoRotate();
    if (!app.ui.rotateFlat)
        fail("human Black against the Mac");
    app.performMenuAction(kViewMenu, kAutoRotateItem);
    if (app.ui.autoRotate || !app.ui.rotateFlat || !app.menuItemEnabled(kViewMenu, kRotateItem))
        fail("auto-rotate off keeps the orientation");
    app.gameState.settings = savedPlayers;
    app.ui.rotateFlat = false;
    app.resetGame();
}

void Application::BoardChecks::checkDualCapturedStrip() {
    // Both boards: the captured row closes the panel.
    loadBoardAidsGame("1. e4 d5 2. exd5 Qxd5 3. Nc3 Qxd2+ 4. Qxd2 Nf6 5. Qd8+ Kxd8 *");
    app.setBothBoards(true);
    if (app.boardLayout.viewHeight() != app.boardLayout.dualCanvasHeight(app.boardLayout.zoom()) +
                                            app.boardLayout.extraHeight() ||
        app.boardLayout.panelGeometry().capturedTop + BoardLayout::kCapturedHeight !=
            app.boardLayout.viewHeight())
        fail("panel height with captures");
    saveBoardAidsFrame("board-aids-both.png");
}

void Application::BoardChecks::checkWideDualLayout() {
    // A larger window (or full screen) is filled at the whole-pixel scale, not padded:
    // the flat board is centred in the extra width, the move list gains rows.
    const int baseWidth = app.boardLayout.viewWidth(), baseHeight = app.boardLayout.viewHeight();
    const int rowsBefore = app.boardLayout.panelGeometry().movesRows,
              zoomBefore = app.boardLayout.zoom();
    app.window.resize(2 * baseWidth + 100, 2 * baseHeight + 300);
    app.window.sync();
    app.applyLayout(false);
    int outputWidth = 0, outputHeight = 0;
    SDL_GetRenderOutputSize(app.rendererPtr, &outputWidth, &outputHeight);
    if (outputWidth >= 2 * baseWidth + 100) {
        // The zoom never shrinks in a larger window; the rest is filled at its scale.
        const int canvasWidth = app.boardLayout.dualCanvasWidth(app.boardLayout.zoom()),
                  canvasHeight = app.boardLayout.dualCanvasHeight(app.boardLayout.zoom());
        const int scale = std::min(outputWidth / canvasWidth, outputHeight / canvasHeight);
        if (app.boardLayout.zoom() < zoomBefore || scale < 1 ||
            app.boardLayout.extraWidth() != outputWidth / scale - canvasWidth ||
            app.boardLayout.extraHeight() != outputHeight / scale - canvasHeight ||
            app.presentedWidth != app.boardLayout.viewWidth() ||
            app.presentedHeight != app.boardLayout.viewHeight() ||
            app.boardLayout.panelGeometry().movesRows <= rowsBefore)
            fail("extra space filled");
        if (app.boardLayout.flatViewOrigin() !=
            app.boardLayout.columnLeft() + app.boardLayout.extraWidth() / 2)
            fail("flat board centred in the extra width");
        // The centre of e4 on the shifted flat board still selects e4.
        int col = 4, row = 4;
        int x = app.boardLayout.flatViewOrigin() - BoardLayout::kFlatViewLeft +
                (flat_hit_x[row * 9 + col] + flat_hit_x[row * 9 + col + 1]) / 2;
        int y = 20 + (flat_hit_y[row] + flat_hit_y[row + 1]) / 2;
        if (app.boardLayout.boardSquareAt(x, y) != row * 8 + col ||
            app.boardLayout.boardSquareAt(app.boardLayout.columnLeft() + 2, y) != -1)
            fail("hit test on the centred flat board");
        saveBoardAidsFrame("both-boards-filled.png");
    }
}

void Application::BoardChecks::checkZoomedDualLayout() {
    // A window twice the zoom-2 canvas zooms the 3D board: it fills the left, the 2D
    // board and the stacked panel share the right column, and clicks map back.
    app.window.resize(2 * app.boardLayout.dualCanvasWidth(2),
                      2 * app.boardLayout.dualCanvasHeight(2));
    app.window.sync();
    app.applyLayout(false);
    int outputWidth = 0, outputHeight = 0;
    SDL_GetRenderOutputSize(app.rendererPtr, &outputWidth, &outputHeight);
    if (outputWidth >= 2 * app.boardLayout.dualCanvasWidth(2) &&
        outputHeight >= 2 * app.boardLayout.dualCanvasHeight(2)) {
        const BoardLayout::PanelGeometry panel = app.boardLayout.panelGeometry();
        if (app.boardLayout.zoom() < 2 || !app.boardLayout.largeLayout() ||
            app.boardLayout.perspectiveRect().w != app.logicalWidth * app.boardLayout.zoom() ||
            app.boardLayout.columnLeft() != app.boardLayout.perspectiveRect().w || !panel.stacked ||
            panel.left != app.boardLayout.columnLeft() ||
            panel.top != 20 + original_content_height || panel.movesRows < 3 ||
            panel.capturedTop !=
                20 + app.boardLayout.perspectiveRect().h + app.boardLayout.extraHeight())
            fail("zoomed 3D board layout");
        checkZoomedPerspectiveHitTests();
        checkPerspectiveCache();
        // Under the 2D board is the panel, not the 3D board: a move there is clickable.
        auto tokens =
            app.moveList.tokens(app.gameState.session, app.boardLayout.panelGeometry().moveArea());
        if (tokens.empty() || tokens.front().x < panel.left)
            fail("stacked panel moves");
        // The flat board still sits at the top of the column.
        int col = 4, row = 4;
        int x = app.boardLayout.flatViewOrigin() - BoardLayout::kFlatViewLeft +
                (flat_hit_x[row * 9 + col] + flat_hit_x[row * 9 + col + 1]) / 2;
        int y = 20 + (flat_hit_y[row] + flat_hit_y[row + 1]) / 2;
        if (app.boardLayout.boardSquareAt(x, y) != row * 8 + col)
            fail("hit test on the column's flat board");
        saveBoardAidsFrame("both-boards-zoomed.png");
    }
}

void Application::BoardChecks::checkZoomedPerspectiveHitTests() {
    const auto &layout = app.boardLayout;
    const int zoom = layout.zoom();
    // Test the corners and e2 at their zoomed positions.
    for (int display : {0, 7, 52, 63}) {
        int row = display / 8, col = display % 8;
        int x =
            zoom *
            (perspective_hit_x[row * 9 + col] + perspective_hit_x[row * 9 + col + 1] +
             perspective_hit_x[(row + 1) * 9 + col] + perspective_hit_x[(row + 1) * 9 + col + 1]) /
            4;
        int y = 20 + zoom * (perspective_hit_y[row] + perspective_hit_y[row + 1]) / 2;
        if (layout.boardSquareAt(x, y) != display)
            fail("hit test on the zoomed 3D board");
    }
    if (layout.boardSquareAt(10, 20 + layout.perspectiveRect().h + 1) != -1)
        fail("below the zoomed 3D board");
}

void Application::BoardChecks::checkPerspectiveCache() {
    BoardRenderer board(app.rendererPtr, app.background);
    unsigned perspectiveDraws = 0;
    unsigned flatDraws = 0;
    SDL_Rect perspectiveClip{};
    auto draw = [&](const std::optional<BoardRenderer::PerspectiveContent> &content) {
        board.draw(app.boardLayout, false, content, [&](bool flat, bool) {
            if (flat)
                ++flatDraws;
            else {
                ++perspectiveDraws;
                require(SDL_GetRenderClipRect(app.rendererPtr, &perspectiveClip),
                        "Read board clip");
            }
        });
    };
    BoardRenderer::PerspectiveContent content{};
    draw(content);
    draw(content);
    if (perspectiveDraws != 1 || flatDraws != 2)
        fail("unchanged perspective board was redrawn");
    content.coordinates = true;
    draw(content);
    draw(std::nullopt);
    draw(content);
    board.resetPerspectiveTarget();
    draw(content);
    if (perspectiveDraws != 5 || flatDraws != 6)
        fail("perspective cache did not refresh after a change, animation, or target reset");

    auto &frame = content.moving.emplace();
    frame.fadingSprite = -1;
    frame.fadePhase = -1;
    const auto blank = frame;
    frame.sprites[0].visible = 1;
    frame.sprites[0].x = frame.sprites[0].y = 160;
    const SDL_Rect original = frame.damageSince(blank);
    draw(content);
    frame.sprites[0].x += 10;
    draw(content);
    const SDL_Rect swept{original.x, original.y, original.w + 10, original.h};
    if (SDL_RectEmpty(&original) || !SDL_RectsEqual(&perspectiveClip, &swept))
        fail("sprite movement did not clip redraws to both bounds");
    draw(content);
    if (perspectiveDraws != 7)
        fail("identical animation frame was redrawn");
    frame.fadingSprite = 0;
    frame.fadePhase = 0;
    draw(content);
    const SDL_Rect moved{original.x + 10, original.y, original.w, original.h};
    if (!SDL_RectsEqual(&perspectiveClip, &moved))
        fail("fade did not invalidate its sprite bounds");
    frame.sprites[0].visible = 0;
    draw(content);
    if (perspectiveDraws != 9 || !SDL_RectsEqual(&perspectiveClip, &moved))
        fail("hidden sprite did not restore its previous bounds");
}

void Application::checkBoards() {
    BoardChecks(*this).run();
}
