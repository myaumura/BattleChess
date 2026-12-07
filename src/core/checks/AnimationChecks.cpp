#include "core/ApplicationInternal.h"
#include "util/PGNImport.h"
#include "Presentation.h"
#include <cassert>
#include <cstdlib>
#include <initializer_list>
#include <iostream>
#include <stdexcept>

namespace {
    constexpr unsigned kMaxAnimationTicks = 20000;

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
        void checkPawnSpeedScaling();
        void checkDelayedCastling();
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
        checkPawnSpeedScaling();
        checkDelayedCastling();
        animation.speed = 1;
        animation.fast = savedFast;
        animation.soundEnabled = savedSound;
        animation.mirror3D = savedMirror;
        animation.cancel();
        recoveredCore::resetBoard(&position);
        exerciseMove(position, {0x34, 0x14, 0, 6, 0}, false);
        exerciseMove(position, {0x34, 0x14, 0, 6, 0}, true);
    }

    void AnimationChecks::checkPawnSpeedScaling() {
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
    }

    void AnimationChecks::checkDelayedCastling() {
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

class Application::IdleChecks {
  public:
    explicit IdleChecks(Application &app) : app(app) {}
    void run();

  private:
    Application &app;

    void prepareQuietBoard();
    void checkDisabledPlayback(const uint8_t *display, unsigned startedBefore);
    uint64_t checkPlayback(const uint8_t *display);
    void saveFrame();
    uint64_t checkKeyInterrupt(const uint8_t *display, uint64_t now);
    void checkIdleGate();
    void checkQuietPeriodReset(const uint8_t *display, uint64_t now);
};

void Application::IdleChecks::run() {
    app.animation.cancel();
    app.gameState.session = GameSession();
    bool savedFlat = app.ui.flat;
    app.ui.flat = false;
    const uint8_t savedWhite = app.gameState.settings.whitePlayer;
    app.gameState.settings.whitePlayer = 0;
    prepareQuietBoard();
    uint8_t display[64];
    recoveredCore::setupDisplayBoard(&app.gameState.session.game.position, display);
    const uint32_t randomBefore = app.animation.sharedRandomState();
    const unsigned startedBefore = app.idle.started();
    checkDisabledPlayback(display, startedBefore);
    const uint64_t started = checkPlayback(display);
    const uint64_t interrupted = checkKeyInterrupt(display, started);
    checkIdleGate();
    checkQuietPeriodReset(display, interrupted);

    if (app.animation.sharedRandomState() != randomBefore)
        throw std::runtime_error("Idle animation consumed the shared RNG");
    app.performMenuAction(kViewMenu, kIdleAnimationsItem);
    if (app.idle.enabled() || app.idle.current())
        throw std::runtime_error("Idle Animations did not turn off");
    app.animation.cancel();
    app.gameState.settings.whitePlayer = savedWhite;
    app.ui.flat = savedFlat;
    app.gameState.session = GameSession();
}

void Application::IdleChecks::prepareQuietBoard() {
    const auto moves = importPgn("1. e4 e5 *").moves;
    require(moves.size() == 2 && app.gameState.session.apply(moves[0], false) &&
                app.gameState.session.apply(moves[1]),
            "Prepare idle board after a move");
    app.syncAnimation();
    require(!app.idleAllowed(), "Idle gate during move playback");
    app.animation.finishImmediately();
    require(app.animation.displays(app.gameState.session.game.position, false),
            "Cached idle board");
}

void Application::IdleChecks::checkDisabledPlayback(const uint8_t *display,
                                                    unsigned startedBefore) {
    if (!app.idleAllowed())
        throw std::runtime_error("Idle gate closed on a quiet human turn");

    // Off by default: nothing plays however long the board stays quiet.
    const uint64_t now = SDL_GetTicks();
    app.idle.update(now, true, display, 1);
    app.idle.update(now + 10 * IdleAnimator::kMaxDelay, true, display, 1);
    if (app.idle.enabled() || app.idle.current() || app.idle.started() != startedBefore)
        throw std::runtime_error("Idle animation played while disabled");
}

uint64_t Application::IdleChecks::checkPlayback(const uint8_t *display) {
    app.performMenuAction(kViewMenu, kIdleAnimationsItem);
    if (!app.idle.enabled())
        throw std::runtime_error("Idle Animations menu item did not enable playback");
    uint64_t now = SDL_GetTicks();
    app.idle.update(now, true, display, 1);
    app.idle.update(now + IdleAnimator::kMinDelay - 1, true, display, 1);
    if (app.idle.current())
        throw std::runtime_error("Idle clip started before the quiet period");
    now += IdleAnimator::kMaxDelay;
    app.idle.update(now, true, display, 1);
    auto first = app.idle.current();
    if (!first || (display[first->square] & 7) != 1 ||
        first->white != bool(display[first->square] & 64))
        throw std::runtime_error("Idle clip did not start on a bishop");
    // Half a second in, the clip has advanced five frames.
    app.idle.update(now + 5 * IdleAnimator::kFrameMilliseconds, true, display, 1);
    auto later = app.idle.current();
    if (!later || later->square != first->square || later->frame != first->frame + 5)
        throw std::runtime_error("Idle clip did not advance");
    saveFrame();
    // A clip ends on its own; the longest has 29 frames.
    app.idle.update(now + 30 * IdleAnimator::kFrameMilliseconds, true, display, 1);
    if (app.idle.current())
        throw std::runtime_error("Idle clip did not end");
    return now;
}

void Application::IdleChecks::saveFrame() {
    app.render();
    if (!app.options.screenshotPath.empty()) {
        Surface image(SDL_RenderReadPixels(app.rendererPtr, nullptr), SDL_DestroySurface);
        require(bool(image), "Idle screenshot");
        auto path = app.options.screenshotPath.parent_path() / "idle-animation.png";
        require(SDL_SavePNG(image.get(), path.u8string().c_str()), "Idle screenshot save");
    }
}

uint64_t Application::IdleChecks::checkKeyInterrupt(const uint8_t *display, uint64_t now) {
    // Input stops a running clip.
    now += IdleAnimator::kMaxDelay * 2;
    app.idle.update(now, true, display, 1);
    if (!app.idle.current())
        throw std::runtime_error("Idle clip did not restart after the quiet period");
    SDL_Event key{};
    key.type = SDL_EVENT_KEY_DOWN;
    key.key.key = SDLK_A;
    app.handleEvent(key);
    if (app.idle.current())
        throw std::runtime_error("Key press did not stop the idle clip");
    return now;
}

void Application::IdleChecks::checkIdleGate() {
    // The gate: flat board, the Mac's turn, an open menu or dialog.
    app.ui.flat = true;
    bool flatBlocked = !app.idleAllowed();
    app.ui.flat = false;
    app.gameState.settings.whitePlayer = 1;
    bool macBlocked = !app.idleAllowed();
    app.gameState.settings.whitePlayer = 0;
    app.menuBar.open(kViewMenu);
    bool menuBlocked = !app.idleAllowed();
    app.menuBar.close();
    app.showAlert("Idle check");
    bool alertBlocked = !app.idleAllowed();
    app.dismissAlert(1);
    if (!flatBlocked || !macBlocked || !menuBlocked || !alertBlocked || !app.idleAllowed())
        throw std::runtime_error("Idle gate did not block");
}

void Application::IdleChecks::checkQuietPeriodReset(const uint8_t *display, uint64_t now) {
    // Leaving the gate open again waits a full quiet period before the next clip.
    app.idle.update(now, false, display, 1);
    app.idle.update(now + 1, true, display, 1);
    app.idle.update(now + 2, true, display, 1);
    if (app.idle.current())
        throw std::runtime_error("Idle clip started without a quiet period");
}

void Application::checkIdleAnimations() {
    IdleChecks(*this).run();
}
