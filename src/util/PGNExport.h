#ifndef BC_PGN_EXPORT_H
#define BC_PGN_EXPORT_H
#include "Game.h"
#include <string>
#include <vector>

/* Native PGN export; no original entry point. The original save format stores
 * only the current position, so the movetext comes from the session snapshots. */
class PGNExport {
  public:
    struct Tags {
        std::string event = "Battle Chess game";
        std::string site = "BattleChess";
        std::string date = "????.??.??";
        std::string white = "?";
        std::string black = "?";
        std::string result; // Explicit recorded outcome, if available.
    };

    /* past holds the game before each committed move, oldest first; current is the
     * game after the last move. Returns an empty string if a snapshot does not follow
     * from its predecessor by one legal move. */
    static std::string serialize(const std::vector<game::BCGame> &past, const game::BCGame &current,
                                 const Tags &tags);

    /* Recover one committed move from consecutive session snapshots. */
    static bool recoverMove(const game::BCGame &before, const game::BCGame &after,
                            game::BCMove &move);

    /* Standard Algebraic Notation for a legal move, including check suffixes. */
    static std::string sanMove(const game::BCGame &game, const game::BCMove &move);

    /* Forsyth-Edwards Notation for the position; the engine does not track clocks. */
    static std::string fenPosition(const game::BCGame &game);

  private:
    PGNExport() = delete;
};

#endif
