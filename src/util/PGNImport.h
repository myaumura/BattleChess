#ifndef BC_PGN_IMPORT_H
#define BC_PGN_IMPORT_H
#include "Game.h"
#include <string>
#include <vector>

/* Native PGN import; no original entry point. Reads the first game of a PGN text:
 * the optional SetUp/FEN start position and the main line. Comments, variations,
 * annotation glyphs and move numbers are skipped. */
struct PgnImport {
    game::BCGame start{};
    std::vector<game::BCMove> moves; // Legal moves, in order, starting from start.
    std::string white, black, result;
    std::string error; // Empty on success.
};

bool parseFen(const std::string &fen, game::BCGame &game, std::string &error);
PgnImport importPgn(const std::string &text);

#endif
