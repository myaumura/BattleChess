#include "util/PGNImport.h"
#include "SetupBoard.h"
#include <algorithm>
#include <cctype>
#include <cstring>
#include <sstream>
#include <string_view>
#include <utility>

namespace {
    constexpr uint8_t kQueen = 2;

    /* SAN piece letters; FEN uses the same letters with case for color. */
    uint8_t pieceFromLetter(char letter) {
        constexpr std::string_view letters = " KQRBNP";
        size_t index = letters.find(char(std::toupper(static_cast<unsigned char>(letter))));
        return index == std::string_view::npos ? 0 : uint8_t(index);
    }

    bool isResult(const std::string &token) {
        return token == "1-0" || token == "0-1" || token == "1/2-1/2" || token == "*";
    }

    /* Strip move numbers ("12." / "12..."), check marks and annotation suffixes. */
    std::string cleanMoveToken(std::string token) {
        size_t digits = 0;
        while (digits < token.size() && std::isdigit(static_cast<unsigned char>(token[digits])))
            ++digits;
        if (digits && digits < token.size() && token[digits] == '.') {
            size_t dots = digits;
            while (dots < token.size() && token[dots] == '.')
                ++dots;
            token.erase(0, dots);
        }
        while (!token.empty() && std::strchr("+#!?", token.back()))
            token.pop_back();
        return token;
    }

    struct Tokens {
        std::vector<std::pair<std::string, std::string>> tags;
        std::vector<std::string> movetext;
        std::string result;
    };

    /* Tokenize the first game. Movetext ends at a result token or the next tag section. */
    bool tokenize(const std::string &text, Tokens &tokens, std::string &error) {
        size_t i = 0;
        if (text.compare(0, 3, "\xEF\xBB\xBF") == 0)
            i = 3;
        int variationDepth = 0;
        bool inMovetext = false;
        while (i < text.size()) {
            char c = text[i];
            bool lineStart = i == 0 || text[i - 1] == '\n';
            if (lineStart && c == '%') {
                // Escape line.
                i = text.find('\n', i);
                i = i == std::string::npos ? text.size() : i;
                continue;
            }
            if (std::isspace(static_cast<unsigned char>(c))) {
                ++i;
                continue;
            }
            if (c == '{') {
                size_t end = text.find('}', i);
                if (end == std::string::npos) {
                    error = "Unterminated comment";
                    return false;
                }
                i = end + 1;
                continue;
            }
            if (c == ';') {
                i = text.find('\n', i);
                i = i == std::string::npos ? text.size() : i;
                continue;
            }
            if (c == '[' && variationDepth == 0) {
                if (inMovetext)
                    break; // Next game's tag section.
                size_t name = text.find_first_not_of(" \t\r\n", i + 1);
                size_t space = text.find_first_of(" \t\r\n", name);
                size_t open = text.find_first_not_of(" \t\r\n", space);
                if (open == std::string::npos || text[open] != '"') {
                    error = "Invalid PGN tag";
                    return false;
                }
                std::string value;
                size_t close = open + 1;
                while (close < text.size() && text[close] != '"') {
                    if (text[close] == '\\' && close + 1 < text.size())
                        ++close;
                    value += text[close++];
                }
                size_t end = text.find_first_not_of(" \t\r\n", close + 1);
                if (end == std::string::npos || text[end] != ']') {
                    error = "Unterminated tag";
                    return false;
                }
                tokens.tags.emplace_back(text.substr(name, space - name), std::move(value));
                i = end + 1;
                continue;
            }
            if (c == '(') {
                ++variationDepth;
                ++i;
                continue;
            }
            if (c == ')') {
                variationDepth = std::max(0, variationDepth - 1);
                ++i;
                continue;
            }
            if (c == '$') {
                size_t start = ++i;
                while (i < text.size() && std::isdigit(static_cast<unsigned char>(text[i])))
                    ++i;
                if (i == start) {
                    error = "Invalid PGN annotation";
                    return false;
                }
                continue;
            }
            size_t end = i;
            while (end < text.size() && !std::isspace(static_cast<unsigned char>(text[end])) &&
                   !std::strchr("{}();[]$", text[end]))
                ++end;
            if (end == i) {
                error = "Unexpected character in PGN movetext";
                return false;
            }
            std::string token = text.substr(i, end - i);
            i = end;
            if (variationDepth)
                continue;
            inMovetext = true;
            if (isResult(token)) {
                tokens.result = token;
                break;
            }
            token = cleanMoveToken(token);
            if (!token.empty())
                tokens.movetext.push_back(token);
        }
        return true;
    }

    std::string tagValue(const Tokens &tokens, const char *name) {
        for (auto &[key, value] : tokens.tags)
            if (key == name)
                return value;
        return {};
    }
} // namespace

bool parseFen(const std::string &fen, game::BCGame &game, std::string &error) {
    std::istringstream fields(fen);
    std::string placement, side = "w", castling = "-", enPassant = "-";
    fields >> placement >> side >> castling >> enPassant;
    recoveredCore::Position position{};
    int rank = 7, file = 0;
    for (char c : placement) {
        if (c == '/') {
            if (file != 8 || rank == 0) {
                error = "Invalid FEN board";
                return false;
            }
            --rank;
            file = 0;
        } else if (c >= '1' && c <= '8') {
            file += c - '0';
        } else if (uint8_t piece = pieceFromLetter(c); piece && file < 8) {
            unsigned color = std::islower(static_cast<unsigned char>(c)) ? 1 : 0;
            if (!recoveredCore::insertPiece(&position, piece, color, unsigned(rank * 16 + file))) {
                error = "Too many pieces in FEN";
                return false;
            }
            ++file;
        } else {
            error = "Invalid FEN board";
            return false;
        }
        if (file > 8) {
            error = "Invalid FEN board";
            return false;
        }
    }
    if (rank != 0 || file != 8 || (side != "w" && side != "b")) {
        error = "Invalid FEN";
        return false;
    }
    position.side = side == "b";
    position.opponent = !position.side;
    if (const char *problem = setupBoard::validate(&position)) {
        error = problem;
        return false;
    }
    game::BCGame start;
    if (!setupBoard::commit(&start, &position)) {
        error = "Invalid FEN position";
        return false;
    }
    unsigned rights = 0;
    if (castling != "-") {
        const std::string symbols = "QKqk";
        for (char symbol : castling) {
            size_t index = symbols.find(symbol);
            if (index == std::string::npos || (rights & (1u << index))) {
                error = "Invalid FEN castling rights";
                return false;
            }
            rights |= 1u << index;
        }
        unsigned available =
            game::castlingRights(&start, 0) | (game::castlingRights(&start, 1) << 2);
        if (rights & ~available) {
            error = "Invalid FEN castling rights";
            return false;
        }
    }
    start.explicitCastlingRights = game::kExplicitCastling | rights;
    // The engine derives en passant from the previous move, so record the double step.
    if (enPassant != "-") {
        const char targetRank = start.position.side ? '3' : '6';
        if (enPassant.size() != 2 || enPassant[0] < 'a' || enPassant[0] > 'h' ||
            enPassant[1] != targetRank) {
            error = "Invalid FEN en passant target";
            return false;
        }
        int target = recoveredCore::calcSquare(static_cast<unsigned char>(enPassant[0]),
                                               static_cast<unsigned char>(enPassant[1]));
        int direction = start.position.side ? 16 : -16;
        int to = target + direction, from = target - direction;
        const recoveredCore::Square &pawn = start.position.board[to];
        if (pawn.piece != recoveredCore::kPawn || pawn.side != start.position.opponent ||
            start.position.board[target].piece || start.position.board[from].piece) {
            error = "Invalid FEN en passant target";
            return false;
        }
        start.history[start.historyCount++] = {uint16_t(to), uint16_t(from), 0,
                                               recoveredCore::kPawn, 0};
    }
    game = start;
    return true;
}

static bool resolveMove(const game::BCGame &game, const std::string &rawToken,
                        game::BCMove &resolved, std::string &error) {
    game::BCMove moves[game::kMoveCapacity];
    size_t count = game::legalMoves(&game, moves);

    std::string castle = rawToken;
    for (char &c : castle)
        if (c == '0')
            c = 'O';
    if (castle == "O-O" || castle == "O-O-O") {
        bool kingside = castle == "O-O";
        for (size_t i = 0; i < count; ++i)
            if (moves[i].isCastle() && (moves[i].to > moves[i].from) == kingside) {
                resolved = moves[i];
                return true;
            }
        error = "Illegal castling";
        return false;
    }

    // [Piece][from file][from rank][x]<to file><to rank>[=promotion]; '-' separates
    // long algebraic squares ("e2-e4") and is dropped.
    std::string text;
    uint8_t promotion = 0;
    for (size_t i = 0; i < rawToken.size(); ++i) {
        char c = rawToken[i];
        if (c == '-')
            continue;
        if (c == '=') {
            promotion = i + 2 == rawToken.size() ? pieceFromLetter(rawToken[i + 1]) : 0;
            if (promotion < 2 || promotion > 5) {
                error = "Invalid promotion";
                return false;
            }
            break;
        }
        text += c;
    }
    // Promotion without '=': "e8Q", or lowercase UCI style "e7e8q".
    if (!promotion && text.size() >= 3 &&
        std::isdigit(static_cast<unsigned char>(text[text.size() - 2]))) {
        uint8_t piece = pieceFromLetter(text.back());
        if (piece >= 2 && piece <= 5) {
            promotion = piece;
            text.pop_back();
        }
    }
    if (text.size() < 2) {
        error = "Unreadable move";
        return false;
    }
    int toFile = text[text.size() - 2] - 'a', toRank = text[text.size() - 1] - '1';
    if (toFile < 0 || toFile > 7 || toRank < 0 || toRank > 7) {
        error = "Unreadable move";
        return false;
    }
    std::string prefix = text.substr(0, text.size() - 2);
    uint8_t piece = recoveredCore::kPawn;
    if (!prefix.empty() && std::isupper(static_cast<unsigned char>(prefix[0]))) {
        piece = pieceFromLetter(prefix[0]);
        if (!piece) {
            error = "Unknown piece";
            return false;
        }
        prefix.erase(0, 1);
    }
    bool capture = !prefix.empty() && (prefix.back() == 'x' || prefix.back() == ':');
    if (capture)
        prefix.pop_back();
    int fromFile = -1, fromRank = -1;
    for (char c : prefix) {
        if (fromFile < 0 && fromRank < 0 && c >= 'a' && c <= 'h')
            fromFile = c - 'a';
        else if (fromRank < 0 && c >= '1' && c <= '8')
            fromRank = c - '1';
        else {
            error = "Unreadable move";
            return false;
        }
    }
    // Long algebraic notation names the source square; its piece decides the type.
    if (piece == recoveredCore::kPawn && fromFile >= 0 && fromRank >= 0) {
        uint8_t onSquare = game.position.board[fromRank * 16 + fromFile].piece;
        if (onSquare)
            piece = onSquare;
    }
    int to = toRank * 16 + toFile, matches = 0;
    for (size_t i = 0; i < count; ++i) {
        const game::BCMove &move = moves[i];
        if (move.movingPiece() != piece || move.to != to ||
            (capture && !move.captured && !move.isEnPassant()))
            continue;
        if ((fromFile >= 0 && (move.from & 7) != fromFile) ||
            (fromRank >= 0 && (move.from >> 4) != fromRank))
            continue;
        if (move.isPromotion() && move.piece != (promotion ? promotion : kQueen))
            continue;
        if (!move.isPromotion() && promotion)
            continue;
        resolved = move;
        ++matches;
    }
    if (matches == 1)
        return true;
    error = matches ? "Ambiguous move" : "Illegal move";
    return false;
}

PgnImport importPgn(const std::string &text) {
    PgnImport result;
    Tokens tokens;
    if (!tokenize(text, tokens, result.error))
        return result;
    if (tokens.tags.empty() && tokens.movetext.empty() && tokens.result.empty()) {
        result.error = "PGN contains no game";
        return result;
    }
    std::string variant = tagValue(tokens, "Variant");
    if (!variant.empty() && variant != "Standard" && variant != "From Position") {
        result.error = "Unsupported variant: " + variant;
        return result;
    }
    std::string fen = tagValue(tokens, "FEN");
    if (!fen.empty()) {
        if (!parseFen(fen, result.start, result.error))
            return result;
    } else {
        game::init(&result.start);
    }
    result.white = tagValue(tokens, "White");
    result.black = tagValue(tokens, "Black");
    result.result = tokens.result.empty() ? tagValue(tokens, "Result") : tokens.result;
    if (!isResult(result.result))
        result.result.clear();
    game::BCGame game = result.start;
    int ply = 0;
    for (const std::string &token : tokens.movetext) {
        game::BCMove move;
        std::string problem;
        int number = (ply + (result.start.position.side ? 1 : 0)) / 2 + 1;
        std::string label = std::to_string(number) +
                            ((ply + result.start.position.side) % 2 ? "... " : ". ") + token;
        if (!resolveMove(game, token, move, problem)) {
            result.error = problem + ": " + label;
            return result;
        }
        if (!game::apply(&game, move, nullptr)) {
            result.error = "Illegal move: " + label;
            return result;
        }
        result.moves.push_back(move);
        ++ply;
    }
    return result;
}
