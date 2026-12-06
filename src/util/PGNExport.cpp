#include "util/PGNExport.h"
#include "Adjudication.h"
#include <cstdlib>

namespace {
    constexpr int kLineWidth = 80;

    char fileChar(int square) {
        return char('a' + (square & 7));
    }

    char rankChar(int square) {
        return char('1' + (square >> 4));
    }

    std::string squareName(int square) {
        return {fileChar(square), rankChar(square)};
    }

    char pieceLetter(uint8_t piece) {
        static const char letters[] = " KQRBNP";
        return piece <= recoveredCore::kPawn ? letters[piece] : '?';
    }

    bool samePlacement(const recoveredCore::Position &a, const recoveredCore::Position &b) {
        if (a.side != b.side)
            return false;
        for (int square = 0; square <= 0x77; ++square) {
            if (!recoveredCore::isBoardSquare(square))
                continue;
            const recoveredCore::Square &x = a.board[square], &y = b.board[square];
            if (x.piece != y.piece || (x.piece && x.side != y.side))
                return false;
        }
        return true;
    }

    bool isStandardStart(const game::BCGame &game) {
        game::BCGame initial;
        game::init(&initial);
        return samePlacement(game.position, initial.position) &&
               game::castlingRights(&game, 0) == 3 && game::castlingRights(&game, 1) == 3;
    }

    std::string resultText(const game::BCGame &game) {
        switch (adjudication::adjudicate(game)) {
        case adjudication::Outcome::checkmate:
            return game.position.side ? "1-0" : "0-1";
        case adjudication::Outcome::stalemate:
            return "1/2-1/2";
        default:
            return "*";
        }
    }

    std::string tagLine(const char *name, const std::string &value) {
        std::string escaped;
        for (char c : value) {
            if (c == '"' || c == '\\')
                escaped += '\\';
            escaped += c;
        }
        return std::string("[") + name + " \"" + escaped + "\"]\n";
    }

    void appendToken(std::string &movetext, int &lineLength, const std::string &token) {
        if (lineLength && lineLength + 1 + int(token.size()) > kLineWidth) {
            movetext += '\n';
            lineLength = 0;
        } else if (lineLength) {
            movetext += ' ';
            ++lineLength;
        }
        movetext += token;
        lineLength += int(token.size());
    }
} // namespace

bool PGNExport::recoverMove(const game::BCGame &before, const game::BCGame &after,
                            game::BCMove &found) {
    game::BCMove moves[game::kMoveCapacity];
    size_t count = game::legalMoves(&before, moves);
    for (size_t i = 0; i < count; ++i) {
        game::BCGame trial = before;
        if (game::apply(&trial, moves[i], nullptr) &&
            samePlacement(trial.position, after.position)) {
            found = moves[i];
            return true;
        }
    }
    // SEARCHSM can commit moves past the human generator's 80-record limit.
    if (!after.historyCount || after.historyCount > game::kHistoryCapacity)
        return false;
    const game::BCMove &committed = after.history[after.historyCount - 1];
    game::BCGame trial = before;
    if (!game::killerMoveValid(&trial, committed) || !game::commitSearchMove(&trial, committed) ||
        trial.historyCount != after.historyCount || !samePlacement(trial.position, after.position))
        return false;
    found = committed;
    return true;
}

std::string PGNExport::sanMove(const game::BCGame &game, const game::BCMove &move) {
    std::string san;
    if (move.isCastle()) {
        san = move.to > move.from ? "O-O" : "O-O-O";
    } else {
        uint8_t piece = move.movingPiece();
        bool capture = move.captured || move.isEnPassant();
        if (piece == recoveredCore::kPawn) {
            if (capture)
                san += fileChar(move.from);
        } else {
            san += pieceLetter(piece);
            game::BCMove moves[game::kMoveCapacity];
            size_t count = game::legalMoves(&game, moves);
            bool ambiguous = false, sameFile = false, sameRank = false;
            for (size_t i = 0; i < count; ++i) {
                const game::BCMove &other = moves[i];
                if (other.to != move.to || other.from == move.from || other.isCastle() ||
                    other.movingPiece() != piece)
                    continue;
                ambiguous = true;
                sameFile |= (other.from & 7) == (move.from & 7);
                sameRank |= (other.from >> 4) == (move.from >> 4);
            }
            if (ambiguous && (!sameFile || sameRank))
                san += fileChar(move.from);
            if (ambiguous && sameFile)
                san += rankChar(move.from);
        }
        if (capture)
            san += 'x';
        san += squareName(move.to);
        if (move.isPromotion()) {
            san += '=';
            san += pieceLetter(move.piece);
        }
    }
    game::BCGame after = game;
    if (game::apply(&after, move, nullptr)) {
        auto outcome = adjudication::adjudicate(after);
        if (outcome == adjudication::Outcome::checkmate)
            san += '#';
        else if (outcome == adjudication::Outcome::check)
            san += '+';
    }
    return san;
}

std::string PGNExport::fenPosition(const game::BCGame &game) {
    const recoveredCore::Position &position = game.position;
    std::string fen;
    for (int rank = 7; rank >= 0; --rank) {
        int empty = 0;
        for (int file = 0; file < 8; ++file) {
            const recoveredCore::Square &square = position.board[rank * 16 + file];
            if (!square.piece) {
                ++empty;
                continue;
            }
            if (empty)
                fen += char('0' + empty);
            empty = 0;
            char letter = pieceLetter(square.piece);
            fen += square.side ? char(letter - 'A' + 'a') : letter;
        }
        if (empty)
            fen += char('0' + empty);
        if (rank)
            fen += '/';
    }
    fen += position.side ? " b " : " w ";
    unsigned white = game::castlingRights(&game, 0), black = game::castlingRights(&game, 1);
    std::string castling;
    if (white & 2)
        castling += 'K';
    if (white & 1)
        castling += 'Q';
    if (black & 2)
        castling += 'k';
    if (black & 1)
        castling += 'q';
    fen += castling.empty() ? "-" : castling;
    std::string enPassant = "-";
    if (game.historyCount) {
        const game::BCMove &last = game.history[game.historyCount - 1];
        if (last.piece == recoveredCore::kPawn && !last.special &&
            std::abs(int(last.to) - int(last.from)) == 32)
            enPassant = squareName((last.to + last.from) / 2);
    }
    return fen + " " + enPassant + " 0 1";
}

std::string PGNExport::serialize(const std::vector<game::BCGame> &past, const game::BCGame &current,
                                 const Tags &tags) {
    const game::BCGame &start = past.empty() ? current : past.front();
    std::string result = tags.result.empty() ? resultText(current) : tags.result;
    std::string pgn = tagLine("Event", tags.event) + tagLine("Site", tags.site) +
                      tagLine("Date", tags.date) + tagLine("Round", "-") +
                      tagLine("White", tags.white) + tagLine("Black", tags.black) +
                      tagLine("Result", result);
    if (!isStandardStart(start))
        pgn += tagLine("SetUp", "1") + tagLine("FEN", fenPosition(start));
    pgn += '\n';

    std::string movetext;
    int lineLength = 0, moveNumber = 1;
    for (size_t i = 0; i < past.size(); ++i) {
        const game::BCGame &before = past[i];
        const game::BCGame &after = i + 1 < past.size() ? past[i + 1] : current;
        game::BCMove move;
        if (!recoverMove(before, after, move))
            return {};
        bool black = before.position.side;
        if (!black)
            appendToken(movetext, lineLength, std::to_string(moveNumber) + ".");
        else if (i == 0)
            appendToken(movetext, lineLength, std::to_string(moveNumber) + "...");
        appendToken(movetext, lineLength, sanMove(before, move));
        if (black)
            ++moveNumber;
    }
    appendToken(movetext, lineLength, result);
    return pgn + movetext + "\n";
}
