#ifndef BC_SAVE_GAME_H
#define BC_SAVE_GAME_H
#include "recovered_core.h"

namespace saveGame {
    enum { BC_SAVE_FILE_SIZE = 78 };
    struct BCSaveFile {
        uint8_t bytes[BC_SAVE_FILE_SIZE];
    };
    struct BCSaveSettings {
        uint8_t level, whitePlayer, blackPlayer, board2d, sound, flag20;
    };
    /* Encode updates known fields and preserves opaque bytes. Zero-init new files. */
    int encode(BCSaveFile *, const Position *, const BCSaveSettings *);
    int decode(Position *, BCSaveSettings *, const uint8_t *, size_t);
    int read(const char *, BCSaveFile *, Position *, BCSaveSettings *);
    int write(const char *, const BCSaveFile *);
} // namespace saveGame

#endif
