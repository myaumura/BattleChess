#ifndef BC_APPLICATION_INTERNAL_H
#define BC_APPLICATION_INTERNAL_H

#include "game/GameState.h"
#include "interface/FileDialog.h"
#include "object/GameTextures.h"
#include "system/SDLHelpers.h"
#include "ui/UIState.h"
#include "drawing/AnimationHost.h"
#include "features/idle/IdleAnimator.h"
#include "management/ComputerPlayer.h"
#include "management/ModemHost.h"
#include "original.hpp"
#include <exception>

struct ApplicationOptions {
    fs::path data, screenshotPath;
    std::string serialPath;
    bool modemQuitWindow = false;
    bool smoke = false, check = false, flat = false, animationCheck = false, modemCheck = false;
    bool both = false;
};

/* Internal host interface. The UI and game state belong to the SDL thread; the
 * recovered C engine and asynchronous hosts keep their existing interfaces.
 * Window, renderer, textures and animation outlive Application in runApplication. */
class Application {
  public:
    Application(const ApplicationOptions &, SDL_Window *, SDL_Renderer *, GameTextures &,
                AnimationHost &, uint32_t &randomState);
    ~Application();
    int run();

  private:
    const ApplicationOptions &options;
    SDL_Window *window;
    SDL_Renderer *rendererPtr;
    GameTextures &textures;
    AnimationHost &animation;
    GameState gameState;
    ComputerPlayer computer;
    ModemHost modem;
    Cursor blockedCursor, thinkingCursor, checkedCursor;
    UIState ui;
    IdleAnimator idle;

    int presentedWidth = 0, presentedHeight = 0;
    int presentedOutputWidth = 0, presentedOutputHeight = 0;
    bool drawingFrame = false;
    std::exception_ptr resizeDrawError;
    static constexpr int kFlatViewMargin = 8;
    static constexpr int kFlatViewLeft = flat_hit_x[0] - kFlatViewMargin;
    static constexpr int kFlatViewWidth = flat_hit_x[8] + kFlatViewMargin - kFlatViewLeft;
    static constexpr int kPanelHeight = 112;
    struct PanelToken {
        std::string text;
        int ply; // Move index, or -1 for a move number.
        int x, row, width;
    };
    std::vector<game::BCGame> panelLine;
    std::vector<std::string> panelSan;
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
    static constexpr int kActionsMenu = 7;
    static constexpr int kExportPgnItem = 0, kImportPgnItem = 1, kExportGifItem = 2;
    static constexpr int kAnimationSpeedItem = 4, kBothBoardsItem = 5, kFullScreenItem = 6;
    static constexpr int kIdleAnimationsItem = 7;
    static constexpr int kMenuWidth = 250;
    const OriginalMenu &menuResource(int index);
    bool menuVisible(int index) const;
    int menuHeadingX(int index) const;
    int menuLeft(int index) const;
    bool menuItemEnabled(int menu, int item);
    void performMenuAction(int menu, int item);
    int menuHeadingAt(int x, int y);
    SDL_Rect speedMenuBounds() const;
    void trackMenu(int x, int y);
    void closeMenu();

    // Dialogs
    void showAlert(const std::string &value);
    void dismissAlert(int item);
    void openTimeDialog();
    void acceptTextDialog();
    void handleTextKey(SDL_Keycode, SDL_Keymod);
    void openFileDialog(FileOperation);

    // Input
    void handleEvent(const SDL_Event &);
    void handlePointerRelease(int x, int y);
    void handlePointerPress(int x, int y);
    int boardSquareAt(int x, int y) const;
    void setBothBoards(bool on);

    // Saved games and exports
    void saveGame(const fs::path &path);
    void exportPgnFile(fs::path path);
    void importPgnFile(const fs::path &path);
    void receiveFileResult(const FileResult &);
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
    void updateModem();

    // Board, menus and dialogs (ApplicationRender.cpp).
    static bool SDLCALL redrawOnLiveResize(void *userdata, SDL_Event *event);
    void render(bool saveScreenshot = true);
    bool dualView() const;
    int viewWidth() const;
    void applyLayout(bool resizeWindow);
    const recoveredCore::Position &flatViewPosition() const;
    void renderBoard();
    void renderBoardView(bool viewFlat, bool primary);
    void renderMenus();
    void renderDialogs();
    void captureScreenshot();

    // Information panel and full screen (ApplicationPanel.cpp).
    int viewHeight() const;
    const std::vector<std::string> &panelMoves();
    std::vector<PanelToken> panelTokens();
    void renderPanel();
    void handlePanelPress(int x, int y);
    bool fullscreen() const;
    void toggleFullscreen();

    // Existing native integration probes (ApplicationChecks.cpp).
    void checkModem();
    void checkSmoke();
    void checkBothBoards();
    void checkMovePanel();
    void checkIdleAnimations();
    void checkPgnImportAndGifExport(const fs::path &directory);
    void checkModemLocalMove();
    void checkModemRemoteMove();
    void checkModemPromotion();
    void checkModemWhiteQuit();
    void checkModemBlackAndLocalQuit();
    void checkBoardInteraction();
    void checkCustomCursors();
    void preparePromotionPosition();
    void checkPromotionSelection();
    void checkMenuTracking();
    void checkGameDialogs();
    void checkSavedGameDialogs(const fs::path &temporary);
    void checkNewGameConfirmation();
    void checkBoardSetup();
    void checkCheckmateReset();
    void checkStalemateReset();
    void queueFocusLossEvents();
    void checkFocusLossAndQueueAboutEvents();
    void checkAboutAndPromotionWalk();
    void checkThinkingTime();
    void checkComputerPlay();
    void checkLoadedPlayerModes();
    void checkForcedComputerMove();
    void checkMoveHintAndHistory();
    void checkComputerForceAndReset();
    void waitForComputerResult();
};

uint8_t playerForSide(const saveGame::BCSaveSettings &, unsigned side);
int checkAnimation(AnimationHost &, SDL_Renderer *, const fs::path &screenshotPath);

#endif
