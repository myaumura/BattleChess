#include "core/ApplicationInternal.h"
#include "features/lichess/LichessClient.h"
#include "ui/components/MacBitmapFont.h"
#include "util/PGNExport.h"
#include "Adjudication.h"
#include "Presentation.h"
#include <cstdlib>
#include <cstring>

/* Native Lichess Board API integration; no original entry point. Network transfers run
 * in LichessClient; everything here runs on the SDL thread. The recovered engine never
 * moves or advises for the player's account: while a Lichess game runs, computer play,
 * hints and local-only commands are disabled. API facts follow the published OpenAPI
 * specification (lichess-org/api). */

namespace {
    constexpr const char *kTokenPage =
        "https://lichess.org/account/oauth/token/create?scopes%5B%5D=board:play"
        "&scopes%5B%5D=challenge:read&scopes%5B%5D=challenge:write&description=Battle+Chess";
    constexpr Uint64 kEventsRetry = 5000, kGameRetry = 2000;

    std::string errorText(const LichessMessage &message) {
        if (!message.error.empty())
            return message.error;
        if (auto json = Json::parse(message.body))
            if (auto text = (*json)["error"].str(); !text.empty())
                return text;
        return "HTTP " + std::to_string(message.status);
    }

    std::string lichessPgnResult(const LichessGameState &state) {
        if (state.winner == "white")
            return "1-0";
        if (state.winner == "black")
            return "0-1";
        if (state.status == "draw" || state.status == "stalemate" || state.status == "outoftime" ||
            state.status == "insufficientMaterialClaim")
            return "1/2-1/2";
        return {};
    }

    bool isCaptureIn(const game::BCGame &before, const game::BCMove &move) {
        const auto &mover = before.position.board[move.from];
        return before.position.board[move.to].piece ||
               (mover.piece == 6 && (move.from & 7) != (move.to & 7));
    }
} // namespace

bool Application::lichessMenuVisible() const {
    return lichess.connection.available() && !ui.editing && !modem.connected();
}

/* Native Lichess: send the player's own move the moment it commits. */
bool Application::sendLichessMove(game::BCMove move, unsigned movingSide) {
    if (!lichess.game.active)
        return false;
    if (lichess.game.ready && (movingSide == 0) == (lichess.game.color == "white")) {
        std::string uci = {char('a' + (move.from & 7)), char('1' + (move.from >> 4)),
                           char('a' + (move.to & 7)), char('1' + (move.to >> 4))};
        if (move.special && move.piece >= 2 && move.piece <= 5)
            uci += "  qrbn"[move.piece];
        lichess.connection.request("move", "POST",
                                   "/api/board/game/" + lichess.game.id + "/move/" + uci);
    }
    return true;
}

// ---------------------------------------------------------------- menu

const char *Application::lichessMenuLabel(int item) const {
    static std::string labels[kLichessItemCount];
    std::string &label = labels[item];
    switch (item) {
    case kLichessConnect:
        label = lichess.connection.connected    ? "Disconnect"
                : lichess.connection.connecting ? "Connecting..."
                                                : "Connect...";
        break;
    case kLichessForget:
        label = "Forget Lichess Token";
        break;
    case kLichessGames:
        label = "Games...";
        break;
    case kLichessLeave:
        label = "Leave Game";
        break;
    case kLichessAnalyse:
        label = lichess.game.onlineSession && !lichess.game.active && !lichess.game.id.empty()
                    ? "Open Game on Lichess"
                    : "Analyse Game on Lichess";
        break;
    case kLichessPlayAi:
        label = "Play Lichess AI";
        break;
    case kLichessChallenge:
        label = lichess.lobby.challenging ? "Cancel Challenge" : "Challenge Player...";
        break;
    case kLichessSeek:
        label = lichess.lobby.seeking ? "Cancel Search" : "Find Opponent";
        break;
    case kLichessTime:
        label = std::string("Time: ") + lichessTimeControls()[lichess.lobby.timeControl].label;
        break;
    case kLichessAnimations:
        label = std::string("Animations: ") + lichessPolicyName(lichess.policy);
        break;
    case kLichessDraw:
        label = lichess.game.opponentOffersDraw ? "Accept Draw" : "Offer Draw";
        break;
    case kLichessResign:
        label = splitUciMoves(lichess.game.state.moves).size() < 2 ? "Abort Game" : "Resign";
        break;
    default:
        label = "-";
    }
    return label.c_str();
}

bool Application::lichessItemEnabled(int item) const {
    const bool idle = lichess.connection.connected && !lichess.game.active &&
                      !lichess.lobby.seeking && !lichess.lobby.challenging;
    switch (item) {
    case kLichessConnect:
        return !lichess.connection.connecting;
    case kLichessForget:
        return !lichess.game.active;
    case kLichessGames:
        return lichess.connection.connected;
    case kLichessLeave:
        return lichess.game.active;
    case kLichessAnalyse:
        return !lichess.game.active && ((lichess.game.onlineSession && !lichess.game.id.empty()) ||
                                        !gameState.session.past.empty());
    case kLichessPlayAi:
        return idle;
    case kLichessChallenge:
        return idle || (lichess.lobby.challenging && !lichess.game.active);
    case kLichessSeek:
        return lichess.connection.connected && !lichess.game.active && !lichess.lobby.challenging &&
               (lichess.lobby.seeking || lichessTimeControls()[lichess.lobby.timeControl].seekable);
    case kLichessTime:
        return !lichess.game.active && !lichess.lobby.seeking;
    case kLichessAnimations:
        return true;
    case kLichessDraw:
    case kLichessResign:
        return lichess.game.active && lichess.game.ready;
    default:
        return false;
    }
}

std::string Application::lichessColorPreference() const {
    bool whiteHuman = gameState.settings.whitePlayer == 0,
         blackHuman = gameState.settings.blackPlayer == 0;
    if (whiteHuman && !blackHuman)
        return "white";
    if (blackHuman && !whiteHuman)
        return "black";
    return "random";
}

void Application::lichessMenuAction(int item) {
    switch (item) {
    case kLichessConnect: {
        if (lichess.connection.connected || lichess.connection.connecting) {
            lichessDisconnect();
            return;
        }
        const char *environment =
            lichess.connection.offline
                ? nullptr
                : std::getenv(lichess.connection.usesTestServer() ? "BC_LICHESS_TEST_TOKEN"
                                                                  : "BC_LICHESS_TOKEN");
        std::string token = environment && *environment ? environment : "";
        if (token.empty() && lichess.connection.usesKeychain())
            token = loadLichessToken();
        if (!token.empty()) {
            lichessConnect(token, false);
            return;
        }
        if (lichess.connection.usesTestServer()) {
            showAlert("Set BC_LICHESS_TEST_TOKEN to connect to the test server.");
            return;
        }
        openLichessPrompt(kTokenPrompt);
        lichess.connection.openUrl(kTokenPage);
        return;
    }
    case kLichessForget: {
        const bool stored = lichess.connection.usesKeychain() && lichessTokenStorageAvailable();
        if (stored)
            forgetLichessToken();
        lichessDisconnect();
        lichess.connection.token.clear();
        showAlert(stored ? "The Lichess token was removed from the Keychain."
                         : "The Lichess token was forgotten.");
        return;
    }
    case kLichessAnalyse:
        if (lichess.game.onlineSession && !lichess.game.id.empty())
            lichess.connection.openUrl(std::string(lichess.connection.baseUrl()) + "/" +
                                       lichess.game.id);
        else
            lichessAnalyse();
        return;
    case kLichessGames:
        openLichessLobby();
        return;
    case kLichessLeave:
        lichessLeaveGame();
        return;
    case kLichessPlayAi:
        lichessStartGame("ai");
        return;
    case kLichessChallenge:
        if (lichess.lobby.challenging) {
            // Closing the keep-alive stream withdraws the challenge.
            lichess.connection.closeStream("challenge");
            lichess.lobby.challenging = lichess.lobby.expectingGame = false;
        } else {
            openLichessPrompt(kUsernamePrompt);
        }
        return;
    case kLichessSeek:
        if (lichess.lobby.seeking) {
            lichess.connection.closeStream("seek");
            lichess.lobby.seeking = lichess.lobby.expectingGame = false;
        } else {
            lichessStartGame("seek");
        }
        return;
    case kLichessTime:
        lichess.lobby.timeControl = (lichess.lobby.timeControl + 1) % lichessTimeControls().size();
        return;
    case kLichessAnimations:
        lichess.policy = LichessAnimationPolicy((int(lichess.policy) + 1) % 4);
        return;
    case kLichessDraw:
        // "yes" both offers and accepts.
        lichess.connection.request("draw", "POST",
                                   "/api/board/game/" + lichess.game.id + "/draw/yes");
        return;
    case kLichessResign: {
        bool abort = splitUciMoves(lichess.game.state.moves).size() < 2;
        ui.dialogButton.cancel();
        ui.alertId = 402;
        ui.message = abort ? "Abort this Lichess game?" : "Resign this Lichess game?";
        ui.confirmAction = kConfirmResign;
        return;
    }
    default:
        return;
    }
}

// ---------------------------------------------------------------- connection

void Application::lichessConnect(const std::string &token, bool fromPrompt) {
    lichess.connection.token = token;
    lichess.connection.tokenFromPrompt = fromPrompt;
    lichess.connection.connecting = true;
    lichess.connection.request("account", "GET", "/api/account");
}

void Application::lichessDisconnect() {
    lichess.connection.closeStream("events");
    lichess.closeGameStream();
    lichess.connection.closeStream("seek");
    lichess.connection.closeStream("challenge");
    lichess.connection.connected = lichess.connection.connecting = lichess.lobby.seeking = false;
    lichess.game.active = false;
    lichess.connection.reconnectEventsAt = lichess.game.reconnectAt = 0;
    lichess.lobby.challenges.clear();
    lichess.lobby.promptedChallenge.clear();
    lichess.lobby.games.clear();
    lichess.lobby.open = lichess.lobby.openOnConnect = false;
    lichess.lobby.status.clear();
    lichess.lobby.expectingGame = lichess.lobby.challenging = false;
}

/* Upload the session's PGN for analysis; works without a token. */
void Application::lichessAnalyse() {
    PGNExport::Tags tags;
    if (gameState.session.future.empty())
        tags.result = gameState.session.recordedResult;
    std::string pgn = PGNExport::serialize(gameState.session.past, gameState.session.game, tags);
    if (pgn.empty()) {
        showAlert("This game cannot be exported as PGN.");
        return;
    }
    lichess.connection.request("import", "POST", "/api/import", "pgn=" + formEscape(pgn));
}

/* Lichess AI, a direct challenge or a public seek, with the menu's time control.
 * Colour follows Settings: a single human side plays that colour, else random. */
void Application::lichessStartGame(const std::string &kind, const std::string &username) {
    const auto &control = lichessTimeControls()[lichess.lobby.timeControl];
    std::string color = "color=" + lichessColorPreference();
    lichess.lobby.expectingGame = true;
    std::string clock = control.days ? "days=" + std::to_string(control.days)
                                     : "clock.limit=" + std::to_string(control.minutes * 60) +
                                           "&clock.increment=" + std::to_string(control.increment);
    if (kind == "ai") {
        // Novice and Level 1 map to AI level 1; Levels 8 and 9 (and custom time) cap at 8.
        int level = gameState.settings.level <= 1   ? 1
                    : gameState.settings.level >= 8 ? 8
                                                    : gameState.settings.level;
        lichess.connection.request("challenge-ai", "POST", "/api/challenge/ai",
                                   "level=" + std::to_string(level) + "&" + clock + "&" + color);
    } else if (kind == "challenge") {
        // keepAliveStream keeps the challenge open until it is answered.
        lichess.connection.openStream("challenge", "POST", "/api/challenge/" + username,
                                      "rated=false&" + clock + "&" + color +
                                          "&keepAliveStream=true");
        lichess.lobby.challenging = true;
        showAlert("Challenge sent to " + username + ". Lichess > Cancel Challenge withdraws it.");
    } else {
        std::string seek = control.days ? "rated=false&days=" + std::to_string(control.days)
                                        : "rated=false&time=" + std::to_string(control.minutes) +
                                              "&increment=" + std::to_string(control.increment);
        lichess.connection.openStream("seek", "POST", "/api/board/seek", seek + "&" + color);
        lichess.lobby.seeking = true;
    }
}

// ---------------------------------------------------------------- incoming

void Application::updateLichess() {
    for (const auto &message : lichess.connection.poll())
        handleLichessMessage(message);
    Uint64 now = SDL_GetTicks();
    if (lichess.connection.connected && lichess.connection.reconnectEventsAt &&
        now >= lichess.connection.reconnectEventsAt) {
        lichess.connection.reconnectEventsAt = 0;
        lichess.connection.openStream("events", "GET", "/api/stream/event");
    }
    if (lichess.game.active && lichess.game.reconnectAt && now >= lichess.game.reconnectAt) {
        lichess.game.reconnectAt = 0;
        lichess.openGameStream();
    }
    if (!animation.busy() && !gameState.session.pending)
        animation.minimumSpeed = 1;
}

void Application::handleLichessMessage(const LichessMessage &incoming) {
    using Kind = LichessMessage::Kind;
    const std::string &tag = incoming.tag;
    if (!lichess.acceptMessage(incoming))
        return;
    if (incoming.kind == Kind::line) {
        auto json = Json::parse(incoming.body);
        if (!json)
            return; // Not JSON: ignore rather than guess.
        if (tag == "events")
            handleLichessEvent(*json);
        else if (tag == "game")
            handleLichessGameLine(*json);
        else if (tag == "challenge") {
            std::string done = (*json)["done"].str();
            if (!done.empty())
                lichess.lobby.challenging = false;
            if (done == "declined" || done == "canceled" || done == "expired")
                lichess.lobby.expectingGame = false;
            if (done == "declined")
                showAlert("The challenge was declined.");
            else if (done == "canceled" || done == "expired")
                showAlert("The challenge was not answered.");
        }
        return;
    }
    if (incoming.kind == Kind::closed) {
        if (tag == "events" && lichess.connection.connected) {
            if (incoming.status == 401) {
                lichessDisconnect();
                showAlert("Lichess no longer accepts this token.");
            } else {
                lichess.connection.reconnectEventsAt = SDL_GetTicks() + kEventsRetry;
            }
        } else if (tag == "game" && lichess.game.active) {
            if (incoming.status >= 400 && incoming.status < 500) {
                // Refused (for example a game the Board API cannot play): leave it.
                lichess.game.active = lichess.game.onlineSession = false;
                for (auto &listed : lichess.lobby.games)
                    if (listed.id == lichess.game.id)
                        listed.boardPlayable = false;
                showAlert("Lichess will not stream this game here (" + errorText(incoming) +
                          "). Play it on lichess.org.");
            } else {
                lichess.game.reconnectAt = SDL_GetTicks() + kGameRetry;
            }
        } else if (tag == "seek") {
            lichess.lobby.seeking = false;
            if (incoming.status != 200)
                showAlert("Lichess did not accept the search: " + errorText(incoming));
        } else if (tag == "challenge") {
            lichess.lobby.challenging = false;
            if (incoming.status != 200 && incoming.status != 0) {
                lichess.lobby.expectingGame = false;
                showAlert("Lichess did not accept the challenge: " + errorText(incoming));
            }
        }
        return;
    }
    // Responses to ordinary requests.
    const bool ok = incoming.status >= 200 && incoming.status < 300;
    if (incoming.status == 429) {
        showAlert("Lichess asks to slow down. Try again in a minute.");
        lichess.connection.connecting = false;
        return;
    }
    if (tag == "account") {
        lichess.connection.connecting = false;
        if (ok) {
            auto json = Json::parse(incoming.body);
            lichess.connection.username =
                json ? (*json)["username"].str("Lichess player") : "Lichess player";
            lichess.connection.connected = true;
            if (lichess.connection.tokenFromPrompt && lichess.connection.usesKeychain() &&
                !saveLichessToken(lichess.connection.token) && lichessTokenStorageAvailable())
                showAlert("Connected, but the token could not be saved in the Keychain.");
            lichess.connection.openStream("events", "GET", "/api/stream/event");
            // Running games show up in the lobby instead of taking over the board.
            lichess.lobby.openOnConnect = true;
            lichess.connection.request("playing", "GET", "/api/account/playing?nb=50");
        } else if (incoming.status == 401) {
            if (!lichess.connection.tokenFromPrompt && lichess.connection.usesKeychain() &&
                !std::getenv("BC_LICHESS_TOKEN"))
                forgetLichessToken();
            lichess.connection.token.clear();
            showAlert("Lichess did not accept this token.");
        } else {
            showAlert("Unable to reach Lichess: " + errorText(incoming));
        }
        return;
    }
    if (tag == "playing") {
        auto json = ok ? Json::parse(incoming.body) : std::nullopt;
        if (!json)
            return;
        std::vector<LichessLobby::Game> games;
        for (const auto &item : (*json)["nowPlaying"].items()) {
            LichessLobby::Game game;
            game.id = item["gameId"].str();
            game.color = item["color"].str("white");
            const Json &opponent = item["opponent"];
            game.opponent = opponent["ai"].integer()
                                ? "Lichess AI level " + std::to_string(opponent["ai"].integer())
                                : opponent["username"].str("Opponent");
            if (long long rating = opponent["rating"].integer())
                game.opponent += " (" + std::to_string(rating) + ")";
            game.speed = item["speed"].str();
            game.myTurn = item["isMyTurn"].boolean();
            game.secondsLeft = item["secondsLeft"].integer(-1);
            // The Board API cannot play bullet; those games stay on lichess.org.
            game.boardPlayable = game.speed != "bullet" && game.speed != "ultraBullet";
            for (const auto &known : lichess.lobby.games)
                if (known.id == game.id && !known.boardPlayable)
                    game.boardPlayable = false;
            if (!game.id.empty())
                games.push_back(game);
        }
        lichess.lobby.games = games;
        if (lichess.lobby.openOnConnect) {
            lichess.lobby.openOnConnect = false;
            if (!lichess.lobby.games.empty() && !lichess.game.active) {
                lichess.lobby.open = true;
                lichess.lobby.selection = 0;
            }
        }
        return;
    }
    if (tag == "import") {
        auto json = ok ? Json::parse(incoming.body) : std::nullopt;
        std::string url = json ? (*json)["url"].str() : "";
        if (!url.empty())
            lichess.connection.openUrl(url);
        else
            showAlert("Lichess did not import the game: " + errorText(incoming));
        return;
    }
    if (!ok) {
        if (tag == "move" && lichess.game.active) {
            // The server rejected a move: rebuild from its state rather than guess.
            lichess.closeGameStream();
            lichess.openGameStream();
        }
        showAlert("Lichess: " + errorText(incoming));
    }
}

void Application::handleLichessEvent(const Json &event) {
    const std::string type = event["type"].str();
    if (type == "gameStart") {
        const Json &game = event["game"];
        std::string id = game["gameId"].str();
        if (id.empty() || (lichess.game.active && id == lichess.game.id))
            return;
        const Json &opponent = game["opponent"];
        std::string name = opponent["ai"].integer()
                               ? "Lichess AI level " + std::to_string(opponent["ai"].integer())
                               : opponent["username"].str("Opponent");
        std::string color = game["color"].str("white");
        // Games the Board API cannot play (for example bullet from the website) stay there.
        bool playable = !game["compat"].has("board") || game["compat"]["board"].boolean();
        if (!playable) {
            for (auto &listed : lichess.lobby.games)
                if (listed.id == id)
                    listed.boardPlayable = false;
            bool known = false;
            for (const auto &listed : lichess.lobby.games)
                known |= listed.id == id;
            if (!known) {
                LichessLobby::Game listed;
                listed.id = id;
                listed.color = color;
                listed.opponent = name;
                listed.speed = game["speed"].str();
                listed.boardPlayable = false;
                lichess.lobby.games.push_back(listed);
            }
            if (lichess.lobby.expectingGame) {
                lichess.lobby.expectingGame = false;
                showAlert("This Lichess game cannot be played from here. Play it on lichess.org.");
            }
            return;
        }
        if (lichess.lobby.expectingGame && !lichess.game.active) {
            lichessJoinGame(id, color, name);
            return;
        }
        bool known = false;
        for (auto &listed : lichess.lobby.games)
            known |= listed.id == id;
        if (!known) {
            LichessLobby::Game listed;
            listed.id = id;
            listed.color = color;
            listed.opponent = name;
            listed.speed = game["speed"].str();
            listed.myTurn = game["isMyTurn"].boolean();
            listed.secondsLeft = game["secondsLeft"].integer(-1);
            lichess.lobby.games.push_back(listed);
        }
        if (!lichess.game.active && !lichess.lobby.open) {
            lichess.lobby.open = true;
            lichess.lobby.selection = 0;
        }
    } else if (type == "gameFinish") {
        std::string id = event["game"]["gameId"].str();
        for (auto it = lichess.lobby.games.begin(); it != lichess.lobby.games.end(); ++it)
            if (it->id == id) {
                lichess.lobby.games.erase(it);
                break;
            }
    } else if (type == "challenge") {
        LichessChallenge challenge = parseChallenge(event["challenge"]);
        if (!challenge.incoming || challenge.id.empty())
            return;
        for (const auto &queued : lichess.lobby.challenges)
            if (queued.id == challenge.id)
                return;
        lichess.lobby.challenges.push_back(challenge);
        // Show it in the lobby, selected, unless a game is being played.
        if (!lichess.game.active) {
            lichess.lobby.open = true;
            auto rows = lobbyRows();
            for (size_t i = 0; i < rows.size(); ++i)
                if (rows[i].challenge && lichess.lobby.challenges[rows[i].index].id == challenge.id)
                    lichess.lobby.selection = int(i);
        }
    } else if (type == "challengeCanceled") {
        std::string id = event["challenge"]["id"].str();
        for (auto it = lichess.lobby.challenges.begin(); it != lichess.lobby.challenges.end(); ++it)
            if (it->id == id) {
                lichess.lobby.challenges.erase(it);
                break;
            }
    }
}

void Application::lichessJoinGame(const std::string &id, const std::string &color,
                                  const std::string &opponent) {
    lichess.game.id = id;
    lichess.game.color = color;
    lichess.game.opponent = opponent;
    lichess.game.active = lichess.game.onlineSession = true;
    lichess.lobby.expectingGame = lichess.lobby.challenging = false;
    // The board turns to the player's side (the 3D board too with Rotate 3D Board Too).
    ui.rotateFlat = color == "black";
    lichess.game.opponentOffersDraw = lichess.game.drawPrompted = lichess.game.opponentGone = false;
    lichess.game.meta = LichessGameFull{};
    lichess.game.state = LichessGameState{};
    lichess.game.reconnectAt = 0;
    animation.cancel();
    gameState.session.pending.reset();
    gameState.session.pendingSent = gameState.session.promotionWalk = lichess.game.fastPending =
        false;
    gameState.session.promotion.clear();
    gameState.session.selected = -1;
    if (lichess.lobby.seeking) {
        lichess.connection.closeStream("seek");
        lichess.lobby.seeking = false;
    }
    lichess.connection.closeStream("challenge");
    lichess.lobby.open = false;
    lichess.lobby.status.clear();
    // Leave local-only modes; the recovered engine stays silent from here on.
    computer.cancel();
    gameState.hint.reset();
    gameState.computerEnding = 0;
    if (ui.editing) {
        ui.editing = false;
        ui.flat = ui.previousFlat;
    }
    ui.textDialog.open = false;
    lichess.openGameStream();
}

void Application::handleLichessGameLine(const Json &event) {
    if (!lichess.game.active)
        return;
    const std::string type = event["type"].str();
    if (type == "gameFull") {
        if (event["id"].str() != lichess.game.id)
            return;
        lichess.game.ready = false;
        lichess.game.meta = parseGameFull(event);
        lichess.game.state = lichess.game.meta.state;
        lichess.game.speed = lichess.game.meta.speed;
        const auto &other =
            lichess.game.color == "white" ? lichess.game.meta.black : lichess.game.meta.white;
        lichess.game.opponent = other.name;
        lichess.game.stateAt = SDL_GetTicks();
        syncLichessGame(true);
    } else if (type == "gameState" && lichess.game.ready) {
        lichess.game.state = parseGameState(event);
        lichess.game.stateAt = SDL_GetTicks();
        syncLichessGame(false);
    } else if (type == "opponentGone") {
        lichess.game.opponentGone = event["gone"].boolean();
    }
}

/* Bring the session to the server's move list. A single new move animates (if it is
 * the opponent's and the policy allows); anything else rebuilds without animation. */
void Application::syncLichessGame(bool full) {
    LichessLine line = buildLichessLine(lichess.game.meta.initialFen, lichess.game.state.moves);
    if (!line.error.empty()) {
        if (full) {
            showAlert(line.error);
        } else {
            lichess.closeGameStream();
            lichess.openGameStream();
        }
        return;
    }
    std::vector<game::BCGame> games{line.start};
    for (const auto &move : line.moves) {
        game::BCGame next = games.back();
        game::apply(&next, move, nullptr);
        games.push_back(next);
    }
    const size_t have = gameState.session.past.size(), total = line.moves.size();
    bool consistent = !full && have <= total &&
                      std::memcmp(&games[have].position, &gameState.session.game.position,
                                  sizeof(recoveredCore::Position)) == 0;
    if (consistent && have + 1 == total) {
        const game::BCMove move = line.moves.back();
        const bool ownMove = (games[have].position.side == 0) == (lichess.game.color == "white");
        auto style = ownMove ? LichessMoveAnimation::none
                             : chooseLichessAnimation(lichess.policy, lichess.game.speed,
                                                      lichess.game.meta.clockInitial > 0,
                                                      lichessClock(lichess.game.color == "white"),
                                                      isCaptureIn(games[have], move));
        if (gameState.session.promotionWalk || !gameState.session.promotion.empty()) {
            gameState.session.promotion.clear();
            gameState.session.promotionWalk = false;
            gameState.session.pending.reset();
        }
        if (style == LichessMoveAnimation::none) {
            gameState.session.apply(move, false);
        } else {
            // A new move replaces any presentation still waiting for its turn.
            if (gameState.session.pending && !gameState.session.pendingSent)
                sendMove(*gameState.session.pending, gameState.session.animationBefore.side);
            gameState.session.apply(move, true);
            gameState.session.pendingSent = true; // Opponent moves are never sent back.
            lichess.game.fastPending = style == LichessMoveAnimation::fast;
        }
    } else if (!consistent || have != total) {
        animation.cancel();
        gameState.session = GameSession();
        gameState.session.game = line.start;
        for (const auto &move : line.moves)
            gameState.session.apply(move, false);
    }
    lichess.game.ready = true;
    gameState.session.bookEligible = false;
    gameState.session.computerRequested = false;

    bool offer =
        lichess.game.color == "white" ? lichess.game.state.bdraw : lichess.game.state.wdraw;
    lichess.game.opponentOffersDraw = offer;
    if (!offer)
        lichess.game.drawPrompted = false;
    if (lichessGameOver(lichess.game.state.status)) {
        if (lichess.game.active) {
            lichess.game.active = false;
            lichess.closeGameStream();
            gameState.session.endingAnnounced = true;
            gameState.session.recordedResult = lichessPgnResult(lichess.game.state);
            showAlert(
                lichessEndMessage(lichess.game.state, lichess.game.color, lichess.game.opponent));
        }
        return;
    }
    if (offer && !lichess.game.drawPrompted && !ui.alertId) {
        lichess.game.drawPrompted = true;
        ui.dialogButton.cancel();
        ui.alertId = 402;
        ui.message = lichess.game.opponent + " offers a draw. Accept?";
        ui.confirmAction = kConfirmAcceptDraw;
    }
}

void Application::lichessDismissAlert(int command, int item) {
    if (command == kConfirmAcceptChallenge) {
        std::string id = lichess.lobby.promptedChallenge;
        lichess.lobby.promptedChallenge.clear();
        if (!lichess.lobby.challenges.empty() && lichess.lobby.challenges.front().id == id)
            lichess.lobby.challenges.pop_front();
        if (id.empty())
            return;
        if (item == 1) {
            lichess.lobby.expectingGame = true;
            lichess.connection.request("accept", "POST", "/api/challenge/" + id + "/accept");
        } else
            lichess.connection.request("decline", "POST", "/api/challenge/" + id + "/decline",
                                       "reason=generic");
    } else if (command == kConfirmAcceptDraw && lichess.game.active && lichess.game.ready) {
        lichess.connection.request("draw", "POST",
                                   "/api/board/game/" + lichess.game.id + "/draw/" +
                                       (item == 1 ? "yes" : "no"));
    } else if (command == kConfirmResign && item == 1 && lichess.game.active &&
               lichess.game.ready) {
        bool abort = splitUciMoves(lichess.game.state.moves).size() < 2;
        lichess.connection.request(abort ? "abort" : "resign", "POST",
                                   "/api/board/game/" + lichess.game.id +
                                       (abort ? "/abort" : "/resign"));
    }
}

// ---------------------------------------------------------------- play

bool Application::lichessOwnTurn() const {
    return lichess.game.active && lichess.game.ready &&
           (gameState.session.game.position.side == 0) == (lichess.game.color == "white");
}

/* Remaining time from the last server state, counting down for the side to move once
 * both players have moved (Lichess starts the clocks then). */
long long Application::lichessClock(bool white) const {
    long long millis = white ? lichess.game.state.wtime : lichess.game.state.btime;
    bool running = lichess.game.active && lichess.game.state.status == "started" &&
                   splitUciMoves(lichess.game.state.moves).size() >= 2 &&
                   (gameState.session.game.position.side == 0) == white;
    if (running)
        millis -= (long long)(SDL_GetTicks() - lichess.game.stateAt);
    return millis < 0 ? 0 : millis;
}

/* A click during an online animation finishes it at once: the clock is the player's. */
void Application::finishLichessAnimation() {
    if (gameState.session.promotionWalk)
        return;
    if (gameState.session.pending && !gameState.session.pendingSent)
        sendMove(*gameState.session.pending, gameState.session.animationBefore.side);
    animation.cancel();
    gameState.session.pending.reset();
    gameState.session.pendingSent = false;
    lichess.game.fastPending = false;
    animation.minimumSpeed = 1;
}

void Application::renderLichessClocks() {
    const int textY = chicago_available ? 1 : 6;
    int right = viewWidth() - 8;
    const int available = right - menuHeadingX(kLichessMenu) - systemTextWidth("Lichess") - 6;
    if (lichess.game.active && lichess.game.meta.clockInitial <= 0) {
        const char *text = lichessOwnTurn() ? "Your move" : "Waiting for opponent";
        if (systemTextWidth(text) > available && !lichessOwnTurn())
            text = "Their move";
        setGrayscale(rendererPtr, 0);
        drawSystemText(rendererPtr, right - systemTextWidth(text), textY, text);
        return;
    }
    if (!lichess.game.onlineSession || lichess.game.meta.clockInitial <= 0)
        return;
    const std::string whiteClock = formatLichessClock(lichessClock(true));
    const std::string blackClock = formatLichessClock(lichessClock(false));
    const bool showColors =
        systemTextWidth("White " + whiteClock) + systemTextWidth("Black " + blackClock) + 16 <=
        available;
    for (bool white : {false, true}) {
        std::string text = showColors ? (white ? "White " : "Black ") : "";
        text += white ? whiteClock : blackClock;
        int width = systemTextWidth(text);
        int left = right - width;
        bool active = lichess.game.active && (gameState.session.game.position.side == 0) == white;
        if (active) {
            setGrayscale(rendererPtr, 0);
            drawRectangle(rendererPtr, left - 3, 1, width + 6, 17);
        }
        setGrayscale(rendererPtr, active ? 255 : 0);
        drawSystemText(rendererPtr, left, textY, text.c_str());
        right = left - (showColors ? 16 : 8);
    }
}

// ---------------------------------------------------------------- text prompts

namespace {
    constexpr int kPromptWidth = 400, kPromptHeight = 112, kButtonWidth = 70, kButtonHeight = 20;

    SDL_Rect promptBox(int viewWidth) {
        return {(viewWidth - kPromptWidth) / 2, 20 + (320 - kPromptHeight) / 2, kPromptWidth,
                kPromptHeight};
    }

    SDL_Rect okButton(SDL_Rect box) {
        return {box.x + box.w - kButtonWidth - 14, box.y + box.h - kButtonHeight - 12, kButtonWidth,
                kButtonHeight};
    }

    SDL_Rect cancelButton(SDL_Rect box) {
        SDL_Rect ok = okButton(box);
        return {ok.x - kButtonWidth - 12, ok.y, kButtonWidth, kButtonHeight};
    }

    bool inside(SDL_Rect r, int x, int y) {
        return x >= r.x && x < r.x + r.w && y >= r.y && y < r.y + r.h;
    }
} // namespace

void Application::openLichessPrompt(int kind) {
    ui.dialogButton.cancel();
    ui.textDialog.resourceId = kind;
    ui.textDialog.text.clear();
    ui.textDialog.cursor = ui.textDialog.anchor = 0;
    ui.textDialog.open = true;
    require(SDL_StartTextInput(window), "Start Lichess input");
}

void Application::renderLichessPrompt() {
    SDL_Rect box = promptBox(viewWidth());
    setGrayscale(rendererPtr, 0);
    drawRectangle(rendererPtr, box.x, box.y, box.w, box.h);
    setGrayscale(rendererPtr, 255);
    drawRectangle(rendererPtr, box.x + 1, box.y + 1, box.w - 2, box.h - 2);
    setGrayscale(rendererPtr, 0);
    drawRectangle(rendererPtr, box.x + 3, box.y + 3, box.w - 6, box.h - 6, false);
    drawRectangle(rendererPtr, box.x + 4, box.y + 4, box.w - 8, box.h - 8, false);
    const int offset = chicago_available ? 0 : 4;
    bool token = ui.textDialog.resourceId == kTokenPrompt;
    drawSystemText(rendererPtr, box.x + 14, box.y + 10 + offset,
                   token ? "Paste a Lichess API token (Command/Ctrl+V)."
                         : "Challenge which Lichess player?");
    drawSystemText(rendererPtr, box.x + 14, box.y + 28 + offset,
                   token ? "Scopes: board:play, challenge:read, challenge:write."
                         : "Uses the Time setting from the Lichess menu.");
    SDL_Rect field{box.x + 14, box.y + 50, box.w - 28, 20};
    drawRectangle(rendererPtr, field.x, field.y, field.w, field.h, false);
    // Tokens show as asterisks; long text shows its end.
    std::string shown = token ? std::string(ui.textDialog.text.size(), '*') : ui.textDialog.text;
    while (!shown.empty() && systemTextWidth(shown) > field.w - 10)
        shown.erase(0, 1);
    drawSystemText(rendererPtr, field.x + 4, field.y + 2 + offset, shown.c_str());
    drawRectangle(rendererPtr, field.x + 4 + systemTextWidth(shown), field.y + 3, 1, 14);
    for (auto [rect, label] :
         {std::pair{okButton(box), "OK"}, std::pair{cancelButton(box), "Cancel"}}) {
        drawRectangle(rendererPtr, rect.x, rect.y, rect.w, rect.h, false);
        if (std::strcmp(label, "OK") == 0)
            drawRectangle(rendererPtr, rect.x - 3, rect.y - 3, rect.w + 6, rect.h + 6, false);
        drawSystemText(rendererPtr, rect.x + (rect.w - systemTextWidth(label)) / 2,
                       rect.y + 2 + offset, label);
    }
}

bool Application::lichessPromptPress(int x, int y) {
    SDL_Rect box = promptBox(viewWidth());
    return inside(okButton(box), x, y) || inside(cancelButton(box), x, y);
}

void Application::lichessPromptRelease(int x, int y) {
    SDL_Rect box = promptBox(viewWidth());
    if (inside(okButton(box), x, y)) {
        acceptLichessPrompt();
    } else if (inside(cancelButton(box), x, y)) {
        ui.textDialog.open = false;
        require(SDL_StopTextInput(window), "Stop Lichess input");
    }
}

void Application::acceptLichessPrompt() {
    std::string text = ui.textDialog.text;
    int kind = ui.textDialog.resourceId;
    ui.textDialog.open = false;
    require(SDL_StopTextInput(window), "Stop Lichess input");
    if (text.empty())
        return;
    if (kind == kTokenPrompt)
        lichessConnect(text, true);
    else
        lichessStartGame("challenge", text);
}

/* Stop following the online game without resigning: it continues on Lichess (with the
 * player's clock running) and can be reopened from the lobby. */
void Application::lichessLeaveGame() {
    if (!lichess.game.active)
        return;
    lichess.closeGameStream();
    finishLichessAnimation();
    lichess.game.active = lichess.game.onlineSession = false;
    lichess.game.reconnectAt = 0;
    gameState.session.computerRequested = false;
    showAlert("The game continues on Lichess and your clock keeps running. Reopen it with "
              "Lichess > Games...");
}

// ---------------------------------------------------------------- lobby

namespace {
    constexpr int kLobbyWidth = 480, kLobbyHeight = 276, kLobbyRows = 7, kRowHeight = 18;
    constexpr Uint64 kDoubleClick = 400;
} // namespace

std::vector<Application::LobbyRow> Application::lobbyRows() const {
    std::vector<LobbyRow> rows;
    for (size_t i = 0; i < lichess.lobby.challenges.size(); ++i)
        rows.push_back({true, i});
    for (size_t i = 0; i < lichess.lobby.games.size(); ++i)
        rows.push_back({false, i});
    return rows;
}

std::string Application::lobbyRowText(const LobbyRow &row) const {
    if (row.challenge) {
        const auto &c = lichess.lobby.challenges[row.index];
        return "Challenge from " + c.challenger + ": " + c.timeControl +
               (c.rated ? " rated" : " casual");
    }
    const auto &g = lichess.lobby.games[row.index];
    std::string text = (lichess.game.active && g.id == lichess.game.id ? "> " : "") + g.opponent +
                       " - " + g.speed + " - " + (g.myTurn ? "your move" : "their move");
    if (g.secondsLeft >= 0 && g.speed != "correspondence")
        text += " - " + formatLichessClock(g.secondsLeft * 1000);
    if (!g.boardPlayable)
        text += lichess.connection.usesTestServer() ? " - on test server" : " - on lichess.org";
    return text;
}

SDL_Rect Application::lobbyBox() const {
    return {(viewWidth() - kLobbyWidth) / 2, 20 + (original_content_height - kLobbyHeight) / 2,
            kLobbyWidth, kLobbyHeight};
}

SDL_Rect Application::lobbyButtonRect(int button) const {
    SDL_Rect box = lobbyBox();
    const int upper = box.y + 192, lower = box.y + box.h - 34;
    switch (button) {
    case kLobbyOpen:
        return {box.x + box.w - 14 - 90, upper, 90, 20};
    case kLobbyDecline:
        return {box.x + box.w - 14 - 90 - 12 - 80, upper, 80, 20};
    case kLobbyTime:
        return {box.x + 14, upper, 170, 20};
    case kLobbyPlayAi:
        return {box.x + 14, lower, 80, 20};
    case kLobbyChallenge:
        return {box.x + 14 + 92, lower, 100, 20};
    case kLobbySeek:
        return {box.x + 14 + 204, lower, 110, 20};
    default:
        return {box.x + box.w - 14 - 70, lower, 70, 20};
    }
}

const char *Application::lobbyButtonLabel(int button) const {
    static std::string labels[kLobbyButtonCount];
    std::string &label = labels[button];
    auto rows = lobbyRows();
    const LobbyRow *row =
        lichess.lobby.selection >= 0 && size_t(lichess.lobby.selection) < rows.size()
            ? &rows[size_t(lichess.lobby.selection)]
            : nullptr;
    switch (button) {
    case kLobbyOpen:
        label = row && row->challenge                                   ? "Accept"
                : row && !lichess.lobby.games[row->index].boardPlayable ? "In Browser"
                                                                        : "Open";
        break;
    case kLobbyDecline:
        label = "Decline";
        break;
    case kLobbyTime:
        label = std::string("Time: ") + lichessTimeControls()[lichess.lobby.timeControl].label;
        break;
    case kLobbyPlayAi:
        label = "Play AI";
        break;
    case kLobbyChallenge:
        label = lichess.lobby.challenging ? "Cancel Ch." : "Challenge...";
        break;
    case kLobbySeek:
        label = lichess.lobby.seeking ? "Cancel Search" : "Find Opponent";
        break;
    default:
        label = "Close";
    }
    return label.c_str();
}

bool Application::lobbyButtonEnabled(int button) const {
    auto rows = lobbyRows();
    bool selected = lichess.lobby.selection >= 0 && size_t(lichess.lobby.selection) < rows.size();
    switch (button) {
    case kLobbyOpen:
        return selected;
    case kLobbyDecline:
        return selected && rows[size_t(lichess.lobby.selection)].challenge;
    case kLobbyTime:
        return lichessItemEnabled(kLichessTime);
    case kLobbyPlayAi:
        return lichessItemEnabled(kLichessPlayAi);
    case kLobbyChallenge:
        return lichessItemEnabled(kLichessChallenge);
    case kLobbySeek:
        return lichessItemEnabled(kLichessSeek);
    default:
        return true;
    }
}

void Application::openLichessLobby() {
    if (!lichess.lobby.open) {
        lichess.lobby.open = true;
        lichess.lobby.selection = 0;
        lichess.lobby.status.clear();
    }
    lichess.connection.request("playing", "GET", "/api/account/playing?nb=50");
}

void Application::renderLichessLobby() {
    SDL_Rect box = lobbyBox();
    setGrayscale(rendererPtr, 0);
    drawRectangle(rendererPtr, box.x, box.y, box.w, box.h);
    setGrayscale(rendererPtr, 255);
    drawRectangle(rendererPtr, box.x + 1, box.y + 1, box.w - 2, box.h - 2);
    setGrayscale(rendererPtr, 0);
    drawRectangle(rendererPtr, box.x + 3, box.y + 3, box.w - 6, box.h - 6, false);
    drawRectangle(rendererPtr, box.x + 4, box.y + 4, box.w - 8, box.h - 8, false);
    const int offset = chicago_available ? 0 : 4;
    std::string title =
        "Lichess games" +
        (lichess.connection.username.empty() ? std::string() : " - " + lichess.connection.username);
    drawSystemText(rendererPtr, box.x + 14, box.y + 10 + offset, title.c_str());

    // The list: challenges first, then games (most urgent first, as Lichess sends them).
    SDL_Rect list{box.x + 14, box.y + 32, box.w - 28, kLobbyRows * kRowHeight + 4};
    drawRectangle(rendererPtr, list.x, list.y, list.w, list.h, false);
    auto rows = lobbyRows();
    if (rows.empty())
        drawSystemText(rendererPtr, list.x + 6, list.y + 2 + offset,
                       "No games in progress. Start one below.");
    int first = std::max(0, lichess.lobby.selection - (kLobbyRows - 1));
    for (int i = first; i < int(rows.size()) && i < first + kLobbyRows; ++i) {
        int y = list.y + 2 + (i - first) * kRowHeight;
        bool selected = i == lichess.lobby.selection;
        if (selected) {
            setGrayscale(rendererPtr, 0);
            drawRectangle(rendererPtr, list.x + 2, y, list.w - 4, kRowHeight);
        }
        setGrayscale(rendererPtr, selected ? 255 : 0);
        std::string text = lobbyRowText(rows[size_t(i)]);
        while (!text.empty() && systemTextWidth(text) > list.w - 12)
            text.pop_back();
        drawSystemText(rendererPtr, list.x + 6, y + offset, text.c_str());
    }
    setGrayscale(rendererPtr, 0);
    std::string status =
        !lichess.lobby.status.empty() ? lichess.lobby.status
        : lichess.lobby.seeking       ? "Searching for an opponent..."
        : lichess.lobby.challenging   ? "Waiting for your challenge to be answered..."
        : lichess.game.active         ? "Leave or finish the current game to start another."
                                      : "";
    drawSystemText(rendererPtr, box.x + 14, box.y + 170 + offset, status.c_str());

    for (int button = 0; button < kLobbyButtonCount; ++button) {
        SDL_Rect r = lobbyButtonRect(button);
        bool enabled = lobbyButtonEnabled(button);
        bool pressed = lichess.lobby.pressed == button;
        setGrayscale(rendererPtr, 0);
        if (pressed)
            drawRectangle(rendererPtr, r.x, r.y, r.w, r.h);
        else
            drawRectangle(rendererPtr, r.x, r.y, r.w, r.h, false);
        if (button == kLobbyOpen && enabled)
            drawRectangle(rendererPtr, r.x - 3, r.y - 3, r.w + 6, r.h + 6, false);
        const char *label = lobbyButtonLabel(button);
        setGrayscale(rendererPtr, pressed ? 255 : enabled ? 0 : 150);
        drawSystemText(rendererPtr, r.x + (r.w - systemTextWidth(label)) / 2, r.y + 2 + offset,
                       label);
    }
}

void Application::lichessLobbyPress(int x, int y) {
    auto inside = [](SDL_Rect r, int px, int py) {
        return px >= r.x && px < r.x + r.w && py >= r.y && py < r.y + r.h;
    };
    SDL_Rect box = lobbyBox();
    SDL_Rect list{box.x + 14, box.y + 32, box.w - 28, kLobbyRows * kRowHeight + 4};
    if (inside(list, x, y)) {
        auto rows = lobbyRows();
        int first = std::max(0, lichess.lobby.selection - (kLobbyRows - 1));
        int row = first + (y - list.y - 2) / kRowHeight;
        if (row < 0 || row >= int(rows.size()))
            return;
        Uint64 now = SDL_GetTicks();
        bool twice = row == lichess.lobby.clickRow && now - lichess.lobby.clickAt < kDoubleClick;
        lichess.lobby.selection = row;
        lichess.lobby.clickRow = row;
        lichess.lobby.clickAt = now;
        if (twice) {
            lichess.lobby.clickRow = -1;
            lichessLobbyAction(kLobbyOpen);
        }
        return;
    }
    for (int button = 0; button < kLobbyButtonCount; ++button)
        if (inside(lobbyButtonRect(button), x, y) && lobbyButtonEnabled(button))
            lichess.lobby.pressed = button;
}

void Application::lichessLobbyRelease(int x, int y) {
    int button = lichess.lobby.pressed;
    lichess.lobby.pressed = -1;
    SDL_Rect r = button >= 0 ? lobbyButtonRect(button) : SDL_Rect{};
    if (button >= 0 && x >= r.x && x < r.x + r.w && y >= r.y && y < r.y + r.h)
        lichessLobbyAction(button);
}

void Application::lichessLobbyKey(SDL_Keycode key) {
    int count = int(lobbyRows().size());
    if (key == SDLK_UP && lichess.lobby.selection > 0)
        --lichess.lobby.selection;
    else if (key == SDLK_DOWN && lichess.lobby.selection + 1 < count)
        ++lichess.lobby.selection;
    else if (key == SDLK_RETURN || key == SDLK_KP_ENTER)
        lichessLobbyAction(kLobbyOpen);
    else if (key == SDLK_ESCAPE)
        lichessLobbyAction(kLobbyClose);
}

void Application::lichessLobbyAction(int button) {
    if (!lobbyButtonEnabled(button))
        return;
    auto rows = lobbyRows();
    const bool selected =
        lichess.lobby.selection >= 0 && size_t(lichess.lobby.selection) < rows.size();
    switch (button) {
    case kLobbyOpen: {
        if (!selected)
            return;
        LobbyRow row = rows[size_t(lichess.lobby.selection)];
        if (row.challenge) {
            std::string id = lichess.lobby.challenges[row.index].id;
            lichess.lobby.challenges.erase(lichess.lobby.challenges.begin() + long(row.index));
            lichess.lobby.expectingGame = true;
            lichess.lobby.status = "Starting the game...";
            lichess.connection.request("accept", "POST", "/api/challenge/" + id + "/accept");
            return;
        }
        LichessLobby::Game game = lichess.lobby.games[row.index];
        if (!game.boardPlayable) {
            lichess.connection.openUrl(std::string(lichess.connection.baseUrl()) + "/" + game.id);
            return;
        }
        if (lichess.game.active && game.id == lichess.game.id) {
            lichess.lobby.open = false;
            return;
        }
        if (lichess.game.active) {
            // Switching games: stop following the current one quietly.
            lichess.closeGameStream();
            finishLichessAnimation();
            lichess.game.active = false;
        }
        lichessJoinGame(game.id, game.color, game.opponent);
        return;
    }
    case kLobbyDecline: {
        LobbyRow row = rows[size_t(lichess.lobby.selection)];
        std::string id = lichess.lobby.challenges[row.index].id;
        lichess.lobby.challenges.erase(lichess.lobby.challenges.begin() + long(row.index));
        lichess.lobby.selection =
            std::max(0, std::min(lichess.lobby.selection, int(rows.size()) - 2));
        lichess.connection.request("decline", "POST", "/api/challenge/" + id + "/decline",
                                   "reason=generic");
        return;
    }
    case kLobbyTime:
        lichessMenuAction(kLichessTime);
        return;
    case kLobbyPlayAi:
        lichess.lobby.status = "Starting a game against the Lichess AI...";
        lichessMenuAction(kLichessPlayAi);
        return;
    case kLobbyChallenge:
        lichessMenuAction(kLichessChallenge);
        return;
    case kLobbySeek:
        lichessMenuAction(kLichessSeek);
        return;
    default:
        lichess.lobby.open = false;
        lichess.lobby.status.clear();
        return;
    }
}
