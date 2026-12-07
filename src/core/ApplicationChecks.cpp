#include "core/ApplicationInternal.h"
#include "Presentation.h"
#include <cassert>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iostream>
#include <stdexcept>

namespace {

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
                require(SDL_SavePNG(image.get(), screenshotPath.string().c_str()),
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
        if (!animation.scene.board[destination])
            throw std::runtime_error("Animation lost moving piece");
        ++cases;
    }

    void AnimationChecks::checkPawnMovement() {
        // Removing speed dispatch must break the elapsed-time comparison, not just a label check.
        bool savedFast = animation.fast, savedSound = animation.soundEnabled;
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
    case 1:
        checkCustomCursors();
        checkBoardInteraction();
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

    ui.menu = 0;
    render();
    assert(SDL_GetCursor() == SDL_GetDefaultCursor());
    ui.menu = -1;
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

void Application::checkPgnImportAndGifExport(const fs::path &directory) {
    auto writeText = [](const fs::path &path, const char *text) {
        std::ofstream out(path, std::ios::binary);
        require(bool(out << text), "Write import fixture");
    };
    // A finished game loads at its final position without the resetting ending alert.
    writeText(directory / "mate.pgn",
              "[White \"Smoke\"]\n1. e4 e5 2. Bc4 Nc6 3. Qh5 Nf6 4. Qxf7# 1-0\n");
    receiveFileResult({FileOperation::importPgn, (directory / "mate.pgn").string(), {}});
    if (ui.alertId || gameState.session.past.size() != 7 || !gameState.session.endingAnnounced ||
        gameState.session.game.position.board[0x65].piece != 2 ||
        gameState.session.computerRequested)
        throw std::runtime_error("PGN import did not load the game");
    finishTurn();
    if (ui.alertId)
        throw std::runtime_error("Imported finished game raised an ending alert");

    // Record the 3D view through the original animations, including capture and mate.
    fs::path gifPath = directory / "mate.gif";
    writeText(gifPath, "old GIF");
    bool savedFlat = ui.flat, savedFast = animation.fast;
    ui.flat = false;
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
    std::ifstream gif(gifPath, std::ios::binary);
    char header[6]{};
    gif.read(header, 6);
    if (std::string(header, 6) != "GIF89a")
        throw std::runtime_error("GIF export wrote too little");
    if (!animation.displays(gameState.session.game.position, ui.flat) || animation.busy() ||
        animation.fast != savedFast || SDL_GetRenderTarget(rendererPtr) != previousTarget ||
        gameState.session.past.size() != 7)
        throw std::runtime_error("GIF export changed live state");
    ui.flat = savedFlat;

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
    receiveFileResult({FileOperation::importPgn, (directory / "bad.pgn").string(), {}});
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
    handlePointerPress(ui.menuX[0], 6);
    assert(ui.menu == 0 && !ui.alertId);
    trackMenu(ui.menuX[2], 6);
    assert(ui.menu == 2 && ui.menuItem == -1);
    bool soundBefore = animation.soundEnabled;
    trackMenu(ui.menuX[2] + 20, 26);
    assert(ui.menuItem == 0 && animation.soundEnabled == soundBefore);
    handlePointerRelease(ui.menuX[2] + 20, 26);
    assert(ui.menu == -1 && animation.soundEnabled != soundBefore);
    animation.soundEnabled = soundBefore;
    double speedBefore = animation.speed;
    constexpr double speeds[] = {1.0, 1.25, 1.5, 1.75, 2.0};
    for (int choice = 0; choice < 5; ++choice) {
        handlePointerPress(ui.menuX[2], 6);
        double before = animation.speed;
        trackMenu(ui.menuX[2] + 20, 26 + 9 * 18);
        assert(ui.menuItem == 9 && animation.speed == before);
        // Keep the parent open on release, then click in the popup to its right.
        handlePointerRelease(ui.menuX[2] + 20, 26 + 9 * 18);
        assert(ui.menu == 2 && ui.menuItem == 9 && animation.speed == before);
        int x = ui.menuX[2] + 270, y = 26 + (9 + choice) * 18;
        trackMenu(x, y);
        assert(ui.menu == 2 && ui.menuItem == 9 && animation.speed == before);
        render();
        if (choice == 2 && !options.screenshotPath.empty()) {
            Surface image(SDL_RenderReadPixels(rendererPtr, nullptr), SDL_DestroySurface);
            require(bool(image), "Speed submenu screenshot");
            auto path = options.screenshotPath.parent_path() / "animation-speed-menu.png";
            require(SDL_SavePNG(image.get(), path.string().c_str()),
                    "Speed submenu screenshot save");
        }
        handlePointerPress(x, y);
        handlePointerRelease(x, y);
        assert(ui.menu == -1 && animation.speed == speeds[choice]);
    }
    // Hover across both popups while held; leaving the popup must cancel selection.
    handlePointerPress(ui.menuX[2], 6);
    trackMenu(ui.menuX[2] + 20, 26 + 9 * 18);
    trackMenu(ui.menuX[2] + 270, 26 + 11 * 18);
    handlePointerRelease(ui.menuX[2] + 270, 26 + 11 * 18);
    assert(ui.menu == -1 && animation.speed == 1.5);
    handlePointerPress(ui.menuX[2], 6);
    trackMenu(ui.menuX[2] + 20, 26 + 9 * 18);
    trackMenu(ui.menuX[2] + 270, 26 + 13 * 18);
    handlePointerRelease(500, 300);
    assert(ui.menu == -1 && animation.speed == 1.5);
    handlePointerPress(ui.menuX[2], 6);
    trackMenu(ui.menuX[2] + 20, 26 + 9 * 18);
    trackMenu(ui.menuX[0], 6);
    handlePointerRelease(ui.menuX[0], 6); // Dragging back onto a title leaves that menu open.
    assert(ui.menu == 0 && ui.menuItem == -1 && animation.speed == 1.5);
    handlePointerPress(ui.menuX[0], 6);
    handlePointerRelease(ui.menuX[0], 6);
    assert(ui.menu == -1 && animation.speed == 1.5);
    handlePointerPress(ui.menuX[2], 6);
    trackMenu(ui.menuX[2] + 20, 26 + 9 * 18);
    SDL_Event escape{};
    escape.type = SDL_EVENT_KEY_DOWN;
    escape.key.key = SDLK_ESCAPE;
    handleEvent(escape);
    assert(ui.menu == -1 && ui.menuItem == -1 && ui.speedMenuItem == -1 && animation.speed == 1.5);
    animation.speed = speedBefore;
    handlePointerPress(ui.menuX[1], 6);
    trackMenu(ui.menuX[1] + 20, 26 + 18); // Undo unavailable with empty history.
    assert(ui.menuItem == -1 && gameState.session.past.empty());
    handlePointerRelease(ui.menuX[1] + 20, 26 + 18);
    assert(ui.menu == -1 && gameState.session.past.empty() && !ui.alertId);
    handlePointerPress(ui.menuX[0], 6);
    trackMenu(500, 300);
    handlePointerRelease(500, 300);
    assert(ui.menu == -1 && !ui.alertId);
    // Click-to-open: releasing the heading keeps the menu open for a second click.
    handlePointerPress(ui.menuX[0], 6);
    handlePointerRelease(ui.menuX[0], 6);
    assert(ui.menu == 0 && ui.menuItem == -1 && !ui.alertId);
    trackMenu(ui.menuX[0] + 20, 26); // Hover without the button highlights rows.
    assert(ui.menu == 0 && ui.menuItem == 0);
    trackMenu(ui.menuX[2], 6); // Moving over another title switches menus.
    assert(ui.menu == 2 && ui.menuItem == -1);
    soundBefore = animation.soundEnabled;
    handlePointerPress(ui.menuX[2] + 20, 26);
    assert(ui.menu == 2 && animation.soundEnabled == soundBefore);
    handlePointerRelease(ui.menuX[2] + 20, 26);
    assert(ui.menu == -1 && animation.soundEnabled != soundBefore);
    animation.soundEnabled = soundBefore;
    // Clicking the open title again closes it.
    handlePointerPress(ui.menuX[0], 6);
    handlePointerRelease(ui.menuX[0], 6);
    handlePointerPress(ui.menuX[0], 6);
    handlePointerRelease(ui.menuX[0], 6);
    assert(ui.menu == -1 && !ui.alertId);
    // A press outside dismisses the menu, even if the pointer returns before release.
    int selectedBefore = gameState.session.selected;
    handlePointerPress(ui.menuX[0], 6);
    handlePointerRelease(ui.menuX[0], 6);
    handlePointerPress(500, 300);
    trackMenu(ui.menuX[0] + 20, 26);
    handlePointerRelease(ui.menuX[0] + 20, 26);
    assert(ui.menu == -1 && gameState.session.selected == selectedBefore && !ui.alertId);
    handlePointerPress(ui.menuX[0], 6);
    handlePointerRelease(ui.menuX[0], 6);
    SDL_Event focusLost{};
    focusLost.type = SDL_EVENT_WINDOW_FOCUS_LOST;
    handleEvent(focusLost);
    handlePointerRelease(ui.menuX[0] + 20, 26);
    assert(ui.menu == -1 && !ui.menuSticky && !ui.alertId);
    // Click Settings, click Animation Speed, click a speed.
    speedBefore = animation.speed;
    handlePointerPress(ui.menuX[2], 6);
    handlePointerRelease(ui.menuX[2], 6);
    const int speedRow = 26 + kAnimationSpeedItem * 18;
    handlePointerPress(ui.menuX[2] + 20, speedRow);
    handlePointerRelease(ui.menuX[2] + 20, speedRow);
    assert(ui.menu == 2 && ui.menuItem == kAnimationSpeedItem);
    const int doubleSpeedRow = speedRow + 4 * 18;
    handlePointerPress(ui.menuX[2] + 270, doubleSpeedRow);
    handlePointerRelease(ui.menuX[2] + 270, doubleSpeedRow);
    assert(ui.menu == -1 && animation.speed == 2.0);
    animation.speed = speedBefore;
}

void Application::checkGameDialogs() {
    auto temporary =
        fs::temp_directory_path() / ("battlechess-ui-" + std::to_string(SDL_GetTicksNS()));
    require(fs::create_directory(temporary), "Smoke directory");
    struct RemoveTemporary {
        fs::path path;
        // Native test cleanup; no original address. Remove only this check's temporary
        // directory.
        ~RemoveTemporary() {
            std::error_code error;
            fs::remove_all(path, error);
        }
    } cleanup{temporary};

    checkSavedGameDialogs(temporary);
    checkBoardSetup();
    checkCheckmateReset();
    checkStalemateReset();
    checkPgnImportAndGifExport(temporary);
    resetGame();
    performMenuAction(0, 4);
}

void Application::checkSavedGameDialogs(const fs::path &temporary) {
    gameState.session.click(52);
    gameState.session.click(36);
    syncAnimation();
    animation.finishImmediately();
    receiveFileResult({FileOperation::save, (temporary / "game").string(), {}});
    assert(!ui.alertId && fs::file_size(gameState.currentFile) == 78);
    auto path = gameState.currentFile;
    checkNewGameConfirmation();
    receiveFileResult({FileOperation::open, path.string(), {}});
    assert(!ui.alertId && gameState.session.game.position.board[0x34].piece == 6 &&
           gameState.session.past.empty());
    auto before = gameState.session.game.position;
    receiveFileResult({FileOperation::open, (temporary / "missing").string(), {}});
    assert(ui.alertId == 406 &&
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
    trackMenu(0, 0);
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
    receiveFileResult({FileOperation::open, temporary.string(), {}});
    std::error_code error;
    fs::remove(temporary, error);
    gameState.currentFile.clear();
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
    receiveFileResult({FileOperation::open, humanSave.string(), {}});
    std::error_code humanSaveError;
    fs::remove(humanSave, humanSaveError);
    gameState.currentFile.clear();
    assert(gameState.settings.whitePlayer == 0 && gameState.session.computerRequested &&
           !gameState.session.bookEligible);
    performMenuAction(2, 3);
    auto computerSave =
        fs::temp_directory_path() / ("battlechess-computer-" + std::to_string(SDL_GetTicksNS()));
    saveGame(computerSave);
    performMenuAction(2, 2);
    receiveFileResult({FileOperation::open, computerSave.string(), {}});
    std::error_code computerSaveError;
    fs::remove(computerSave, computerSaveError);
    gameState.currentFile.clear();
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
