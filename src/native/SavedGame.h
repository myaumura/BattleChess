#ifndef BC_SAVED_GAME_H
#define BC_SAVED_GAME_H

#include "SaveGame.h"
#include <filesystem>

class SavedGame {
  public:
    const std::filesystem::path &path() const {
        return currentPath;
    }

    bool save(std::filesystem::path path, const recoveredCore::Position &position,
              const saveGame::BCSaveSettings &settings);
    void adopt(std::filesystem::path path, const saveGame::BCSaveFile &file);
    void reset();

  private:
    std::filesystem::path currentPath;
    saveGame::BCSaveFile preservedFile{};
};

#endif
