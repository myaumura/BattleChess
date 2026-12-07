#include "features/lichess/LichessState.h"
#include "features/lichess/LichessClient.h"

void LichessState::openGameStream() {
    game.ready = false;
    connection.openStream("game", "GET", "/api/board/game/stream/" + game.id);
}

void LichessState::closeGameStream() {
    game.ready = false;
    connection.closeStream("game");
}

bool LichessState::acceptMessage(const LichessMessage &message) {
    if (!connection.acceptMessage(message))
        return false;
    if (message.kind == LichessMessage::Kind::closed && message.tag == "game")
        game.ready = false;
    return true;
}
