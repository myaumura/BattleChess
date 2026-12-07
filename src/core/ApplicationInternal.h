#ifndef BC_APPLICATION_INTERNAL_H
#define BC_APPLICATION_INTERNAL_H

#include "game/GameState.h"
#include "interface/FileDialog.h"
#include "object/GameTextures.h"
#include "system/SDLHelpers.h"
#include "ui/UIState.h"
#include "drawing/AnimationHost.h"
#include "features/idle/IdleAnimator.h"
#include "features/lichess/LichessProtocol.h"
#include "management/ComputerPlayer.h"
#include "management/ModemHost.h"
#include "original.hpp"
#include <array>
#include <deque>
#include <exception>
#include <memory>
#include <unordered_map>

class LichessClient;
struct LichessMessage;

/* Native Lichess session state (ApplicationLichess.cpp); no original counterpart.
 * The SDL thread owns all of it; the client only moves bytes. */
struct LichessState {
#ifdef BC_HAVE_LICHESS
    std::unique_ptr<LichessClient> client;
#endif
    bool offline = false;            // Smoke checks record requests instead of sending them.
    std::vector<std::string> outbox; // Recorded requests in offline mode.
    std::string testServer;
    std::string token, username;
    bool tokenFromPrompt = false, connecting = false, connected = false;
    Uint64 reconnectEventsAt = 0, reconnectGameAt = 0;
    Uint64 nextStreamGeneration = 0;
    std::unordered_map<std::string, Uint64> streamGenerations;
    // The current or last online game.
    std::string gameId, color, opponent, speed;
    bool inGame = false, gameReady = false, onlineSession = false, seeking = false;
    LichessGameFull meta;
    LichessGameState state;
    Uint64 stateAt = 0;
    bool opponentOffersDraw = false, drawPrompted = false, opponentGone = false;
    size_t timeControl = 0;
    LichessAnimationPolicy policy = LichessAnimationPolicy::automatic;
    bool fastPending = false; // The pending animation is an online Fast one.
    // A game we asked for (AI, challenge, seek, accepted challenge) opens directly; games
    // already running on the account are offered for resuming instead of taking over.
    bool expectingGame = false, challenging = false;

    // Games in progress on the account (GET /api/account/playing and the event stream).
    struct LobbyGame {
        std::string id, color, opponent, speed;
        bool myTurn = false, boardPlayable = true;
        long long secondsLeft = -1;
    };

    std::vector<LobbyGame> games;
    // The lobby: a modal list of running games and incoming challenges.
    bool lobbyOpen = false, lobbyOnConnect = false;
    int lobbySelection = 0, lobbyPressed = -1, lobbyClickRow = -1;
    Uint64 lobbyClickAt = 0;
    std::string lobbyStatus;
    std::deque<LichessChallenge> challenges;
    std::string promptedChallenge;
    explicit LichessState(const char *testServer = nullptr);
    ~LichessState();
    LichessState &operator=(LichessState &&) noexcept;
    const char *baseUrl() const;
    bool usesKeychain() const;
};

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
    LichessState lichess;

    int fillWidth = 0, fillHeight = 0;
    int presentedWidth = 0, presentedHeight = 0;
    int presentedOutputWidth = 0, presentedOutputHeight = 0;
    bool drawingFrame = false;
    std::exception_ptr resizeDrawError;
    static constexpr int kFlatViewMargin = 8;
    static constexpr int kFlatViewLeft = flat_hit_x[0] - kFlatViewMargin;
    static constexpr int kFlatViewWidth = flat_hit_x[8] + kFlatViewMargin - kFlatViewLeft;
    static constexpr int kPanelHeight = 112, kCapturedHeight = 26;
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

    // In the dual view, enlarge the perspective board by a whole number of pixels.
    int boardZoom = 1;
    static constexpr int kMaxBoardZoom = 4;
    Texture perspectiveTarget{nullptr, SDL_DestroyTexture};

    void requestQuit();

    // Menus
    static constexpr int kActionsMenu = 7, kLichessMenu = 8, kViewMenu = 9;
    static constexpr int kExportPgnItem = 0, kImportPgnItem = 1, kExportGifItem = 2;
    static constexpr int kAnimationSpeedItem = 0, kBothBoardsItem = 1, kFullScreenItem = 2;
    static constexpr int kIdleAnimationsItem = 3, kCoordinatesItem = 4, kCapturedItem = 5;
    static constexpr int kRotateItem = 6, kAutoRotateItem = 7, kRotate3DItem = 8;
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
        kLichessItemCount
    };

    // Native text prompts outside the original dialog resources.
    static constexpr int kTokenPrompt = 900, kUsernamePrompt = 901;
    // Native alert commands beyond the original ones.
    static constexpr int kConfirmAcceptChallenge = 20, kConfirmAcceptDraw = 21, kConfirmResign = 22;
    static constexpr int kMenuWidth = 250;

    // Native GIF side prompt, held in ui.alertId like the resource-backed alerts.
    static constexpr int kGifSideAlert = 950;
    bool gifFromBlack = false, gifPromptDefaultBlack = false;

    bool largeLayout() const {
        return dualView() && boardZoom > 1;
    }
    int dualCanvasWidth(int zoom) const;
    int dualCanvasHeight(int zoom) const;
    int columnLeft() const;
    SDL_Rect perspectiveRect() const;
    bool overBoard(int x, int y) const;

    // The panel spans the boards at 1x and sits under the flat board at larger zooms.
    struct PanelGeometry {
        int left, top, width, height;
        int movesLeft, movesRight, movesTop, movesRows;
        int capturedTop;
        bool stacked;
    };
    PanelGeometry panelGeometry() const;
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
    // The 3D board is drawn from Black's side (View → Rotate 3D Board Too).
    bool rotated3D() const {
        return ui.rotate3D && ui.rotateFlat && !ui.editing;
    }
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

    // Board, menus and dialogs (ApplicationRender.cpp).
    static bool SDLCALL redrawOnLiveResize(void *userdata, SDL_Event *event);
    void render(bool saveScreenshot = true);
    bool dualView() const;
    int viewWidth() const;
    int flatViewOrigin() const;
    void applyLayout(bool resizeWindow);
    const recoveredCore::Position &flatViewPosition() const;
    void renderBoard();
    void renderBoardView(bool viewFlat, bool primary);
    void renderMenus();
    void renderDialogs();
    void captureScreenshot();

    // Lichess online play (ApplicationLichess.cpp).
    bool lichessAvailable() const;
    bool lichessMenuVisible() const;
    const char *lichessMenuLabel(int item) const;
    bool lichessItemEnabled(int item) const;
    void lichessMenuAction(int item);
    void lichessRequest(const std::string &tag, const std::string &method, const std::string &path,
                        const std::string &form = "");
    void lichessOpenStream(const std::string &name, const std::string &method,
                           const std::string &path, const std::string &form = "");
    void lichessCloseStream(const std::string &name);
    void lichessConnect(const std::string &token, bool fromPrompt);
    void lichessDisconnect();
    void lichessJoinGame(const std::string &id, const std::string &color,
                         const std::string &opponent);
    void lichessLeaveGame();

    // Lobby (ApplicationLichess.cpp).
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
    int viewHeight() const;
    std::array<std::vector<uint8_t>, 2> capturedPieces() const;
    void renderCaptured(int top, int width);
    void renderBelowBoard();
    void renderCoordinates(bool viewFlat, bool rotated);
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
    void checkBoardAids();
    void checkLichess(const fs::path &directory);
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
