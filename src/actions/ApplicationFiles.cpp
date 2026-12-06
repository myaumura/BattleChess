#include "core/ApplicationInternal.h"
#include "util/PGNExport.h"
#include "util/PGNImport.h"
#include "Adjudication.h"
#include <ctime>
#include <fstream>
#include <iterator>
#include <utility>

/* Native file adapter for SAVEREQ (file offset 0x8d34). Preserve opaque
 * original bytes and change the active filename only after an atomic write. */
void Application::saveGame(const fs::path &path) {
    saveGame::BCSaveFile candidate = gameState.saved;
    gameState.settings.board2d = ui.bothBoards ? ui.flatBeforeBoth : ui.flat;
    gameState.settings.sound = animation.soundEnabled;
    if (!saveGame::encode(&candidate, &gameState.session.game.position, &gameState.settings) ||
        !saveGame::write(path.string().c_str(), &candidate)) {
        showAlert("Unable to save game.");
        return;
    }
    gameState.saved = candidate;
    gameState.currentFile = path;
}

/* Native event adapter for READLOAD (file offset 0x8c9e). Commit a
 * decoded file only after validation; do not silently replace unsupported player modes. */
void Application::receiveFileResult(const FileResult &result) {
    ui.fileWaiting = false;
    if (!result.error.empty()) {
        showAlert(result.error);
        return;
    }
    if (result.path.empty())
        return;
    switch (result.operation) {
    case FileOperation::save:
        saveGame(result.path);
        return;
    case FileOperation::exportPgn:
        exportPgnFile(result.path);
        return;
    case FileOperation::importPgn:
        importPgnFile(result.path);
        return;
    case FileOperation::exportGif:
        exportGifFile(result.path);
        return;
    case FileOperation::open:
        break;
    }
    saveGame::BCSaveFile candidate{};
    recoveredCore::Position position{};
    saveGame::BCSaveSettings loaded{};
    if (!saveGame::read(result.path.c_str(), &candidate, &position, &loaded)) {
        showAlert("Unable to open game.");
        return;
    }
    // Preserve unsupported mode data by refusing the load, rather than changing the game
    // silently.
    if (loaded.whitePlayer > 2 || loaded.blackPlayer > 2) {
        showAlert("Unsupported player control in saved game.");
        return;
    }
    if (loaded.level > 10) {
        showAlert("Unsupported level in saved game.");
        return;
    }
    computer.cancel();
    gameState.hint.reset();
    gameState.computerEnding = 0;
    animation.cancel();
    gameState.session = GameSession();
    // LOADREQ expands the board before GETSETTI replaces player controls.
    gameState.session.computerRequested = playerForSide(gameState.settings, position.side) == 1;
    gameState.session.bookEligible = false;
    setupBoard::commit(&gameState.session.game, &position);
    gameState.saved = candidate;
    sendBoard();
    gameState.settings = loaded;
    if (ui.bothBoards)
        ui.flatBeforeBoth = loaded.board2d;
    else
        ui.flat = loaded.board2d;
    animation.soundEnabled = loaded.sound;
    gameState.currentFile = result.path;
    // GETSETTI (0x74b4) invokes SETLEVEL. Custom minutes are not stored in
    // the 78-byte file, so loading level 10 opens SETTIME again.
    if (loaded.level == 10)
        openTimeDialog();
    else
        timeControl::selectLevel(&gameState.thinkingTime, loaded.level);
}

/* Native PGN import; no original entry point. Load the main line as committed moves
 * so Take Back and Replay can browse it; the board shows the final position. */
void Application::importPgnFile(const fs::path &path) {
    std::ifstream in(path, std::ios::binary);
    PgnImport imported;
    try {
        if (!in)
            throw std::ios_base::failure("Open PGN");
        std::string text(std::istreambuf_iterator<char>{in}, std::istreambuf_iterator<char>{});
        imported = importPgn(text);
    } catch (const std::ios_base::failure &) {
        showAlert("Unable to open PGN.");
        return;
    }
    if (!imported.error.empty()) {
        showAlert("Unable to import PGN. " + imported.error);
        return;
    }
    GameSession loaded;
    loaded.game = imported.start;
    loaded.past.reserve(imported.moves.size());
    for (const game::BCMove &move : imported.moves) {
        if (!loaded.apply(move, false)) {
            showAlert("Unable to import PGN.");
            return;
        }
    }
    loaded.bookEligible = false;
    // A finished game stays on screen: no ending alert, whose OK would reset the board.
    auto outcome = adjudication::adjudicate(loaded.game);
    if (imported.result != "*")
        loaded.recordedResult = imported.result;
    if (!loaded.recordedResult.empty() || outcome == adjudication::Outcome::checkmate ||
        outcome == adjudication::Outcome::stalemate) {
        loaded.importedEnding = loaded.past.size();
        loaded.endingAnnounced = true;
    }
    loaded.computerRequested = !loaded.endingAnnounced &&
                               playerForSide(gameState.settings, loaded.game.position.side) == 1;
    resetGame();
    gameState.session = std::move(loaded);
    sendBoard();
}

/* Native PGN export; no original entry point. The 78-byte save holds only the
 * position, so the moves come from this session's undo snapshots. */
void Application::exportPgnFile(fs::path path) {
    if (path.extension().empty())
        path += ".pgn";
    static const char *const players[] = {"Human", "Mac", "Modem"};
    PGNExport::Tags tags;
    if (std::time_t now = std::time(nullptr); auto *local = std::localtime(&now)) {
        char date[16];
        std::strftime(date, sizeof date, "%Y.%m.%d", local);
        tags.date = date;
    }
    tags.white = gameState.settings.whitePlayer < 3 ? players[gameState.settings.whitePlayer] : "?";
    tags.black = gameState.settings.blackPlayer < 3 ? players[gameState.settings.blackPlayer] : "?";
    if (gameState.session.future.empty())
        tags.result = gameState.session.recordedResult;
    std::string pgn = PGNExport::serialize(gameState.session.past, gameState.session.game, tags);
    fs::path temporary = path;
    temporary += ".tmp";
    std::ofstream out(temporary, std::ios::binary | std::ios::trunc);
    bool written = !pgn.empty() && out && (out << pgn) && (out.close(), !out.fail());
    std::error_code error;
    if (!written || (fs::rename(temporary, path, error), error)) {
        fs::remove(temporary, error);
        showAlert("Unable to export PGN.");
    }
}
