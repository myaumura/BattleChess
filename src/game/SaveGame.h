// Native file adapter for the recovered Macintosh Battle Chess save format.
// Encode and decode the original 78-byte save format and handle native file I/O.

#ifndef BC_SAVE_GAME_H
#define BC_SAVE_GAME_H
#include "RecoveredCore.h"

namespace saveGame {
    constexpr int kFileSize = 78;
    struct BCSaveFile {
        uint8_t bytes[kFileSize];
    };
    struct BCSaveSettings {
        uint8_t level, whitePlayer, blackPlayer, board2d, sound, flag20;
    };
    /* Encode updates known fields and preserves opaque bytes. Zero-init new files. */
    int encode(BCSaveFile *, const recoveredCore::Position *, const BCSaveSettings *);
    int decode(recoveredCore::Position *, BCSaveSettings *, const uint8_t *, size_t);
    int read(const char *, BCSaveFile *, recoveredCore::Position *, BCSaveSettings *);
    int write(const char *, const BCSaveFile *);
} // namespace saveGame

#endif
