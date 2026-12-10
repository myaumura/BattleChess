#include "core/ApplicationInternal.h"
#include "ui/components/MacBitmapFont.h"
#include <algorithm>
#include <cstdlib>

/* Native host for CHESSALE (file offset 0x3aba), using ALRT 406.
 * Queue a message instead of blocking the SDL event loop. */
void Application::showAlert(const std::string &value) {
    ui.dialogButton.cancel();
    ui.alertId = 406;
    ui.centerAlert = false;
    ui.message = value;
    ui.confirmAction = 0;
}

SDL_Point Application::alertOffset(const OriginalDialog &dialog) const {
    if (!ui.centerAlert || dialog.id != 406)
        return {};
    return {(boardLayout.viewWidth() - (dialog.right - dialog.left)) / 2 - dialog.left,
            (boardLayout.viewHeight() - (dialog.bottom - dialog.top)) / 2 - dialog.top};
}

/* Native host for SETTIME, file offset 0x381e. DLOG 403 starts with all
 * existing minute text selected, so typing replaces the old value. */
void Application::openTimeDialog() {
    ui.dialogButton.cancel();
    ui.textDialog.resourceId = 403;
    ui.textDialog.text = std::to_string(timeControl::dialogMinutes(&gameState.thinkingTime));
    ui.textDialog.selectAll();
    ui.textDialog.open = true;
    require(window.startTextInput(), "Start time input");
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
        require(window.stopTextInput(), "Stop modem input");
        return;
    }
    long long minutes = std::strtoll(ui.textDialog.text.c_str(), nullptr, 10);
    timeControl::setMinutes(&gameState.thinkingTime, int32_t(std::clamp(minutes, -1LL, 10001LL)));
    gameState.settings.level = gameState.thinkingTime.level;
    ui.textDialog.open = false;
    require(window.stopTextInput(), "Stop time input");
}

/* Native dialog command adapter for SETTIME 0x381e / SETLEVEL 0x6838.
 * Complete on Enter; ordinary editing only changes the local text field. */
void Application::handleTextKey(SDL_Keycode key, SDL_Keymod modifiers) {
    if (key == SDLK_RETURN || key == SDLK_KP_ENTER) {
        acceptTextDialog();
    } else if (key == SDLK_ESCAPE && ui.textDialog.resourceId >= kTokenPrompt) {
        ui.textDialog.open = false;
        require(window.stopTextInput(), "Stop Lichess input");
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
    ui.centerAlert = false;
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
        suggestion = savedGame.path();
    } else if (operation == FileOperation::exportPgn || operation == FileOperation::exportGif) {
        suggestion = savedGame.path().empty() ? fs::path("Battle Chess") : savedGame.path();
        suggestion.replace_extension(operation == FileOperation::exportPgn ? ".pgn" : ".gif");
    }
    ui.fileWaiting = true;
    window.showFileDialog(operation, suggestion.u8string());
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
        auto dialog = *findResourceDialog(ui.alertId, ResourceDialogKind::alert);
        const auto offset = alertOffset(dialog);
        dialog.left += offset.x;
        dialog.right += offset.x;
        dialog.top += offset.y;
        dialog.bottom += offset.y;
        require(drawResourceDialog(rendererPtr, dialog, params), "Alert dialog");
    }
}
