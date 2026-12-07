// Recovered from Macintosh Battle Chess (1991).
// Encode and validate original serial frames and their checksums.

#include "ModemProtocol.h"
#include <string.h>

namespace modemProtocol {
    namespace {
        /* SENDBLOC 0x10ee2..0x10f38: alternating additive byte checksums; native buffers. */
        void checksum(const uint8_t *bytes, size_t size, uint8_t result[2]) {
            result[0] = 0x20;
            result[1] = 0x30;
            for (size_t i = 0; i < size; ++i)
                result[i & 1] = (uint8_t)(result[i & 1] + bytes[i]);
        }
    } // namespace

    /* SENDBLOC 0x10ede: original wire format, with native capacity/input guards. */
    size_t encode(uint8_t out[kFrameCapacity], uint8_t type, const uint8_t *payload,
                  size_t payloadSize) {
        if (!out || (type & 0xf0) != 0xa0 || payloadSize > kFrameCapacity - 4 ||
            (payloadSize && !payload))
            return 0;
        /* Permit an in-place payload while installing its two-byte header. */
        if (payloadSize)
            memmove(out + 2, payload, payloadSize);
        out[0] = type;
        out[1] = (uint8_t)(payloadSize + 4);
        checksum(out, payloadSize + 2, out + payloadSize + 2);
        return payloadSize + 4;
    }

    /* READBLOC 0x11018..0x11104: binary header/checksum validation; native bounds
     * reject lengths below 4 instead of reproducing the original underflow. */
    int frameValid(const uint8_t *frame, size_t size) {
        uint8_t expected[2];
        if (!frame || size < 4 || size > kFrameCapacity || (frame[0] & 0xf0) != 0xa0 ||
            (frame[1] & 0x7f) != size)
            return 0;
        checksum(frame, size - 2, expected);
        return frame[size - 2] == expected[0] && frame[size - 1] == expected[1];
    }

} // namespace modemProtocol
