#include "core/ApplicationInternal.h"
#include "Adjudication.h"
#include "AnimationPlan.h"
#include "ui/components/MacBitmapFont.h"
#include <algorithm>
#include <stdexcept>

/* Native player-settings lookup for GETSETTI 0x74b4. Retain original control
 * codes (Human 0, Mac 1, Modem 2) when deciding whose turn to schedule. */
uint8_t playerForSide(const saveGame::BCSaveSettings &settings, unsigned side) {
    return side ? settings.blackPlayer : settings.whitePlayer;
}

/* SENDBOAR 0x112c2: only the original 33-byte FILLSAVE body. */
void Application::sendBoard() {
    if (modem.connected() &&
        (gameState.settings.whitePlayer == 2 || gameState.settings.blackPlayer == 2)) {
        uint8_t board[33];
        recoveredCore::fillSave(&gameState.session.game.position, board);
        modem.packet(0xa1, board, sizeof board);
    }
}

/* Native new-game coordinator; RESETGAM is at file offset 0x5724.
 * Drop session history, pending presentation and the previous save association. */
void Application::resetGame() {
    computer.cancel();
    gameState.hint.reset();
    gameState.computerEnding = 0;
    animation.cancel();
    gameState.session = GameSession();
    gameState.session.computerRequested = gameState.settings.whitePlayer == 1;
    gameState.saved = {};
    gameState.currentFile.clear();
    gameState.remotePromotion.clear();
    gameState.remotePromotionPiece = 0;
    modem.clearEnded();
    lichess.onlineSession = false;
}

/* Native scheduling bridge to DOWALK (file offset 0xd3bc). Start each
 * committed move once, using its saved pre-move position. */
/* DOWALK 0xd3bc / FUN0x7630 send to a modem opponent, never echo remote turns. */
void Application::sendMove(game::BCMove move, unsigned movingSide) {
    // Native Lichess: send the player's own move the moment it commits.
    if (lichess.inGame) {
        if (lichess.gameReady && (movingSide == 0) == (lichess.color == "white")) {
            std::string uci = {char('a' + (move.from & 7)), char('1' + (move.from >> 4)),
                               char('a' + (move.to & 7)), char('1' + (move.to >> 4))};
            if (move.special && move.piece >= 2 && move.piece <= 5)
                uci += "  qrbn"[move.piece];
            lichessRequest("move", "POST", "/api/board/game/" + lichess.gameId + "/move/" + uci);
        }
        return;
    }
    if (modem.connected() &&
        (movingSide ? gameState.settings.whitePlayer : gameState.settings.blackPlayer) == 2 &&
        (movingSide ? gameState.settings.blackPlayer : gameState.settings.whitePlayer) != 2) {
        uint8_t squares[] = {uint8_t(move.to), uint8_t(move.from)};
        modem.packet(0xa2, squares, 2);
        if (move.special && move.piece != 1 && move.piece != 6)
            modem.packet(0xa9, &move.piece, 1);
    }
}
void Application::syncAnimation() {
    if (gameState.session.pending) {
        if (!gameState.session.pendingSent) {
            if (!gameState.session.promotionWalk)
                sendMove(*gameState.session.pending, gameState.session.animationBefore.side);
            gameState.session.pendingSent = true;
        }
        if (modem.busy() || animation.busy())
            return;
        // Online Fast animations play at least at 2x; everything else at the chosen speed.
        animation.minimumSpeed = lichess.fastPending ? 2 : 1;
        lichess.fastPending = false;
        animation.mirror3D = rotated3D();
        animation.begin(gameState.session.animationBefore, *gameState.session.pending, ui.flat);
        gameState.session.pending.reset();
        gameState.session.pendingSent = false;
    }
}

/* Native coordinator for DOCHECKM (file offset 0x716a). Wait for
 * presentation, animate the captured king, then show the original ending message. */
/* WAITTOEN 0x3b50: exchange AA before the terminal reset. */
void Application::sendEnding() {
    if (modem.connected() &&
        (gameState.settings.whitePlayer == 2 || gameState.settings.blackPlayer == 2))
        modem.text(std::string("\xaa\x04\xca\x34", 4));
}

void Application::finishTurn() {
    if (!animation.busy() && !gameState.session.pending && !ui.editing && !ui.alertId &&
        !ui.textDialog.open && gameState.session.promotion.empty() &&
        !gameState.session.endingAnnounced) {
        if (gameState.computerEnding) {
            gameState.session.endingAnnounced = true;
            sendEnding();
            showAlert(adjudication::endingMessage(gameState.computerEnding));
            gameState.session.recordedResult = gameState.computerEnding == 0x282 ? "1-0" : "0-1";
            gameState.computerEnding = 0;
            ui.confirmAction = 3;
            return;
        }
        auto outcome = adjudication::adjudicate(gameState.session.game);
        game::BCMove mate{};
        if (outcome == adjudication::Outcome::checkmate && !gameState.session.mateAnimationDone &&
            animationPlan::checkmateMove(&gameState.session.game, &mate)) {
            gameState.session.mateAnimationDone = true;
            animation.minimumSpeed = 1;
            animation.mirror3D = rotated3D();
            animation.begin(gameState.session.game.position, mate, ui.flat);
        } else if ((outcome == adjudication::Outcome::checkmate ||
                    outcome == adjudication::Outcome::stalemate) &&
                   lichess.onlineSession) {
            // Lichess declares the result; the original ending alert would reset the board.
            gameState.session.endingAnnounced = true;
        } else if (outcome == adjudication::Outcome::checkmate ||
                   outcome == adjudication::Outcome::stalemate) {
            gameState.session.endingAnnounced = true;
            sendEnding();
            showAlert(adjudication::endingMessage(
                outcome == adjudication::Outcome::checkmate ? 0x458 : 0x468));
            ui.confirmAction = 3;
        }
    }
}

/* Native asynchronous bridge to computer setup (0x5b7c), FINDHINT (0x6794)
 * and RETURNAN (0x5c38). Consume only complete results on the SDL thread. */
void Application::updateComputer() {
    // Fair play: the recovered engine never moves or advises during a Lichess game.
    if (lichess.inGame) {
        gameState.session.computerRequested = false;
        if (computer.busy())
            computer.cancel();
        computer.takeResult();
        return;
    }
    if (modem.busy() || ui.editing || ui.fileWaiting || ui.alertId || ui.textDialog.open ||
        animation.busy() || gameState.session.pending || !gameState.session.promotion.empty() ||
        gameState.session.endingAnnounced)
        return;
    if (auto result = computer.takeResult()) {
        if (!result->search.cancelled && result->search.hasMove) {
            if (result->hint) {
                gameState.hint = result->search.move;
                gameState.hintStarted = SDL_GetTicks();
            } else {
                gameState.hint.reset();
                if (!gameState.session.apply(result->search.move, true, true))
                    throw std::runtime_error("Original computer returned an illegal move");
                gameState.session.computerRequested =
                    playerForSide(gameState.settings, gameState.session.game.position.side) == 1;
                if (gameState.settings.whitePlayer == gameState.settings.blackPlayer)
                    gameState.computerEnding = adjudication::computerResignation(
                        gameState.session.game, int(gameState.session.past.size()),
                        result->search.score);
                if (gameState.computerEnding) {
                    gameState.session.pending.reset();
                    animation.cancel();
                }
            }
        }
        return;
    }
    if (!computer.busy() && gameState.session.computerRequested) {
        gameState.session.computerRequested = false;
        gameState.session.selected = -1;
        gameState.hint.reset();
        computer.start(gameState.session.game, gameState.session.past,
                       gameState.session.bookEligible, gameState.settings.level,
                       timeControl::searchSeconds(&gameState.thinkingTime), false);
    }
}

/* CNFGETCO 0x2744 and pending-board 0x2d1e: consume only validated native
 * frames; ACK move/promotion immediately, board at its commit boundary. */
void Application::updateModem() {
    bool allowed = !ui.editing && !ui.fileWaiting &&
                   (!ui.alertId || gameState.session.endingAnnounced) && !ui.textDialog.open;
    if (auto result = modem.update(allowed && (gameState.settings.whitePlayer == 2 ||
                                               gameState.settings.blackPlayer == 2))) {
        if (quitting)
            return;
        for (const auto &line : result->messages) {
            /* READBLOC 0x1122c: original strncmp length20, white-first order. */
            if (line.compare(0, 20, "Your Opponent just quit", 20) == 0) {
                if (gameState.settings.whitePlayer == 2)
                    gameState.settings.whitePlayer = 0;
                else if (gameState.settings.blackPlayer == 2)
                    gameState.settings.blackPlayer = 0;
                gameState.remotePromotion.clear();
                gameState.remotePromotionPiece = 0;
            }
            showAlert(macBitmapDecodeRoman(chicago_available ? chicago_glyphs : nullptr, line));
        }
        if (result->status == -2 || (!result->received && result->status < 0)) {
            showAlert("Serial communication failed.");
            return;
        }
        if (result->received && result->status > 0) {
            auto &bytes = result->bytes;
            if (bytes[0] == 0xa1 && result->status == 37) {
                recoveredCore::Position position{};
                recoveredCore::expandSaveBoard(&position, bytes.data() + 2);
                if (setupBoard::validate(&position)) {
                    showAlert("Invalid remote board.");
                    return;
                }
                recoveredCore::calculatePieceLists(&position);
                computer.cancel();
                animation.cancel();
                gameState.hint.reset();
                gameState.session = GameSession();
                gameState.session.bookEligible = false;
                setupBoard::commit(&gameState.session.game, &position);
                gameState.remotePromotion.clear();
                gameState.remotePromotionPiece = 0;
                gameState.session.computerRequested =
                    playerForSide(gameState.settings, position.side) == 1;
                modem.acknowledge();
            } else if (bytes[0] == 0xa2 && result->status == 6) {
                modem.acknowledge();
                gameState.remotePromotion.clear();
                gameState.remotePromotionPiece = 0;
                if (playerForSide(gameState.settings, gameState.session.game.position.side) != 2)
                    return;
                game::BCMove moves[80];
                size_t count = game::legalMoves(&gameState.session.game, moves);
                gameState.remotePromotion.clear();
                for (size_t i = 0; i < count; ++i)
                    if (moves[i].to == bytes[2] && moves[i].from == bytes[3])
                        gameState.remotePromotion.push_back(moves[i]);
                if (gameState.remotePromotion.size() == 1) {
                    gameState.session.apply(gameState.remotePromotion.front());
                    gameState.remotePromotion.clear();
                    gameState.session.computerRequested =
                        playerForSide(gameState.settings, gameState.session.game.position.side) ==
                        1;
                } else if (gameState.remotePromotion.empty()) {
                    modem.text("Boards are not synchronized.\r");
                    sendBoard();
                }
            } else if (bytes[0] == 0xa9 && result->status == 5) {
                modem.acknowledge();
                if (std::any_of(gameState.remotePromotion.begin(), gameState.remotePromotion.end(),
                                [&](game::BCMove move) { return move.piece == bytes[2]; }))
                    gameState.remotePromotionPiece = bytes[2];
            }
        }
    }
    if (gameState.waitingForRemoteEnd && (modem.ended() || (gameState.settings.whitePlayer != 2 &&
                                                            gameState.settings.blackPlayer != 2))) {
        gameState.waitingForRemoteEnd = false;
        ui.alertId = ui.confirmAction = 0;
        resetGame();
    }
    if (!gameState.remotePromotion.empty() && gameState.remotePromotionPiece) {
        for (auto move : gameState.remotePromotion)
            if (move.piece == gameState.remotePromotionPiece) {
                gameState.session.apply(move);
                gameState.session.computerRequested =
                    playerForSide(gameState.settings, gameState.session.game.position.side) == 1;
                break;
            }
        gameState.remotePromotion.clear();
        gameState.remotePromotionPiece = 0;
    }
}
