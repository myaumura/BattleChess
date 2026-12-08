#include "core/ApplicationInternal.h"
#include "util/PGNImport.h"
#include <cassert>
#include <cstring>

class Application::InputChecks {
  public:
    explicit InputChecks(Application &app) : app(app) {}
    void checkCustomCursors();
    void checkMenuTracking();

  private:
    Application &app;
    struct SpeedMenu {
        int viewHeading;
        int speedItemX;
        int speedRow;
        int speedChoiceX;
    };

    SDL_Cursor *checkInCheckCursor(SDL_Cursor *movingCursor);
    void checkThinkingCursor(SDL_Cursor *movingCursor, SDL_Cursor *checkedCursor);
    void checkDefaultCursorOutsideBoard();
    void checkHeldMenuNavigation();
    SpeedMenu checkMenuLayout();
    void checkAllAnimationSpeeds(const SpeedMenu &menu);
    void checkHeldSpeedMenu(const SpeedMenu &menu);
    void checkUnavailableAndOutsideMenuItems();
    void checkStickyMenuNavigation();
    void checkStickySpeedMenu(const SpeedMenu &menu, int choice = 4);
    void checkMenusDuringAnimation(const SpeedMenu &menu);
    void checkFpsMenu();
};

void Application::InputChecks::checkCustomCursors() {
    auto savedSession = app.gameState.session;
    float savedX = app.ui.mouseX, savedY = app.ui.mouseY;
    app.gameState.session = GameSession();
    app.ui.mouseX = app.ui.mouseY = 100;
    app.render();
    assert(SDL_GetCursor() == SDL_GetDefaultCursor());

    app.gameState.session.pending = game::BCMove{};
    app.render();
    SDL_Cursor *movingCursor = SDL_GetCursor();
    assert(movingCursor == app.blockedCursor.get());
    assert(movingCursor != SDL_GetDefaultCursor());

    SDL_Cursor *checkedCursor = checkInCheckCursor(movingCursor);
    checkThinkingCursor(movingCursor, checkedCursor);
    checkDefaultCursorOutsideBoard();

    app.computer.cancel();
    app.gameState.session = savedSession;
    app.ui.mouseX = savedX;
    app.ui.mouseY = savedY;
    app.render();
}

SDL_Cursor *Application::InputChecks::checkInCheckCursor(SDL_Cursor *movingCursor) {
    app.gameState.session.pending.reset();
    app.gameState.session.game.position = {};
    app.gameState.session.game.position.opponent = 1;
    recoveredCore::insertPiece(&app.gameState.session.game.position, 1, 0, 4);
    recoveredCore::insertPiece(&app.gameState.session.game.position, 1, 1, 0x77);
    recoveredCore::insertPiece(&app.gameState.session.game.position, 3, 1, 0x64);
    recoveredCore::calculatePieceLists(&app.gameState.session.game.position);
    assert(game::inCheck(&app.gameState.session.game));
    app.render();
    SDL_Cursor *checkedCursor = SDL_GetCursor();
    assert(checkedCursor == app.checkedCursor.get());
    assert(checkedCursor != SDL_GetDefaultCursor());
    assert(checkedCursor != movingCursor);
    app.gameState.session.pending = game::BCMove{};
    app.render();
    assert(SDL_GetCursor() == movingCursor);
    return checkedCursor;
}

void Application::InputChecks::checkThinkingCursor(SDL_Cursor *movingCursor,
                                                   SDL_Cursor *checkedCursor) {
    app.gameState.session.pending.reset();
    assert(game::inCheck(&app.gameState.session.game));
    app.computer.start(app.gameState.session.game, app.gameState.session.past, false, 0, 1, true);
    app.render();
    assert(SDL_GetCursor() == app.thinkingCursor.get());
    assert(SDL_GetCursor() != SDL_GetDefaultCursor());
    assert(SDL_GetCursor() != movingCursor);
    assert(SDL_GetCursor() != checkedCursor);
}

void Application::InputChecks::checkDefaultCursorOutsideBoard() {
    app.menuBar.open(0);
    app.render();
    assert(SDL_GetCursor() == SDL_GetDefaultCursor());
    app.menuBar.close();
    app.ui.alertId = 402;
    app.render();
    assert(SDL_GetCursor() == SDL_GetDefaultCursor());
    app.ui.alertId = 0;
    app.ui.mouseY = 0;
    app.render();
    assert(SDL_GetCursor() == SDL_GetDefaultCursor());
    app.ui.mouseY = 100;
    SDL_Event leave{};
    leave.type = SDL_EVENT_WINDOW_MOUSE_LEAVE;
    app.handleEvent(leave);
    app.render();
    assert(SDL_GetCursor() == SDL_GetDefaultCursor());
}

void Application::InputChecks::checkMenuTracking() {
    checkHeldMenuNavigation();
    const double speedBefore = app.animation.speed;
    const auto speedMenu = checkMenuLayout();
    checkAllAnimationSpeeds(speedMenu);
    checkHeldSpeedMenu(speedMenu);
    app.animation.speed = speedBefore;
    checkUnavailableAndOutsideMenuItems();
    checkStickyMenuNavigation();
    checkStickySpeedMenu(speedMenu);
    app.animation.speed = speedBefore;
    checkMenusDuringAnimation(speedMenu);
    checkFpsMenu();
}

void Application::InputChecks::checkFpsMenu() {
    const int heading = MenuBar::headingX(kDebugMenu);
    const int item = MenuBar::popupLeft(kDebugMenu, app.boardLayout.viewWidth()) + 16;
    auto toggle = [&] {
        app.handlePointerPress(heading, 6);
        app.handlePointerRelease(item, 26);
    };
    assert(!app.fps && app.menuBar.headingAt(heading, 6) == kDebugMenu);
    toggle();
    assert(app.fps && app.menuChecked(kDebugMenu, kShowFpsItem));
    const Uint64 start = app.fps->startedAt;
    for (unsigned frame = 1; frame < 30; ++frame)
        app.recordPresentedFrame(start + 16 * frame);
    assert(app.fps->rate < 0);
    app.recordPresentedFrame(start + 500);
    assert(app.fps->rate == 60 && app.fps->presents == 0);
    toggle();
    assert(!app.fps && !app.menuChecked(kDebugMenu, kShowFpsItem));
}

void Application::InputChecks::checkHeldMenuNavigation() {
    // Native MenuSelect adapter regression (original call 0x103f6): use event handlers.
    app.handlePointerPress(MenuBar::headingX(0), 6);
    assert(app.menuBar.selection().menu == 0 && !app.ui.alertId);
    app.menuBar.track(MenuBar::headingX(2), 6, app.boardLayout.viewWidth());
    assert(app.menuBar.selection().menu == 2 && app.menuBar.selection().item == -1);
    bool soundBefore = app.animation.soundEnabled;
    app.menuBar.track(MenuBar::headingX(2) + 20, 26, app.boardLayout.viewWidth());
    assert(app.menuBar.selection().item == 0 && app.animation.soundEnabled == soundBefore);
    app.handlePointerRelease(MenuBar::headingX(2) + 20, 26);
    assert(app.menuBar.selection().menu == -1 && app.animation.soundEnabled != soundBefore);
    app.animation.soundEnabled = soundBefore;
}

Application::InputChecks::SpeedMenu Application::InputChecks::checkMenuLayout() {
    const int viewHeading = MenuBar::headingX(kViewMenu);
    const int actionsHeading = viewHeading + MenuBar::headingWidth(kViewMenu);
    assert(app.menuBar.headingAt(viewHeading, 6) == kViewMenu);
    assert(app.menuBar.headingAt(actionsHeading, 6) == kActionsMenu);
    assert(std::strcmp(app.menuResource(kViewMenu).title, "View") == 0);
    if (app.lichessMenuVisible())
        assert(app.menuBar.headingAt(actionsHeading + MenuBar::headingWidth(kActionsMenu), 6) ==
               kLichessMenu);
    assert(app.menuResource(kActionsMenu).count == 3);
    const int speedItemX = MenuBar::popupLeft(kViewMenu, app.boardLayout.viewWidth()) + 20;
    const auto speedPopup = MenuBar::speedMenuBounds(app.boardLayout.viewWidth());
    const int speedRow = speedPopup.y + 4;
    const int speedChoiceX = speedPopup.x + 20;
    assert(speedPopup.x >= 0 && speedPopup.x + speedPopup.w <= app.boardLayout.viewWidth());
    assert(app.menuResource(0).items == menu_401 && app.menuResource(2).items == menu_403);
    return {viewHeading, speedItemX, speedRow, speedChoiceX};
}

void Application::InputChecks::checkAllAnimationSpeeds(const SpeedMenu &menu) {
    constexpr double speeds[] = {1.0, 1.25, 1.5, 1.75, 2.0};
    for (int choice = 0; choice < 5; ++choice) {
        app.handlePointerPress(menu.viewHeading, 6);
        double before = app.animation.speed;
        app.menuBar.track(menu.speedItemX, menu.speedRow, app.boardLayout.viewWidth());
        assert(app.menuBar.selection().item == kAnimationSpeedItem &&
               app.animation.speed == before);
        // Keep the parent open on release, then click in the speed submenu.
        app.handlePointerRelease(menu.speedItemX, menu.speedRow);
        assert(app.menuBar.selection().menu == kViewMenu &&
               app.menuBar.selection().item == kAnimationSpeedItem &&
               app.animation.speed == before);
        int x = menu.speedChoiceX, y = menu.speedRow + choice * 18;
        app.menuBar.track(x, y, app.boardLayout.viewWidth());
        assert(app.menuBar.selection().menu == kViewMenu &&
               app.menuBar.selection().item == kAnimationSpeedItem &&
               app.animation.speed == before);
        app.render();
        if (choice == 2 && !app.options.screenshotPath.empty()) {
            Surface image(SDL_RenderReadPixels(app.rendererPtr, nullptr), SDL_DestroySurface);
            require(bool(image), "Speed submenu screenshot");
            auto path = app.options.screenshotPath.parent_path() / "animation-speed-menu.png";
            require(SDL_SavePNG(image.get(), path.u8string().c_str()),
                    "Speed submenu screenshot save");
        }
        app.handlePointerPress(x, y);
        app.handlePointerRelease(x, y);
        assert(app.menuBar.selection().menu == -1 && app.animation.speed == speeds[choice]);
    }
}

void Application::InputChecks::checkHeldSpeedMenu(const SpeedMenu &menu) {
    // Hover across both popups while held; leaving the popup must cancel selection.
    app.handlePointerPress(menu.viewHeading, 6);
    app.menuBar.track(menu.speedItemX, menu.speedRow, app.boardLayout.viewWidth());
    app.menuBar.track(menu.speedChoiceX, menu.speedRow + 2 * 18, app.boardLayout.viewWidth());
    app.handlePointerRelease(menu.speedChoiceX, menu.speedRow + 2 * 18);
    assert(app.menuBar.selection().menu == -1 && app.animation.speed == 1.5);
    app.handlePointerPress(menu.viewHeading, 6);
    app.menuBar.track(menu.speedItemX, menu.speedRow, app.boardLayout.viewWidth());
    app.menuBar.track(menu.speedChoiceX, menu.speedRow + 4 * 18, app.boardLayout.viewWidth());
    app.handlePointerRelease(500, 300);
    assert(app.menuBar.selection().menu == -1 && app.animation.speed == 1.5);
    app.handlePointerPress(menu.viewHeading, 6);
    app.menuBar.track(menu.speedItemX, menu.speedRow, app.boardLayout.viewWidth());
    app.menuBar.track(MenuBar::headingX(0), 6, app.boardLayout.viewWidth());
    app.handlePointerRelease(MenuBar::headingX(0),
                             6); // Dragging back onto a title leaves that menu open.
    assert(app.menuBar.selection().menu == 0 && app.menuBar.selection().item == -1 &&
           app.animation.speed == 1.5);
    app.handlePointerPress(MenuBar::headingX(0), 6);
    app.handlePointerRelease(MenuBar::headingX(0), 6);
    assert(app.menuBar.selection().menu == -1 && app.animation.speed == 1.5);
    app.handlePointerPress(menu.viewHeading, 6);
    app.menuBar.track(menu.speedItemX, menu.speedRow, app.boardLayout.viewWidth());
    SDL_Event escape{};
    escape.type = SDL_EVENT_KEY_DOWN;
    escape.key.key = SDLK_ESCAPE;
    app.handleEvent(escape);
    assert(app.menuBar.selection().menu == -1 && app.menuBar.selection().item == -1 &&
           app.menuBar.selection().speed == -1 && app.animation.speed == 1.5);
}

void Application::InputChecks::checkUnavailableAndOutsideMenuItems() {
    app.handlePointerPress(MenuBar::headingX(1), 6);
    app.menuBar.track(MenuBar::headingX(1) + 20, 26 + 18,
                      app.boardLayout.viewWidth()); // Undo unavailable with empty history.
    assert(app.menuBar.selection().item == -1 && app.gameState.session.past.empty());
    app.handlePointerRelease(MenuBar::headingX(1) + 20, 26 + 18);
    assert(app.menuBar.selection().menu == -1 && app.gameState.session.past.empty() &&
           !app.ui.alertId);
    app.handlePointerPress(MenuBar::headingX(0), 6);
    app.menuBar.track(500, 300, app.boardLayout.viewWidth());
    app.handlePointerRelease(500, 300);
    assert(app.menuBar.selection().menu == -1 && !app.ui.alertId);
}

void Application::InputChecks::checkStickyMenuNavigation() {
    // Click-to-open: releasing the heading keeps the menu open for a second click.
    app.handlePointerPress(MenuBar::headingX(0), 6);
    app.handlePointerRelease(MenuBar::headingX(0), 6);
    assert(app.menuBar.selection().menu == 0 && app.menuBar.selection().item == -1 &&
           !app.ui.alertId);
    app.menuBar.track(MenuBar::headingX(0) + 20, 26,
                      app.boardLayout.viewWidth()); // Hover without the button highlights rows.
    assert(app.menuBar.selection().menu == 0 && app.menuBar.selection().item == 0);
    app.menuBar.track(MenuBar::headingX(2), 6,
                      app.boardLayout.viewWidth()); // Moving over another title switches menus.
    assert(app.menuBar.selection().menu == 2 && app.menuBar.selection().item == -1);
    const bool soundBefore = app.animation.soundEnabled;
    app.handlePointerPress(MenuBar::headingX(2) + 20, 26);
    assert(app.menuBar.selection().menu == 2 && app.animation.soundEnabled == soundBefore);
    app.handlePointerRelease(MenuBar::headingX(2) + 20, 26);
    assert(app.menuBar.selection().menu == -1 && app.animation.soundEnabled != soundBefore);
    app.animation.soundEnabled = soundBefore;
    // Clicking the open title again closes it.
    app.handlePointerPress(MenuBar::headingX(0), 6);
    app.handlePointerRelease(MenuBar::headingX(0), 6);
    app.handlePointerPress(MenuBar::headingX(0), 6);
    app.handlePointerRelease(MenuBar::headingX(0), 6);
    assert(app.menuBar.selection().menu == -1 && !app.ui.alertId);
    // A press outside dismisses the menu, even if the pointer returns before release.
    int selectedBefore = app.gameState.session.selected;
    app.handlePointerPress(MenuBar::headingX(0), 6);
    app.handlePointerRelease(MenuBar::headingX(0), 6);
    app.handlePointerPress(500, 300);
    app.menuBar.track(MenuBar::headingX(0) + 20, 26, app.boardLayout.viewWidth());
    app.handlePointerRelease(MenuBar::headingX(0) + 20, 26);
    assert(app.menuBar.selection().menu == -1 && app.gameState.session.selected == selectedBefore &&
           !app.ui.alertId);
    app.handlePointerPress(MenuBar::headingX(0), 6);
    app.handlePointerRelease(MenuBar::headingX(0), 6);
    SDL_Event focusLost{};
    focusLost.type = SDL_EVENT_WINDOW_FOCUS_LOST;
    app.handleEvent(focusLost);
    app.handlePointerRelease(MenuBar::headingX(0) + 20, 26);
    assert(app.menuBar.selection().menu == -1 && !app.menuBar.isSticky() && !app.ui.alertId);
}

void Application::InputChecks::checkStickySpeedMenu(const SpeedMenu &menu, int choice) {
    // Click View, click Animation Speed, click a speed.
    app.handlePointerPress(menu.viewHeading, 6);
    app.handlePointerRelease(menu.viewHeading, 6);
    app.handlePointerPress(menu.speedItemX, menu.speedRow);
    app.handlePointerRelease(menu.speedItemX, menu.speedRow);
    assert(app.menuBar.selection().menu == kViewMenu &&
           app.menuBar.selection().item == kAnimationSpeedItem);
    app.render(false);
    const int choiceRow = menu.speedRow + choice * 18;
    app.handlePointerPress(menu.speedChoiceX, choiceRow);
    app.handlePointerRelease(menu.speedChoiceX, choiceRow);
    assert(app.menuBar.selection().menu == -1 && app.animation.speed == 1 + choice * 0.25);
}

void Application::InputChecks::checkMenusDuringAnimation(const SpeedMenu &menu) {
    const auto fight = importPgn("1. e4 d5 2. exd5 *");
    assert(fight.error.empty() && fight.moves.size() == 3);
    auto savedSession = app.gameState.session;
    const bool savedFlat = app.ui.flat;
    const bool savedFast = app.animation.fast, savedSound = app.animation.soundEnabled;
    const double savedSpeed = app.animation.speed;
    app.gameState.session = GameSession();
    for (size_t i = 0; i < fight.moves.size(); ++i)
        assert(app.gameState.session.apply(fight.moves[i], i == 2));

    assert(app.gameState.session.pending && !app.menuItemEnabled(1, 1));
    checkStickySpeedMenu(menu);
    app.animation.fast = app.animation.soundEnabled = false;
    app.ui.flat = false;
    app.syncAnimation();
    assert(app.animation.busy() && !app.animation.scene.flat);
    uint32_t ticks = app.animation.scene.previousTicks + 18;
    app.animation.tick(ticks);
    checkStickySpeedMenu(menu, 0);
    ticks += 6;
    app.animation.tick(ticks);
    assert(app.animation.scene.previousTicks == ticks);

    for (int step = 0; step < 1000 && app.animation.busy() &&
                       app.animation.perspectiveFrame().fadePhase < 0; ++step) {
        ticks += 6;
        app.animation.tick(ticks);
    }
    assert(app.animation.busy() && app.animation.perspectiveFrame().fadePhase == 0);

    app.lichess.game.active = true;
    checkStickySpeedMenu(menu);
    app.lichess.game.active = false;
    assert(app.animation.busy() && app.animation.perspectiveFrame().fadePhase == 0);
    app.animation.tick(ticks + 4);
    assert(app.animation.perspectiveFrame().fadePhase == 0);
    app.animation.tick(ticks + 5);
    assert(app.animation.perspectiveFrame().fadePhase == 1);
    app.animation.finishImmediately();
    assert(!app.animation.busy() && app.animation.perspectiveFrame().fadePhase < 0);

    app.animation.cancel();
    app.animation.fast = savedFast;
    app.animation.soundEnabled = savedSound;
    app.animation.speed = savedSpeed;
    app.ui.flat = savedFlat;
    app.gameState.session = savedSession;
}

void Application::checkCustomCursors() {
    InputChecks(*this).checkCustomCursors();
}

void Application::checkMenuTracking() {
    InputChecks(*this).checkMenuTracking();
}

void Application::queueFocusLossEvents() {
    performMenuAction(5, 0);
    assert(ui.alertId == 402);
    // Native integration: send real queued SDL events through the main dispatcher.
    SDL_Event down{};
    down.type = SDL_EVENT_MOUSE_BUTTON_DOWN;
    down.button.windowID = window.id();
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
    down.button.windowID = window.id();
    down.button.button = SDL_BUTTON_LEFT;
    down.button.x = 2 * about.left + button.left + button.right;
    down.button.y = 2 * about.top + button.top + button.bottom;
    require(SDL_PushEvent(&down), "Push About press");
    down.type = SDL_EVENT_MOUSE_BUTTON_UP;
    require(SDL_PushEvent(&down), "Push About release");
}
