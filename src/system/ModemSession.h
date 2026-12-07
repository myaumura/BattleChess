// Native POSIX adapter for recovered Macintosh Battle Chess modem behavior.
// Manage serial I/O, acknowledgments, retries, dialing, and hang-up.

#ifndef BC_MODEM_SESSION_H
#define BC_MODEM_SESSION_H
#include "ModemProtocol.h"

namespace modemSession {
    struct BCModemSession {
        int fd;
        int receiveError;
        int ended;
        void (*message)(void *context, const char *text);
        void *context;
        int (*cancelled)(void *context);
        void *cancelContext;
    };
    /* Native device adapter. Caller owns returned descriptor and closes it. */
    int open(const char *path);
    void close(int fd);
    int available(const BCModemSession *session);
    int write(BCModemSession *session, const uint8_t *bytes, size_t size);
    /* READBLOC writes into a 256-byte caller buffer, including on failure.
     * Returns frame size, -1 timeout/protocol failure, -2 native I/O failure. */
    int readBlock(BCModemSession *session, uint8_t bytes[256]);
    /* SENDBLOC intentionally shares its send/receive buffer, including original
     * retry behavior. 0=ACK, -1=original failure alert, -2=native I/O failure. */
    int sendBlock(BCModemSession *session, uint8_t bytes[256]);
    int acknowledge(BCModemSession *session);
    int dial(BCModemSession *session, const char *number);
    int hangUp(BCModemSession *session);
} // namespace modemSession

#endif
