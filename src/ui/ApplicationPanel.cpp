#include "core/ApplicationInternal.h"
#include "ui/components/MacBitmapFont.h"
#include "Adjudication.h"
#include <algorithm>
#include <array>
#include <string>

/* Native side-by-side information panel; no original entry point. With the 3D board at
 * its original size it sits under both boards: game status on the left, the session's
 * move list on the right. With a zoomed 3D board it is stacked in the right column under
 * the 2D board: status above, moves below. */

namespace {
    const char *playerName(uint8_t player) {
        return player == 0 ? "Human" : player == 1 ? "Mac" : "Modem";
    }
} // namespace

/* Native captured-pieces list; no original entry point. Each committed move removes at
 * most one piece of the side that did not move (en passant included); a promoting pawn
 * belongs to the mover and is not a capture. */
std::array<std::vector<uint8_t>, 2> Application::capturedPieces() const {
    auto count = [](const recoveredCore::Position &position, unsigned side, uint8_t piece) {
        int total = 0;
        for (int rank = 0; rank < 8; ++rank)
            for (int file = 0; file < 8; ++file) {
                const auto &square = position.board[(rank << 4) | file];
                total += square.piece == piece && square.side == side;
            }
        return total;
    };
    const auto &session = gameState.session;
    std::array<std::vector<uint8_t>, 2> captured;
    for (size_t i = 0; i < session.past.size(); ++i) {
        const recoveredCore::Position &before = session.past[i].position;
        const recoveredCore::Position &after =
            i + 1 < session.past.size() ? session.past[i + 1].position : session.game.position;
        unsigned victim = before.side ? 0 : 1;
        for (uint8_t piece = 2; piece <= 6; ++piece)
            for (int lost = count(before, victim, piece) - count(after, victim, piece); lost > 0;
                 --lost)
                captured[victim].push_back(piece);
    }
    // Queen, rook, bishop, knight, pawn: the engine's piece codes 2..6 in that order.
    for (auto &list : captured)
        std::sort(list.begin(), list.end());
    return captured;
}

void Application::renderCaptured(int top, int width) {
    setGrayscale(rendererPtr, 255);
    drawRectangle(rendererPtr, 0, top, width, BoardLayout::kCapturedHeight);
    setGrayscale(rendererPtr, 0);
    drawRectangle(rendererPtr, 0, top, width, 1);
    static const int values[7] = {0, 0, 9, 5, 3, 3, 1};
    auto captured = capturedPieces();
    int material[2] = {0, 0}; // Material won by White (index 0) and Black (1).
    for (uint8_t piece : captured[1])
        material[0] += values[piece];
    for (uint8_t piece : captured[0])
        material[1] += values[piece];
    const int textOffset = chicago_available ? 0 : 4;
    for (unsigned taker = 0; taker < 2; ++taker) {
        int x = (taker == 0 ? 0 : width / 2) + BoardLayout::kPanelPadding;
        if (taker == 1)
            drawRectangle(rendererPtr, width / 2, top + 4, 1, BoardLayout::kCapturedHeight - 8);
        const char *label = taker == 0 ? "White" : "Black";
        drawSystemText(rendererPtr, x, top + 5 + textOffset, label);
        x += systemTextWidth(label) + 8;
        // The captured side's own flat sprites at half size: one screen pixel per sprite
        // pixel at the default 2x window.
        unsigned victim = 1 - taker;
        for (uint8_t piece : captured[victim])
            x += figureRenderer.drawCapturedPiece(piece, victim, x,
                                                  top + BoardLayout::kCapturedHeight - 3) -
                 2;
        int lead = material[taker] - material[1 - taker];
        if (lead > 0)
            drawSystemText(rendererPtr, x + 8, top + 5 + textOffset,
                           ("+" + std::to_string(lead)).c_str());
    }
}

/* The panel under both boards, or the captured strip under the single board. */
void Application::renderBelowBoard() {
    if (boardLayout.dualView())
        renderPanel();
    else if (ui.showCaptured)
        renderCaptured(20 + original_content_height, boardLayout.viewWidth());
}

void Application::renderPanel() {
    if (!boardLayout.dualView())
        return;
    // (Below the single board, renderBelowBoard draws only the captured strip.)
    const BoardLayout::PanelGeometry g = boardLayout.panelGeometry();
    const int top = g.top;
    setGrayscale(rendererPtr, 255);
    drawRectangle(rendererPtr, g.left, top, g.width, g.height);
    setGrayscale(rendererPtr, 0);
    drawRectangle(rendererPtr, g.left, top, g.width, 1);
    if (g.stacked) {
        // The column's left edge continues the seam beside the zoomed 3D board.
        drawRectangle(rendererPtr, g.left, top, 1, g.height);
        drawRectangle(rendererPtr, g.left + BoardLayout::kPanelPadding,
                      g.movesTop - BoardLayout::kPanelPadding,
                      g.width - 2 * BoardLayout::kPanelPadding, 1);
    } else
        drawRectangle(rendererPtr, BoardLayout::kStatusWidth, top + BoardLayout::kPanelPadding, 1,
                      g.height - 2 * BoardLayout::kPanelPadding);
    const int textOffset = chicago_available ? 0 : 4;
    auto rowY = [&](int row) {
        return top + BoardLayout::kPanelPadding + row * BoardLayout::kRowHeight;
    };

    // Status: outcome or side to move, computer activity, players and level.
    const char *side = gameState.session.game.position.side ? "Black" : "White";
    std::string status;
    auto outcome = adjudication::adjudicate(gameState.session.game);
    if (outcome == adjudication::Outcome::checkmate)
        status = std::string("Checkmate: ") +
                 (gameState.session.game.position.side ? "White" : "Black") + " wins";
    else if (outcome == adjudication::Outcome::stalemate)
        status = "Stalemate";
    else
        status = std::string(side) + " to move" +
                 (game::inCheck(&gameState.session.game) ? ", check" : "");
    std::string lines[] = {
        status,
        computer.busy()                    ? "Mac is thinking..."
        : gameState.session.future.empty() ? ""
                                           : "Viewing history",
        std::string("White: ") + playerName(gameState.settings.whitePlayer),
        std::string("Black: ") + playerName(gameState.settings.blackPlayer),
        std::string("Computer: ") + (gameState.settings.level < 10
                                         ? menuResource(3).items[gameState.settings.level].label
                                         : "custom time"),
    };
    if (lichess.game.onlineSession) {
        auto player = [](const LichessPlayer &p) {
            return p.rating ? p.name + " (" + std::to_string(p.rating) + ")" : p.name;
        };
        lines[1] = !lichess.game.active        ? "Lichess game over"
                   : lichess.game.opponentGone ? "Opponent left the game"
                   : lichessOwnTurn()          ? "Your move"
                                               : "Waiting for " + lichess.game.opponent;
        lines[2] = "White: " + player(lichess.game.meta.white);
        lines[3] = "Black: " + player(lichess.game.meta.black);
        lines[4] =
            "Lichess " + lichess.game.speed + ", animations " + lichessPolicyName(lichess.policy);
    }
    for (int row = 0; row < 5; ++row)
        drawSystemText(rendererPtr, g.left + BoardLayout::kPanelPadding, rowY(row) + textOffset,
                       lines[row].c_str());

    moveList.draw(rendererPtr, gameState.session, g.moveArea());
    if (ui.showCaptured)
        renderCaptured(g.capturedTop, boardLayout.viewWidth());
}

/* Clicking a move shows the position after it, stepping through Take Back or Replay
 * so the session history behaves exactly as with the menu commands. */
void Application::handlePanelPress(int x, int y) {
    const auto target =
        moveList.moveCountAt(gameState.session, boardLayout.panelGeometry().moveArea(), x, y);
    if (!target)
        return;
    while (gameState.session.past.size() > *target && menuItemEnabled(1, 1))
        performMenuAction(1, 1);
    while (gameState.session.past.size() < *target && menuItemEnabled(1, 2))
        performMenuAction(1, 2);
}
