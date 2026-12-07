#ifndef BC_GAME_STATE_H
#define BC_GAME_STATE_H

#include "entity/GameSession.h"
#include "SaveGame.h"
#include "TimeControl.h"
#include <cstdint>
#include <filesystem>
#include <optional>
#include <vector>

struct GameState {
    explicit GameState(bool smoke) : settings{0, 0, uint8_t(smoke ? 0 : 1), 0, 1, 0} {
    }

    GameSession session;
    saveGame::BCSaveFile saved{};
    saveGame::BCSaveSettings settings;
    timeControl::BCThinkingTime thinkingTime{0, 6};
    std::filesystem::path currentFile;

    std::optional<game::BCMove> hint;
    uint64_t hintStarted = 0;
    unsigned computerEnding = 0;

    bool autoAnswer = false, waitingForRemoteEnd = false;
    std::vector<game::BCMove> remotePromotion;
    uint8_t remotePromotionPiece = 0;
};

#endif
