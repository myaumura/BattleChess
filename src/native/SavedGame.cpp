#include "native/SavedGame.h"
#include <utility>

/* Native file adapter for SAVEREQ (file offset 0x8d34). Preserve opaque
 * original bytes and change the active filename only after an atomic write. */
bool SavedGame::save(std::filesystem::path path, const recoveredCore::Position &position,
                     const saveGame::BCSaveSettings &settings) {
    saveGame::BCSaveFile candidate = preservedFile;
    if (!saveGame::encode(&candidate, &position, &settings) ||
        !saveGame::write(path.string().c_str(), &candidate))
        return false;
    adopt(std::move(path), candidate);
    return true;
}

void SavedGame::adopt(std::filesystem::path path, const saveGame::BCSaveFile &file) {
    currentPath = std::move(path);
    preservedFile = file;
}

void SavedGame::reset() {
    currentPath.clear();
    preservedFile = {};
}
