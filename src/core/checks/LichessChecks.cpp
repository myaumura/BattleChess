#include "core/ApplicationInternal.h"
#include "features/lichess/LichessClient.h"
#include "Presentation.h"
#include <algorithm>
#include <cstring>
#include <fstream>
#include <iterator>
#include <stdexcept>

/* Lichess flow with injected server replies; requests are recorded, never sent. */
class Application::LichessChecks {
  public:
    explicit LichessChecks(Application &app) : app(app) {}
    void run(const fs::path &directory);

  private:
    Application &app;
    [[noreturn]] static void fail(const std::string &what) {
        throw std::runtime_error("Lichess: " + what);
    }

    bool sent(const std::string &request) const;
    bool sentPrefix(const std::string &prefix) const;
    void reply(const std::string &tag, int status, const std::string &body);
    void line(const std::string &stream, const std::string &body, Uint64 generation = 0);
    void state(const std::string &moves, const std::string &extra = "");
    void shot(const char *name);
    void click(int engineSquare);
    void press(int button);
    void checkConnect();
    void checkLobbyListing();
    void checkLobbyNavigation();
    LichessMessage checkRefusedGame();
    void checkOutgoingChallenge();
    void checkAnalysisUpload();
    void checkGameStart();
    void checkFairPlay(const LichessMessage &refused);
    void checkOptimisticMove();
    void checkOpponentMoves();
    void checkResyncAndDraw();
    void checkResignation(const fs::path &directory);
    void checkIncomingChallenge();
    void checkTestServer();
    void checkPuzzleFetch();
    void checkPuzzleResults();
};

void Application::LichessChecks::run(const fs::path &directory) {
    app.animation.cancel();
    app.gameState.session = GameSession();
    const saveGame::BCSaveSettings savedSettings = app.gameState.settings;
    const bool savedFlat = app.ui.flat;
    app.ui.flat = false;
    app.gameState.settings.whitePlayer = 0;
    app.gameState.settings.blackPlayer = 1;
    app.gameState.settings.level = 2;
    app.lichess.connection.outbox.clear();

    checkConnect();
    checkLobbyListing();
    checkLobbyNavigation();
    const auto refused = checkRefusedGame();
    checkOutgoingChallenge();
    checkAnalysisUpload();
    checkGameStart();
    checkFairPlay(refused);
    checkOptimisticMove();
    checkOpponentMoves();
    checkResyncAndDraw();
    checkResignation(directory);
    checkIncomingChallenge();
    checkTestServer();
    checkPuzzleFetch();
    checkPuzzleResults();

    app.animation.cancel();
    app.animation.minimumSpeed = 1;
    app.lichess = LichessState();
    app.lichess.connection.offline = true;
    app.ui.rotateFlat = false;
    app.gameState.session = GameSession();
    app.gameState.settings = savedSettings;
    app.ui.flat = savedFlat;
}

bool Application::LichessChecks::sent(const std::string &request) const {
    return std::find(app.lichess.connection.outbox.begin(), app.lichess.connection.outbox.end(),
                     request) != app.lichess.connection.outbox.end();
}

bool Application::LichessChecks::sentPrefix(const std::string &prefix) const {
    return std::any_of(app.lichess.connection.outbox.begin(), app.lichess.connection.outbox.end(),
                       [&](const std::string &r) { return r.rfind(prefix, 0) == 0; });
}

void Application::LichessChecks::reply(const std::string &tag, int status,
                                       const std::string &body) {
    LichessMessage message;
    message.tag = tag;
    message.status = status;
    message.body = body;
    app.handleLichessMessage(message);
}

void Application::LichessChecks::line(const std::string &stream, const std::string &body,
                                      Uint64 generation) {
    LichessMessage message;
    message.kind = LichessMessage::Kind::line;
    message.tag = stream;
    message.streamGeneration =
        generation ? generation : app.lichess.connection.streamGeneration(stream);
    message.status = 200;
    message.body = body;
    app.handleLichessMessage(message);
}

void Application::LichessChecks::state(const std::string &moves, const std::string &extra) {
    line("game", R"({"type":"gameState","moves":")" + moves +
                     R"(","wtime":590000,"btime":600000,"winc":0,"binc":0,"status":"started")" +
                     extra + "}");
}

void Application::LichessChecks::shot(const char *name) {
    app.render();
    if (app.options.screenshotPath.empty())
        return;
    Surface image(SDL_RenderReadPixels(app.rendererPtr, nullptr), SDL_DestroySurface);
    require(bool(image), "Lichess screenshot");
    auto path = app.options.screenshotPath.parent_path() / name;
    require(SDL_SavePNG(image.get(), path.u8string().c_str()), "Lichess screenshot save");
}

void Application::LichessChecks::click(int engineSquare) {
    int display = presentation::engineToDisplay(engineSquare), row = display / 8, col = display % 8;
    int x = (perspective_hit_x[row * 9 + col] + perspective_hit_x[row * 9 + col + 1]) / 2;
    int y = 20 + (perspective_hit_y[row] + perspective_hit_y[row + 1]) / 2;
    app.handlePointerPress(x, y);
    app.handlePointerRelease(x, y);
}

void Application::LichessChecks::press(int button) {
    SDL_Rect r = app.lobbyButtonRect(button);
    app.handlePointerPress(r.x + r.w / 2, r.y + r.h / 2);
    app.handlePointerRelease(r.x + r.w / 2, r.y + r.h / 2);
}

void Application::LichessChecks::checkConnect() {
    if (app.menuBar.headingAt(MenuBar::headingX(kLichessMenu) + 5, 6) != kLichessMenu)
        fail("menu missing from the Modem slot");
    if (app.menuItemEnabled(kLichessMenu, kLichessPlayAi) ||
        app.menuItemEnabled(kLichessMenu, kLichessAnalyse))
        fail("play and analyse enabled before connecting or moving");

    // Connect: without a token the prompt opens together with the token page.
    app.performMenuAction(kLichessMenu, kLichessConnect);
    if (app.ui.textDialog.open) {
        if (app.ui.textDialog.resourceId != kTokenPrompt ||
            !sentPrefix("OPEN https://lichess.org/account/oauth/token/create"))
            fail("token prompt");
        app.ui.textDialog.replace("lip_Test-Token");    // '-' is not a token character...
        app.ui.textDialog.replace("lip_TestToken_123"); // ...so only this lands.
        if (app.ui.textDialog.text != "lip_TestToken_123")
            fail("token characters");
        shot("lichess-token-prompt.png");
        app.acceptTextDialog();
    }
    if (!sent("GET /api/account") || !app.lichess.connection.connecting)
        fail("account request");
    reply("account", 200, R"({"id":"tester","username":"Tester"})");
    if (!app.lichess.connection.connected || app.lichess.connection.username != "Tester" ||
        !sent("STREAM events GET /api/stream/event"))
        fail("connection");
}

void Application::LichessChecks::checkLobbyListing() {
    // Connecting lists running games in the lobby; nothing takes over the board.
    if (!sent("GET /api/account/playing?nb=50"))
        fail("running games requested");
    reply(
        "playing", 200,
        R"({"nbMyTurn":1,"nowPlaying":[{"gameId":"old1","fullId":"old1xxxx","color":"black",)"
        R"("fen":"","hasMoved":true,"isMyTurn":true,"lastMove":"e2e4","opponent":{"id":"f",)"
        R"("username":"Friend","rating":1500},"perf":"correspondence","rated":false,"rating":1500,)"
        R"("secondsLeft":86000,"source":"friend","speed":"correspondence","variant":{"key":"standard"}},)"
        R"({"gameId":"web1","fullId":"web1xxxx","color":"white","fen":"","hasMoved":true,)"
        R"("isMyTurn":false,"lastMove":"","opponent":{"id":"g","username":"Speedy"},"perf":"bullet",)"
        R"("rated":true,"rating":1500,"secondsLeft":50,"source":"pool","speed":"bullet",)"
        R"("variant":{"key":"standard"}}]})");
    if (!app.lichess.lobby.open || app.lichess.game.active || app.lobbyRows().size() != 2 ||
        app.lichess.lobby.games[1].boardPlayable)
        fail("lobby on connect");
    if (app.lobbyRowText(app.lobbyRows()[0]) != "Friend (1500) - correspondence - your move")
        fail("lobby row text");
    shot("lichess-lobby.png");
    if (app.menuItemEnabled(0, 0))
        fail("menus behind the lobby");
}

void Application::LichessChecks::checkLobbyNavigation() {
    // Keys move the selection; a bullet game can only be opened in the browser.
    app.lichessLobbyKey(SDLK_DOWN);
    if (std::string(app.lobbyButtonLabel(kLobbyOpen)) != "In Browser")
        fail("bullet game marked for the browser");
    app.lichessLobbyKey(SDLK_RETURN);
    const std::string &opened = app.lichess.connection.outbox.back();
    if (opened.rfind("OPEN ", 0) != 0 || opened.compare(opened.size() - 5, 5, "/web1") != 0)
        fail("bullet game opened in the browser");
    app.lichessLobbyKey(SDLK_ESCAPE);
    if (app.lichess.lobby.open)
        fail("Escape closes the lobby");

    // Games... reopens it; Open joins the selected game.
    app.performMenuAction(kLichessMenu, kLichessGames);
    if (!app.lichess.lobby.open)
        fail("Games... opens the lobby");
    app.lichess.lobby.selection = 0;
    press(kLobbyOpen);
    if (!app.lichess.game.active || app.lichess.game.color != "black" || app.lichess.lobby.open ||
        !sent("STREAM game GET /api/board/game/stream/old1") || !app.ui.rotateFlat)
        fail("open a game from the lobby (as Black, 2D board rotated)");

    // Leave Game returns to a local board without resigning.
    app.performMenuAction(kLichessMenu, kLichessLeave);
    if (app.lichess.game.active || app.ui.alertId != 406 ||
        sentPrefix("POST /api/board/game/old1/resign") || !sent("CLOSE game"))
        fail("leave game");
    app.dismissAlert(1);
    if (!app.menuItemEnabled(0, 0))
        fail("New Game after leaving");
}

LichessMessage Application::LichessChecks::checkRefusedGame() {
    // A game Lichess refuses to stream is left and marked for the browser.
    app.lichessJoinGame("old1", "black", "Friend");
    const Uint64 retiredGameStream = app.lichess.connection.streamGeneration("game");
    LichessMessage refused;
    refused.kind = LichessMessage::Kind::closed;
    refused.tag = "game";
    refused.streamGeneration = retiredGameStream;
    refused.status = 400;
    refused.body = R"({"error":"This game cannot be played with the Board API."})";
    app.handleLichessMessage(refused);
    if (app.lichess.game.active || app.ui.alertId != 406 ||
        app.lichess.lobby.games[0].boardPlayable)
        fail("refused game stream is left");
    app.dismissAlert(1);
    click(0x14); // e2: the board works again.
    if (app.gameState.session.selected != 0x14)
        fail("board locked after leaving an online game");
    app.gameState.session = GameSession();
    return refused;
}

void Application::LichessChecks::checkOutgoingChallenge() {
    // Challenge a friend from the lobby, then withdraw it.
    app.openLichessLobby();
    press(kLobbyChallenge);
    if (!app.ui.textDialog.open || app.ui.textDialog.resourceId != kUsernamePrompt)
        fail("username prompt");
    app.ui.textDialog.replace("friend_1");
    app.acceptTextDialog();
    if (!sent("STREAM challenge POST /api/challenge/friend_1 rated=false&clock.limit=600&"
              "clock.increment=0&color=white&keepAliveStream=true") ||
        !app.lichess.lobby.challenging || app.ui.alertId != 406)
        fail("challenge sent");
    app.dismissAlert(1);
    if (std::string(app.lobbyButtonLabel(kLobbyChallenge)) != "Cancel Ch." ||
        app.lobbyButtonEnabled(kLobbyPlayAi))
        fail("pending challenge in the lobby");
    press(kLobbyChallenge);
    if (app.lichess.lobby.challenging || app.lichess.lobby.expectingGame ||
        !sent("CLOSE challenge"))
        fail("challenge withdrawn");
    press(kLobbyClose);
    if (app.lichess.lobby.open)
        fail("Close button");
}

void Application::LichessChecks::checkAnalysisUpload() {
    // Analysis upload for a local game.
    game::BCMove moves[game::kMoveCapacity];
    game::legalMoves(&app.gameState.session.game, moves);
    app.gameState.session.apply(moves[0], false);
    app.performMenuAction(kLichessMenu, kLichessAnalyse);
    if (!sentPrefix("POST /api/import pgn="))
        fail("analysis upload");
    reply("import", 200, R"({"id":"imp1","url":"https://lichess.org/imp1"})");
    if (!sent("OPEN https://lichess.org/imp1"))
        fail("analysis page");
    app.gameState.session = GameSession();
}

void Application::LichessChecks::checkGameStart() {
    // Play the AI as White (Settings: Human White, Mac Black), level from the Level menu.
    app.lichess.lobby.timeControl = 0;
    app.performMenuAction(kLichessMenu, kLichessPlayAi);
    if (!sent("POST /api/challenge/ai level=2&clock.limit=600&clock.increment=0&color=white"))
        fail("AI challenge request");
    if (!app.gameState.session.apply({0x34, 0x14, 0, 6, 0}, true))
        fail("join fixture: pending local move");
    line("events", R"({"type":"gameStart","game":{"gameId":"g1","fullId":"g1xxxx","color":"white",)"
                   R"("opponent":{"id":null,"username":"AI","ai":2}}})");
    if (!app.lichess.game.active || !sent("STREAM game GET /api/board/game/stream/g1"))
        fail("game start");
    if (app.menuItemEnabled(kLichessMenu, kLichessPuzzle))
        fail("puzzle loading cannot interrupt an online game");
    app.syncAnimation();
    if (app.animation.busy() || app.gameState.session.pending ||
        sentPrefix("POST /api/board/game/g1/move/"))
        fail("joining must not animate or send a pending local move");
    state("e2e4 e7e5");
    click(0x06);
    click(0x25);
    if (app.gameState.session.pending || app.gameState.session.past.size() != 1)
        fail("gameState before gameFull must not unlock the board");
    line("game", R"({"type":"gameFull","id":"retired","state":{"moves":"","status":"started"}})");
    if (app.gameState.session.past.size() != 1)
        fail("a gameFull for a previous game must not replace the board");
    line("game", R"({"type":"gameFull","id":"g1","initialFen":"invalid",)"
                 R"("state":{"moves":"","status":"started"}})");
    if (app.lichess.game.ready || app.gameState.session.past.size() != 1 || app.ui.alertId != 406)
        fail("an invalid gameFull must leave the board locked");
    app.dismissAlert(1);
    line(
        "game",
        R"({"type":"gameFull","id":"g1","initialFen":"startpos","speed":"rapid",)"
        R"("clock":{"initial":600000,"increment":0},"white":{"id":"tester","name":"Tester",)"
        R"("rating":1500},"black":{"aiLevel":2},"state":{"type":"gameState",)"
        R"("moves":"e2e4 e7e5","wtime":600000,"btime":600000,"winc":0,"binc":0,"status":"started"}})");
    if (app.gameState.session.past.size() != 2 || app.animation.busy() ||
        app.gameState.session.pending)
        fail("gameFull sync without animation");
}

void Application::LichessChecks::checkFairPlay(const LichessMessage &refused) {
    // Fair play: no engine moves, hints or local history commands.
    if (app.menuItemEnabled(1, 0) || app.menuItemEnabled(1, 1) || app.menuItemEnabled(1, 3) ||
        app.menuItemEnabled(0, 0) || app.menuItemEnabled(2, 6) ||
        app.menuItemEnabled(kActionsMenu, kExportGifItem) ||
        !app.menuItemEnabled(kActionsMenu, kExportPgnItem) ||
        !app.menuItemEnabled(kViewMenu, kAnimationSpeedItem) ||
        app.menuItemEnabled(kViewMenu, kIdleAnimationsItem))
        fail("menus during an online game");
    app.gameState.session.computerRequested = true;
    app.updateComputer();
    if (app.computer.busy() || app.gameState.session.computerRequested)
        fail("engine ran during an online game");

    line("game", R"({"type":"gameState","moves":"","status":"started"})", refused.streamGeneration);
    if (app.gameState.session.past.size() != 2 || !app.lichessOwnTurn())
        fail("a state from a retired stream must not replace the board");
    app.handleLichessMessage(refused);
    if (!app.lichessOwnTurn() || app.ui.alertId)
        fail("closing a retired stream must not lock or leave the active game");
}

void Application::LichessChecks::checkOptimisticMove() {
    // Own move: sent at commit; Auto + rapid + quiet = fast animation.
    click(0x06);
    click(0x25);
    if (app.gameState.session.past.size() != 3)
        fail("own move");
    app.syncAnimation();
    if (!sent("POST /api/board/game/g1/move/g1f3") || !app.animation.busy() ||
        app.animation.minimumSpeed != 2)
        fail("own move sent and animated fast");
    state("e2e4 e7e5 g1f3");
    if (app.gameState.session.past.size() != 3 || !app.animation.busy() ||
        app.gameState.session.pending)
        fail("a matching server echo preserves the optimistic move and animation");
}

void Application::LichessChecks::checkOpponentMoves() {
    // The reply arrives mid-animation; the flat board already shows it.
    state("e2e4 e7e5 g1f3 b8c6");
    if (app.gameState.session.past.size() != 4 || !app.gameState.session.pending ||
        std::memcmp(&app.flatViewPosition(), &app.gameState.session.game.position,
                    sizeof(recoveredCore::Position)) != 0)
        fail("opponent reply queued with the flat board up to date");
    // A click finishes the animation and selects at once.
    click(0x05);
    if (app.animation.busy() || app.gameState.session.pending ||
        app.gameState.session.selected != 0x05)
        fail("click during animation");
    app.gameState.session.selected = -1;

    // Server echo of an own move does not animate; an opponent capture under Auto/rapid
    // appears at once.
    state("e2e4 e7e5 g1f3 b8c6 f1b5");
    if (app.gameState.session.past.size() != 5 || app.gameState.session.pending)
        fail("own move echo");
    state("e2e4 e7e5 g1f3 b8c6 f1b5 c6d4");
    app.finishLichessAnimation();
    state("e2e4 e7e5 g1f3 b8c6 f1b5 c6d4 f3d4");
    state("e2e4 e7e5 g1f3 b8c6 f1b5 c6d4 f3d4 e5d4");
    if (app.gameState.session.past.size() != 8 || app.gameState.session.pending ||
        app.animation.busy())
        fail("opponent capture shown at once");
    long long clock = app.lichessClock(true);
    if (clock > 590000 || clock < 580000)
        fail("white clock");
    if (formatLichessClock(app.lichessClock(false)) != "10:00")
        fail("black clock");
    app.menuBar.open(kLichessMenu);
    shot("lichess-game.png");
    app.menuBar.close();
}

void Application::LichessChecks::checkResyncAndDraw() {
    // A jump of several moves (or a mismatch) rebuilds without animation.
    state("e2e4 e7e5 g1f3 b8c6 f1b5 c6d4 f3d4 e5d4 e1g1 g8f6 d2d3");
    if (app.gameState.session.past.size() != 11 || app.gameState.session.pending)
        fail("multi-move resync");

    // Draw offer from the opponent, accepted.
    state("e2e4 e7e5 g1f3 b8c6 f1b5 c6d4 f3d4 e5d4 e1g1 g8f6 d2d3", R"(,"bdraw":true)");
    if (app.ui.alertId != 402 || app.ui.confirmAction != kConfirmAcceptDraw)
        fail("draw offer prompt");
    app.dismissAlert(1);
    if (!sent("POST /api/board/game/g1/draw/yes"))
        fail("draw accepted");
}

void Application::LichessChecks::checkResignation(const fs::path &directory) {
    // Resign through the menu.
    app.performMenuAction(kLichessMenu, kLichessResign);
    if (app.ui.alertId != 402 || app.ui.confirmAction != kConfirmResign)
        fail("resign confirmation");
    app.dismissAlert(1);
    if (!sent("POST /api/board/game/g1/resign"))
        fail("resign request");
    line("game",
         R"({"type":"gameState","moves":"e2e4 e7e5 g1f3 b8c6 f1b5 c6d4 f3d4 e5d4 e1g1 g8f6 d2d3",)"
         R"("wtime":500000,"btime":600000,"winc":0,"binc":0,"status":"resign","winner":"black"})");
    if (app.lichess.game.active || app.ui.alertId != 406 ||
        app.ui.message != "Lichess AI level 2 wins by resignation." || !sent("CLOSE game"))
        fail("game end");
    app.dismissAlert(1);
    if (app.gameState.session.past.size() != 11 || !app.menuItemEnabled(0, 0))
        fail("finished game stays on the board");
    const fs::path resultPath = directory / "lichess-result.pgn";
    app.exportPgnFile(resultPath);
    std::ifstream resultFile(resultPath);
    std::string recorded((std::istreambuf_iterator<char>(resultFile)),
                         std::istreambuf_iterator<char>{});
    if (recorded.find("[Result \"0-1\"]") == std::string::npos ||
        recorded.rfind(" 0-1\n") != recorded.size() - 5)
        fail("PGN records the resignation result");
    app.performMenuAction(kLichessMenu, kLichessAnalyse);
    if (app.lichess.connection.outbox.back().size() < 3 ||
        app.lichess.connection.outbox.back().compare(
            app.lichess.connection.outbox.back().size() - 3, 3, "/g1") != 0)
        fail("finished game opens on Lichess");
}

void Application::LichessChecks::checkIncomingChallenge() {
    // An incoming challenge opens the lobby with it selected; Decline answers it.
    line("events", R"({"type":"challenge","challenge":{"id":"ch1","direction":"in","rated":false,)"
                   R"("speed":"rapid","color":"random","challenger":{"id":"x","name":"Opponent"},)"
                   R"("timeControl":{"type":"clock","limit":600,"increment":0,"show":"10+0"}}})");
    if (!app.lichess.lobby.open ||
        !app.lobbyRows()[size_t(app.lichess.lobby.selection)].challenge ||
        app.lobbyRowText(app.lobbyRows()[size_t(app.lichess.lobby.selection)]) !=
            "Challenge from Opponent: 10+0 casual" ||
        std::string(app.lobbyButtonLabel(kLobbyOpen)) != "Accept")
        fail("incoming challenge in the lobby");
    press(kLobbyDecline);
    if (!sent("POST /api/challenge/ch1/decline reason=generic") ||
        !app.lichess.lobby.challenges.empty())
        fail("challenge declined");
    press(kLobbyClose);

    app.performMenuAction(kLichessMenu, kLichessConnect);
    if (app.lichess.connection.connected || !sent("CLOSE events"))
        fail("disconnect");
}

void Application::LichessChecks::checkTestServer() {
    app.lichess = LichessState("http://127.0.0.1:8080/");
    if (app.lichess.connection.usesKeychain())
        fail("test server must not use the Lichess Keychain entry");
    app.lichess.connection.offline = true;
    app.performMenuAction(kLichessMenu, kLichessConnect);
    if (!app.ui.alertId || app.ui.textDialog.open || !app.lichess.connection.outbox.empty())
        fail("test server without a test token must not open the production token page");
    app.dismissAlert(1);
    app.lichess.game.onlineSession = true;
    app.lichess.game.id = "fixture";
    app.performMenuAction(kLichessMenu, kLichessAnalyse);
    if (!sent("OPEN http://127.0.0.1:8080/fixture"))
        fail("test game opens on the configured server");
}

void Application::LichessChecks::checkPuzzleFetch() {
    if (!app.menuItemEnabled(kLichessMenu, kLichessPuzzle))
        fail("puzzle loading is available without an account");

    app.performMenuAction(kLichessMenu, kLichessPuzzle);
    if (!sent("GET /api/puzzle/next"))
        fail("load puzzle requests a random puzzle");
    reply("puzzle", 200,
          R"({"game":{"pgn":"e4 e5 Nf3 Nc6"},)"
          R"("puzzle":{"id":"guest","initialPly":2,"solution":["g8f6"]}})");
    const auto &session = app.gameState.session;
    const auto &position = session.game.position;
    if (position.side != 1 || position.board[0x25].piece != 5 || position.board[0x52].piece ||
        !session.past.empty() || session.bookEligible || session.computerRequested ||
        app.lichess.game.onlineSession || app.gameState.settings.blackPlayer != 0)
        fail("puzzle starts after its setup move with Black under local control");
    app.dismissAlert(1);

    app.performMenuAction(kLichessMenu, kLichessPuzzle);
    reply("puzzle", 200,
          R"({"game":{"pgn":"e4"},"puzzle":{"id":"guest","initialPly":5,"solution":["e7e5"]}})");
    if (!app.ui.alertId || position.side != 1 || position.board[0x25].piece != 5)
        fail("a malformed puzzle leaves the current position in place");
    app.dismissAlert(1);

    const char *fen =
        R"({"puzzle":{"id":"guest","fen":"4k3/4p3/8/8/8/8/4P3/4K3 w - - 0 1",)"
        R"("solution":["e2e4","e7e5","e1d2"]}})";
    app.performMenuAction(kLichessMenu, kLichessPuzzle);
    app.dismissAlert(1);
    if (app.menuItemEnabled(kLichessMenu, kLichessPuzzle))
        fail("a cancelled fetch must finish before the next request");
    reply("puzzle", 200, fen);
    if (app.ui.alertId || position.side != 1 || position.board[0x25].piece != 5)
        fail("a cancelled fetch cannot replace the board");

    app.performMenuAction(kLichessMenu, kLichessPuzzle);
    reply("puzzle", 200, fen);
    if (position.side != 0 || position.board[0x14].piece != 6 || position.board[0x25].piece)
        fail("puzzle FEN loads without game PGN");
    app.dismissAlert(1);
    auto play = [&](int from, int to) {
        click(from);
        click(to);
        app.syncAnimation();
        app.animation.cancel();
        app.finishTurn();
    };
    play(0x14, 0x34); // e2e4
    if (position.side != 0 || position.board[0x34].piece != 6 ||
        position.board[0x44].piece != 6 || session.past.size() != 2)
        fail("a correct guest move plays the puzzle reply");
    app.syncAnimation();
    app.animation.cancel();

    app.performMenuAction(1, 3);
    if (!app.gameState.hint || app.gameState.hint->from != 0x04 ||
        app.gameState.hint->to != 0x13 || app.computer.busy() || session.past.size() != 2)
        fail("a guest hint shows the next puzzle move without playing it");

    play(0x04, 0x15); // e1f2, a legal move outside the solution
    if (!app.ui.alertId || app.ui.message.find("Incorrect move") == std::string::npos ||
        position.side != 0 || position.board[0x04].piece != 1 || position.board[0x15].piece ||
        session.past.size() != 2 || !session.future.empty())
        fail("a wrong guest move is reverted and shows an alert");

    const bool wasBoth = app.ui.bothBoards;
    app.setBothBoards(true);
    shot("lichess-puzzle-alert.png");
    const auto &alert = *findResourceDialog(406, ResourceDialogKind::alert);
    const auto &ok = original_dialog_items[alert.first];
    const int x = (app.boardLayout.viewWidth() - (alert.right - alert.left)) / 2 +
                  (ok.left + ok.right) / 2;
    const int y = (app.boardLayout.viewHeight() - (alert.bottom - alert.top)) / 2 +
                  (ok.top + ok.bottom) / 2;
    app.handlePointerPress(x, y);
    app.handlePointerRelease(x, y);
    if (app.ui.alertId)
        fail("the centered puzzle alert's OK button dismisses it in the side-by-side view");
    app.setBothBoards(wasBoth);

    play(0x04, 0x13); // e1d2
    if (!app.ui.alertId || app.ui.message != "Puzzle solved." || sentPrefix("POST /api/puzzle/"))
        fail("guests can solve a puzzle after a mistake without submitting a result");
    app.dismissAlert(1);
}

void Application::LichessChecks::checkPuzzleResults() {
    const std::string path = "POST /api/puzzle/batch/mix?nb=0 ";
    const std::string won = path + R"({"solutions":[{"id":"abc12","win":true,"rated":true}]})";
    const std::string lost = path + R"({"solutions":[{"id":"def34","win":false,"rated":true}]})";
    auto play = [&](int from, int to) {
        click(from);
        click(to);
        app.syncAnimation();
        app.animation.cancel();
        app.finishTurn();
    };
    auto load = [&](const char *id) {
        app.performMenuAction(kLichessMenu, kLichessPuzzle);
        reply("puzzle", 200, std::string(R"({"puzzle":{"id":")") + id +
              R"(","fen":"rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1",)"
              R"("solution":["e2e4","e7e5","g1f3"]}})");
        app.dismissAlert(1);
    };

    app.lichess.connection.connected = true;
    load("abc12");
    play(0x14, 0x34); // e2e4
    if (app.gameState.session.game.position.board[0x44].piece != 6 || sentPrefix(path))
        fail("puzzle plays the opponent reply before reporting a result");
    app.syncAnimation();
    app.animation.cancel();
    play(0x06, 0x25); // g1f3
    if (!sent(won))
        fail("a completed puzzle reports one rated win to the account");
    reply("puzzle-result", 200, R"({"rounds":[{"id":"abc12","win":true,"ratingDiff":9}]})");
    app.dismissAlert(1);

    load("def34");
    play(0x13, 0x33); // d2d4, a legal move outside the solution
    if (!sent(lost) || !app.gameState.session.past.empty())
        fail("a wrong move reports a rated loss and returns to the puzzle position");
    reply("puzzle-result", 403, "{}");
    if (!app.ui.alertId || app.ui.message.find("puzzle:write") == std::string::npos)
        fail("a rejected result explains the missing puzzle permission");
    app.dismissAlert(1);
    play(0x14, 0x34);
    app.syncAnimation();
    app.animation.cancel();
    play(0x06, 0x25);
    const auto &requests = app.lichess.connection.outbox;
    if (std::count_if(requests.begin(), requests.end(), [&](const std::string &request) {
            return request.rfind(path, 0) == 0;
        }) != 2)
        fail("retrying after a wrong move cannot submit a second result");
    app.dismissAlert(1);

    load("ghi56");
    app.performMenuAction(1, 3);
    if (!app.gameState.hint || app.gameState.hint->from != 0x14 ||
        app.gameState.hint->to != 0x34)
        fail("a signed-in puzzle shows the same solution hint");
    play(0x14, 0x34);
    app.syncAnimation();
    app.animation.cancel();
    play(0x06, 0x25);
    if (!sent(path + R"({"solutions":[{"id":"ghi56","win":true,"rated":false}]})"))
        fail("a hinted solve syncs as an unrated result");
    reply("puzzle-result", 200, R"({"rounds":[{"id":"ghi56","win":true,"ratingDiff":0}]})");
    app.dismissAlert(1);
}

void Application::checkLichess(const fs::path &directory) {
    LichessChecks(*this).run(directory);
}
