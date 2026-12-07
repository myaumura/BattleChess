#include "ui/MoveList.h"
#include "drawing/BoardLayout.h"
#include "entity/GameSession.h"
#include "system/SDLHelpers.h"
#include "ui/components/MacBitmapFont.h"
#include "util/PGNExport.h"
#include <algorithm>
#include <cstring>

namespace {
    constexpr int kTokenGap = 6;
} // namespace

/* The whole line of play: committed history, the shown game, then the moves Replay
 * would restore (future is a stack, nearest move last). */
const std::vector<std::string> &MoveList::moves(const GameSession &session) {
    std::vector<game::BCGame> currentLine = session.past;
    currentLine.push_back(session.game);
    currentLine.insert(currentLine.end(), session.future.rbegin(), session.future.rend());
    bool same = currentLine.size() == line.size();
    for (size_t i = 0; same && i < line.size(); ++i)
        same = std::memcmp(&currentLine[i], &line[i], sizeof(game::BCGame)) == 0;
    if (same)
        return san;
    line = currentLine;
    san.clear();
    for (size_t i = 0; i + 1 < line.size(); ++i) {
        game::BCMove move;
        if (!PGNExport::recoverMove(line[i], line[i + 1], move))
            break; // A position set up mid-session ends the readable line.
        san.push_back(PGNExport::sanMove(line[i], move));
    }
    return san;
}

/* Lay out move numbers and moves in rows, keeping each number with its moves, and
 * scroll so the most recent committed move stays visible. */
std::vector<MoveList::Token> MoveList::tokens(const GameSession &session, SDL_Rect area) {
    const auto &labels = moves(session);
    std::vector<Token> tokens;
    const int left = area.x, right = area.x + area.w;
    int x = left, row = 0;
    bool blackFirst = !line.empty() && line.front().position.side;
    size_t i = 0;
    for (int number = 1; i < labels.size(); ++number) {
        // A group is "n. white black", or "n... black" when Black moved first.
        std::vector<Token> group;
        std::string label = std::to_string(number) + (blackFirst && i == 0 ? "..." : ".");
        group.push_back({label, -1, 0, 0, systemTextWidth(label)});
        size_t count = blackFirst && i == 0 ? 1 : 2;
        for (size_t k = 0; k < count && i < labels.size(); ++k, ++i)
            group.push_back({labels[i], int(i), 0, 0, systemTextWidth(labels[i])});
        int width = -kTokenGap;
        for (auto &token : group)
            width += token.width + kTokenGap;
        if (x > left && x + width > right) {
            x = left;
            ++row;
        }
        for (auto &token : group) {
            token.x = x;
            token.row = row;
            x += token.width + kTokenGap;
            tokens.push_back(token);
        }
        x += kTokenGap;
    }
    const int visible = area.h / BoardLayout::kRowHeight;
    int currentRow = 0;
    for (auto &token : tokens)
        if (token.ply == int(session.past.size()) - 1)
            currentRow = token.row;
    int firstRow = std::max(0, currentRow - visible + 1);
    std::vector<Token> shown;
    for (auto &token : tokens)
        if (token.row >= firstRow && token.row < firstRow + visible) {
            token.row -= firstRow;
            shown.push_back(token);
        }
    return shown;
}

void MoveList::draw(SDL_Renderer *renderer, const GameSession &session, SDL_Rect area) {
    const int textOffset = chicago_available ? 0 : 4;
    // Moves: the last committed move inverted, moves Replay would restore in gray.
    const int current = int(session.past.size()) - 1;
    for (const auto &token : tokens(session, area)) {
        int y = area.y + token.row * BoardLayout::kRowHeight;
        bool highlighted = token.ply >= 0 && token.ply == current;
        if (highlighted) {
            setGrayscale(renderer, 0);
            drawRectangle(renderer, token.x - 2, y, token.width + 4, BoardLayout::kRowHeight - 1);
        }
        setGrayscale(renderer, highlighted ? 255 : token.ply > current ? 150 : 0);
        drawSystemText(renderer, token.x, y + textOffset, token.text.c_str());
    }
}

std::optional<size_t> MoveList::moveCountAt(const GameSession &session, SDL_Rect area, int x,
                                            int y) {
    for (const auto &token : tokens(session, area)) {
        const int tokenY = area.y + token.row * BoardLayout::kRowHeight;
        if (token.ply >= 0 && x >= token.x - 2 && x < token.x + token.width + 2 && y >= tokenY &&
            y < tokenY + BoardLayout::kRowHeight)
            return size_t(token.ply) + 1;
    }
    return std::nullopt;
}
