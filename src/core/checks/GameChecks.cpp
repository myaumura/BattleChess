#include "core/ApplicationInternal.h"
#include "Presentation.h"
#include <cassert>
#include <cstring>
#include <initializer_list>
#include <stdexcept>
#include <utility>

namespace {
    constexpr Uint64 kComputerCheckTimeoutMs = 10000;
} // namespace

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

class Application::GameChecks {
  public:
    explicit GameChecks(Application &app) : app(app) {}
    void checkThinkingTime();
    void checkComputerPlay();

  private:
    Application &app;

    void checkThinkingTimeLimits();
    void checkRestoredThinkingTime();
    void checkLoadedPlayerModes();
    void checkForcedComputerMove();
    void checkMoveHintAndHistory();
    void checkComputerForceAndReset();
    void waitForComputerResult();
};

void Application::GameChecks::checkThinkingTime() {
    app.animation.cancel();
    app.gameState.session = GameSession();
    for (int level = 0; level <= 9; ++level) {
        app.performMenuAction(3, level);
        assert(app.gameState.settings.level == level);
    }
    checkThinkingTimeLimits();
    checkRestoredThinkingTime();
}

void Application::GameChecks::checkThinkingTimeLimits() {
    app.performMenuAction(3, 10);
    assert(app.ui.textDialog.open && app.ui.textDialog.text == "21");
    app.ui.textDialog.replace("10001");
    int32_t secondsBeforeClick = app.gameState.thinkingTime.seconds;
    app.handlePointerPress(200, 168); // DLOG403 item1, independently read from the original DITL.
    assert(app.ui.textDialog.open && app.gameState.thinkingTime.seconds == secondsBeforeClick);
    app.handlePointerRelease(200, 168);
    assert(!app.ui.textDialog.open && app.gameState.thinkingTime.seconds == 600000 &&
           app.gameState.settings.level == 10);
    app.performMenuAction(3, 10);
    app.handleTextKey(SDLK_BACKSPACE, SDL_KMOD_NONE);
    app.ui.textDialog.replace("0");
    app.handleTextKey(SDLK_RETURN, SDL_KMOD_NONE);
    assert(app.gameState.thinkingTime.seconds == 60);
}

void Application::GameChecks::checkRestoredThinkingTime() {
    auto temporary =
        fs::temp_directory_path() / ("battlechess-time-" + std::to_string(SDL_GetTicksNS()));
    app.saveGame(temporary);
    app.performMenuAction(3, 2);
    app.receiveFileResult({FileOperation::open, temporary.u8string(), {}});
    std::error_code error;
    fs::remove(temporary, error);
    app.savedGame.reset();
    assert(app.ui.textDialog.open && app.gameState.settings.level == 10 &&
           app.ui.textDialog.text == "1");
    app.ui.textDialog.replace("12");
    app.handleTextKey(SDLK_HOME, SDL_KMOD_NONE);
    app.handleTextKey(SDLK_DELETE, SDL_KMOD_NONE);
    assert(app.ui.textDialog.text == "2");
    app.handleTextKey(SDLK_RETURN, SDL_KMOD_NONE);
    assert(app.gameState.thinkingTime.seconds == 120);
    app.performMenuAction(3, 10);
}

void Application::GameChecks::checkComputerPlay() {
    app.acceptTextDialog();
    app.resetGame();
    app.performMenuAction(3, 0);

    checkLoadedPlayerModes();
    checkForcedComputerMove();
    checkMoveHintAndHistory();
    checkComputerForceAndReset();
    app.performMenuAction(2, 2);
    app.performMenuAction(2, 5);
}

void Application::GameChecks::checkLoadedPlayerModes() {
    auto humanSave =
        fs::temp_directory_path() / ("battlechess-human-" + std::to_string(SDL_GetTicksNS()));
    app.saveGame(humanSave);
    app.performMenuAction(2, 3);
    app.receiveFileResult({FileOperation::open, humanSave.u8string(), {}});
    std::error_code humanSaveError;
    fs::remove(humanSave, humanSaveError);
    app.savedGame.reset();
    assert(app.gameState.settings.whitePlayer == 0 && app.gameState.session.computerRequested &&
           !app.gameState.session.bookEligible);
    app.performMenuAction(2, 3);
    auto computerSave =
        fs::temp_directory_path() / ("battlechess-computer-" + std::to_string(SDL_GetTicksNS()));
    app.saveGame(computerSave);
    app.performMenuAction(2, 2);
    app.receiveFileResult({FileOperation::open, computerSave.u8string(), {}});
    std::error_code computerSaveError;
    fs::remove(computerSave, computerSaveError);
    app.savedGame.reset();
    assert(app.gameState.settings.whitePlayer == 1 && !app.gameState.session.computerRequested &&
           !app.gameState.session.bookEligible);
}

void Application::GameChecks::checkForcedComputerMove() {
    app.performMenuAction(1, 0);
    assert(app.gameState.settings.whitePlayer == 1 && app.gameState.session.computerRequested);
    app.updateComputer();
    waitForComputerResult();
    assert(!app.computer.busy() && app.gameState.session.past.size() == 1 &&
           app.gameState.session.pending);
    app.syncAnimation();
    app.animation.finishImmediately();
}

void Application::GameChecks::checkMoveHintAndHistory() {
    app.performMenuAction(2, 2);
    assert(app.gameState.settings.whitePlayer == 0);
    auto beforeHint = app.gameState.session.game;
    app.performMenuAction(1, 3);
    waitForComputerResult();
    assert(!app.computer.busy() && app.gameState.hint &&
           !std::memcmp(&beforeHint, &app.gameState.session.game, sizeof(beforeHint)));
    app.performMenuAction(1, 1);
    assert(!app.gameState.session.computerRequested && !app.gameState.hint);
    app.performMenuAction(1, 2);
    assert(!app.gameState.session.computerRequested);
}

void Application::GameChecks::checkComputerForceAndReset() {
    app.performMenuAction(2, 6);
    app.updateComputer();
    app.performMenuAction(1, 0);
    waitForComputerResult();
    assert(!app.computer.busy() && app.gameState.session.past.size() == 2 &&
           app.gameState.session.pending);
    app.syncAnimation();
    app.animation.finishImmediately();
    app.performMenuAction(2, 3);
    app.updateComputer();
    app.performMenuAction(0, 0);
    assert(app.ui.alertId == 402);
    app.dismissAlert(1);
    assert(!app.computer.busy() && app.gameState.session.past.empty() &&
           app.gameState.session.bookEligible);
}

void Application::GameChecks::waitForComputerResult() {
    const Uint64 deadline = SDL_GetTicks() + kComputerCheckTimeoutMs;
    while (app.computer.busy() && SDL_GetTicks() < deadline) {
        app.updateComputer();
        SDL_Delay(1);
    }
}

void Application::checkThinkingTime() {
    GameChecks(*this).checkThinkingTime();
}

void Application::checkComputerPlay() {
    GameChecks(*this).checkComputerPlay();
}
