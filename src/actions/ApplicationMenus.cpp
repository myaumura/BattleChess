#include "core/ApplicationInternal.h"
#include <algorithm>
#include <iterator>
#include <stdexcept>

/* Native MENU-resource lookup; no original address. Keep titles, actions
 * and shortcuts tied to the extracted menu inventory. */
const OriginalMenu &Application::menuResource(int index) {
    // Native Lichess menu; labels change with the connection (lichessMenuLabel).
    if (index == kLichessMenu) {
        static const std::vector<OriginalItem> items = {{"Connect...", 0},
                                                        {"Forget Lichess Token", 0},
                                                        {"Games...", 0},
                                                        {"Analyse Game on Lichess", 0},
                                                        {"-", 0},
                                                        {"Play Lichess AI", 0},
                                                        {"Challenge Player...", 0},
                                                        {"Find Opponent", 0},
                                                        {"Time", 0},
                                                        {"Animations", 0},
                                                        {"-", 0},
                                                        {"Offer Draw", 0},
                                                        {"Resign", 0},
                                                        {"Leave Game", 0},
                                                        {"Load Puzzle...", 0}};
        static const OriginalMenu lichessMenu{0, "Lichess", items.data(), int(items.size())};
        return lichessMenu;
    }
    if (index == kActionsMenu) {
        static constexpr OriginalItem items[] = {
            {"Export PGN...", 'E'}, {"Import PGN...", 'I'}, {"Export GIF...", 'G'}};
        static constexpr OriginalMenu actions{0, "Actions", items, int(std::size(items))};
        return actions;
    }
    if (index == kViewMenu) {
        static constexpr OriginalItem items[] = {
            {"Animation Speed", 0}, {"Show Both Boards", 0},          {"Enter Full Screen", 0},
            {"Idle Animations", 0}, {"Show Coordinates", 0},          {"Show Captured Pieces", 0},
            {"Rotate Board", 0},    {"Rotate for Player to Move", 0}, {"Rotate 3D Board Too", 0},
            {"Show Legal Moves", 0}};
        static constexpr OriginalMenu view{0, "View", items, int(std::size(items))};
        return view;
    }
    if (index == kDebugMenu) {
        static constexpr OriginalItem items[] = {{"Show FPS", 0}};
        static constexpr OriginalMenu debug{0, "Debug", items, int(std::size(items))};
        return debug;
    }
    static constexpr int menuIds[] = {401, 402, 403, 404, 400, 405, 406};
    for (auto &m : original_menus)
        if (m.id == menuIds[index])
            return m;
    throw std::runtime_error("Missing MENU");
}

/* Native menu availability; no direct original entry point. Protect modal
 * transitions while allowing force/cancel commands during asynchronous search. */
bool Application::menuItemEnabled(int m, int item) {
    const bool playingMove = animation.busy() || gameState.session.pending;
    if (modem.busy() || ui.fileWaiting || ui.alertId || ui.textDialog.open || lichess.lobby.open ||
        (!playingMove && !gameState.session.promotion.empty()))
        return false;
    if (ui.editing)
        return m == 5 && item >= 0 && item < 3;
    if (m == kDebugMenu)
        return item == kShowFpsItem;
    if (m == kViewMenu) {
        const bool boardAid = item == kCoordinatesItem || item == kCapturedItem ||
                              item == kLegalMovesItem;
        const bool rotate = item == kAutoRotateItem || item == kRotate3DItem ||
                            (item == kRotateItem && !ui.autoRotate);
        return boardAid || (!playingMove && rotate) || item == kFullScreenItem ||
               (item == kIdleAnimationsItem && !lichess.game.active) ||
               ((item == kAnimationSpeedItem || (item == kBothBoardsItem && !playingMove)) &&
                (lichess.game.active || !computer.busy()));
    }
    if (playingMove)
        return (m == 0 && item == 6) || (m == 2 && item == 0);
    if (m == kLichessMenu)
        return lichessMenuVisible() && lichessItemEnabled(item);
    if (m == kActionsMenu)
        return item == kExportPgnItem ||
               (!lichess.game.active &&
                (item == kImportPgnItem || (item == kExportGifItem && !computer.busy())));
    // Keep engine assistance and commands that change the position off during online play.
    if (lichess.game.active)
        return (m == 0 && item == 6) || (m == 2 && (item == 0 || (item == 1 && !ui.bothBoards))) ||
               (m == 4 && item == 0);
    if (lichess.puzzle) {
        if (m == 1)
            return item == 3 && gameState.session.past.size() == lichess.puzzle->nextMove;
        if (m == 2 && item >= 2)
            return false;
    }
    if (computer.busy())
        return (m == 1 && item == 0) || (m == 0 && (item == 0 || item == 1 || item == 6)) ||
               (m == 2 && (item == 2 || item == 3 || item == 5 || item == 6));
    return (m == 0 && (item <= 4 || item == 6)) ||
           (m == 1 && ((item == 0 && playerForSide(gameState.settings,
                                                   gameState.session.game.position.side) == 1) ||
                       item == 3 || (item == 1 && !gameState.session.past.empty()) ||
                       (item == 2 && !gameState.session.future.empty()))) ||
           (m == 2 &&
            (item == 0 || (item == 1 && !ui.bothBoards) || item == 2 || item == 3 || item == 5 ||
             item == 6 || (modem.connected() && (item == 4 || item == 7)))) ||
           (m == 6 && modem.connected() && item >= 0 && item < 4) || (m == 4 && item == 0) ||
           (m == 3 && item >= 0 && item <= 10);
}

/* Native dispatch for CHECKOPT (file offset 0x58bc) and BOARDSET
 * (0x2d9c). Route original menu items to recovered behavior or platform adapters. */
void Application::performMenuAction(int m, int item) {
    if (!menuItemEnabled(m, item))
        return;
    // HANDLEME 0x10604 clears menu highlighting for both MenuSelect and MenuKey.
    menuBar.close();
    if (m == kDebugMenu) {
        if (fps)
            fps.reset();
        else
            fps = FpsSample{SDL_GetTicks()};
        return;
    }
    if (m == 0) {
        if (item == 0) {
            ui.alertId = 402;
            ui.message = original_message_new_game;
            ui.confirmAction = 1;
        }
        if (item == 1)
            openFileDialog(FileOperation::open);
        if (item == 2) {
            if (savedGame.path().empty())
                openFileDialog(FileOperation::save);
            else
                saveGame(savedGame.path());
        }
        if (item == 3)
            openFileDialog(FileOperation::save);
        if (item == 4) {
            lichess.puzzle.reset();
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
    }
    if (m == kActionsMenu) {
        if (item == kExportPgnItem)
            openFileDialog(FileOperation::exportPgn);
        if (item == kImportPgnItem)
            openFileDialog(FileOperation::importPgn);
        if (item == kExportGifItem)
            openGifDialog();
    }
    if (m == kViewMenu) {
        if (item == kAnimationSpeedItem) {
            menuBar.open(kViewMenu, kAnimationSpeedItem);
        }
        if (item == kBothBoardsItem)
            setBothBoards(!ui.bothBoards);
        if (item == kFullScreenItem)
            toggleFullscreen();
        if (item == kIdleAnimationsItem)
            idle.setEnabled(!idle.enabled(), SDL_GetTicks());
        if (item == kCoordinatesItem)
            ui.showCoordinates = !ui.showCoordinates;
        if (item == kLegalMovesItem)
            ui.showLegalMoves = !ui.showLegalMoves;
        if (item == kRotateItem) {
            ui.rotateFlat = !ui.rotateFlat;
            gameState.session.selected = -1;
        }
        if (item == kAutoRotateItem)
            ui.autoRotate = !ui.autoRotate;
        if (item == kRotate3DItem) {
            ui.rotate3D = !ui.rotate3D;
            gameState.session.selected = -1;
        }
        if (item == kCapturedItem) {
            ui.showCaptured = !ui.showCaptured;
            applyLayout(true);
        }
    }
    if (m == kLichessMenu)
        lichessMenuAction(item);
    if (m == 1 && item == 0) {
        if (computer.busy())
            computer.force();
        else
            gameState.session.computerRequested = true;
    }
    if (m == 1 && item == 3) {
        gameState.session.selected = -1;
        gameState.session.computerRequested = false;
        if (auto &puzzle = lichess.puzzle) {
            puzzle->usedHint = true;
            gameState.hint = puzzle->solution[puzzle->nextMove];
            gameState.hintStarted = SDL_GetTicks();
            return;
        }
        gameState.hint.reset();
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
            require(window.startTextInput(), "Start modem input");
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
                gameState.session.importedEnding.reset();
                gameState.session.recordedResult.clear();
                lichess.game.onlineSession = false;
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

bool Application::menuVisible(int index) const {
    if (ui.editing)
        return index == 5;
    if (index == kLichessMenu)
        return lichessMenuVisible();
    return index != 5 && (index != 6 || modem.connected());
}

const char *Application::menuLabel(int menu, int item, const char *label) const {
    if (menu == 1 && item == 3 && lichess.puzzle)
        return lichess.puzzle->syncResult && !lichess.puzzle->submitted ? "Show Hint (Unrated)"
                                                                      : "Show Hint";
    if (menu == 2 && item == 0)
        return animation.soundEnabled ? "Turn Sound Off" : "Turn Sound On";
    if (menu == 2 && item == 1)
        return ui.flat ? "Switch to 3D Board" : "Switch to 2D Board";
    if (menu == kLichessMenu)
        return lichessMenuLabel(item);
    if (menu == kViewMenu && item == kFullScreenItem)
        return window.fullscreen() ? "Exit Full Screen" : "Enter Full Screen";
    return label;
}

bool Application::menuChecked(int menu, int item) const {
    return (menu == 2 && (item == 2 + gameState.settings.whitePlayer ||
                          item == 5 + gameState.settings.blackPlayer)) ||
           (menu == 3 && item == gameState.settings.level) ||
           (menu == 6 && item == 2 && gameState.autoAnswer) ||
           (menu == kDebugMenu && item == kShowFpsItem && fps.has_value()) ||
           (menu == kViewMenu && item == kBothBoardsItem && ui.bothBoards) ||
           (menu == kViewMenu && item == kRotateItem && ui.rotateFlat) ||
           (menu == kViewMenu && item == kAutoRotateItem && ui.autoRotate) ||
           (menu == kViewMenu && item == kRotate3DItem && ui.rotate3D) ||
           (menu == kViewMenu && item == kCoordinatesItem && ui.showCoordinates) ||
           (menu == kViewMenu && item == kCapturedItem && ui.showCaptured) ||
           (menu == kViewMenu && item == kLegalMovesItem && ui.showLegalMoves) ||
           (menu == kViewMenu && item == kIdleAnimationsItem && idle.enabled());
}

void Application::renderMenus() {
    menuBar.draw(rendererPtr, boardLayout.viewWidth(), animation.speed,
                 [this] { renderLichessClocks(); });
}
