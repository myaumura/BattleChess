#ifndef BC_APPLICATION_INTERNAL_H
#define BC_APPLICATION_INTERNAL_H

#include "core/ApplicationWindow.h"
#include "game/GameState.h"
#include "interface/FileDialog.h"
#include "object/GameTextures.h"
#include "system/SDLHelpers.h"
#include "ui/UIState.h"
#include "ui/MoveList.h"
#include "ui/MenuBar.h"
#include "drawing/AnimationHost.h"
#include "drawing/BoardRenderer.h"
#include "drawing/BoardLayout.h"
#include "drawing/FigureRenderer.h"
#include "features/idle/IdleAnimator.h"
#include "features/lichess/LichessState.h"
#include "management/ComputerPlayer.h"
#include "management/ModemHost.h"
#include "native/SavedGame.h"
#include "original.hpp"
#include <array>
#include <optional>

struct ApplicationOptions {
    fs::path data, screenshotPath;
    std::string serialPath;
    bool modemQuitWindow = false;
    bool smoke = false, check = false, flat = false, animationCheck = false, modemCheck = false;
    bool both = false;
    // --rotate-3d: start with View → Rotate 3D Board Too switched on.
    bool rotate3D = false;
};

/* Internal host interface. The UI and game state belong to the SDL thread; the
 * recovered C engine and asynchronous hosts keep their existing interfaces.
 * Window, renderer, artwork and animation outlive Application in runApplication. */
class Application {
  public:
    Application(const ApplicationOptions &, ApplicationWindow &, GameTextures &,
                const BackgroundRenderer &, AnimationHost &, uint32_t &randomState);
    ~Application();
    int run();

  private:
    const ApplicationOptions &options;
    ApplicationWindow &window;
    SDL_Renderer *rendererPtr;
    GameTextures &textures;
    const BackgroundRenderer &background;
    AnimationHost &animation;
    BoardRenderer boardRenderer;
    FigureRenderer figureRenderer;
    GameState gameState;
    SavedGame savedGame;
    ComputerPlayer computer;
    ModemHost modem;
    Cursor blockedCursor, thinkingCursor, checkedCursor;
    UIState ui;
    BoardLayout boardLayout{ui};
    IdleAnimator idle;
    LichessState lichess;

    int presentedWidth = 0, presentedHeight = 0;
    int presentedOutputWidth = 0, presentedOutputHeight = 0;
    bool drawingFrame = false;
    struct FpsSample {
        Uint64 startedAt;
        unsigned presents = 0;
        int rate = -1;
    };
    std::optional<FpsSample> fps;
    MoveList moveList;
    MenuBar menuBar{{
        [this](int menu) -> const OriginalMenu & { return menuResource(menu); },
        [this](int menu) { return menuVisible(menu); },
        [this](int menu, int item) { return menuItemEnabled(menu, item); },
        [this](int menu, int item, const char *label) { return menuLabel(menu, item, label); },
        [this](int menu, int item) { return menuChecked(menu, item); },
    }};
    int gifProgressFrames = 0;
    bool gifProgressCaptured = false;
    bool running = true, quitting = false;
    Uint64 quitDeadline = 0;
    int rendered = 0;
    Uint32 fileEvent;
    const int logicalWidth = original_content_width;
    enum class ModemCheckStage : uint8_t {
        localMove,
        remoteMove,
        remotePromotion,
        whiteQuit,
        blackQuit,
        localQuit,
    };
    ModemCheckStage modemCheckStage = ModemCheckStage::localMove;
    Uint64 modemCheckDeadline = 0;

    void requestQuit();

    // Menus
    static constexpr int kActionsMenu = 7, kLichessMenu = 8, kViewMenu = MenuBar::kViewMenu;
    static constexpr int kDebugMenu = MenuBar::kDebugMenu, kShowFpsItem = 0;
    static constexpr int kExportPgnItem = 0, kImportPgnItem = 1, kExportGifItem = 2;
    static constexpr int kAnimationSpeedItem = MenuBar::kAnimationSpeedItem;
    static constexpr int kBothBoardsItem = 1, kFullScreenItem = 2;
    static constexpr int kIdleAnimationsItem = 3, kCoordinatesItem = 4, kCapturedItem = 5;
    static constexpr int kRotateItem = 6, kAutoRotateItem = 7, kRotate3DItem = 8;
    static constexpr int kLegalMovesItem = 9;
    // Native Lichess menu rows.
    enum LichessItem {
        kLichessConnect = 0,
        kLichessForget,
        kLichessGames,
        kLichessAnalyse,
        kLichessSeparator1,
        kLichessPlayAi,
        kLichessChallenge,
        kLichessSeek,
        kLichessTime,
        kLichessAnimations,
        kLichessSeparator2,
        kLichessDraw,
        kLichessResign,
        kLichessLeave,
        kLichessPuzzle,
        kLichessItemCount
    };

    // Native text prompts outside the original dialog resources.
    static constexpr int kTokenPrompt = 900, kUsernamePrompt = 901;
    // Native alert commands beyond the original ones.
    static constexpr int kConfirmAcceptChallenge = 20, kConfirmAcceptDraw = 21, kConfirmResign = 22;
    static constexpr int kFetchingPuzzle = 23;

    // Native GIF side prompt, held in ui.alertId like the resource-backed alerts.
    static constexpr int kGifSideAlert = 950;
    bool gifFromBlack = false, gifPromptDefaultBlack = false;

    const OriginalMenu &menuResource(int index);
    bool menuVisible(int index) const;
    const char *menuLabel(int menu, int item, const char *label) const;
    bool menuChecked(int menu, int item) const;
    bool menuItemEnabled(int menu, int item);
    void performMenuAction(int menu, int item);

    // Dialogs
    void showAlert(const std::string &value);
    void dismissAlert(int item);
    SDL_Point alertOffset(const OriginalDialog &dialog) const;
    void openTimeDialog();
    void acceptTextDialog();
    void handleTextKey(SDL_Keycode, SDL_Keymod);
    void openFileDialog(FileOperation);

    // Input
    void handleEvent(const SDL_Event &);
    void handlePointerRelease(int x, int y);
    void handlePointerPress(int x, int y);
    void setBothBoards(bool on);

    // Saved games and exports
    void saveGame(const fs::path &path);
    void exportPgnFile(fs::path path);
    void importPgnFile(const fs::path &path);
    void receiveFileResult(const FileResult &);
    void openGifDialog();
    void renderGifSidePrompt();
    void gifSidePromptRelease(int x, int y);
    void gifSidePromptKey(SDL_Keycode key);
    void chooseGifSide(int choice);
    int exportGifFile(fs::path path);

    // Turn scheduling and remote play (ApplicationGame.cpp).
    void sendBoard();
    void resetGame();
    void sendMove(game::BCMove, unsigned movingSide);
    void syncAnimation();
    void sendEnding();
    void finishTurn();
    void updateComputer();
    bool idleAllowed() const;
    void updateIdle();
    void updateAutoRotate();
    void updateModem();

    // Frame composition and board layout (ApplicationRender.cpp).
    void render(bool saveScreenshot = true);
    void applyLayout(bool resizeWindow);
    const recoveredCore::Position &flatViewPosition() const;
    void renderBoard();
    void renderBoardView(bool viewFlat, bool primary,
                         const BoardRenderer::MoveMarkers &moveMarkers);
    void renderMenus();
    void renderDialogs();
    void renderFps();
    void recordPresentedFrame(Uint64 now);
    void captureScreenshot();

    // Lichess online play (ApplicationLichess.cpp).
    bool lichessMenuVisible() const;
    const char *lichessMenuLabel(int item) const;
    bool lichessItemEnabled(int item) const;
    void lichessMenuAction(int item);
    bool sendLichessMove(game::BCMove move, unsigned movingSide);
    void lichessConnect(const std::string &token, bool fromPrompt);
    void lichessDisconnect();
    void lichessJoinGame(const std::string &id, const std::string &color,
                         const std::string &opponent);
    void lichessLeaveGame();
    void showPuzzleAlert(const std::string &value);
    void updateLichessPuzzle();

    // Lobby (LichessLobbyUI.cpp).
    enum LobbyButton {
        kLobbyOpen,
        kLobbyDecline,
        kLobbyTime,
        kLobbyPlayAi,
        kLobbyChallenge,
        kLobbySeek,
        kLobbyClose,
        kLobbyButtonCount
    };

    struct LobbyRow {
        bool challenge;
        size_t index;
    };

    std::vector<LobbyRow> lobbyRows() const;
    std::string lobbyRowText(const LobbyRow &row) const;
    SDL_Rect lobbyBox() const;
    SDL_Rect lobbyButtonRect(int button) const;
    const char *lobbyButtonLabel(int button) const;
    bool lobbyButtonEnabled(int button) const;
    void openLichessLobby();
    void renderLichessLobby();
    void lichessLobbyPress(int x, int y);
    void lichessLobbyRelease(int x, int y);
    void lichessLobbyKey(SDL_Keycode key);
    void lichessLobbyAction(int button);
    void lichessAnalyse();
    void lichessStartGame(const std::string &kind, const std::string &username = "");
    void lichessDismissAlert(int command, int item);
    void updateLichess();
    void handleLichessMessage(const LichessMessage &message);
    void handleLichessEvent(const Json &event);
    void handleLichessGameLine(const Json &event);
    void syncLichessGame(bool full);
    void finishLichessAnimation();
    bool lichessOwnTurn() const;
    long long lichessClock(bool white) const;
    std::string lichessColorPreference() const;
    void renderLichessClocks();
    void openLichessPrompt(int kind);
    void renderLichessPrompt();
    bool lichessPromptPress(int x, int y);
    void lichessPromptRelease(int x, int y);
    void acceptLichessPrompt();

    // Information panel and full screen (ApplicationPanel.cpp).
    std::array<std::vector<uint8_t>, 2> capturedPieces() const;
    void renderCaptured(int top, int width);
    void renderBelowBoard();
    void renderPanel();
    void handlePanelPress(int x, int y);
    void toggleFullscreen();

    // Native integration checks (ApplicationChecks.cpp and checks/).
    class BoardChecks;
    class FileChecks;
    class GameChecks;
    class IdleChecks;
    class InputChecks;
    class LichessChecks;
    class ModemChecks;

    void checkModem();
    void checkSmoke();
    void checkBoards();
    void checkIdleAnimations();
    void checkLichess(const fs::path &directory);
    void checkPgnImportAndGifExport(const fs::path &directory);
    void checkCustomCursors();
    void preparePromotionPosition();
    void checkPromotionSelection();
    void checkMenuTracking();
    void checkGameDialogs();
    void checkSavedGameDialogs(const fs::path &temporary);
    void checkBoardSetup();
    void checkCheckmateReset();
    void checkStalemateReset();
    void queueFocusLossEvents();
    void checkFocusLossAndQueueAboutEvents();
    void checkAboutAndPromotionWalk();
    void checkThinkingTime();
    void checkComputerPlay();
};

uint8_t playerForSide(const saveGame::BCSaveSettings &, unsigned side);
int checkAnimation(AnimationHost &, SDL_Renderer *, const fs::path &screenshotPath);

#endif
