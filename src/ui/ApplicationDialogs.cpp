#include "core/ApplicationInternal.h"
#include <algorithm>
#include <cstdlib>

/* Native host for CHESSALE (file offset 0x3aba), using ALRT 406.
 * Queue a message instead of blocking the SDL event loop. */
void Application::showAlert(const std::string &value) {
    ui.dialogButton.cancel();
    ui.alertId = 406;
    ui.message = value;
    ui.confirmAction = 0;
}

/* Native host for SETTIME, file offset 0x381e. DLOG 403 starts with all
 * existing minute text selected, so typing replaces the old value. */
void Application::openTimeDialog() {
    ui.dialogButton.cancel();
    ui.textDialog.resourceId = 403;
    ui.textDialog.text = std::to_string(timeControl::dialogMinutes(&gameState.thinkingTime));
    ui.textDialog.selectAll();
    ui.textDialog.open = true;
    require(SDL_StartTextInput(window), "Start time input");
}
/* Native dialog completion for SETTIME (0x381e) / SETLEVEL (0x6838).
 * The original dialog has OK only; clamp numeric input before storing seconds. */
void Application::acceptTextDialog() {
    ui.dialogButton.cancel();
    if (ui.textDialog.resourceId >= kTokenPrompt) {
        acceptLichessPrompt();
        return;
    }
    if (ui.textDialog.resourceId != 403) {
        if (!ui.textDialog.text.empty()) {
            if (ui.textDialog.resourceId == 405)
                modem.text("ATDT " + ui.textDialog.text + "\r");
            else
                modem.text(ui.textDialog.text == "+++"
                               ? ui.textDialog.text
                               : ui.textDialog.text + std::string("\0\r", 2));
        }
        ui.textDialog.open = false;
        require(SDL_StopTextInput(window), "Stop modem input");
        return;
    }
    long long minutes = std::strtoll(ui.textDialog.text.c_str(), nullptr, 10);
    timeControl::setMinutes(&gameState.thinkingTime, int32_t(std::clamp(minutes, -1LL, 10001LL)));
    gameState.settings.level = gameState.thinkingTime.level;
    ui.textDialog.open = false;
    require(SDL_StopTextInput(window), "Stop time input");
}

/* Native dialog command adapter for SETTIME 0x381e / SETLEVEL 0x6838.
 * Complete on Enter; ordinary editing only changes the local text field. */
void Application::handleTextKey(SDL_Keycode key, SDL_Keymod modifiers) {
    if (key == SDLK_RETURN || key == SDLK_KP_ENTER) {
        acceptTextDialog();
    } else if (key == SDLK_ESCAPE && ui.textDialog.resourceId >= kTokenPrompt) {
        ui.textDialog.open = false;
        require(SDL_StopTextInput(window), "Stop Lichess input");
    } else {
        ui.textDialog.key(key, modifiers);
    }
}

/* Native alert acknowledgement; DOCHECKM (file offset 0x716a) calls
 * the reset at 0x5692 after terminal messages. Cancel must not change the board. */
void Application::dismissAlert(int item) {
    ui.dialogButton.cancel();
    if (item == 1 && ui.confirmAction == 3 && modem.connected() &&
        (gameState.settings.whitePlayer == 2 || gameState.settings.blackPlayer == 2) &&
        !modem.ended()) {
        gameState.waitingForRemoteEnd = true;
        return;
    }
    int command = ui.confirmAction;
    ui.alertId = 0;
    ui.confirmAction = 0;
    if (command >= kConfirmAcceptChallenge) {
        lichessDismissAlert(command, item);
        return;
    }
    if (item == 1) {
        if (command == 1) {
            resetGame();
            sendBoard();
        }
        if (command == 2)
            ui.setup.clear();
        // Local and online results stay available for review. Modem peers reset together.
        if (command == 3 && modem.connected() &&
            (gameState.settings.whitePlayer == 2 || gameState.settings.blackPlayer == 2))
            resetGame();
    }
}

/* Native OS picker; no original entry point. Exports suggest the saved game's name. */
void Application::openFileDialog(FileOperation operation) {
    fs::path suggestion;
    if (operation == FileOperation::save) {
        suggestion = gameState.currentFile;
    } else if (operation == FileOperation::exportPgn || operation == FileOperation::exportGif) {
        suggestion =
            gameState.currentFile.empty() ? fs::path("Battle Chess") : gameState.currentFile;
        suggestion.replace_extension(operation == FileOperation::exportPgn ? ".pgn" : ".gif");
    }
    ui.fileWaiting = true;
    showFileDialog(window, operation, suggestion.string());
}
