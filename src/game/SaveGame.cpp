// Native file adapter for the recovered Macintosh Battle Chess save format.
// Encode and decode the original 78-byte save format and handle native file I/O.

#include "SaveGame.h"
#include "SetupBoard.h"
#include "system/AtomicFile.h"
#ifdef __APPLE__
#include <sys/xattr.h>
#endif

namespace saveGame {
    /* SAVEREQ 0x8d34; DOLOAD 0x90ca and DOSAVE 0x91da transfer 0x4e
     * bytes at A5-0x14d8. No signature, history, or endian-sized fields added. */
    /* Original: SAVEREQ, file offset 0x8d34.
     * Purpose: Update known board/settings fields while preserving opaque save bytes. */
    int encode(BCSaveFile *file, const recoveredCore::Position *position, const BCSaveSettings *s) {
        if (!file || !s || setupBoard::validate(position) || s->whitePlayer > 3 ||
            s->blackPlayer > 3 || s->board2d > 1 || s->sound > 1)
            return 0;
        recoveredCore::fillSave(position, file->bytes + 40);
        file->bytes[74] = s->level;
        /* PUTSETTI explicitly clears flag20 before storing. */
        file->bytes[75] =
            s->blackPlayer | (s->whitePlayer << 2) | (s->board2d << 4) | (s->sound << 6);
        return 1;
    }

    /* Native helper (no direct original address).
     * Purpose: Validate and decode the DOLOAD (0x90ca), EXPANDSA (0x6d50), and GETSETTI (0x74b4)
     * fields. */
    int decode(recoveredCore::Position *position, BCSaveSettings *s, const uint8_t *bytes,
               size_t size) {
        if (!position || !s || !bytes || size != kFileSize)
            return 0;
        recoveredCore::Position candidate = {};
        recoveredCore::expandSaveBoard(&candidate, bytes + 40);
        if (setupBoard::validate(&candidate))
            return 0;
        recoveredCore::calculatePieceLists(&candidate);
        BCSaveSettings settings = {bytes[74],
                                   static_cast<uint8_t>((bytes[75] >> 2) & 3),
                                   static_cast<uint8_t>(bytes[75] & 3),
                                   static_cast<uint8_t>((bytes[75] >> 4) & 1),
                                   static_cast<uint8_t>((bytes[75] >> 6) & 1),
                                   static_cast<uint8_t>((bytes[75] >> 5) & 1)};
        *position = candidate;
        *s = settings;
        return 1;
    }

    /* Native helper (no direct original address).
     * Purpose: Read exactly one original 78-byte save and commit only validated output. */
    int read(const std::filesystem::path &path, BCSaveFile *file, recoveredCore::Position *position,
             BCSaveSettings *s) {
        if (path.empty() || !file)
            return 0;
#ifdef _WIN32
        FILE *input = _wfopen(path.c_str(), L"rb");
#else
        FILE *input = fopen(path.c_str(), "rb");
#endif
        if (!input)
            return 0;
        BCSaveFile candidate;
        size_t n = fread(candidate.bytes, 1, sizeof candidate.bytes, input);
        int extra = fgetc(input), failed = ferror(input);
        int closed = fclose(input);
        if (n != sizeof candidate.bytes || extra != EOF || failed || closed ||
            !decode(position, s, candidate.bytes, n))
            return 0;
        *file = candidate;
        return 1;
    }

    /* Native helper (no direct original address).
     * Purpose: Write a temporary data fork and rename after successful close to preserve existing
     * saves. On macOS retain DOSAVE's 'Game'/'IPBC' identity (0x929c..0x92a8),
     * required by DOLOAD's file-type filter at 0x9100. */
    int write(const std::filesystem::path &path, const BCSaveFile *file) {
        if (!file)
            return 0;
        AtomicFile replacement;
        FILE *output = replacement.open(path);
        if (!output)
            return 0;
#ifdef __APPLE__
        const uint8_t finderInfo[32] = {'G', 'a', 'm', 'e', 'I', 'P', 'B', 'C'};
        if (fsetxattr(fileno(output), "com.apple.FinderInfo", finderInfo, sizeof finderInfo, 0, 0))
            return 0;
#endif
        return fwrite(file->bytes, 1, sizeof file->bytes, output) == sizeof file->bytes &&
               replacement.commit();
    }

} // namespace saveGame
