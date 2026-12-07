#include "SearchMoves.h"
#include <assert.h>
#include <string.h>

struct Trace {
    game::BCMove moves[256];
    size_t count, stop;
};
/* Native test callback: record SEARCHSM emissions and simulate SEARCHLO cutoff. */
static int record(void *context, game::BCMove move) {
    Trace *trace = static_cast<Trace *>(context);
    assert(trace->count < 256);
    trace->moves[trace->count++] = move;
    return trace->stop && trace->count == trace->stop;
}
/* Native fixture: two kings with open board, preserving engine list rebuilding order. */
static game::BCGame emptyGame(void) {
    game::BCGame game = {};
    game.position.opponent = 1;
    recoveredCore::insertPiece(&game.position, 1, 0, 4);
    recoveredCore::insertPiece(&game.position, 1, 1, 0x74);
    recoveredCore::calculatePieceLists(&game.position);
    return game;
}
/* Native check: compare exact original eight-byte record fields. */
static void expect(game::BCMove move, unsigned to, unsigned from, unsigned special, unsigned piece,
                   unsigned captured) {
    assert(move.to == to && move.from == from && move.special == special && move.piece == piece &&
           move.captured == captured);
}
/* Native check runner: independent expected SEARCHSM order and transactional PERFORM. */
int main(void) {
    game::BCGame game = emptyGame();
    recoveredCore::insertPiece(&game.position, 3, 0, 0x33);
    recoveredCore::calculatePieceLists(&game.position);
    Trace trace = {};
    assert(!searchMoves::quietFrom(&game, 0x33, record, &trace));
    static const unsigned rook_destinations[] = {0x23, 0x13, 0x03, 0x43, 0x53, 0x63, 0x73,
                                                 0x32, 0x31, 0x30, 0x34, 0x35, 0x36, 0x37};
    assert(trace.count == sizeof rook_destinations / sizeof *rook_destinations);
    for (size_t i = 0; i < trace.count; ++i)
        expect(trace.moves[i], rook_destinations[i], 0x33, 0, 3, 0);
    trace = {};
    trace.stop = 3;
    assert(searchMoves::quietFrom(&game, 0x33, record, &trace) && trace.count == 3);

    game = emptyGame();
    recoveredCore::insertPiece(&game.position, 6, 0, 0x32);
    recoveredCore::insertPiece(&game.position, 6, 0, 0x34);
    recoveredCore::insertPiece(&game.position, 5, 0, 0x22);
    recoveredCore::insertPiece(&game.position, 3, 0, 0x03);
    recoveredCore::insertPiece(&game.position, 2, 1, 0x43);
    recoveredCore::calculatePieceLists(&game.position);
    trace = Trace{};
    assert(!searchMoves::capturesTo(&game, 0x43, record, &trace));
    assert(trace.count == 4);
    expect(trace.moves[0], 0x43, 0x32, 0, 6, 2);
    expect(trace.moves[1], 0x43, 0x34, 0, 6, 2);
    expect(trace.moves[2], 0x43, 0x22, 0, 5, 2);
    expect(trace.moves[3], 0x43, 0x03, 0, 3, 2);

    game = emptyGame();
    recoveredCore::insertPiece(&game.position, 6, 0, 0x63);
    recoveredCore::insertPiece(&game.position, 3, 1, 0x72);
    recoveredCore::calculatePieceLists(&game.position);
    trace = Trace{};
    assert(!searchMoves::capturesTo(&game, 0x72, record, &trace) && trace.count == 4);
    for (unsigned i = 0; i < 4; ++i)
        expect(trace.moves[i], 0x72, 0x63, 1, i + 2, 3);
    trace = {};
    trace.stop = 2;
    assert(searchMoves::quietFrom(&game, 0x63, record, &trace) && trace.count == 2);
    expect(trace.moves[0], 0x73, 0x63, 1, 2, 0);
    expect(trace.moves[1], 0x73, 0x63, 1, 3, 0);

    game = emptyGame();
    recoveredCore::insertPiece(&game.position, 3, 0, 0);
    recoveredCore::insertPiece(&game.position, 3, 0, 7);
    recoveredCore::calculatePieceLists(&game.position);
    assert(game::castlingRights(&game, 0) == 3);
    trace = Trace{};
    assert(!searchMoves::castles(&game, record, &trace) && trace.count == 2);
    expect(trace.moves[0], 6, 4, 1, 1, 0);
    expect(trace.moves[1], 2, 4, 1, 1, 0);
    game.history[game.historyCount++] = game::BCMove{7, 0x17, 0, 3, 0};
    assert(game::castlingRights(&game, 0) == 1);
    trace = Trace{};
    assert(!searchMoves::castles(&game, record, &trace) && trace.count == 1);
    expect(trace.moves[0], 2, 4, 1, 1, 0);

    game = emptyGame();
    recoveredCore::insertPiece(&game.position, 6, 0, 0x42);
    recoveredCore::insertPiece(&game.position, 6, 0, 0x44);
    recoveredCore::insertPiece(&game.position, 6, 1, 0x43);
    recoveredCore::calculatePieceLists(&game.position);
    game.history[game.historyCount++] = game::BCMove{0x43, 0x63, 0, 6, 0};
    trace = Trace{};
    assert(!searchMoves::enPassant(&game, record, &trace) && trace.count == 2);
    expect(trace.moves[0], 0x53, 0x42, 1, 6, 0);
    expect(trace.moves[1], 0x53, 0x44, 1, 6, 0);
    assert(game::killerMoveValid(&game, trace.moves[0]));
    assert(!game::killerMoveValid(&game, game::BCMove{0x52, 0x42, 1, 6, 0}));

    /* CHECK 0xc558 scans root history plus search slots; hypothetical PERFORM
     * must not run STOREMOV and discard an old rook/king destination. */
    game = emptyGame();
    recoveredCore::insertPiece(&game.position, 3, 0, 7);
    recoveredCore::calculatePieceLists(&game.position);
    game.position.side = 1;
    game.position.opponent = 0;
    game.historyCount = game::kHistoryCapacity;
    for (size_t i = 0; i < game.historyCount; ++i)
        game.history[i] = game::BCMove{0x22, 0x10, 0, 5, 0};
    game.history[0] = game::BCMove{7, 0x17, 0, 3, 0};
    assert(game::castlingRights(&game, 0) == 0);
    game::BCGame root_history_game = game;
    assert(game::searchApply(&game, game::BCMove{0x73, 0x74, 0, 1, 0}));
    assert(game.historyCount == game::kHistoryCapacity + 1);
    assert(game.history[0].to == 7 && game::castlingRights(&game, 0) == 0);
    trace = Trace{};
    assert(!searchMoves::castles(&game, record, &trace) && trace.count == 0);

    for (unsigned ply = 1; ply < 24; ++ply) {
        unsigned side = game.position.side;
        unsigned from = game.position.pieces[side][0].square;
        unsigned to = (from & 7) == 4 ? from - 1 : from + 1;
        assert(game::searchApply(
            &game, game::BCMove{static_cast<uint16_t>(to), static_cast<uint16_t>(from), 0, 1, 0}));
    }
    assert(game.historyCount == game::kSearchHistoryCapacity);
    assert(game.history[0].to == 7);
    game::BCGame full_search_game = game;
    assert(!game::searchApply(&game, game::BCMove{0x73, 0x74, 0, 1, 0}));
    assert(memcmp(&game, &full_search_game, sizeof game) == 0);
    assert(!game::commitSearchMove(&game, game::BCMove{0x73, 0x74, 0, 1, 0}));
    assert(!game::apply(&game, game::BCMove{0x73, 0x74, 0, 1, 0}, nullptr));
    assert(memcmp(&game, &full_search_game, sizeof game) == 0);
    game = root_history_game;
    assert(game::commitSearchMove(&game, game::BCMove{0x73, 0x74, 0, 1, 0}));
    assert(game.historyCount == game::kHistoryCapacity && game.history[0].to == 0x22);
    assert(game.history[game::kHistoryCapacity - 1].to == 0x73);
    game = root_history_game;
    assert(game::apply(&game, game::BCMove{0x73, 0x74, 0, 1, 0}, nullptr));
    assert(game.historyCount == game::kHistoryCapacity && game.history[0].to == 0x22);

    /* SEARCHSM does not inherit INITMOVG's 80-record truncation. */
    game = emptyGame();
    static const unsigned queen_squares[] = {0x11, 0x13, 0x15, 0x17, 0x51, 0x53, 0x55, 0x57};
    for (unsigned i = 0; i < 8; ++i)
        recoveredCore::insertPiece(&game.position, 2, 0, queen_squares[i]);
    recoveredCore::calculatePieceLists(&game.position);
    trace = Trace{};
    for (unsigned i = 0; i < 8; ++i)
        assert(!searchMoves::quietFrom(&game, queen_squares[i], record, &trace));
    assert(trace.count > game::kMoveCapacity);

    /* Pinned rook may be emitted, but direct search application must roll back. */
    game = emptyGame();
    game.position.board[0x74].piece = 0;
    recoveredCore::insertPiece(&game.position, 1, 1, 0x77);
    recoveredCore::insertPiece(&game.position, 3, 1, 0x74);
    recoveredCore::insertPiece(&game.position, 3, 0, 0x14);
    recoveredCore::calculatePieceLists(&game.position);
    game::BCGame before = game;
    assert(!game::searchApply(&game, game::BCMove{0x13, 0x14, 0, 3, 0}));
    assert(memcmp(&before, &game, sizeof game) == 0);
    int white_index = game.position.board[0x14].listIndex;
    int black_index = game.position.board[0x74].listIndex;
    assert(game::searchApply(&game, game::BCMove{0x74, 0x14, 0, 3, 3}));
    assert(game.position.board[0x74].listIndex == white_index);
    assert(game.position.pieces[1][black_index].piece == 0);
    assert(game.position.lastPiece[1] == before.position.lastPiece[1]);
    assert(game.position.side == 1 && game.historyCount == 1);

    /* Pawn promotion retains its former pawn slot; do not sort/rebuild lists. */
    game = emptyGame();
    recoveredCore::insertPiece(&game.position, 6, 0, 0x60);
    recoveredCore::insertPiece(&game.position, 6, 0, 0x16);
    recoveredCore::calculatePieceLists(&game.position);
    int pawn_index = game.position.board[0x60].listIndex;
    assert(game::searchApply(&game, game::BCMove{0x70, 0x60, 1, 2, 0}));
    assert(game.position.board[0x70].listIndex == pawn_index);
    assert(game.position.pieces[0][pawn_index].piece == 2);
    assert(game.position.lastNonpawn[0] == pawn_index);
    return 0;
}
