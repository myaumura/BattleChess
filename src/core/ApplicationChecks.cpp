#include "core/ApplicationInternal.h"
#include "system/AtomicFile.h"
#include "features/lichess/LichessClient.h"
#include "util/PGNImport.h"
#include "Presentation.h"
#include <algorithm>
#include <cassert>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iostream>
#include <iterator>
#include <stdexcept>

namespace {
    struct SmokeDirectory {
        explicit SmokeDirectory(const char *prefix) : path(createTemporaryDirectory(prefix)) {
            require(!path.empty(), "Smoke directory");
        }
        ~SmokeDirectory() {
            std::error_code error;
            fs::remove_all(path, error);
        }

        fs::path path;
    };

    constexpr unsigned kMaxAnimationTicks = 20000;
    constexpr Uint64 kComputerCheckTimeoutMs = 10000;

    /* Native animation probes retain one position and case counter across the
     * original sequence of movement, capture, turn and special-move scenarios. */
    class AnimationChecks {
      public:
        AnimationChecks(AnimationHost &animation, SDL_Renderer *rendererPtr,
                        const fs::path &screenshotPath)
            : animation(animation), rendererPtr(rendererPtr), screenshotPath(screenshotPath) {
        }

        unsigned run() {
            checkPawnMovement();
            checkCapturePairs();
            checkPieceDirections();
            checkKnightMoves();
            checkSpecialMoves();
            return cases;
        }

      private:
        AnimationHost &animation;
        SDL_Renderer *rendererPtr;
        const fs::path &screenshotPath;
        unsigned cases = 0;
        recoveredCore::Position position{};

        void exerciseMove(const recoveredCore::Position &position, game::BCMove move, bool flat);
        void checkPawnMovement();
        void checkCapturePairs();
        void checkPieceDirections();
        void checkKnightMoves();
        void checkSpecialMoves();
    };

    /* Native integration check; no original address. Drive a real recovered
     * animation to completion and reject stalled graphs or a lost mover. */
    void AnimationChecks::exerciseMove(const recoveredCore::Position &position, game::BCMove move,
                                       bool flat) {
        animation.begin(position, move, flat);
        unsigned ticks = 0;
        while (animation.busy() && ticks++ < kMaxAnimationTicks) {
            animation.tick(animation.scene.previousTicks + 6);
            if (ticks % 7 == 0)
                animation.draw();
            if (!screenshotPath.empty() && move.piece == 6 && move.captured == 6 && ticks == 70) {
                animation.draw();
                Surface image(SDL_RenderReadPixels(rendererPtr, nullptr), SDL_DestroySurface);
                require(bool(image), "Animation screenshot");
                require(SDL_SavePNG(image.get(), screenshotPath.u8string().c_str()),
                        "Animation screenshot save");
            }
        }
        if (animation.busy())
            throw std::runtime_error(
                "Animation integration timeout case=" + std::to_string(cases) +
                " piece=" + std::to_string(move.piece) +
                " victim=" + std::to_string(move.captured) + " from=" + std::to_string(move.from) +
                " to=" + std::to_string(move.to) + " head=" + std::to_string(animation.scene.head) +
                " type=" + std::to_string(animation.scene.active[animation.scene.head].type));
        int destination = presentation::engineToDisplay(move.to);
        if (animation.mirror3D && !flat)
            destination = 63 - destination;
        if (!animation.scene.board[destination])
            throw std::runtime_error("Animation lost moving piece");
        ++cases;
    }

    void AnimationChecks::checkPawnMovement() {
        // Removing speed dispatch must break the elapsed-time comparison, not just a label check.
        bool savedFast = animation.fast, savedSound = animation.soundEnabled;
        // Timing does not depend on orientation; its asserts use White-side squares.
        bool savedMirror = animation.mirror3D;
        animation.mirror3D = false;
        animation.fast = false;
        animation.soundEnabled = false;
        constexpr double speeds[] = {1.0, 1.25, 1.5, 1.75, 2.0};
        unsigned durations[5]{};
        for (int choice = 0; choice < 5; ++choice) {
            animation.cancel();
            animation.speed = speeds[choice];
            recoveredCore::resetBoard(&position);
            animation.begin(position, {0x34, 0x14, 0, 6, 0}, false);
            uint32_t started = animation.scene.previousTicks;
            while (animation.busy() && durations[choice] < kMaxAnimationTicks) {
                ++durations[choice];
                animation.tick(started + durations[choice]);
            }
            assert(!animation.busy());
            assert(animation.scene.board[presentation::engineToDisplay(0x34)]);
            const auto &sprite =
                animation.scene
                    .sprites[animation.scene.spriteAt[presentation::engineToDisplay(0x34)]];
            assert(sprite.visible && sprite.square == presentation::engineToDisplay(0x34));
        }
        for (int choice = 1; choice < 5; ++choice) {
            assert(durations[choice] < durations[choice - 1]);
            assert(durations[choice] * speeds[choice] >= durations[0]);
            assert(durations[choice] * speeds[choice] < durations[0] + speeds[choice]);
        }
        // A delayed host update must carry its accelerated passes through both castling submoves.
        animation.cancel();
        position = {};
        recoveredCore::insertPiece(&position, 1, 0, 4);
        recoveredCore::insertPiece(&position, 3, 0, 7);
        animation.begin(position, {6, 4, 1, 1, 0}, false);
        animation.tick(animation.scene.previousTicks + 12000);
        assert(!animation.busy());
        assert(animation.scene.board[presentation::engineToDisplay(6)] &&
               animation.scene.board[presentation::engineToDisplay(5)]);
        assert(!animation.scene.board[presentation::engineToDisplay(4)] &&
               !animation.scene.board[presentation::engineToDisplay(7)]);
        animation.speed = 1;
        animation.fast = savedFast;
        animation.soundEnabled = savedSound;
        animation.mirror3D = savedMirror;
        animation.cancel();
        recoveredCore::resetBoard(&position);
        exerciseMove(position, {0x34, 0x14, 0, 6, 0}, false);
        exerciseMove(position, {0x34, 0x14, 0, 6, 0}, true);
    }

    void AnimationChecks::checkCapturePairs() {
        for (unsigned side = 0; side < 2; ++side)
            for (unsigned piece = 1; piece <= 6; ++piece)
                for (unsigned victim = 1; victim <= 6; ++victim) {
                    if (piece == 1 && victim == 1)
                        continue;
                    uint16_t to = piece == 4 || piece == 6 ? (side ? 0x22 : 0x44)
                                  : piece == 5             ? 0x54
                                  : piece == 1             ? 0x34
                                                           : 0x37;
                    position = {};
                    recoveredCore::insertPiece(&position, piece, side, 0x33);
                    recoveredCore::insertPiece(&position, victim, 1 - side, to);
                    exerciseMove(position, {to, 0x33, 0, uint8_t(piece), uint8_t(victim)}, false);
                }
    }

    void AnimationChecks::checkPieceDirections() {
        for (unsigned piece = 1; piece <= 6; ++piece)
            for (int to : {0x22, 0x23, 0x24, 0x32, 0x34, 0x42, 0x43, 0x44, 0x12, 0x14, 0x21, 0x25,
                           0x41, 0x45, 0x52, 0x54}) {
                int dx = std::abs((to & 7) - 3), dy = std::abs((to >> 4) - 3);
                if ((piece == 1 && (dx > 1 || dy > 1)) || (piece == 3 && dx && dy) ||
                    (piece == 4 && dx != dy) || (piece == 5 && dx * dy != 2) ||
                    (piece == 6 && to != 0x43) || (piece == 2 && dx && dy && dx != dy))
                    continue;
                position = {};
                recoveredCore::insertPiece(&position, piece, 0, 0x33);
                exerciseMove(position, {uint16_t(to), 0x33, 0, uint8_t(piece), 0}, false);
            }
    }

    void AnimationChecks::checkKnightMoves() {
        recoveredCore::resetBoard(&position);
        for (game::BCMove move : std::initializer_list<game::BCMove>{{0x20, 1, 0, 5, 0},
                                                                     {0x22, 1, 0, 5, 0},
                                                                     {0x25, 6, 0, 5, 0},
                                                                     {0x27, 6, 0, 5, 0},
                                                                     {0x50, 0x71, 0, 5, 0},
                                                                     {0x52, 0x71, 0, 5, 0}})
            exerciseMove(position, move, false);
    }

    void AnimationChecks::checkSpecialMoves() {
        position = {};
        recoveredCore::insertPiece(&position, 1, 0, 4);
        recoveredCore::insertPiece(&position, 3, 0, 7);
        exerciseMove(position, {6, 4, 1, 1, 0}, false);
        position = {};
        recoveredCore::insertPiece(&position, 6, 0, 0x44);
        recoveredCore::insertPiece(&position, 6, 1, 0x43);
        exerciseMove(position, {0x53, 0x44, 1, 6, 0}, false);
    }
} // namespace

int checkAnimation(AnimationHost &animation, SDL_Renderer *rendererPtr,
                   const fs::path &screenshotPath) {
    AnimationChecks checks(animation, rendererPtr, screenshotPath);
    const unsigned cases = checks.run();
    std::cout << "Animation integration: " << cases
              << " move/capture/turn/special cases terminated and rendered\n";
    return 0;
}

void Application::checkModem() {
    require(SDL_GetTicks() < modemCheckDeadline, "Modem integration timeout");
    // Preserve consecutive transitions within one event-loop iteration.
    checkModemLocalMove();
    checkModemRemoteMove();
    checkModemPromotion();
    checkModemWhiteQuit();
    checkModemBlackAndLocalQuit();
    if (modemCheckStage >= ModemCheckStage::remotePromotion)
        ui.alertId = 0;
}

void Application::checkModemLocalMove() {
    if (!modem.busy() && modemCheckStage == ModemCheckStage::localMove) {
        gameState.session.click(52);
        gameState.session.click(36);
        require(gameState.session.past.size() == 1, "Modem local move");
        modemCheckStage = ModemCheckStage::remoteMove;
    }
}

void Application::checkModemRemoteMove() {
    if (modemCheckStage == ModemCheckStage::remoteMove && gameState.session.past.size() == 2 &&
        !modem.busy()) {
        require(gameState.session.game.position.board[0x44].piece == 6 &&
                    gameState.session.game.position.board[0x34].piece == 6,
                "Modem remote move");
        saveGame::BCSaveFile candidate{};
        recoveredCore::Position restored{};
        saveGame::BCSaveSettings restoredSettings{};
        require(
            saveGame::encode(&candidate, &gameState.session.game.position, &gameState.settings) &&
                saveGame::decode(&restored, &restoredSettings, candidate.bytes,
                                 sizeof candidate.bytes) &&
                restoredSettings.blackPlayer == 2,
            "Modem save control");
        modemCheckStage = ModemCheckStage::remotePromotion;
    }
}

void Application::checkModemPromotion() {
    if (modemCheckStage == ModemCheckStage::remotePromotion &&
        gameState.session.game.position.board[0].piece == 3 &&
        gameState.session.game.position.board[0].side == 1 && gameState.session.past.size() == 1) {
        require(gameState.remotePromotion.empty() && !gameState.remotePromotionPiece,
                "Remote promotion consumed");
        gameState.settings.whitePlayer = 2;
        gameState.waitingForRemoteEnd = true;
        gameState.session.endingAnnounced = true;
        modemCheckStage = ModemCheckStage::whiteQuit;
    }
}

void Application::checkModemWhiteQuit() {
    if (modemCheckStage == ModemCheckStage::whiteQuit && gameState.settings.whitePlayer == 0) {
        require(gameState.settings.blackPlayer == 2, "Remote quit clears white first");
        modemCheckStage = ModemCheckStage::blackQuit;
        std::cout << "Remote quit white-first passed\n" << std::flush;
    }
}

void Application::checkModemBlackAndLocalQuit() {
    if (modemCheckStage == ModemCheckStage::blackQuit && gameState.settings.blackPlayer == 0) {
        require(!gameState.waitingForRemoteEnd && gameState.session.past.empty() &&
                    gameState.session.game.position.board[0x14].piece == 6,
                "Quit exits terminal wait");
        gameState.settings.blackPlayer = 2;
        ui.alertId = 0;
        animation.cancel();
        gameState.session.pending.reset();
        if (options.modemQuitWindow) {
            SDL_Event quitEvent{};
            quitEvent.type = SDL_EVENT_QUIT;
            require(SDL_PushEvent(&quitEvent), "Push native quit test event");
        } else
            performMenuAction(0, 6);
        modemCheckStage = ModemCheckStage::localQuit;
        std::cout << "Native modem PTY integration passed: moves, save control, "
                     "stale/invalid promotion, remote/local quit\n";
    }
}

void Application::checkSmoke() {
    if (!options.smoke)
        return;
    switch (rendered) {
    case 0: {
        if (options.both)
            break;
        // The first board frame should fill the window with the captured strip visible.
        int outputWidth, outputHeight;
        float scaleX, scaleY;
        require(SDL_GetRenderOutputSize(rendererPtr, &outputWidth, &outputHeight),
                "Read startup render size");
        require(SDL_GetRenderScale(rendererPtr, &scaleX, &scaleY), "Read startup canvas scale");
        if (boardLayout.viewWidth() * scaleX < outputWidth - 1 ||
            boardLayout.viewHeight() * scaleY < outputHeight - 1)
            throw std::runtime_error("Startup canvas is smaller than the window");
        break;
    }
    case 1:
        setBothBoards(false);
        checkCustomCursors();
        checkBoardInteraction();
        checkBothBoards();
        checkMovePanel();
        checkBoardAids();
        checkIdleAnimations();
        break;
    case 2:
        checkPromotionSelection();
        checkMenuTracking();
        checkGameDialogs();
        break;
    case 3:
        queueFocusLossEvents();
        break;
    case 4:
        checkFocusLossAndQueueAboutEvents();
        break;
    case 5:
        checkAboutAndPromotionWalk();
        break;
    case 6:
        checkThinkingTime();
        break;
    case 7:
        checkComputerPlay();
        break;
    }
}

void Application::checkCustomCursors() {
    auto savedSession = gameState.session;
    float savedX = ui.mouseX, savedY = ui.mouseY;
    gameState.session = GameSession();
    ui.mouseX = ui.mouseY = 100;
    render();
    assert(SDL_GetCursor() == SDL_GetDefaultCursor());

    gameState.session.pending = game::BCMove{};
    render();
    SDL_Cursor *movingCursor = SDL_GetCursor();
    assert(movingCursor == blockedCursor.get());
    assert(movingCursor != SDL_GetDefaultCursor());

    gameState.session.pending.reset();
    gameState.session.game.position = {};
    gameState.session.game.position.opponent = 1;
    recoveredCore::insertPiece(&gameState.session.game.position, 1, 0, 4);
    recoveredCore::insertPiece(&gameState.session.game.position, 1, 1, 0x77);
    recoveredCore::insertPiece(&gameState.session.game.position, 3, 1, 0x64);
    recoveredCore::calculatePieceLists(&gameState.session.game.position);
    assert(game::inCheck(&gameState.session.game));
    render();
    SDL_Cursor *checkedCursor = SDL_GetCursor();
    assert(checkedCursor == this->checkedCursor.get());
    assert(checkedCursor != SDL_GetDefaultCursor());
    assert(checkedCursor != movingCursor);
    gameState.session.pending = game::BCMove{};
    render();
    assert(SDL_GetCursor() == movingCursor);

    gameState.session.pending.reset();
    assert(game::inCheck(&gameState.session.game));
    computer.start(gameState.session.game, gameState.session.past, false, 0, 1, true);
    render();
    assert(SDL_GetCursor() == thinkingCursor.get());
    assert(SDL_GetCursor() != SDL_GetDefaultCursor());
    assert(SDL_GetCursor() != movingCursor);
    assert(SDL_GetCursor() != checkedCursor);

    menuBar.open(0);
    render();
    assert(SDL_GetCursor() == SDL_GetDefaultCursor());
    menuBar.close();
    ui.alertId = 402;
    render();
    assert(SDL_GetCursor() == SDL_GetDefaultCursor());
    ui.alertId = 0;
    ui.mouseY = 0;
    render();
    assert(SDL_GetCursor() == SDL_GetDefaultCursor());
    ui.mouseY = 100;
    SDL_Event leave{};
    leave.type = SDL_EVENT_WINDOW_MOUSE_LEAVE;
    handleEvent(leave);
    render();
    assert(SDL_GetCursor() == SDL_GetDefaultCursor());

    computer.cancel();
    gameState.session = savedSession;
    ui.mouseX = savedX;
    ui.mouseY = savedY;
    render();
}

void Application::checkBoardInteraction() {
    // Exercise the actual click path in both projections.
    for (bool mode : {false, true}) {
        animation.cancel();
        ui.flat = mode;
        gameState.session = GameSession();
        const int *xs = ui.flat ? flat_hit_x : perspective_hit_x;
        const int *ys = ui.flat ? flat_hit_y : perspective_hit_y;
        for (int d : {52, 36}) {
            int row = d / 8, col = d % 8;
            handlePointerPress((xs[row * 9 + col] + xs[row * 9 + col + 1]) / 2,
                               20 + (ys[row] + ys[row + 1]) / 2);
        }
        syncAnimation();
        animation.finishImmediately();
        if (gameState.session.game.position.board[0x34].piece != 6 ||
            gameState.session.game.position.side != 1)
            throw std::runtime_error("Click-path e4 failed");
        performMenuAction(1, 1);
        if (gameState.session.game.position.board[0x14].piece != 6)
            throw std::runtime_error("Take Back failed");
        performMenuAction(1, 2);
        if (gameState.session.game.position.board[0x34].piece != 6)
            throw std::runtime_error("Replay failed");
    }
}

void Application::checkBothBoards() {
    animation.cancel();
    ui.flat = true;
    gameState.session = GameSession();
    const int heading = MenuBar::headingX(kViewMenu);
    handlePointerPress(heading, 6);
    handlePointerRelease(heading, 6);
    const int bothBoardsX = MenuBar::popupLeft(kViewMenu, boardLayout.viewWidth()) + 20;
    const int bothBoardsY = 26 + kBothBoardsItem * 18;
    handlePointerPress(bothBoardsX, bothBoardsY);
    handlePointerRelease(bothBoardsX, bothBoardsY);
    const int dualWidth =
        boardLayout.dualCanvasWidth(boardLayout.zoom()) + boardLayout.extraWidth();
    const int dualHeight =
        boardLayout.dualCanvasHeight(boardLayout.zoom()) + boardLayout.extraHeight();
    if (!ui.bothBoards || ui.flat || !boardLayout.dualView() ||
        boardLayout.viewWidth() != dualWidth || presentedWidth != dualWidth ||
        boardLayout.zoom() < 1 || boardLayout.zoom() > BoardLayout::kMaxBoardZoom ||
        boardLayout.viewHeight() != dualHeight || presentedHeight != dualHeight)
        throw std::runtime_error("Both-boards layout failed");
    require(SDL_SetWindowSize(window, dualWidth + 120, dualHeight + 300) && SDL_SyncWindow(window),
            "Resize dual-view window");
    SDL_Event expose{};
    expose.type = SDL_EVENT_WINDOW_EXPOSED;
    expose.window.windowID = SDL_GetWindowID(window);
    expose.window.data1 = 1;
    require(SDL_PushEvent(&expose), "Send live-resize expose event");
    int outputWidth, outputHeight;
    require(SDL_GetRenderOutputSize(rendererPtr, &outputWidth, &outputHeight), "Resize output");
    if (presentedOutputWidth != outputWidth || presentedOutputHeight != outputHeight)
        throw std::runtime_error("Live resize did not redraw before returning to the event loop");

    renderBoard();
    float windowX, windowY;
    require(SDL_RenderCoordinatesToWindow(rendererPtr, 0, 0, &windowX, &windowY),
            "Convert dual-view origin");
    if (windowX != 0 || windowY != 0)
        throw std::runtime_error("Both-boards menu bar is not at the top of the window");
    SDL_Rect viewport;
    require(SDL_GetRenderViewport(rendererPtr, &viewport) &&
                SDL_SetRenderViewport(rendererPtr, nullptr),
            "Read resized window margin");
    const SDL_Rect corner{0, outputHeight - 1, 1, 1};
    Surface margin(SDL_RenderReadPixels(rendererPtr, &corner), SDL_DestroySurface);
    require(SDL_SetRenderViewport(rendererPtr, &viewport), "Restore resized viewport");
    Uint8 red = 0, green = 0, blue = 0;
    require(bool(margin) && SDL_ReadSurfacePixel(margin.get(), 0, 0, &red, &green, &blue, nullptr),
            "Read margin pixel");
    if (red != 255 || green != 255 || blue != 255)
        throw std::runtime_error("Resized window has a black margin");
    // Select e2 on the perspective board (left) and choose e4 on the flat board (right).
    // The perspective board may be zoomed; its squares scale with it.
    auto centre = [&](bool viewFlat, int display, int offset) {
        const int *xs = viewFlat ? flat_hit_x : perspective_hit_x;
        const int *ys = viewFlat ? flat_hit_y : perspective_hit_y;
        const int zoom = viewFlat ? 1 : boardLayout.zoom();
        int row = display / 8, col = display % 8;
        return std::pair<int, int>{offset + zoom * (xs[row * 9 + col] + xs[row * 9 + col + 1]) / 2,
                                   20 + zoom * (ys[row] + ys[row + 1]) / 2};
    };
    auto [fromX, fromY] = centre(false, 52, 0);
    auto [toX, toY] = centre(true, 36, boardLayout.flatViewOrigin() - BoardLayout::kFlatViewLeft);
    if (boardLayout.boardSquareAt(fromX, fromY) != 52 || boardLayout.boardSquareAt(toX, toY) != 36)
        throw std::runtime_error("Both-boards hit test failed");
    handlePointerPress(fromX, fromY);
    handlePointerPress(toX, toY);
    if (gameState.session.game.position.board[0x34].piece != 6)
        throw std::runtime_error("Both-boards move failed");
    syncAnimation();
    const recoveredCore::Position &during = flatViewPosition();
    if (!animation.busy() || during.board[0x14].piece != 6 || during.board[0x34].piece)
        throw std::runtime_error("Flat view advanced before the animation finished");
    renderBoard();
    animation.finishImmediately();
    const recoveredCore::Position &after = flatViewPosition();
    if (after.board[0x14].piece || after.board[0x34].piece != 6)
        throw std::runtime_error("Flat view did not follow the finished move");
    renderBoard();
    performMenuAction(0, 4);
    if (!ui.editing || boardLayout.dualView() || !ui.flat ||
        boardLayout.viewWidth() != logicalWidth)
        throw std::runtime_error("Board setup did not use the single flat view");
    performMenuAction(5, 2);
    if (ui.editing || !boardLayout.dualView() || ui.flat)
        throw std::runtime_error("Both-boards view not restored after setup");
    performMenuAction(kViewMenu, kBothBoardsItem);
    applyLayout(false);
    if (ui.bothBoards || !ui.flat || boardLayout.viewWidth() != logicalWidth ||
        presentedWidth != logicalWidth ||
        presentedHeight !=
            20 + original_content_height + (ui.showCaptured ? BoardLayout::kCapturedHeight : 0))
        throw std::runtime_error("Both-boards view did not restore the single board");
    // Leave the flat single view and a fresh game, as the following checks expect.
    animation.cancel();
    gameState.session = GameSession();
}

void Application::checkMovePanel() {
    auto load = [&](const std::string &text) {
        PgnImport imported = importPgn(text);
        if (!imported.error.empty())
            throw std::runtime_error("Panel check PGN: " + imported.error);
        resetGame();
        gameState.session.game = imported.start;
        for (const game::BCMove &move : imported.moves)
            if (!gameState.session.apply(move, false))
                throw std::runtime_error("Panel check move rejected");
    };
    // A game too long for the panel scrolls to keep the latest move in view.
    std::string shuffle;
    for (int i = 0; i < 30; ++i)
        shuffle += "Nf3 Nf6 Ng1 Ng8 ";
    load(shuffle + "*");
    setBothBoards(true);
    applyLayout(false);
    auto tokens = moveList.tokens(gameState.session, boardLayout.panelGeometry().moveArea());
    auto shows = [&](int ply) {
        return std::any_of(tokens.begin(), tokens.end(),
                           [&](const MoveList::Token &token) { return token.ply == ply; });
    };
    if (moveList.moves(gameState.session).size() != 120 || !shows(119) || shows(0))
        throw std::runtime_error("Panel did not scroll to the latest move");

    // A realistic game that fits: numbering, castling and captures in SAN.
    load("1. e4 e5 2. Nf3 Nc6 3. Bb5 a6 4. Ba4 Nf6 5. O-O Be7 6. Re1 b5 7. Bb3 d6 8. c3 O-O "
         "9. h3 Nb8 10. d4 Nbd7 11. c4 c6 12. cxb5 axb5 13. Nc3 Bb7 14. Bg5 b4 15. Nb1 h6 "
         "16. Bh4 c5 17. dxe5 Nxe4 18. Bxe7 Qxe7 19. exd6 Qf6 20. Nbd2 Nxd6 *");
    const auto &moves = moveList.moves(gameState.session);
    tokens = moveList.tokens(gameState.session, boardLayout.panelGeometry().moveArea());
    if (moves.size() != 40 || moves.front() != "e4" || moves[8] != "O-O" ||
        moves.back() != "Nxd6" || !shows(0) || !shows(39) || tokens.front().text != "1.")
        throw std::runtime_error("Panel move list is wrong");
    render();
    if (!options.screenshotPath.empty()) {
        Surface image(SDL_RenderReadPixels(rendererPtr, nullptr), SDL_DestroySurface);
        require(bool(image), "Panel screenshot");
        auto path = options.screenshotPath.parent_path() / "both-boards-panel.png";
        require(SDL_SavePNG(image.get(), path.u8string().c_str()), "Panel screenshot save");
    }

    // Clicking a move jumps there through the ordinary history, and back again.
    auto clickPly = [&](int ply) {
        for (const auto &token :
             moveList.tokens(gameState.session, boardLayout.panelGeometry().moveArea()))
            if (token.ply == ply) {
                int y = boardLayout.panelGeometry().movesTop + token.row * 18 + 4;
                handlePointerPress(token.x + 1, y);
                handlePointerRelease(token.x + 1, y);
                return;
            }
        throw std::runtime_error("Panel move not shown");
    };
    clickPly(9); // 5... Be7
    if (gameState.session.past.size() != 10 || gameState.session.future.size() != 30 ||
        moveList.moves(gameState.session).size() != 40)
        throw std::runtime_error("Panel click did not take back");
    clickPly(39);
    if (gameState.session.past.size() != 40 || !gameState.session.future.empty())
        throw std::runtime_error("Panel click did not replay");
    // Number labels are not moves.
    auto number =
        moveList.tokens(gameState.session, boardLayout.panelGeometry().moveArea()).front();
    handlePointerPress(number.x + 1, boardLayout.panelGeometry().movesTop + 4);
    if (gameState.session.past.size() != 40)
        throw std::runtime_error("Panel number label changed the game");

    // Full screen toggles from View and keeps the layout consistent.
    bool wasFullscreen = fullscreen();
    performMenuAction(kViewMenu, kFullScreenItem);
    performMenuAction(kViewMenu, kFullScreenItem);
    applyLayout(false);
    if (fullscreen() != wasFullscreen || ui.alertId || presentedHeight != boardLayout.viewHeight())
        throw std::runtime_error("Full screen toggle failed");

    setBothBoards(false);
    applyLayout(false);
    animation.cancel();
    gameState.session = GameSession();
}

/* Captured pieces and coordinates: history-based capture list, layout and drawing. */
void Application::checkBoardAids() {
    auto fail = [](const std::string &what) { throw std::runtime_error("Board aids: " + what); };
    auto load = [&](const std::string &text) {
        PgnImport game = importPgn(text);
        if (!game.error.empty())
            fail("PGN " + game.error);
        resetGame();
        gameState.session.game = game.start;
        for (const game::BCMove &move : game.moves)
            if (!gameState.session.apply(move, false))
                fail("move rejected");
    };
    auto shot = [&](const char *name) {
        applyLayout(false);
        render();
        if (options.screenshotPath.empty())
            return;
        Surface image(SDL_RenderReadPixels(rendererPtr, nullptr), SDL_DestroySurface);
        require(bool(image), "Board aids screenshot");
        auto path = options.screenshotPath.parent_path() / name;
        require(SDL_SavePNG(image.get(), path.u8string().c_str()), "Board aids screenshot save");
    };
    const bool savedFlat = ui.flat;
    if (!ui.showCoordinates || !ui.showCaptured)
        fail("aids should be on by default");

    // A pawn exchange, a queen trade and an additional White pawn lost on d2.
    load("1. e4 d5 2. exd5 Qxd5 3. Nc3 Qxd2+ 4. Qxd2 Nf6 5. Qd8+ Kxd8 *");
    auto captured = capturedPieces();
    if (captured[0] != std::vector<uint8_t>{2, 6, 6} || captured[1] != std::vector<uint8_t>{2, 6})
        fail("captured lists");
    ui.flat = false;
    shot("board-aids-3d.png");
    ui.flat = true;
    shot("board-aids-2d.png");

    // En passant counts; promotion does not.
    load("1. e4 a6 2. e5 d5 3. exd6 *");
    captured = capturedPieces();
    if (!captured[0].empty() || captured[1] != std::vector<uint8_t>{6})
        fail("en passant capture");
    load("[FEN \"k7/7P/8/8/8/8/8/K7 w - - 0 1\"]\n\n1. h8=Q *");
    captured = capturedPieces();
    if (!captured[0].empty() || !captured[1].empty())
        fail("promotion counted as a capture");

    // Toggles: the strip changes the single view's height; coordinates only drawing.
    const int withStrip = boardLayout.viewHeight();
    performMenuAction(kViewMenu, kCapturedItem);
    applyLayout(false);
    if (ui.showCaptured || boardLayout.viewHeight() != withStrip - BoardLayout::kCapturedHeight ||
        presentedHeight != boardLayout.viewHeight())
        fail("captured strip toggle");
    performMenuAction(kViewMenu, kCapturedItem);
    performMenuAction(kViewMenu, kCoordinatesItem);
    if (ui.showCoordinates)
        fail("coordinates toggle");
    render();
    performMenuAction(kViewMenu, kCoordinatesItem);
    if (!ui.showCaptured || !ui.showCoordinates || boardLayout.viewHeight() != withStrip)
        fail("aids restored");

    // README screenshots: opening position in both views, and a pawn combat mid-fight.
    if (!options.screenshotPath.empty()) {
        resetGame();
        ui.flat = false;
        shot("readme-perspective.png");
        performMenuAction(kViewMenu, kCapturedItem);
        performMenuAction(kViewMenu, kCoordinatesItem);
        shot("original-comparison.png");
        performMenuAction(kViewMenu, kCoordinatesItem);
        performMenuAction(kViewMenu, kCapturedItem);
        ui.flat = true;
        shot("readme-flat.png");
        ui.flat = false;
        load("1. e4 d5 *");
        const PgnImport fight = importPgn("1. e4 d5 2. exd5 *");
        if (!fight.error.empty() || fight.moves.size() != 3)
            fail("combat move");
        const auto capture = fight.moves.back();
        recoveredCore::Position before = gameState.session.game.position;
        gameState.session.apply(capture, false);
        unsigned steps = 0;
        animation.begin(before, capture, false);
        while (animation.busy() && steps < 20000) {
            animation.tick(animation.scene.previousTicks + 6);
            ++steps;
        }
        for (int percent : {45, 60, 75}) {
            animation.cancel();
            animation.begin(before, capture, false);
            for (unsigned step = 0; step < steps * unsigned(percent) / 100; ++step)
                animation.tick(animation.scene.previousTicks + 6);
            std::string name = "readme-combat-" + std::to_string(percent) + ".png";
            shot(name.c_str());
        }
        animation.cancel();
    }

    // Rotated 2D board: Black's side at the bottom, for over-the-board play.
    for (int k = 0; k < 8; ++k)
        if (AnimationRenderer::mirrorFlatAxis(flat_x[k], false) != flat_x[7 - k] ||
            AnimationRenderer::mirrorFlatAxis(flat_y[k], true) != flat_y[7 - k])
            fail("flat mirror anchors");
    resetGame();
    ui.flat = true;
    auto centre = [](int screenSquare) {
        int row = screenSquare / 8, col = screenSquare % 8;
        return std::pair<int, int>{(flat_hit_x[row * 9 + col] + flat_hit_x[row * 9 + col + 1]) / 2,
                                   20 + (flat_hit_y[row] + flat_hit_y[row + 1]) / 2};
    };
    auto [topLeftX, topLeftY] = centre(0);
    if (boardLayout.boardSquareAt(topLeftX, topLeftY) != 0)
        fail("unrotated top-left is a8");
    performMenuAction(kViewMenu, kRotateItem);
    if (!ui.rotateFlat || boardLayout.boardSquareAt(topLeftX, topLeftY) != 63)
        fail("rotated top-left is h1");
    // e2 (display 52) now sits at screen square 11.
    auto [e2X, e2Y] = centre(63 - 52);
    handlePointerPress(e2X, e2Y);
    handlePointerRelease(e2X, e2Y);
    if (gameState.session.selected != 0x14)
        fail("click on the rotated board");
    shot("board-rotated.png");
    gameState.session.selected = -1;
    {
        // A move animating on the rotated board, caught halfway.
        game::BCMove moves[game::kMoveCapacity];
        size_t count = game::legalMoves(&gameState.session.game, moves);
        game::BCMove knight{};
        for (size_t i = 0; i < count; ++i)
            if (moves[i].from == 0x06 && moves[i].to == 0x25)
                knight = moves[i];
        recoveredCore::Position before = gameState.session.game.position;
        gameState.session.apply(knight, false);
        animation.begin(before, knight, true);
        for (int step = 0; step < 6; ++step)
            animation.tick(animation.scene.previousTicks + 6);
        shot("board-rotated-move.png");
        animation.cancel();
    }
    // Rotate 3D Board Too: the 3D board follows the same orientation, and only then.
    {
        ui.flat = false;
        auto centre3D = [](int screenSquare) {
            int row = screenSquare / 8, col = screenSquare % 8;
            return std::pair<int, int>{
                (perspective_hit_x[row * 9 + col] + perspective_hit_x[row * 9 + col + 1] +
                 perspective_hit_x[(row + 1) * 9 + col] +
                 perspective_hit_x[(row + 1) * 9 + col + 1]) /
                    4,
                20 + (perspective_hit_y[row] + perspective_hit_y[row + 1]) / 2};
        };
        auto [x3, y3] = centre3D(0);
        const bool startRotate3D = ui.rotate3D;
        ui.rotate3D = false;
        if (boardLayout.boardSquareAt(x3, y3) != 0)
            fail("3D board stays White's side with 3D rotation off");
        performMenuAction(kViewMenu, kRotate3DItem);
        if (!ui.rotate3D || !boardLayout.rotated3D() || boardLayout.boardSquareAt(x3, y3) != 63)
            fail("rotated 3D top-left is h1");
        shot("board-rotated-3d.png");
        performMenuAction(kViewMenu, kRotateItem);
        if (boardLayout.rotated3D() || boardLayout.boardSquareAt(x3, y3) != 0)
            fail("3D board follows Rotate Board");
        performMenuAction(kViewMenu, kRotateItem);
        performMenuAction(kViewMenu, kRotate3DItem);
        if (ui.rotate3D || boardLayout.boardSquareAt(x3, y3) != 0)
            fail("Rotate 3D Board Too off");
        ui.rotate3D = startRotate3D;
        ui.flat = true;
    }
    performMenuAction(kViewMenu, kRotateItem);
    if (ui.rotateFlat || boardLayout.boardSquareAt(topLeftX, topLeftY) != 0)
        fail("rotation off");

    // Rotate for Player to Move: two humans see their own side, turn by turn.
    const saveGame::BCSaveSettings savedPlayers = gameState.settings;
    gameState.settings.whitePlayer = gameState.settings.blackPlayer = 0;
    resetGame();
    performMenuAction(kViewMenu, kAutoRotateItem);
    if (!ui.autoRotate || menuItemEnabled(kViewMenu, kRotateItem))
        fail("auto-rotate on, manual rotation disabled");
    updateAutoRotate();
    if (ui.rotateFlat)
        fail("White to move faces White");
    {
        game::BCMove moves[game::kMoveCapacity];
        game::legalMoves(&gameState.session.game, moves);
        gameState.session.apply(moves[0], true); // Animation pending: no turn yet.
        updateAutoRotate();
        if (ui.rotateFlat)
            fail("board turned during the move");
        gameState.session.pending.reset();
        updateAutoRotate();
        if (!ui.rotateFlat)
            fail("Black to move faces Black");
        game::legalMoves(&gameState.session.game, moves);
        gameState.session.apply(moves[0], false);
        updateAutoRotate();
        if (ui.rotateFlat)
            fail("White to move again faces White");
    }
    // Against the Mac the board faces the human side.
    gameState.settings.whitePlayer = 1;
    gameState.settings.blackPlayer = 0;
    updateAutoRotate();
    if (!ui.rotateFlat)
        fail("human Black against the Mac");
    performMenuAction(kViewMenu, kAutoRotateItem);
    if (ui.autoRotate || !ui.rotateFlat || !menuItemEnabled(kViewMenu, kRotateItem))
        fail("auto-rotate off keeps the orientation");
    gameState.settings = savedPlayers;
    ui.rotateFlat = false;
    resetGame();

    // Both boards: the captured row closes the panel.
    load("1. e4 d5 2. exd5 Qxd5 3. Nc3 Qxd2+ 4. Qxd2 Nf6 5. Qd8+ Kxd8 *");
    setBothBoards(true);
    if (boardLayout.viewHeight() !=
            boardLayout.dualCanvasHeight(boardLayout.zoom()) + boardLayout.extraHeight() ||
        boardLayout.panelGeometry().capturedTop + BoardLayout::kCapturedHeight !=
            boardLayout.viewHeight())
        fail("panel height with captures");
    shot("board-aids-both.png");

    // A larger window (or full screen) is filled at the whole-pixel scale, not padded:
    // the flat board is centred in the extra width, the move list gains rows.
    {
        const int baseWidth = boardLayout.viewWidth(), baseHeight = boardLayout.viewHeight();
        const int rowsBefore = boardLayout.panelGeometry().movesRows,
                  zoomBefore = boardLayout.zoom();
        SDL_SetWindowSize(window, 2 * baseWidth + 100, 2 * baseHeight + 300);
        SDL_SyncWindow(window);
        applyLayout(false);
        int outputWidth = 0, outputHeight = 0;
        SDL_GetRenderOutputSize(rendererPtr, &outputWidth, &outputHeight);
        if (outputWidth >= 2 * baseWidth + 100) {
            // The zoom never shrinks in a larger window; the rest is filled at its scale.
            const int canvasWidth = boardLayout.dualCanvasWidth(boardLayout.zoom()),
                      canvasHeight = boardLayout.dualCanvasHeight(boardLayout.zoom());
            const int scale = std::min(outputWidth / canvasWidth, outputHeight / canvasHeight);
            if (boardLayout.zoom() < zoomBefore || scale < 1 ||
                boardLayout.extraWidth() != outputWidth / scale - canvasWidth ||
                boardLayout.extraHeight() != outputHeight / scale - canvasHeight ||
                presentedWidth != boardLayout.viewWidth() ||
                presentedHeight != boardLayout.viewHeight() ||
                boardLayout.panelGeometry().movesRows <= rowsBefore)
                fail("extra space filled");
            if (boardLayout.flatViewOrigin() !=
                boardLayout.columnLeft() + boardLayout.extraWidth() / 2)
                fail("flat board centred in the extra width");
            // The centre of e4 on the shifted flat board still selects e4.
            int col = 4, row = 4;
            int x = boardLayout.flatViewOrigin() - BoardLayout::kFlatViewLeft +
                    (flat_hit_x[row * 9 + col] + flat_hit_x[row * 9 + col + 1]) / 2;
            int y = 20 + (flat_hit_y[row] + flat_hit_y[row + 1]) / 2;
            if (boardLayout.boardSquareAt(x, y) != row * 8 + col ||
                boardLayout.boardSquareAt(boardLayout.columnLeft() + 2, y) != -1)
                fail("hit test on the centred flat board");
            shot("both-boards-filled.png");
        }
        // A window twice the zoom-2 canvas zooms the 3D board: it fills the left, the 2D
        // board and the stacked panel share the right column, and clicks map back.
        SDL_SetWindowSize(window, 2 * boardLayout.dualCanvasWidth(2),
                          2 * boardLayout.dualCanvasHeight(2));
        SDL_SyncWindow(window);
        applyLayout(false);
        SDL_GetRenderOutputSize(rendererPtr, &outputWidth, &outputHeight);
        if (outputWidth >= 2 * boardLayout.dualCanvasWidth(2) &&
            outputHeight >= 2 * boardLayout.dualCanvasHeight(2)) {
            const BoardLayout::PanelGeometry panel = boardLayout.panelGeometry();
            if (boardLayout.zoom() < 2 || !boardLayout.largeLayout() ||
                boardLayout.perspectiveRect().w != logicalWidth * boardLayout.zoom() ||
                boardLayout.columnLeft() != boardLayout.perspectiveRect().w || !panel.stacked ||
                panel.left != boardLayout.columnLeft() ||
                panel.top != 20 + original_content_height || panel.movesRows < 3 ||
                panel.capturedTop !=
                    20 + boardLayout.perspectiveRect().h + boardLayout.extraHeight())
                fail("zoomed 3D board layout");
            // e2 at its zoomed position, a8 at the zoomed top-left, and nothing below the board.
            const int zoom = boardLayout.zoom();
            auto zoomed = [&](int display) {
                int row = display / 8, col = display % 8;
                return std::pair<int, int>{
                    zoom *
                        (perspective_hit_x[row * 9 + col] + perspective_hit_x[row * 9 + col + 1] +
                         perspective_hit_x[(row + 1) * 9 + col] +
                         perspective_hit_x[(row + 1) * 9 + col + 1]) /
                        4,
                    20 + zoom * (perspective_hit_y[row] + perspective_hit_y[row + 1]) / 2};
            };
            for (int display : {0, 7, 52, 63}) {
                auto [x, y] = zoomed(display);
                if (boardLayout.boardSquareAt(x, y) != display)
                    fail("hit test on the zoomed 3D board");
            }
            if (boardLayout.boardSquareAt(10, 20 + boardLayout.perspectiveRect().h + 1) != -1)
                fail("below the zoomed 3D board");
            // Under the 2D board is the panel, not the 3D board: a move there is clickable.
            auto tokens =
                moveList.tokens(gameState.session, boardLayout.panelGeometry().moveArea());
            if (tokens.empty() || tokens.front().x < panel.left)
                fail("stacked panel moves");
            // The flat board still sits at the top of the column.
            int col = 4, row = 4;
            int x = boardLayout.flatViewOrigin() - BoardLayout::kFlatViewLeft +
                    (flat_hit_x[row * 9 + col] + flat_hit_x[row * 9 + col + 1]) / 2;
            int y = 20 + (flat_hit_y[row] + flat_hit_y[row + 1]) / 2;
            if (boardLayout.boardSquareAt(x, y) != row * 8 + col)
                fail("hit test on the column's flat board");
            shot("both-boards-zoomed.png");
        }
        applyLayout(true);
        SDL_SyncWindow(window);
        applyLayout(false);
    }
    setBothBoards(false);
    applyLayout(false);
    ui.flat = savedFlat;
    animation.cancel();
    gameState.session = GameSession();
}

void Application::checkIdleAnimations() {
    animation.cancel();
    gameState.session = GameSession();
    bool savedFlat = ui.flat;
    ui.flat = false;
    const uint8_t savedWhite = gameState.settings.whitePlayer;
    gameState.settings.whitePlayer = 0;
    const auto moves = importPgn("1. e4 e5 *").moves;
    require(moves.size() == 2 && gameState.session.apply(moves[0], false) &&
                gameState.session.apply(moves[1]),
            "Prepare idle board after a move");
    syncAnimation();
    require(!idleAllowed(), "Idle gate during move playback");
    animation.finishImmediately();
    require(animation.displays(gameState.session.game.position, false), "Cached idle board");
    uint8_t display[64];
    recoveredCore::setupDisplayBoard(&gameState.session.game.position, display);
    const uint32_t randomBefore = animation.sharedRandomState();
    const unsigned startedBefore = idle.started();
    if (!idleAllowed())
        throw std::runtime_error("Idle gate closed on a quiet human turn");

    // Off by default: nothing plays however long the board stays quiet.
    uint64_t now = SDL_GetTicks();
    idle.update(now, true, display, 1);
    idle.update(now + 10 * IdleAnimator::kMaxDelay, true, display, 1);
    if (idle.enabled() || idle.current() || idle.started() != startedBefore)
        throw std::runtime_error("Idle animation played while disabled");

    performMenuAction(kViewMenu, kIdleAnimationsItem);
    if (!idle.enabled())
        throw std::runtime_error("Idle Animations menu item did not enable playback");
    now = SDL_GetTicks();
    idle.update(now, true, display, 1);
    idle.update(now + IdleAnimator::kMinDelay - 1, true, display, 1);
    if (idle.current())
        throw std::runtime_error("Idle clip started before the quiet period");
    now += IdleAnimator::kMaxDelay;
    idle.update(now, true, display, 1);
    auto first = idle.current();
    if (!first || (display[first->square] & 7) != 1 ||
        first->white != bool(display[first->square] & 64))
        throw std::runtime_error("Idle clip did not start on a bishop");
    // Half a second in, the clip has advanced five frames.
    idle.update(now + 5 * IdleAnimator::kFrameMilliseconds, true, display, 1);
    auto later = idle.current();
    if (!later || later->square != first->square || later->frame != first->frame + 5)
        throw std::runtime_error("Idle clip did not advance");
    render();
    if (!options.screenshotPath.empty()) {
        Surface image(SDL_RenderReadPixels(rendererPtr, nullptr), SDL_DestroySurface);
        require(bool(image), "Idle screenshot");
        auto path = options.screenshotPath.parent_path() / "idle-animation.png";
        require(SDL_SavePNG(image.get(), path.u8string().c_str()), "Idle screenshot save");
    }
    // A clip ends on its own; the longest has 29 frames.
    idle.update(now + 30 * IdleAnimator::kFrameMilliseconds, true, display, 1);
    if (idle.current())
        throw std::runtime_error("Idle clip did not end");

    // Input stops a running clip.
    now += IdleAnimator::kMaxDelay * 2;
    idle.update(now, true, display, 1);
    if (!idle.current())
        throw std::runtime_error("Idle clip did not restart after the quiet period");
    SDL_Event key{};
    key.type = SDL_EVENT_KEY_DOWN;
    key.key.key = SDLK_A;
    handleEvent(key);
    if (idle.current())
        throw std::runtime_error("Key press did not stop the idle clip");

    // The gate: flat board, the Mac's turn, an open menu or dialog.
    ui.flat = true;
    bool flatBlocked = !idleAllowed();
    ui.flat = false;
    gameState.settings.whitePlayer = 1;
    bool macBlocked = !idleAllowed();
    gameState.settings.whitePlayer = 0;
    menuBar.open(kViewMenu);
    bool menuBlocked = !idleAllowed();
    menuBar.close();
    showAlert("Idle check");
    bool alertBlocked = !idleAllowed();
    dismissAlert(1);
    if (!flatBlocked || !macBlocked || !menuBlocked || !alertBlocked || !idleAllowed())
        throw std::runtime_error("Idle gate did not block");
    // Leaving the gate open again waits a full quiet period before the next clip.
    idle.update(now, false, display, 1);
    idle.update(now + 1, true, display, 1);
    idle.update(now + 2, true, display, 1);
    if (idle.current())
        throw std::runtime_error("Idle clip started without a quiet period");

    if (animation.sharedRandomState() != randomBefore)
        throw std::runtime_error("Idle animation consumed the shared RNG");
    performMenuAction(kViewMenu, kIdleAnimationsItem);
    if (idle.enabled() || idle.current())
        throw std::runtime_error("Idle Animations did not turn off");
    animation.cancel();
    gameState.settings.whitePlayer = savedWhite;
    ui.flat = savedFlat;
    gameState.session = GameSession();
}

/* Lichess flow with injected server replies; requests are recorded, never sent. */
void Application::checkLichess(const fs::path &directory) {
    auto fail = [](const std::string &what) { throw std::runtime_error("Lichess: " + what); };
    auto sent = [&](const std::string &request) {
        return std::find(lichess.connection.outbox.begin(), lichess.connection.outbox.end(),
                         request) != lichess.connection.outbox.end();
    };
    auto sentPrefix = [&](const std::string &prefix) {
        return std::any_of(lichess.connection.outbox.begin(), lichess.connection.outbox.end(),
                           [&](const std::string &r) { return r.rfind(prefix, 0) == 0; });
    };
    auto reply = [&](const std::string &tag, int status, const std::string &body) {
        LichessMessage message;
        message.tag = tag;
        message.status = status;
        message.body = body;
        handleLichessMessage(message);
    };
    auto line = [&](const std::string &stream, const std::string &body, Uint64 generation = 0) {
        LichessMessage message;
        message.kind = LichessMessage::Kind::line;
        message.tag = stream;
        message.streamGeneration =
            generation ? generation : lichess.connection.streamGeneration(stream);
        message.status = 200;
        message.body = body;
        handleLichessMessage(message);
    };
    auto state = [&](const std::string &moves, const std::string &extra = "") {
        line("game", R"({"type":"gameState","moves":")" + moves +
                         R"(","wtime":590000,"btime":600000,"winc":0,"binc":0,"status":"started")" +
                         extra + "}");
    };
    auto shot = [&](const char *name) {
        render();
        if (options.screenshotPath.empty())
            return;
        Surface image(SDL_RenderReadPixels(rendererPtr, nullptr), SDL_DestroySurface);
        require(bool(image), "Lichess screenshot");
        auto path = options.screenshotPath.parent_path() / name;
        require(SDL_SavePNG(image.get(), path.u8string().c_str()), "Lichess screenshot save");
    };
    auto click = [&](int engineSquare) {
        int display = presentation::engineToDisplay(engineSquare), row = display / 8,
            col = display % 8;
        int x = (perspective_hit_x[row * 9 + col] + perspective_hit_x[row * 9 + col + 1]) / 2;
        int y = 20 + (perspective_hit_y[row] + perspective_hit_y[row + 1]) / 2;
        handlePointerPress(x, y);
        handlePointerRelease(x, y);
    };

    animation.cancel();
    gameState.session = GameSession();
    const saveGame::BCSaveSettings savedSettings = gameState.settings;
    const bool savedFlat = ui.flat;
    ui.flat = false;
    gameState.settings.whitePlayer = 0;
    gameState.settings.blackPlayer = 1;
    gameState.settings.level = 2;
    lichess.connection.outbox.clear();

    if (menuBar.headingAt(MenuBar::headingX(kLichessMenu) + 5, 6) != kLichessMenu)
        fail("menu missing from the Modem slot");
    if (menuItemEnabled(kLichessMenu, kLichessPlayAi) ||
        menuItemEnabled(kLichessMenu, kLichessAnalyse))
        fail("play and analyse enabled before connecting or moving");

    // Connect: without a token the prompt opens together with the token page.
    performMenuAction(kLichessMenu, kLichessConnect);
    if (ui.textDialog.open) {
        if (ui.textDialog.resourceId != kTokenPrompt ||
            !sentPrefix("OPEN https://lichess.org/account/oauth/token/create"))
            fail("token prompt");
        ui.textDialog.replace("lip_Test-Token");    // '-' is not a token character...
        ui.textDialog.replace("lip_TestToken_123"); // ...so only this lands.
        if (ui.textDialog.text != "lip_TestToken_123")
            fail("token characters");
        shot("lichess-token-prompt.png");
        acceptTextDialog();
    }
    if (!sent("GET /api/account") || !lichess.connection.connecting)
        fail("account request");
    reply("account", 200, R"({"id":"tester","username":"Tester"})");
    if (!lichess.connection.connected || lichess.connection.username != "Tester" ||
        !sent("STREAM events GET /api/stream/event"))
        fail("connection");

    // Connecting lists running games in the lobby; nothing takes over the board.
    if (!sent("GET /api/account/playing?nb=50"))
        fail("running games requested");
    reply(
        "playing", 200,
        R"({"nbMyTurn":1,"nowPlaying":[{"gameId":"old1","fullId":"old1xxxx","color":"black",)"
        R"("fen":"","hasMoved":true,"isMyTurn":true,"lastMove":"e2e4","opponent":{"id":"f",)"
        R"("username":"Friend","rating":1500},"perf":"correspondence","rated":false,"rating":1500,)"
        R"("secondsLeft":86000,"source":"friend","speed":"correspondence","variant":{"key":"standard"}},)"
        R"({"gameId":"web1","fullId":"web1xxxx","color":"white","fen":"","hasMoved":true,)"
        R"("isMyTurn":false,"lastMove":"","opponent":{"id":"g","username":"Speedy"},"perf":"bullet",)"
        R"("rated":true,"rating":1500,"secondsLeft":50,"source":"pool","speed":"bullet",)"
        R"("variant":{"key":"standard"}}]})");
    if (!lichess.lobby.open || lichess.game.active || lobbyRows().size() != 2 ||
        lichess.lobby.games[1].boardPlayable)
        fail("lobby on connect");
    if (lobbyRowText(lobbyRows()[0]) != "Friend (1500) - correspondence - your move")
        fail("lobby row text");
    shot("lichess-lobby.png");
    if (menuItemEnabled(0, 0))
        fail("menus behind the lobby");
    auto press = [&](int button) {
        SDL_Rect r = lobbyButtonRect(button);
        handlePointerPress(r.x + r.w / 2, r.y + r.h / 2);
        handlePointerRelease(r.x + r.w / 2, r.y + r.h / 2);
    };
    // Keys move the selection; a bullet game can only be opened in the browser.
    lichessLobbyKey(SDLK_DOWN);
    if (std::string(lobbyButtonLabel(kLobbyOpen)) != "In Browser")
        fail("bullet game marked for the browser");
    lichessLobbyKey(SDLK_RETURN);
    const std::string &opened = lichess.connection.outbox.back();
    if (opened.rfind("OPEN ", 0) != 0 || opened.compare(opened.size() - 5, 5, "/web1") != 0)
        fail("bullet game opened in the browser");
    lichessLobbyKey(SDLK_ESCAPE);
    if (lichess.lobby.open)
        fail("Escape closes the lobby");

    // Games... reopens it; Open joins the selected game.
    performMenuAction(kLichessMenu, kLichessGames);
    if (!lichess.lobby.open)
        fail("Games... opens the lobby");
    lichess.lobby.selection = 0;
    press(kLobbyOpen);
    if (!lichess.game.active || lichess.game.color != "black" || lichess.lobby.open ||
        !sent("STREAM game GET /api/board/game/stream/old1") || !ui.rotateFlat)
        fail("open a game from the lobby (as Black, 2D board rotated)");

    // Leave Game returns to a local board without resigning.
    performMenuAction(kLichessMenu, kLichessLeave);
    if (lichess.game.active || ui.alertId != 406 ||
        sentPrefix("POST /api/board/game/old1/resign") || !sent("CLOSE game"))
        fail("leave game");
    dismissAlert(1);
    if (!menuItemEnabled(0, 0))
        fail("New Game after leaving");

    // A game Lichess refuses to stream is left and marked for the browser.
    lichessJoinGame("old1", "black", "Friend");
    const Uint64 retiredGameStream = lichess.connection.streamGeneration("game");
    LichessMessage refused;
    refused.kind = LichessMessage::Kind::closed;
    refused.tag = "game";
    refused.streamGeneration = retiredGameStream;
    refused.status = 400;
    refused.body = R"({"error":"This game cannot be played with the Board API."})";
    handleLichessMessage(refused);
    if (lichess.game.active || ui.alertId != 406 || lichess.lobby.games[0].boardPlayable)
        fail("refused game stream is left");
    dismissAlert(1);
    click(0x14); // e2: the board works again.
    if (gameState.session.selected != 0x14)
        fail("board locked after leaving an online game");
    gameState.session = GameSession();

    // Challenge a friend from the lobby, then withdraw it.
    openLichessLobby();
    press(kLobbyChallenge);
    if (!ui.textDialog.open || ui.textDialog.resourceId != kUsernamePrompt)
        fail("username prompt");
    ui.textDialog.replace("friend_1");
    acceptTextDialog();
    if (!sent("STREAM challenge POST /api/challenge/friend_1 rated=false&clock.limit=600&"
              "clock.increment=0&color=white&keepAliveStream=true") ||
        !lichess.lobby.challenging || ui.alertId != 406)
        fail("challenge sent");
    dismissAlert(1);
    if (std::string(lobbyButtonLabel(kLobbyChallenge)) != "Cancel Ch." ||
        lobbyButtonEnabled(kLobbyPlayAi))
        fail("pending challenge in the lobby");
    press(kLobbyChallenge);
    if (lichess.lobby.challenging || lichess.lobby.expectingGame || !sent("CLOSE challenge"))
        fail("challenge withdrawn");
    press(kLobbyClose);
    if (lichess.lobby.open)
        fail("Close button");

    // Analysis upload for a local game.
    game::BCMove moves[game::kMoveCapacity];
    game::legalMoves(&gameState.session.game, moves);
    gameState.session.apply(moves[0], false);
    performMenuAction(kLichessMenu, kLichessAnalyse);
    if (!sentPrefix("POST /api/import pgn="))
        fail("analysis upload");
    reply("import", 200, R"({"id":"imp1","url":"https://lichess.org/imp1"})");
    if (!sent("OPEN https://lichess.org/imp1"))
        fail("analysis page");
    gameState.session = GameSession();

    // Play the AI as White (Settings: Human White, Mac Black), level from the Level menu.
    lichess.lobby.timeControl = 0;
    performMenuAction(kLichessMenu, kLichessPlayAi);
    if (!sent("POST /api/challenge/ai level=2&clock.limit=600&clock.increment=0&color=white"))
        fail("AI challenge request");
    if (!gameState.session.apply({0x34, 0x14, 0, 6, 0}, true))
        fail("join fixture: pending local move");
    line("events", R"({"type":"gameStart","game":{"gameId":"g1","fullId":"g1xxxx","color":"white",)"
                   R"("opponent":{"id":null,"username":"AI","ai":2}}})");
    if (!lichess.game.active || !sent("STREAM game GET /api/board/game/stream/g1"))
        fail("game start");
    syncAnimation();
    if (animation.busy() || gameState.session.pending ||
        sentPrefix("POST /api/board/game/g1/move/"))
        fail("joining must not animate or send a pending local move");
    state("e2e4 e7e5");
    click(0x06);
    click(0x25);
    if (gameState.session.pending || gameState.session.past.size() != 1)
        fail("gameState before gameFull must not unlock the board");
    line("game", R"({"type":"gameFull","id":"retired","state":{"moves":"","status":"started"}})");
    if (gameState.session.past.size() != 1)
        fail("a gameFull for a previous game must not replace the board");
    line("game", R"({"type":"gameFull","id":"g1","initialFen":"invalid",)"
                 R"("state":{"moves":"","status":"started"}})");
    if (lichess.game.ready || gameState.session.past.size() != 1 || ui.alertId != 406)
        fail("an invalid gameFull must leave the board locked");
    dismissAlert(1);
    line(
        "game",
        R"({"type":"gameFull","id":"g1","initialFen":"startpos","speed":"rapid",)"
        R"("clock":{"initial":600000,"increment":0},"white":{"id":"tester","name":"Tester",)"
        R"("rating":1500},"black":{"aiLevel":2},"state":{"type":"gameState",)"
        R"("moves":"e2e4 e7e5","wtime":600000,"btime":600000,"winc":0,"binc":0,"status":"started"}})");
    if (gameState.session.past.size() != 2 || animation.busy() || gameState.session.pending)
        fail("gameFull sync without animation");

    // Fair play: no engine moves, hints or local history commands.
    if (menuItemEnabled(1, 0) || menuItemEnabled(1, 1) || menuItemEnabled(1, 3) ||
        menuItemEnabled(0, 0) || menuItemEnabled(2, 6) ||
        menuItemEnabled(kActionsMenu, kExportGifItem) ||
        !menuItemEnabled(kActionsMenu, kExportPgnItem) ||
        !menuItemEnabled(kViewMenu, kAnimationSpeedItem) ||
        menuItemEnabled(kViewMenu, kIdleAnimationsItem))
        fail("menus during an online game");
    gameState.session.computerRequested = true;
    updateComputer();
    if (computer.busy() || gameState.session.computerRequested)
        fail("engine ran during an online game");

    line("game", R"({"type":"gameState","moves":"","status":"started"})",
         retiredGameStream);
    if (gameState.session.past.size() != 2 || !lichessOwnTurn())
        fail("a state from a retired stream must not replace the board");
    handleLichessMessage(refused);
    if (!lichessOwnTurn() || ui.alertId)
        fail("closing a retired stream must not lock or leave the active game");

    // Own move: sent at commit; Auto + rapid + quiet = fast animation.
    click(0x06);
    click(0x25);
    if (gameState.session.past.size() != 3)
        fail("own move");
    syncAnimation();
    if (!sent("POST /api/board/game/g1/move/g1f3") || !animation.busy() ||
        animation.minimumSpeed != 2)
        fail("own move sent and animated fast");
    state("e2e4 e7e5 g1f3");
    if (gameState.session.past.size() != 3 || !animation.busy() || gameState.session.pending)
        fail("a matching server echo preserves the optimistic move and animation");

    // The reply arrives mid-animation; the flat board already shows it.
    state("e2e4 e7e5 g1f3 b8c6");
    if (gameState.session.past.size() != 4 || !gameState.session.pending ||
        std::memcmp(&flatViewPosition(), &gameState.session.game.position,
                    sizeof(recoveredCore::Position)) != 0)
        fail("opponent reply queued with the flat board up to date");
    // A click finishes the animation and selects at once.
    click(0x05);
    if (animation.busy() || gameState.session.pending || gameState.session.selected != 0x05)
        fail("click during animation");
    gameState.session.selected = -1;

    // Server echo of an own move does not animate; an opponent capture under Auto/rapid
    // appears at once.
    state("e2e4 e7e5 g1f3 b8c6 f1b5");
    if (gameState.session.past.size() != 5 || gameState.session.pending)
        fail("own move echo");
    state("e2e4 e7e5 g1f3 b8c6 f1b5 c6d4");
    finishLichessAnimation();
    state("e2e4 e7e5 g1f3 b8c6 f1b5 c6d4 f3d4");
    state("e2e4 e7e5 g1f3 b8c6 f1b5 c6d4 f3d4 e5d4");
    if (gameState.session.past.size() != 8 || gameState.session.pending || animation.busy())
        fail("opponent capture shown at once");
    long long clock = lichessClock(true);
    if (clock > 590000 || clock < 580000)
        fail("white clock");
    if (formatLichessClock(lichessClock(false)) != "10:00")
        fail("black clock");
    menuBar.open(kLichessMenu);
    shot("lichess-game.png");
    menuBar.close();

    // A jump of several moves (or a mismatch) rebuilds without animation.
    state("e2e4 e7e5 g1f3 b8c6 f1b5 c6d4 f3d4 e5d4 e1g1 g8f6 d2d3");
    if (gameState.session.past.size() != 11 || gameState.session.pending)
        fail("multi-move resync");

    // Draw offer from the opponent, accepted.
    state("e2e4 e7e5 g1f3 b8c6 f1b5 c6d4 f3d4 e5d4 e1g1 g8f6 d2d3", R"(,"bdraw":true)");
    if (ui.alertId != 402 || ui.confirmAction != kConfirmAcceptDraw)
        fail("draw offer prompt");
    dismissAlert(1);
    if (!sent("POST /api/board/game/g1/draw/yes"))
        fail("draw accepted");

    // Resign through the menu.
    performMenuAction(kLichessMenu, kLichessResign);
    if (ui.alertId != 402 || ui.confirmAction != kConfirmResign)
        fail("resign confirmation");
    dismissAlert(1);
    if (!sent("POST /api/board/game/g1/resign"))
        fail("resign request");
    line("game",
         R"({"type":"gameState","moves":"e2e4 e7e5 g1f3 b8c6 f1b5 c6d4 f3d4 e5d4 e1g1 g8f6 d2d3",)"
         R"("wtime":500000,"btime":600000,"winc":0,"binc":0,"status":"resign","winner":"black"})");
    if (lichess.game.active || ui.alertId != 406 ||
        ui.message != "Lichess AI level 2 wins by resignation." || !sent("CLOSE game"))
        fail("game end");
    dismissAlert(1);
    if (gameState.session.past.size() != 11 || !menuItemEnabled(0, 0))
        fail("finished game stays on the board");
    const fs::path resultPath = directory / "lichess-result.pgn";
    exportPgnFile(resultPath);
    std::ifstream resultFile(resultPath);
    std::string recorded((std::istreambuf_iterator<char>(resultFile)),
                         std::istreambuf_iterator<char>{});
    if (recorded.find("[Result \"0-1\"]") == std::string::npos ||
        recorded.rfind(" 0-1\n") != recorded.size() - 5)
        fail("PGN records the resignation result");
    performMenuAction(kLichessMenu, kLichessAnalyse);
    if (lichess.connection.outbox.back().size() < 3 ||
        lichess.connection.outbox.back().compare(lichess.connection.outbox.back().size() - 3, 3,
                                                 "/g1") != 0)
        fail("finished game opens on Lichess");

    // An incoming challenge opens the lobby with it selected; Decline answers it.
    line("events", R"({"type":"challenge","challenge":{"id":"ch1","direction":"in","rated":false,)"
                   R"("speed":"rapid","color":"random","challenger":{"id":"x","name":"Opponent"},)"
                   R"("timeControl":{"type":"clock","limit":600,"increment":0,"show":"10+0"}}})");
    if (!lichess.lobby.open || !lobbyRows()[size_t(lichess.lobby.selection)].challenge ||
        lobbyRowText(lobbyRows()[size_t(lichess.lobby.selection)]) !=
            "Challenge from Opponent: 10+0 casual" ||
        std::string(lobbyButtonLabel(kLobbyOpen)) != "Accept")
        fail("incoming challenge in the lobby");
    press(kLobbyDecline);
    if (!sent("POST /api/challenge/ch1/decline reason=generic") ||
        !lichess.lobby.challenges.empty())
        fail("challenge declined");
    press(kLobbyClose);

    performMenuAction(kLichessMenu, kLichessConnect);
    if (lichess.connection.connected || !sent("CLOSE events"))
        fail("disconnect");

    lichess = LichessState("http://127.0.0.1:8080/");
    if (lichess.connection.usesKeychain())
        fail("test server must not use the Lichess Keychain entry");
    lichess.connection.offline = true;
    performMenuAction(kLichessMenu, kLichessConnect);
    if (!ui.alertId || ui.textDialog.open || !lichess.connection.outbox.empty())
        fail("test server without a test token must not open the production token page");
    dismissAlert(1);
    lichess.game.onlineSession = true;
    lichess.game.id = "fixture";
    performMenuAction(kLichessMenu, kLichessAnalyse);
    if (!sent("OPEN http://127.0.0.1:8080/fixture"))
        fail("test game opens on the configured server");

    animation.cancel();
    animation.minimumSpeed = 1;
    lichess = LichessState();
    lichess.connection.offline = true;
    ui.rotateFlat = false;
    gameState.session = GameSession();
    gameState.settings = savedSettings;
    ui.flat = savedFlat;
}

void Application::checkPgnImportAndGifExport(const fs::path &directory) {
    auto writeText = [](const fs::path &path, const char *text) {
        std::ofstream out(path, std::ios::binary);
        require(bool(out << text), "Write import fixture");
    };
    // A finished game loads at its final position without the resetting ending alert.
    writeText(directory / "mate.pgn",
              "[White \"Smoke\"]\n1. e4 e5 2. Bc4 Nc6 3. Qh5 Nf6 4. Qxf7# 1-0\n");
    receiveFileResult({FileOperation::importPgn, (directory / "mate.pgn").u8string(), {}});
    if (ui.alertId || gameState.session.past.size() != 7 || !gameState.session.endingAnnounced ||
        gameState.session.game.position.board[0x65].piece != 2 ||
        gameState.session.computerRequested)
        throw std::runtime_error("PGN import did not load the game");
    finishTurn();
    if (ui.alertId)
        throw std::runtime_error("Imported finished game raised an ending alert");

    const auto pgnPath = directory / fs::u8path(u8"game \u68cb.pgn");
    auto otherFile = pgnPath;
    otherFile += ".tmp";
    writeText(pgnPath, "old PGN");
    writeText(otherFile, "keep");
    receiveFileResult({FileOperation::exportPgn, pgnPath.u8string(), {}});
    if (ui.alertId || std::ifstream(pgnPath).get() != '[' ||
        std::ifstream(otherFile).get() != 'k')
        throw std::runtime_error("PGN replacement clobbered an unrelated temporary file");

    // Export the 3D view from a flat live board, including capture and mate.
    fs::path gifPath = directory / "mate.gif";
    writeText(gifPath, "old GIF");
    bool savedFlat = ui.flat, savedFast = animation.fast;
    ui.flat = true;
    animation.begin(gameState.session.past.back().position,
                    gameState.session.game.history[gameState.session.game.historyCount - 1],
                    ui.flat);
    animation.finishImmediately();
    SDL_Texture *previousTarget = SDL_GetRenderTarget(rendererPtr);
    game::BCGame before = gameState.session.past[1];
    gameState.session.past[1] = gameState.session.past.front();
    if (exportGifFile(gifPath) || !ui.alertId || std::ifstream(gifPath).peek() != 'o')
        throw std::runtime_error("Failed GIF export overwrote the destination");
    dismissAlert(1);
    gameState.session.past[1] = before;
    if (exportGifFile(directory / "mate") < 40 || ui.alertId)
        throw std::runtime_error("GIF export failed");
    if (gifProgressFrames < 3)
        throw std::runtime_error("GIF export showed no progress");
    auto readBytes = [](const fs::path &path) {
        std::ifstream in(path, std::ios::binary);
        return std::string(std::istreambuf_iterator<char>{in}, std::istreambuf_iterator<char>{});
    };
    const std::string single = readBytes(gifPath);
    if (single.compare(0, 6, "GIF89a") != 0)
        throw std::runtime_error("GIF export wrote too little");
    if (!animation.displays(gameState.session.game.position, ui.flat) || animation.busy() ||
        animation.fast != savedFast || SDL_GetRenderTarget(rendererPtr) != previousTarget ||
        gameState.session.past.size() != 7)
        throw std::runtime_error("GIF export changed live state");
    setBothBoards(true);
    const fs::path dualPath = directory / "mate-both.gif";
    if (!exportGifFile(dualPath) || ui.alertId || readBytes(dualPath) != single)
        throw std::runtime_error("GIF export differs between views");
    setBothBoards(false);
    ui.flat = savedFlat;

    // Export GIF first asks for a side, defaulting to the side the board is viewed from.
    // Cancel (click or Escape) leaves no file dialog behind; a side is kept for the export.
    const bool savedRotate = ui.rotateFlat, savedAuto = ui.autoRotate, savedRotate3D = ui.rotate3D;
    ui.autoRotate = false;
    ui.rotateFlat = true;
    ui.rotate3D = false;
    ui.flat = false;
    for (bool dual : {false, true}) {
        setBothBoards(dual);
        performMenuAction(kActionsMenu, kExportGifItem);
        if (ui.alertId != kGifSideAlert || gifPromptDefaultBlack)
            throw std::runtime_error("GIF default should follow the visible 3D board");
        gifSidePromptKey(SDLK_ESCAPE);
    }
    ui.rotate3D = true;
    performMenuAction(kActionsMenu, kExportGifItem);
    if (ui.alertId != kGifSideAlert || !gifPromptDefaultBlack)
        throw std::runtime_error("GIF default should follow the rotated 3D board");
    gifSidePromptKey(SDLK_ESCAPE);
    setBothBoards(false);
    ui.flat = true;
    ui.rotate3D = false;
    performMenuAction(kActionsMenu, kExportGifItem);
    if (ui.alertId != kGifSideAlert || !gifPromptDefaultBlack || ui.fileWaiting)
        throw std::runtime_error("GIF side prompt did not open from Black's view");
    if (!options.screenshotPath.empty()) {
        render();
        Surface image(SDL_RenderReadPixels(rendererPtr, nullptr), SDL_DestroySurface);
        require(bool(image), "GIF side prompt screenshot");
        auto shot = options.screenshotPath.parent_path() / "gif-side-prompt.png";
        require(SDL_SavePNG(image.get(), shot.u8string().c_str()), "GIF side prompt save");
    }
    handlePointerPress(0, 30); // Outside the buttons: nothing happens.
    handlePointerRelease(0, 30);
    if (ui.alertId != kGifSideAlert)
        throw std::runtime_error("GIF side prompt closed on a stray click");
    {
        // Cancel is the leftmost of the three buttons (see sidePromptButton).
        const int boxX = (boardLayout.viewWidth() - 300) / 2, boxY = 20 + (320 - 92) / 2;
        const int cancelX = boxX + 300 - 14 - 3 * 64 - 2 * 12 + 10, cancelY = boxY + 92 - 12 - 10;
        handlePointerPress(cancelX, cancelY);
        handlePointerRelease(cancelX, cancelY);
    }
    if (ui.alertId || ui.fileWaiting)
        throw std::runtime_error("GIF side prompt Cancel failed");
    ui.rotateFlat = false;
    performMenuAction(kActionsMenu, kExportGifItem);
    if (ui.alertId != kGifSideAlert || gifPromptDefaultBlack)
        throw std::runtime_error("GIF side prompt did not default to White");
    SDL_Event escape{};
    escape.type = SDL_EVENT_KEY_DOWN;
    escape.key.key = SDLK_ESCAPE;
    handleEvent(escape);
    if (ui.alertId || ui.fileWaiting)
        throw std::runtime_error("GIF side prompt Escape failed");
    ui.rotateFlat = savedRotate;
    ui.autoRotate = savedAuto;
    ui.rotate3D = savedRotate3D;
    ui.flat = savedFlat;

    // From Black's side the export is a different, valid recording of the same game, and
    // the live state is again untouched.
    gifFromBlack = true;
    fs::path blackPath = options.screenshotPath.empty()
                             ? directory / "mate-black.gif"
                             : options.screenshotPath.parent_path() / "smoke-export-black.gif";
    const auto randomBefore = animation.sharedRandomState();
    const bool mirrorBefore = animation.mirror3D;
    const int blackFrames = exportGifFile(blackPath);
    gifFromBlack = false;
    std::string black = readBytes(blackPath);
    if (blackFrames < 40 || ui.alertId || black.compare(0, 6, "GIF89a") != 0 || black == single)
        throw std::runtime_error("GIF export from Black's side failed");
    if (animation.sharedRandomState() != randomBefore || animation.busy() ||
        animation.mirror3D != mirrorBefore || SDL_GetRenderTarget(rendererPtr) != previousTarget ||
        gameState.session.past.size() != 7)
        throw std::runtime_error("Black GIF export changed live state");

    // The imported moves are ordinary history: Take Back reopens the game.
    performMenuAction(1, 1);
    if (gameState.session.past.size() != 6 || gameState.session.endingAnnounced)
        throw std::runtime_error("Take Back after PGN import failed");
    performMenuAction(1, 2);
    finishTurn();
    if (ui.alertId || animation.busy() || gameState.session.past.size() != 7 ||
        !gameState.session.endingAnnounced)
        throw std::runtime_error("Replay did not restore the imported ending");

    // A bad file reports the move and leaves the current game alone.
    writeText(directory / "bad.pgn", "1. e4 e5 2. Ke3 *\n");
    receiveFileResult({FileOperation::importPgn, (directory / "bad.pgn").u8string(), {}});
    if (!ui.alertId || ui.message != "Unable to import PGN. Illegal move: 2. Ke3" ||
        gameState.session.past.size() != 7)
        throw std::runtime_error("Invalid PGN was not rejected");
    dismissAlert(1);
}

void Application::preparePromotionPosition() {
    gameState.session.game = {};
    gameState.session.game.position.opponent = 1;
    recoveredCore::insertPiece(&gameState.session.game.position, 1, 0, 4);
    recoveredCore::insertPiece(&gameState.session.game.position, 1, 1, 0x74);
    recoveredCore::insertPiece(&gameState.session.game.position, 6, 0, 0x60);
    recoveredCore::calculatePieceLists(&gameState.session.game.position);
}

void Application::checkPromotionSelection() {
    gameState.session = GameSession();
    preparePromotionPosition();
    gameState.session.click(presentation::engineToDisplay(0x60));
    gameState.session.click(presentation::engineToDisplay(0x70));
    if (gameState.session.promotion.size() != 4)
        throw std::runtime_error("Promotion chooser failed");
    syncAnimation();
    animation.finishImmediately();
    handlePointerPress(200, 150);
    if (gameState.session.game.position.board[0x70].piece != 2)
        throw std::runtime_error("Promotion selection failed");
    syncAnimation();
    animation.finishImmediately();
    gameState.session = GameSession();
}

void Application::checkMenuTracking() {
    // Native MenuSelect adapter regression (original call 0x103f6): use event handlers.
    handlePointerPress(MenuBar::headingX(0), 6);
    assert(menuBar.selection().menu == 0 && !ui.alertId);
    menuBar.track(MenuBar::headingX(2), 6, boardLayout.viewWidth());
    assert(menuBar.selection().menu == 2 && menuBar.selection().item == -1);
    bool soundBefore = animation.soundEnabled;
    menuBar.track(MenuBar::headingX(2) + 20, 26, boardLayout.viewWidth());
    assert(menuBar.selection().item == 0 && animation.soundEnabled == soundBefore);
    handlePointerRelease(MenuBar::headingX(2) + 20, 26);
    assert(menuBar.selection().menu == -1 && animation.soundEnabled != soundBefore);
    animation.soundEnabled = soundBefore;
    double speedBefore = animation.speed;
    const int viewHeading = MenuBar::headingX(kViewMenu);
    const int actionsHeading = viewHeading + MenuBar::headingWidth(kViewMenu);
    assert(menuBar.headingAt(viewHeading, 6) == kViewMenu);
    assert(menuBar.headingAt(actionsHeading, 6) == kActionsMenu);
    assert(std::strcmp(menuResource(kViewMenu).title, "View") == 0);
    if (lichessMenuVisible())
        assert(menuBar.headingAt(actionsHeading + MenuBar::headingWidth(kActionsMenu), 6) ==
               kLichessMenu);
    assert(menuResource(kActionsMenu).count == 3);
    const int speedItemX = MenuBar::popupLeft(kViewMenu, boardLayout.viewWidth()) + 20;
    const auto speedPopup = MenuBar::speedMenuBounds(boardLayout.viewWidth());
    const int speedRow = speedPopup.y + 4;
    const int speedChoiceX = speedPopup.x + 20;
    assert(speedPopup.x >= 0 && speedPopup.x + speedPopup.w <= boardLayout.viewWidth());
    assert(menuResource(0).items == menu_401 && menuResource(2).items == menu_403);
    constexpr double speeds[] = {1.0, 1.25, 1.5, 1.75, 2.0};
    for (int choice = 0; choice < 5; ++choice) {
        handlePointerPress(viewHeading, 6);
        double before = animation.speed;
        menuBar.track(speedItemX, speedRow, boardLayout.viewWidth());
        assert(menuBar.selection().item == kAnimationSpeedItem && animation.speed == before);
        // Keep the parent open on release, then click in the speed submenu.
        handlePointerRelease(speedItemX, speedRow);
        assert(menuBar.selection().menu == kViewMenu &&
               menuBar.selection().item == kAnimationSpeedItem && animation.speed == before);
        int x = speedChoiceX, y = speedRow + choice * 18;
        menuBar.track(x, y, boardLayout.viewWidth());
        assert(menuBar.selection().menu == kViewMenu &&
               menuBar.selection().item == kAnimationSpeedItem && animation.speed == before);
        render();
        if (choice == 2 && !options.screenshotPath.empty()) {
            Surface image(SDL_RenderReadPixels(rendererPtr, nullptr), SDL_DestroySurface);
            require(bool(image), "Speed submenu screenshot");
            auto path = options.screenshotPath.parent_path() / "animation-speed-menu.png";
            require(SDL_SavePNG(image.get(), path.u8string().c_str()),
                    "Speed submenu screenshot save");
        }
        handlePointerPress(x, y);
        handlePointerRelease(x, y);
        assert(menuBar.selection().menu == -1 && animation.speed == speeds[choice]);
    }
    // Hover across both popups while held; leaving the popup must cancel selection.
    handlePointerPress(viewHeading, 6);
    menuBar.track(speedItemX, speedRow, boardLayout.viewWidth());
    menuBar.track(speedChoiceX, speedRow + 2 * 18, boardLayout.viewWidth());
    handlePointerRelease(speedChoiceX, speedRow + 2 * 18);
    assert(menuBar.selection().menu == -1 && animation.speed == 1.5);
    handlePointerPress(viewHeading, 6);
    menuBar.track(speedItemX, speedRow, boardLayout.viewWidth());
    menuBar.track(speedChoiceX, speedRow + 4 * 18, boardLayout.viewWidth());
    handlePointerRelease(500, 300);
    assert(menuBar.selection().menu == -1 && animation.speed == 1.5);
    handlePointerPress(viewHeading, 6);
    menuBar.track(speedItemX, speedRow, boardLayout.viewWidth());
    menuBar.track(MenuBar::headingX(0), 6, boardLayout.viewWidth());
    handlePointerRelease(MenuBar::headingX(0),
                         6); // Dragging back onto a title leaves that menu open.
    assert(menuBar.selection().menu == 0 && menuBar.selection().item == -1 &&
           animation.speed == 1.5);
    handlePointerPress(MenuBar::headingX(0), 6);
    handlePointerRelease(MenuBar::headingX(0), 6);
    assert(menuBar.selection().menu == -1 && animation.speed == 1.5);
    handlePointerPress(viewHeading, 6);
    menuBar.track(speedItemX, speedRow, boardLayout.viewWidth());
    SDL_Event escape{};
    escape.type = SDL_EVENT_KEY_DOWN;
    escape.key.key = SDLK_ESCAPE;
    handleEvent(escape);
    assert(menuBar.selection().menu == -1 && menuBar.selection().item == -1 &&
           menuBar.selection().speed == -1 && animation.speed == 1.5);
    animation.speed = speedBefore;
    handlePointerPress(MenuBar::headingX(1), 6);
    menuBar.track(MenuBar::headingX(1) + 20, 26 + 18,
                  boardLayout.viewWidth()); // Undo unavailable with empty history.
    assert(menuBar.selection().item == -1 && gameState.session.past.empty());
    handlePointerRelease(MenuBar::headingX(1) + 20, 26 + 18);
    assert(menuBar.selection().menu == -1 && gameState.session.past.empty() && !ui.alertId);
    handlePointerPress(MenuBar::headingX(0), 6);
    menuBar.track(500, 300, boardLayout.viewWidth());
    handlePointerRelease(500, 300);
    assert(menuBar.selection().menu == -1 && !ui.alertId);
    // Click-to-open: releasing the heading keeps the menu open for a second click.
    handlePointerPress(MenuBar::headingX(0), 6);
    handlePointerRelease(MenuBar::headingX(0), 6);
    assert(menuBar.selection().menu == 0 && menuBar.selection().item == -1 && !ui.alertId);
    menuBar.track(MenuBar::headingX(0) + 20, 26,
                  boardLayout.viewWidth()); // Hover without the button highlights rows.
    assert(menuBar.selection().menu == 0 && menuBar.selection().item == 0);
    menuBar.track(MenuBar::headingX(2), 6,
                  boardLayout.viewWidth()); // Moving over another title switches menus.
    assert(menuBar.selection().menu == 2 && menuBar.selection().item == -1);
    soundBefore = animation.soundEnabled;
    handlePointerPress(MenuBar::headingX(2) + 20, 26);
    assert(menuBar.selection().menu == 2 && animation.soundEnabled == soundBefore);
    handlePointerRelease(MenuBar::headingX(2) + 20, 26);
    assert(menuBar.selection().menu == -1 && animation.soundEnabled != soundBefore);
    animation.soundEnabled = soundBefore;
    // Clicking the open title again closes it.
    handlePointerPress(MenuBar::headingX(0), 6);
    handlePointerRelease(MenuBar::headingX(0), 6);
    handlePointerPress(MenuBar::headingX(0), 6);
    handlePointerRelease(MenuBar::headingX(0), 6);
    assert(menuBar.selection().menu == -1 && !ui.alertId);
    // A press outside dismisses the menu, even if the pointer returns before release.
    int selectedBefore = gameState.session.selected;
    handlePointerPress(MenuBar::headingX(0), 6);
    handlePointerRelease(MenuBar::headingX(0), 6);
    handlePointerPress(500, 300);
    menuBar.track(MenuBar::headingX(0) + 20, 26, boardLayout.viewWidth());
    handlePointerRelease(MenuBar::headingX(0) + 20, 26);
    assert(menuBar.selection().menu == -1 && gameState.session.selected == selectedBefore &&
           !ui.alertId);
    handlePointerPress(MenuBar::headingX(0), 6);
    handlePointerRelease(MenuBar::headingX(0), 6);
    SDL_Event focusLost{};
    focusLost.type = SDL_EVENT_WINDOW_FOCUS_LOST;
    handleEvent(focusLost);
    handlePointerRelease(MenuBar::headingX(0) + 20, 26);
    assert(menuBar.selection().menu == -1 && !menuBar.isSticky() && !ui.alertId);
    // Click View, click Animation Speed, click a speed.
    speedBefore = animation.speed;
    handlePointerPress(viewHeading, 6);
    handlePointerRelease(viewHeading, 6);
    handlePointerPress(speedItemX, speedRow);
    handlePointerRelease(speedItemX, speedRow);
    assert(menuBar.selection().menu == kViewMenu &&
           menuBar.selection().item == kAnimationSpeedItem);
    const int doubleSpeedRow = speedRow + 4 * 18;
    handlePointerPress(speedChoiceX, doubleSpeedRow);
    handlePointerRelease(speedChoiceX, doubleSpeedRow);
    assert(menuBar.selection().menu == -1 && animation.speed == 2.0);
    animation.speed = speedBefore;
}

void Application::checkGameDialogs() {
    const SmokeDirectory temporary("battlechess-ui");
    checkSavedGameDialogs(temporary.path);
    checkBoardSetup();
    checkCheckmateReset();
    checkStalemateReset();
    checkPgnImportAndGifExport(temporary.path);
    checkLichess(temporary.path);
    resetGame();
    performMenuAction(0, 4);
}

void Application::checkSavedGameDialogs(const fs::path &temporary) {
    gameState.session.click(52);
    gameState.session.click(36);
    syncAnimation();
    animation.finishImmediately();
    const auto newSave = temporary / fs::u8path(u8"saved game \u68cb");
    receiveFileResult({FileOperation::save, newSave.u8string(), {}});
    assert(!ui.alertId && fs::file_size(savedGame.path()) == 78);
    auto path = savedGame.path();
    require(bool(std::fstream(path, std::ios::in | std::ios::out | std::ios::binary).put('X')),
            "Set an opaque byte in the saved game");
    checkNewGameConfirmation();
    assert(savedGame.path().empty());
    receiveFileResult({FileOperation::open, path.u8string(), {}});
    assert(!ui.alertId && gameState.session.game.position.board[0x34].piece == 6 &&
           gameState.session.past.empty());
    receiveFileResult({FileOperation::save, (path / "unwritable").u8string(), {}});
    assert(ui.alertId == 406 && savedGame.path() == path);
    dismissAlert(1);
    saveGame(path);
    assert(!ui.alertId && std::ifstream(path, std::ios::binary).get() == 'X');
    auto before = gameState.session.game.position;
    receiveFileResult({FileOperation::open, (temporary / "missing").u8string(), {}});
    assert(ui.alertId == 406 && savedGame.path() == path &&
           gameState.session.game.position.board[0x34].piece == before.board[0x34].piece);
    dismissAlert(1);
}

void Application::checkNewGameConfirmation() {
    performMenuAction(0, 0);
    assert(ui.alertId == 402);
    // Native regression for ModalDialog/TrackControl: Down must not commit.
    handlePointerPress(158, 174);
    assert(ui.alertId == 402 && gameState.session.game.position.board[0x34].piece == 6);
    handlePointerRelease(0, 0); // Releasing outside cancels the press, not the dialog.
    assert(ui.alertId == 402 && gameState.session.game.position.board[0x34].piece == 6);
    handlePointerPress(158, 174);
    handlePointerRelease(311, 174); // Dragging OK onto Cancel cannot activate Cancel.
    assert(ui.alertId == 402 && gameState.session.game.position.board[0x34].piece == 6);
    handlePointerPress(311, 174);
    menuBar.track(0, 0, boardLayout.viewWidth());
    handlePointerRelease(311, 174); // Leave and re-enter the captured button.
    assert(!ui.alertId && gameState.session.game.position.board[0x34].piece == 6);
    performMenuAction(0, 0);
    dismissAlert(2);
    assert(gameState.session.game.position.board[0x34].piece == 6);
    performMenuAction(0, 0);
    dismissAlert(1);
    assert(gameState.session.game.position.board[0x14].piece == 6);
}

void Application::checkBoardSetup() {
    performMenuAction(0, 4);
    assert(ui.editing && ui.flat);
    performMenuAction(5, 0);
    assert(ui.alertId == 402);
    dismissAlert(1);
    performMenuAction(5, 2);
    assert(ui.editing && ui.alertId == 406);
    dismissAlert(1);
    performMenuAction(5, 1);
    performMenuAction(5, 2);
    assert(!ui.editing && !ui.alertId && gameState.session.game.position.board[0x34].piece == 6);
}

void Application::checkCheckmateReset() {
    resetGame();
    for (auto pair : std::initializer_list<std::pair<int, int>>{
             {0x15, 0x25}, {0x64, 0x44}, {0x16, 0x36}, {0x73, 0x37}}) {
        gameState.session.click(presentation::engineToDisplay(pair.first));
        gameState.session.click(presentation::engineToDisplay(pair.second));
        syncAnimation();
        animation.finishImmediately();
    }
    finishTurn();
    assert(gameState.session.mateAnimationDone);
    animation.finishImmediately();
    finishTurn();
    assert(ui.alertId == 406 && ui.message == "Check and mate.");
    dismissAlert(1);
    // The finished game stays on the board: exportable, frozen, until New Game.
    assert(!ui.alertId && gameState.session.mateAnimationDone &&
           gameState.session.endingAnnounced && gameState.session.past.size() == 4 &&
           gameState.session.game.position.board[0x37].piece == 2);
    assert(menuItemEnabled(kActionsMenu, kExportPgnItem) &&
           menuItemEnabled(kActionsMenu, kExportGifItem) && menuItemEnabled(1, 1));
    gameState.session.click(presentation::engineToDisplay(0x14));
    handlePointerPress(250, 200);
    assert(gameState.session.past.size() == 4);
    performMenuAction(0, 0);
    assert(ui.alertId == 402);
    dismissAlert(1);
    assert(!gameState.session.mateAnimationDone && !gameState.session.endingAnnounced &&
           gameState.session.past.empty() &&
           gameState.session.game.position.board[0x14].piece == 6);
}

void Application::checkStalemateReset() {
    resetGame();
    gameState.session.game = {};
    gameState.session.game.position.side = 1;
    gameState.session.game.position.opponent = 0;
    recoveredCore::insertPiece(&gameState.session.game.position, 1, 1, 0x70);
    recoveredCore::insertPiece(&gameState.session.game.position, 1, 0, 0x52);
    recoveredCore::insertPiece(&gameState.session.game.position, 2, 0, 0x51);
    recoveredCore::calculatePieceLists(&gameState.session.game.position);
    finishTurn();
    assert(ui.alertId == 406 && ui.message == "Stalemate. How boring!");
    dismissAlert(1);
    assert(!ui.alertId && gameState.session.endingAnnounced &&
           gameState.session.game.position.board[0x51].piece == 2);
}

void Application::queueFocusLossEvents() {
    performMenuAction(5, 0);
    assert(ui.alertId == 402);
    // Native integration: send real queued SDL events through the main dispatcher.
    SDL_Event down{};
    down.type = SDL_EVENT_MOUSE_BUTTON_DOWN;
    down.button.windowID = SDL_GetWindowID(window);
    down.button.button = SDL_BUTTON_LEFT;
    down.button.x = 2 * 158;
    down.button.y = 2 * 174;
    require(SDL_PushEvent(&down), "Push dialog press");
    SDL_Event lost{};
    lost.type = SDL_EVENT_WINDOW_FOCUS_LOST;
    lost.window.windowID = down.button.windowID;
    require(SDL_PushEvent(&lost), "Push focus loss");
    down.type = SDL_EVENT_MOUSE_BUTTON_UP;
    require(SDL_PushEvent(&down), "Push cancelled release");
}

void Application::checkFocusLossAndQueueAboutEvents() {
    assert(ui.alertId == 402); // Focus loss must cancel the queued OK press.
    dismissAlert(2);
    performMenuAction(5, 2);
    performMenuAction(4, 0);
    assert(ui.alertId == 400);
    const auto &about = *findResourceDialog(400, ResourceDialogKind::alert);
    const auto &button = original_dialog_items[about.first];
    assert(button.type == 4);
    SDL_Event down{};
    down.type = SDL_EVENT_MOUSE_BUTTON_DOWN;
    down.button.windowID = SDL_GetWindowID(window);
    down.button.button = SDL_BUTTON_LEFT;
    down.button.x = 2 * about.left + button.left + button.right;
    down.button.y = 2 * about.top + button.top + button.bottom;
    require(SDL_PushEvent(&down), "Push About press");
    down.type = SDL_EVENT_MOUSE_BUTTON_UP;
    require(SDL_PushEvent(&down), "Push About release");
}

void Application::checkAboutAndPromotionWalk() {
    assert(!ui.alertId); // The queued mouse release must close About.
    resetGame();
    ui.flat = false;
    preparePromotionPosition();
    gameState.session.click(presentation::engineToDisplay(0x60));
    gameState.session.click(presentation::engineToDisplay(0x70));
    syncAnimation();
    animation.finishImmediately();
    assert(gameState.session.promotionWalk &&
           gameState.session.game.position.board[0x60].piece == 6 &&
           animation.scene.board[presentation::engineToDisplay(0x70)]);
}

void Application::checkThinkingTime() {
    animation.cancel();
    gameState.session = GameSession();
    for (int level = 0; level <= 9; ++level) {
        performMenuAction(3, level);
        assert(gameState.settings.level == level);
    }
    performMenuAction(3, 10);
    assert(ui.textDialog.open && ui.textDialog.text == "21");
    ui.textDialog.replace("10001");
    int32_t secondsBeforeClick = gameState.thinkingTime.seconds;
    handlePointerPress(200, 168); // DLOG403 item1, independently read from the original DITL.
    assert(ui.textDialog.open && gameState.thinkingTime.seconds == secondsBeforeClick);
    handlePointerRelease(200, 168);
    assert(!ui.textDialog.open && gameState.thinkingTime.seconds == 600000 &&
           gameState.settings.level == 10);
    performMenuAction(3, 10);
    handleTextKey(SDLK_BACKSPACE, SDL_KMOD_NONE);
    ui.textDialog.replace("0");
    handleTextKey(SDLK_RETURN, SDL_KMOD_NONE);
    assert(gameState.thinkingTime.seconds == 60);
    auto temporary =
        fs::temp_directory_path() / ("battlechess-time-" + std::to_string(SDL_GetTicksNS()));
    saveGame(temporary);
    performMenuAction(3, 2);
    receiveFileResult({FileOperation::open, temporary.u8string(), {}});
    std::error_code error;
    fs::remove(temporary, error);
    savedGame.reset();
    assert(ui.textDialog.open && gameState.settings.level == 10 && ui.textDialog.text == "1");
    ui.textDialog.replace("12");
    handleTextKey(SDLK_HOME, SDL_KMOD_NONE);
    handleTextKey(SDLK_DELETE, SDL_KMOD_NONE);
    assert(ui.textDialog.text == "2");
    handleTextKey(SDLK_RETURN, SDL_KMOD_NONE);
    assert(gameState.thinkingTime.seconds == 120);
    performMenuAction(3, 10);
}

void Application::checkComputerPlay() {
    acceptTextDialog();
    resetGame();
    performMenuAction(3, 0);

    checkLoadedPlayerModes();
    checkForcedComputerMove();
    checkMoveHintAndHistory();
    checkComputerForceAndReset();
    performMenuAction(2, 2);
    performMenuAction(2, 5);
}

void Application::checkLoadedPlayerModes() {
    auto humanSave =
        fs::temp_directory_path() / ("battlechess-human-" + std::to_string(SDL_GetTicksNS()));
    saveGame(humanSave);
    performMenuAction(2, 3);
    receiveFileResult({FileOperation::open, humanSave.u8string(), {}});
    std::error_code humanSaveError;
    fs::remove(humanSave, humanSaveError);
    savedGame.reset();
    assert(gameState.settings.whitePlayer == 0 && gameState.session.computerRequested &&
           !gameState.session.bookEligible);
    performMenuAction(2, 3);
    auto computerSave =
        fs::temp_directory_path() / ("battlechess-computer-" + std::to_string(SDL_GetTicksNS()));
    saveGame(computerSave);
    performMenuAction(2, 2);
    receiveFileResult({FileOperation::open, computerSave.u8string(), {}});
    std::error_code computerSaveError;
    fs::remove(computerSave, computerSaveError);
    savedGame.reset();
    assert(gameState.settings.whitePlayer == 1 && !gameState.session.computerRequested &&
           !gameState.session.bookEligible);
}

void Application::checkForcedComputerMove() {
    performMenuAction(1, 0);
    assert(gameState.settings.whitePlayer == 1 && gameState.session.computerRequested);
    updateComputer();
    waitForComputerResult();
    assert(!computer.busy() && gameState.session.past.size() == 1 && gameState.session.pending);
    syncAnimation();
    animation.finishImmediately();
}

void Application::checkMoveHintAndHistory() {
    performMenuAction(2, 2);
    assert(gameState.settings.whitePlayer == 0);
    auto beforeHint = gameState.session.game;
    performMenuAction(1, 3);
    waitForComputerResult();
    assert(!computer.busy() && gameState.hint &&
           !std::memcmp(&beforeHint, &gameState.session.game, sizeof(beforeHint)));
    performMenuAction(1, 1);
    assert(!gameState.session.computerRequested && !gameState.hint);
    performMenuAction(1, 2);
    assert(!gameState.session.computerRequested);
}

void Application::checkComputerForceAndReset() {
    performMenuAction(2, 6);
    updateComputer();
    performMenuAction(1, 0);
    waitForComputerResult();
    assert(!computer.busy() && gameState.session.past.size() == 2 && gameState.session.pending);
    syncAnimation();
    animation.finishImmediately();
    performMenuAction(2, 3);
    updateComputer();
    performMenuAction(0, 0);
    assert(ui.alertId == 402);
    dismissAlert(1);
    assert(!computer.busy() && gameState.session.past.empty() && gameState.session.bookEligible);
}

void Application::waitForComputerResult() {
    const Uint64 deadline = SDL_GetTicks() + kComputerCheckTimeoutMs;
    while (computer.busy() && SDL_GetTicks() < deadline) {
        updateComputer();
        SDL_Delay(1);
    }
}
