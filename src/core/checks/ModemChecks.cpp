#include "core/ApplicationInternal.h"
#include <iostream>

class Application::ModemChecks {
  public:
    explicit ModemChecks(Application &app) : app(app) {}
    void run();

  private:
    Application &app;

    void checkModemLocalMove();
    void checkModemRemoteMove();
    void checkSaveControl();
    void checkModemPromotion();
    void checkModemWhiteQuit();
    void checkModemBlackAndLocalQuit();
    void requestLocalQuit();
};

void Application::ModemChecks::run() {
    require(SDL_GetTicks() < app.modemCheckDeadline, "Modem integration timeout");
    // Preserve consecutive transitions within one event-loop iteration.
    checkModemLocalMove();
    checkModemRemoteMove();
    checkModemPromotion();
    checkModemWhiteQuit();
    checkModemBlackAndLocalQuit();
    if (app.modemCheckStage >= ModemCheckStage::remotePromotion)
        app.ui.alertId = 0;
}

void Application::ModemChecks::checkModemLocalMove() {
    if (!app.modem.busy() && app.modemCheckStage == ModemCheckStage::localMove) {
        app.gameState.session.click(52);
        app.gameState.session.click(36);
        require(app.gameState.session.past.size() == 1, "Modem local move");
        app.modemCheckStage = ModemCheckStage::remoteMove;
    }
}

void Application::ModemChecks::checkModemRemoteMove() {
    if (app.modemCheckStage == ModemCheckStage::remoteMove &&
        app.gameState.session.past.size() == 2 && !app.modem.busy()) {
        require(app.gameState.session.game.position.board[0x44].piece == 6 &&
                    app.gameState.session.game.position.board[0x34].piece == 6,
                "Modem remote move");
        checkSaveControl();
        app.modemCheckStage = ModemCheckStage::remotePromotion;
    }
}

void Application::ModemChecks::checkSaveControl() {
    saveGame::BCSaveFile candidate{};
    recoveredCore::Position restored{};
    saveGame::BCSaveSettings restoredSettings{};
    require(saveGame::encode(&candidate, &app.gameState.session.game.position,
                             &app.gameState.settings) &&
                saveGame::decode(&restored, &restoredSettings, candidate.bytes,
                                 sizeof candidate.bytes) &&
                restoredSettings.blackPlayer == 2,
            "Modem save control");
}

void Application::ModemChecks::checkModemPromotion() {
    if (app.modemCheckStage == ModemCheckStage::remotePromotion &&
        app.gameState.session.game.position.board[0].piece == 3 &&
        app.gameState.session.game.position.board[0].side == 1 &&
        app.gameState.session.past.size() == 1) {
        require(app.gameState.remotePromotion.empty() && !app.gameState.remotePromotionPiece,
                "Remote promotion consumed");
        app.gameState.settings.whitePlayer = 2;
        app.gameState.waitingForRemoteEnd = true;
        app.gameState.session.endingAnnounced = true;
        app.modemCheckStage = ModemCheckStage::whiteQuit;
    }
}

void Application::ModemChecks::checkModemWhiteQuit() {
    if (app.modemCheckStage == ModemCheckStage::whiteQuit &&
        app.gameState.settings.whitePlayer == 0) {
        require(app.gameState.settings.blackPlayer == 2, "Remote quit clears white first");
        app.modemCheckStage = ModemCheckStage::blackQuit;
        std::cout << "Remote quit white-first passed\n" << std::flush;
    }
}

void Application::ModemChecks::checkModemBlackAndLocalQuit() {
    if (app.modemCheckStage == ModemCheckStage::blackQuit &&
        app.gameState.settings.blackPlayer == 0) {
        require(!app.gameState.waitingForRemoteEnd && app.gameState.session.past.empty() &&
                    app.gameState.session.game.position.board[0x14].piece == 6,
                "Quit exits terminal wait");
        app.gameState.settings.blackPlayer = 2;
        app.ui.alertId = 0;
        app.animation.cancel();
        app.gameState.session.pending.reset();
        requestLocalQuit();
        app.modemCheckStage = ModemCheckStage::localQuit;
        std::cout << "Native modem PTY integration passed: moves, save control, "
                     "stale/invalid promotion, remote/local quit\n";
    }
}

void Application::ModemChecks::requestLocalQuit() {
    if (app.options.modemQuitWindow) {
        SDL_Event quitEvent{};
        quitEvent.type = SDL_EVENT_QUIT;
        require(SDL_PushEvent(&quitEvent), "Push native quit test event");
    } else
        app.performMenuAction(0, 6);
}

void Application::checkModem() {
    ModemChecks(*this).run();
}
