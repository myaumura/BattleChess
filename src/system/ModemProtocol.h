// Recovered from Macintosh Battle Chess (1991).
// Encode and validate original serial frames and their checksums.

#ifndef BC_MODEM_PROTOCOL_H
#define BC_MODEM_PROTOCOL_H
#include <stddef.h>
#include <stdint.h>

namespace modemProtocol {
    constexpr int kFrameCapacity = 39;
    /* Output is type,length,payload,checksum-even,checksum-odd. Returns 0 on bad input. */
    size_t encode(uint8_t out[kFrameCapacity], uint8_t type, const uint8_t *payload,
                  size_t payloadSize);
    /* Complete binary frame only; text and serial retry policy belong to the host. */
    int frameValid(const uint8_t *frame, size_t size);
} // namespace modemProtocol

#endif
