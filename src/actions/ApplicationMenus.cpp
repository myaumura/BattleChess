#include "core/ApplicationInternal.h"
#include <iterator>
#include <stdexcept>

/* Native MENU-resource lookup; no original address. Keep titles, actions
 * and shortcuts tied to the extracted menu inventory. */
const OriginalMenu &Application::menuResource(int index) {
    // Native File extension appended after Quit so original item indices stay intact.
    if (index == 0) {
        static const std::vector<OriginalItem> items = [] {
            std::vector<OriginalItem> items(std::begin(menu_401), std::end(menu_401));
            items.insert(
                items.end(),
                {{"-", 0}, {"Export PGN...", 'E'}, {"Import PGN...", 'I'}, {"Export GIF...", 'G'}});
            return items;
        }();
        static const OriginalMenu fileMenu{401, "File", items.data(), int(items.size())};
        return fileMenu;
    }
    // Native settings extension; generated Macintosh resources remain untouched.
    if (index == 2) {
        static const std::vector<OriginalItem> items = [] {
            std::vector<OriginalItem> items(std::begin(menu_403), std::end(menu_403));
            items.insert(items.end(), {{"-", 0}, {"Animation Speed", 0}});
            return items;
        }();
        static const OriginalMenu settingsMenu{403, "Settings", items.data(), int(items.size())};
        return settingsMenu;
    }
    for (auto &m : original_menus)
        if (m.id == ui.menuIds[index])
            return m;
    throw std::runtime_error("Missing MENU");
}

/* Native menu availability; no direct original entry point. Protect modal
 * transitions while allowing force/cancel commands during asynchronous search. */
bool Application::menuItemEnabled(int m, int item) {
    if (modem.busy() || ui.fileWaiting || ui.alertId || ui.textDialog.open || animation.busy() ||
        gameState.session.pending || !gameState.session.promotion.empty())
        return false;
    if (ui.editing)
        return m == 5 && item >= 0 && item < 3;
    if (computer.busy())
        return (m == 1 && item == 0) ||
               (m == 0 && (item == 0 || item == 1 || item == 6 || item == kExportPgnItem ||
                           item == kImportPgnItem)) ||
               (m == 2 && (item == 2 || item == 3 || item == 5 || item == 6));
    return (m == 0 && (item <= 4 || item == 6 || item == kExportPgnItem || item == kImportPgnItem ||
                       item == kExportGifItem)) ||
           (m == 1 && ((item == 0 && playerForSide(gameState.settings,
                                                   gameState.session.game.position.side) == 1) ||
                       item == 3 || (item == 1 && !gameState.session.past.empty()) ||
                       (item == 2 && !gameState.session.future.empty()))) ||
           (m == 2 &&
            (item == 0 || item == 1 || item == 2 || item == 3 || item == 5 || item == 6 ||
             (modem.connected() && (item == 4 || item == 7)) || item == kAnimationSpeedItem)) ||
           (m == 6 && modem.connected() && item >= 0 && item < 4) || (m == 4 && item == 0) ||
           (m == 3 && item >= 0 && item <= 10);
}

/* Native dispatch for CHECKOPT (file offset 0x58bc) and BOARDSET
 * (0x2d9c). Route original menu items to recovered behavior or platform adapters. */
void Application::performMenuAction(int m, int item) {
    if (!menuItemEnabled(m, item))
        return;
    // HANDLEME 0x10604 clears menu highlighting for both MenuSelect and MenuKey.
    closeMenu();
    if (m == 0) {
        if (item == 0) {
            ui.alertId = 402;
            ui.message = original_message_new_game;
            ui.confirmAction = 1;
        }
        if (item == 1)
            openFileDialog(FileOperation::open);
        if (item == 2) {
            if (gameState.currentFile.empty())
                openFileDialog(FileOperation::save);
            else
                saveGame(gameState.currentFile);
        }
        if (item == 3)
            openFileDialog(FileOperation::save);
        if (item == 4) {
            computer.cancel();
            gameState.hint.reset();
            gameState.computerEnding = 0;
            animation.cancel();
            ui.previousFlat = ui.flat;
            ui.flat = true;
            ui.editing = true;
            ui.setup.begin(gameState.session.game.position);
            gameState.session.selected = -1;
        }
        if (item == 6)
            requestQuit();
        if (item == kExportPgnItem)
            openFileDialog(FileOperation::exportPgn);
        if (item == kImportPgnItem)
            openFileDialog(FileOperation::importPgn);
        if (item == kExportGifItem)
            openFileDialog(FileOperation::exportGif);
    }
    if (m == 1 && item == 0) {
        if (computer.busy())
            computer.force();
        else
            gameState.session.computerRequested = true;
    }
    if (m == 1 && item == 3) {
        gameState.hint.reset();
        gameState.session.selected = -1;
        gameState.session.computerRequested = false;
        computer.start(gameState.session.game, gameState.session.past,
                       gameState.session.bookEligible, gameState.settings.level,
                       timeControl::searchSeconds(&gameState.thinkingTime), true);
    }
    if (m == 1 && item == 1) {
        computer.cancel();
        gameState.hint.reset();
        gameState.computerEnding = 0;
        animation.cancel();
        gameState.session.mateAnimationDone = false;
        gameState.session.undo();
    }
    if (m == 1 && item == 2) {
        computer.cancel();
        gameState.hint.reset();
        gameState.computerEnding = 0;
        animation.cancel();
        gameState.session.mateAnimationDone = false;
        gameState.session.replay();
    }
    if (m == 2 && item == 0)
        animation.soundEnabled = !animation.soundEnabled;
    if (m == 2 && item == kAnimationSpeedItem) {
        ui.menu = 2;
        ui.menuItem = kAnimationSpeedItem;
        ui.menuSticky = true;
    }
    if (m == 2 && item == 1) {
        animation.cancel();
        ui.flat = !ui.flat;
        gameState.session.selected = -1;
    }
    if (m == 2 && item >= 2 && item <= 7) {
        computer.cancel();
        gameState.hint.reset();
        gameState.session.selected = -1;
        if (item < 5)
            gameState.settings.whitePlayer = uint8_t(item - 2);
        else
            gameState.settings.blackPlayer = uint8_t(item - 5);
        if (item == 4 || item == 7)
            modem.text("ATE\r");
        gameState.session.computerRequested =
            playerForSide(gameState.settings, gameState.session.game.position.side) == 1;
    }
    if (m == 6) {
        if (item == 0 || item == 3) {
            ui.textDialog.resourceId = item == 0 ? 405 : 404;
            ui.textDialog.text.clear();
            ui.textDialog.cursor = ui.textDialog.anchor = 0;
            ui.textDialog.open = true;
            require(SDL_StartTextInput(window), "Start modem input");
        }
        if (item == 1)
            modem.hangUp();
        if (item == 2) {
            gameState.autoAnswer = !gameState.autoAnswer;
            modem.text(gameState.autoAnswer ? "ATS0=1\r" : "ATS0=0\r");
        }
    }
    if (m == 3) {
        if (item == 10)
            openTimeDialog();
        else if (timeControl::selectLevel(&gameState.thinkingTime, unsigned(item)))
            gameState.settings.level = gameState.thinkingTime.level;
    }
    if (m == 4) {
        ui.alertId = 400;
        ui.message.clear();
    }
    if (m == 5) {
        if (item == 0) {
            ui.alertId = 402;
            ui.message = original_message_clear_board;
            ui.confirmAction = 2;
        }
        if (item == 1)
            ui.setup.restore();
        if (item == 2) {
            if (auto error = ui.setup.done(gameState.session.game))
                showAlert(error);
            else {
                gameState.session.past.clear();
                gameState.session.future.clear();
                gameState.session.bookEligible = false;
                gameState.session.computerRequested =
                    playerForSide(gameState.settings, gameState.session.game.position.side) == 1;
                gameState.session.mateAnimationDone = false;
                gameState.session.endingAnnounced = false;
                ui.editing = false;
                ui.flat = ui.previousFlat;
                sendBoard();
            }
        }
    }
}

/* Native MenuSelect adapter (original call 0x103f6): hit-test visible headings. */
int Application::menuHeadingAt(int x, int y) {
    if (y < 0 || y >= 20)
        return -1;
    for (int i = 0; i < 7; ++i)
        if ((ui.editing ? i == 5 : i != 5 && (i != 6 || modem.connected())) && x >= ui.menuX[i] &&
            x < ui.menuX[i] + ui.menuWidth[i])
            return i;
    return -1;
}

SDL_Rect Application::speedMenuBounds() const {
    return {ui.menuX[2] + 249, 22 + kAnimationSpeedItem * 18, 128, 5 * 18 + 4};
}

void Application::closeMenu() {
    ui.menu = ui.menuItem = ui.speedMenuItem = -1;
    ui.menuSticky = false;
}

/* Native MenuSelect adapter (0x103f6): track headings and enabled rows in the open menu. */
void Application::trackMenu(int x, int y) {
    if (ui.menu < 0)
        return;
    int heading = menuHeadingAt(x, y);
    if (heading >= 0)
        ui.menu = heading;
    ui.speedMenuItem = -1;
    if (ui.menu == 2 && ui.menuItem == kAnimationSpeedItem &&
        menuItemEnabled(2, kAnimationSpeedItem)) {
        auto bounds = speedMenuBounds();
        if (x >= bounds.x && x < bounds.x + bounds.w && y >= bounds.y && y < bounds.y + bounds.h) {
            if (y >= bounds.y + 2 && y < bounds.y + 2 + 5 * 18)
                ui.speedMenuItem = (y - bounds.y - 2) / 18;
            return;
        }
    }
    ui.menuItem = -1;
    if (x >= ui.menuX[ui.menu] && x < ui.menuX[ui.menu] + 250 && y >= 22) {
        int item = (y - 22) / 18;
        if (item < menuResource(ui.menu).count && menuItemEnabled(ui.menu, item) &&
            std::string(menuResource(ui.menu).items[item].label) != "-")
            ui.menuItem = item;
    }
}
