#include "core/ApplicationInternal.h"
#include "ui/components/MacBitmapFont.h"
#include "Adjudication.h"
#include "Presentation.h"
#include <algorithm>
#include <memory>

/* Native SDL dispatcher; consume events on the host thread in their original order. */
void Application::handleEvent(const SDL_Event &e) {
    if (e.type == SDL_EVENT_QUIT)
        requestQuit();
    if (e.type == SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED)
        applyLayout(false);
    if (e.type == SDL_EVENT_WINDOW_FOCUS_LOST) {
        ui.dialogButton.cancel();
        closeMenu();
    }
    if (e.type == SDL_EVENT_WINDOW_MOUSE_LEAVE)
        ui.mouseX = ui.mouseY = -1;
    if (e.type == SDL_EVENT_WINDOW_MOUSE_ENTER) {
        float x, y;
        SDL_GetMouseState(&x, &y);
        require(SDL_RenderCoordinatesFromWindow(rendererPtr, x, y, &ui.mouseX, &ui.mouseY),
                "Cursor conversion");
    }
    if (e.type == fileEvent) {
        std::unique_ptr<FileResult> result(static_cast<FileResult *>(e.user.data1));
        receiveFileResult(*result);
    }
    if (e.type == SDL_EVENT_MOUSE_MOTION) {
        require(SDL_RenderCoordinatesFromWindow(rendererPtr, e.motion.x, e.motion.y, &ui.mouseX,
                                                &ui.mouseY),
                "Cursor conversion");
        trackMenu(int(ui.mouseX), int(ui.mouseY));
    }
    // Any click or key press ends an idle clip and restarts the quiet period.
    if (e.type == SDL_EVENT_MOUSE_BUTTON_DOWN || e.type == SDL_EVENT_KEY_DOWN)
        idle.interrupt(SDL_GetTicks());
    if (e.type == SDL_EVENT_MOUSE_BUTTON_DOWN && e.button.button == SDL_BUTTON_LEFT) {
        float x, y;
        require(SDL_RenderCoordinatesFromWindow(rendererPtr, e.button.x, e.button.y, &x, &y),
                "Mouse conversion");
        ui.mouseX = x;
        ui.mouseY = y;
        handlePointerPress(int(x), int(y));
    }
    if (e.type == SDL_EVENT_MOUSE_BUTTON_UP && e.button.button == SDL_BUTTON_LEFT) {
        float x, y;
        require(SDL_RenderCoordinatesFromWindow(rendererPtr, e.button.x, e.button.y, &x, &y),
                "Mouse conversion");
        ui.mouseX = x;
        ui.mouseY = y;
        handlePointerRelease(int(x), int(y));
    }
    if (ui.textDialog.open && e.type == SDL_EVENT_TEXT_INPUT) {
        ui.textDialog.replace(e.text.text);
        return;
    }
    if (ui.textDialog.open && e.type == SDL_EVENT_KEY_DOWN) {
        handleTextKey(e.key.key, e.key.mod);
        return;
    }
    if (e.type == SDL_EVENT_KEY_DOWN && ui.alertId == kGifSideAlert) {
        if (!e.key.repeat)
            gifSidePromptKey(e.key.key);
        return;
    }
    if (e.type == SDL_EVENT_KEY_DOWN && lichess.lobby.open && !ui.alertId) {
        lichessLobbyKey(e.key.key);
        return;
    }
    if (e.type == SDL_EVENT_KEY_DOWN && !e.key.repeat) {
        if (e.key.key == SDLK_ESCAPE) {
            closeMenu();
            gameState.session.selected = -1;
            if (ui.alertId == 402)
                dismissAlert(2);
        }
        if ((e.key.key == SDLK_RETURN || e.key.key == SDLK_KP_ENTER) && ui.alertId)
            dismissAlert(1);
        // F11 or the macOS Control-Command-F shortcut.
        if (e.key.key == SDLK_F11 ||
            (e.key.key == SDLK_F && (e.key.mod & SDL_KMOD_GUI) && (e.key.mod & SDL_KMOD_CTRL))) {
            toggleFullscreen();
            return;
        }
        if (e.key.mod & (SDL_KMOD_CTRL | SDL_KMOD_GUI)) {
            if (e.key.key == SDLK_N)
                performMenuAction(0, 0);
            if (e.key.key == SDLK_O)
                performMenuAction(0, 1);
            if (e.key.key == SDLK_S)
                performMenuAction(0, 2);
            if (e.key.key == SDLK_E)
                performMenuAction(kActionsMenu, kExportPgnItem);
            if (e.key.key == SDLK_I)
                performMenuAction(kActionsMenu, kImportPgnItem);
            if (e.key.key == SDLK_G)
                performMenuAction(kActionsMenu, kExportGifItem);
            if (e.key.key == SDLK_Q)
                performMenuAction(0, 6);
            if (e.key.key == SDLK_F)
                performMenuAction(1, 0);
            if (e.key.key == SDLK_M)
                performMenuAction(1, 3);
            if (e.key.key == SDLK_T)
                performMenuAction(6, 3);
            if (e.key.key == SDLK_B)
                performMenuAction(1, 1);
            if (e.key.key == SDLK_R)
                performMenuAction(1, 2);
        }
    }
}

/* Native ModalDialog/MenuSelect adapter (0x3894/0x103f6): dispatch mouse
 * commands only on release; a drag cannot activate a different button.
 * Native extension: releasing over a menu title keeps that menu open, so a
 * second click selects an item (press-drag-release still works). */
void Application::handlePointerRelease(int x, int y) {
    if (ui.textDialog.open && ui.textDialog.resourceId >= kTokenPrompt) {
        lichessPromptRelease(x, y);
        return;
    }
    if (lichess.lobby.open && !ui.alertId && !ui.textDialog.open) {
        lichessLobbyRelease(x, y);
        return;
    }
    if (ui.alertId == kGifSideAlert && !ui.textDialog.open) {
        gifSidePromptRelease(x, y);
        return;
    }
    const auto *dialog = ui.textDialog.open ? findResourceDialog(ui.textDialog.resourceId,
                                                                 ResourceDialogKind::dialog)
                         : ui.alertId ? findResourceDialog(ui.alertId, ResourceDialogKind::alert)
                                      : nullptr;
    int item = ui.dialogButton.release(dialog, x, y);
    if (dialog) {
        if (item == 1 && ui.textDialog.open)
            acceptTextDialog();
        else if (item == 2 && ui.textDialog.open && ui.textDialog.resourceId == 404) {
            ui.textDialog.open = false;
            require(SDL_StopTextInput(window), "Stop modem input");
        } else if (ui.alertId && item)
            dismissAlert(item);
        return;
    }
    if (ui.menu < 0)
        return;
    trackMenu(x, y);
    if (!ui.menuSticky && menuHeadingAt(x, y) >= 0) {
        ui.menuSticky = true;
        return;
    }
    int selectedMenu = ui.menu, selectedItem = ui.menuItem;
    int selectedSpeed = ui.speedMenuItem;
    closeMenu();
    if (selectedMenu == kViewMenu && selectedItem == kAnimationSpeedItem && selectedSpeed >= 0 &&
        menuItemEnabled(kViewMenu, kAnimationSpeedItem)) {
        animation.speed = 1 + selectedSpeed * 0.25;
        return;
    }
    if (selectedItem >= 0)
        performMenuAction(selectedMenu, selectedItem);
}

/* Native side-by-side hit test; no original entry point. The cropped right view
 * maps back to flat-board content coordinates. */
int Application::boardSquareAt(int x, int y) const {
    // A rotated 2D board shows display square 63 - i where square i would be.
    auto flatSquare = [&](int square) {
        return square >= 0 && ui.rotateFlat && !ui.editing ? 63 - square : square;
    };
    if (!overBoard(x, y))
        return -1;
    if (dualView() && x >= columnLeft())
        return x >= flatViewOrigin() && x < flatViewOrigin() + kFlatViewWidth
                   ? flatSquare(presentation::hitSquare(x - flatViewOrigin() + kFlatViewLeft,
                                                        y - 20, true))
                   : -1;
    const int zoom = dualView() ? boardZoom : 1;
    int square = presentation::hitSquare(x / zoom, (y - 20) / zoom, ui.flat);
    if (!ui.flat && rotated3D() && square >= 0)
        return 63 - square;
    return ui.flat ? flatSquare(square) : square;
}

/* Native side-by-side toggle; no original entry point. The perspective board
 * hosts the recovered animations, so the left view is always 3D while active. */
void Application::setBothBoards(bool on) {
    if (on == ui.bothBoards)
        return;
    if (on)
        ui.flatBeforeBoth = ui.flat;
    bool target = on ? false : ui.flatBeforeBoth;
    if (ui.flat != target) {
        animation.cancel();
        ui.flat = target;
    }
    ui.bothBoards = on;
    gameState.session.selected = -1;
    applyLayout(true);
}

/* Native hit-test dispatcher; no single original entry point. Modal
 * dialogs and setup consume clicks before ordinary board interaction. */
void Application::handlePointerPress(int x, int y) {
    if (ui.fileWaiting || modem.busy())
        return;
    if (ui.textDialog.open && ui.textDialog.resourceId >= kTokenPrompt) {
        lichessPromptPress(x, y);
        return;
    }
    // Online: a click never waits for an animation; it finishes it and carries on.
    if (lichess.game.active && !ui.alertId && !ui.textDialog.open &&
        (animation.busy() || (gameState.session.pending && !gameState.session.promotionWalk)))
        finishLichessAnimation();
    if (ui.textDialog.open) {
        const auto &dialog =
            *findResourceDialog(ui.textDialog.resourceId, ResourceDialogKind::dialog);
        ui.dialogButton.press(dialog, x, y);
        int item = hitResourceDialog(dialog, x, y);
        if (item == (ui.textDialog.resourceId == 404 ? 4 : 2)) {
            const auto &field =
                original_dialog_items[dialog.first + (ui.textDialog.resourceId == 404 ? 3 : 1)];
            int relativeX = x - dialog.left - field.left - 4;
            ui.textDialog.cursor = ui.textDialog.anchor =
                chicago_available
                    ? macBitmapCaret(chicago_glyphs, ui.textDialog.text, relativeX)
                    : std::min(ui.textDialog.text.size(), size_t(std::max(0, relativeX / 8)));
        }
        return;
    }
    if (ui.alertId == kGifSideAlert)
        return;
    if (ui.alertId) {
        auto *d = findResourceDialog(ui.alertId, ResourceDialogKind::alert);
        ui.dialogButton.press(*d, x, y);
        return;
    }
    if (lichess.lobby.open) {
        lichessLobbyPress(x, y);
        return;
    }
    if (animation.busy() || gameState.session.pending)
        return;
    if (!gameState.session.promotion.empty()) {
        auto *d = findResourceDialog(408, ResourceDialogKind::dialog);
        int item = hitResourceDialog(*d, x, y);
        const int piece[] = {4, 5, 2, 3};
        if (item >= 2 && item <= 5)
            for (auto m : gameState.session.promotion)
                if (m.piece == piece[item - 2]) {
                    animation.cancel();
                    sendMove(m, gameState.session.game.position.side);
                    if (gameState.session.apply(m, false))
                        gameState.session.computerRequested =
                            playerForSide(gameState.settings,
                                          gameState.session.game.position.side) == 1;
                    return;
                }
        return;
    }
    if (y < 20) {
        const int heading = menuHeadingAt(x, y);
        // Clicking the title of an open click-opened menu closes it.
        const int nextMenu = ui.menuSticky && heading == ui.menu ? -1 : heading;
        closeMenu();
        ui.menu = nextMenu;
        return;
    }
    if (ui.menu >= 0) {
        if (ui.menuSticky) {
            trackMenu(x, y);
            if (ui.menuItem < 0)
                closeMenu();
        }
        return;
    }
    if (dualView()) {
        const PanelGeometry panel = panelGeometry();
        if (x >= panel.left && y >= panel.top && y < panel.top + panel.height) {
            handlePanelPress(x, y);
            return;
        }
    }
    if (!overBoard(x, y))
        return;
    int display = boardSquareAt(x, y);
    if (ui.editing) {
        if (auto error = ui.setup.click(x, y - 20,
                                        display < 0 ? -1 : presentation::displayToEngine(display)))
            showAlert(error);
        return;
    }
    if ((lichess.game.active && !lichessOwnTurn()) || gameState.session.endingAnnounced)
        return;
    // READOPTI 0x5812 permits board input after history browsing, even on a Mac side.
    if ((!lichess.game.active &&
         playerForSide(gameState.settings, gameState.session.game.position.side) == 2) ||
        computer.busy() ||
        (gameState.session.computerRequested &&
         playerForSide(gameState.settings, gameState.session.game.position.side) == 1))
        return;
    gameState.hint.reset();
    if (gameState.session.mateAnimationDone ||
        adjudication::adjudicate(gameState.session.game) == adjudication::Outcome::stalemate)
        return;
    unsigned previousSide = gameState.session.game.position.side;
    gameState.session.click(display);
    if (gameState.session.game.position.side != previousSide && lichess.game.active) {
        // The player's own online move follows the same animation policy, and is sent at
        // once when it does not animate.
        const game::BCMove move = *gameState.session.pending;
        game::BCGame before{};
        before.position = gameState.session.animationBefore;
        bool capture =
            before.position.board[move.to].piece ||
            (before.position.board[move.from].piece == 6 && (move.from & 7) != (move.to & 7));
        auto style = chooseLichessAnimation(lichess.policy, lichess.game.speed,
                                            lichess.game.meta.clockInitial > 0,
                                            lichessClock(lichess.game.color == "white"), capture);
        if (style == LichessMoveAnimation::none) {
            sendMove(move, previousSide);
            gameState.session.pending.reset();
        } else {
            lichess.game.fastPending = style == LichessMoveAnimation::fast;
        }
        return;
    }
    if (gameState.session.game.position.side != previousSide) {
        // Playing on after an online game makes it a local game again.
        lichess.game.onlineSession = false;
        gameState.session.computerRequested =
            playerForSide(gameState.settings, gameState.session.game.position.side) == 1;
    }
}
