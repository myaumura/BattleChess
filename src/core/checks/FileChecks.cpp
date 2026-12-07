#include "core/ApplicationInternal.h"
#include <cassert>
#include <fstream>
#include <iterator>
#include <stdexcept>
#include <utility>

class Application::FileChecks {
  public:
    explicit FileChecks(Application &app) : app(app) {}
    void checkPgnAndGif(const fs::path &directory);
    void checkSavedGames(const fs::path &temporary);

  private:
    Application &app;
    struct GifExport {
        std::string bytes;
        SDL_Texture *target;
    };

    void checkFinishedPgnImport(const fs::path &directory);
    void checkPgnReplacement(const fs::path &directory);
    GifExport checkWhiteGifExport(const fs::path &directory);
    void checkGifSidePrompt();
    void checkGifPerspectiveDefault();
    void checkGifPromptCancellation();
    void checkBlackGifExport(const fs::path &directory, const GifExport &whiteGif);
    void checkImportedHistory();
    void checkInvalidPgn(const fs::path &directory);
    void checkNewGameConfirmation();
    static void writeText(const fs::path &path, const char *text);
    static std::string readBytes(const fs::path &path);
};

void Application::FileChecks::checkPgnAndGif(const fs::path &directory) {
    checkFinishedPgnImport(directory);
    checkPgnReplacement(directory);
    const auto whiteGif = checkWhiteGifExport(directory);
    checkGifSidePrompt();
    checkBlackGifExport(directory, whiteGif);
    checkImportedHistory();
    checkInvalidPgn(directory);
}

void Application::FileChecks::checkSavedGames(const fs::path &temporary) {
    app.gameState.session.click(52);
    app.gameState.session.click(36);
    app.syncAnimation();
    app.animation.finishImmediately();
    const auto newSave = temporary / fs::u8path(u8"saved game \u68cb");
    app.receiveFileResult({FileOperation::save, newSave.u8string(), {}});
    assert(!app.ui.alertId && fs::file_size(app.savedGame.path()) == 78);
    auto path = app.savedGame.path();
    require(bool(std::fstream(path, std::ios::in | std::ios::out | std::ios::binary).put('X')),
            "Set an opaque byte in the saved game");
    checkNewGameConfirmation();
    assert(app.savedGame.path().empty());
    app.receiveFileResult({FileOperation::open, path.u8string(), {}});
    assert(!app.ui.alertId && app.gameState.session.game.position.board[0x34].piece == 6 &&
           app.gameState.session.past.empty());
    app.receiveFileResult({FileOperation::save, (path / "unwritable").u8string(), {}});
    assert(app.ui.alertId == 406 && app.savedGame.path() == path);
    app.dismissAlert(1);
    app.saveGame(path);
    assert(!app.ui.alertId && std::ifstream(path, std::ios::binary).get() == 'X');
    auto before = app.gameState.session.game.position;
    app.receiveFileResult({FileOperation::open, (temporary / "missing").u8string(), {}});
    assert(app.ui.alertId == 406 && app.savedGame.path() == path &&
           app.gameState.session.game.position.board[0x34].piece == before.board[0x34].piece);
    app.dismissAlert(1);
}

void Application::FileChecks::checkFinishedPgnImport(const fs::path &directory) {
    // A finished game loads at its final position without the resetting ending alert.
    writeText(directory / "mate.pgn",
              "[White \"Smoke\"]\n1. e4 e5 2. Bc4 Nc6 3. Qh5 Nf6 4. Qxf7# 1-0\n");
    app.receiveFileResult({FileOperation::importPgn, (directory / "mate.pgn").u8string(), {}});
    if (app.ui.alertId || app.gameState.session.past.size() != 7 ||
        !app.gameState.session.endingAnnounced ||
        app.gameState.session.game.position.board[0x65].piece != 2 ||
        app.gameState.session.computerRequested)
        throw std::runtime_error("PGN import did not load the game");
    app.finishTurn();
    if (app.ui.alertId)
        throw std::runtime_error("Imported finished game raised an ending alert");
}

void Application::FileChecks::checkPgnReplacement(const fs::path &directory) {
    const auto pgnPath = directory / fs::u8path(u8"game \u68cb.pgn");
    auto otherFile = pgnPath;
    otherFile += ".tmp";
    writeText(pgnPath, "old PGN");
    writeText(otherFile, "keep");
    app.receiveFileResult({FileOperation::exportPgn, pgnPath.u8string(), {}});
    if (app.ui.alertId || std::ifstream(pgnPath).get() != '[' ||
        std::ifstream(otherFile).get() != 'k')
        throw std::runtime_error("PGN replacement clobbered an unrelated temporary file");
}

Application::FileChecks::GifExport
Application::FileChecks::checkWhiteGifExport(const fs::path &directory) {
    // Export the 3D view from a flat live board, including capture and mate.
    fs::path gifPath = directory / "mate.gif";
    writeText(gifPath, "old GIF");
    bool savedFlat = app.ui.flat, savedFast = app.animation.fast;
    app.ui.flat = true;
    app.animation.begin(
        app.gameState.session.past.back().position,
        app.gameState.session.game.history[app.gameState.session.game.historyCount - 1],
        app.ui.flat);
    app.animation.finishImmediately();
    SDL_Texture *previousTarget = SDL_GetRenderTarget(app.rendererPtr);
    game::BCGame before = app.gameState.session.past[1];
    app.gameState.session.past[1] = app.gameState.session.past.front();
    if (app.exportGifFile(gifPath) || !app.ui.alertId || std::ifstream(gifPath).peek() != 'o')
        throw std::runtime_error("Failed GIF export overwrote the destination");
    app.dismissAlert(1);
    app.gameState.session.past[1] = before;
    if (app.exportGifFile(directory / "mate") < 40 || app.ui.alertId)
        throw std::runtime_error("GIF export failed");
    if (app.gifProgressFrames < 3)
        throw std::runtime_error("GIF export showed no progress");
    std::string single = readBytes(gifPath);
    if (single.compare(0, 6, "GIF89a") != 0)
        throw std::runtime_error("GIF export wrote too little");
    if (!app.animation.displays(app.gameState.session.game.position, app.ui.flat) ||
        app.animation.busy() || app.animation.fast != savedFast ||
        SDL_GetRenderTarget(app.rendererPtr) != previousTarget ||
        app.gameState.session.past.size() != 7)
        throw std::runtime_error("GIF export changed live state");
    app.setBothBoards(true);
    const fs::path dualPath = directory / "mate-both.gif";
    if (!app.exportGifFile(dualPath) || app.ui.alertId || readBytes(dualPath) != single)
        throw std::runtime_error("GIF export differs between views");
    app.setBothBoards(false);
    app.ui.flat = savedFlat;
    return {std::move(single), previousTarget};
}

void Application::FileChecks::checkGifSidePrompt() {
    // Export GIF first asks for a side, defaulting to the side the board is viewed from.
    // Cancel (click or Escape) leaves no file dialog behind; a side is kept for the export.
    const bool savedFlat = app.ui.flat;
    const bool savedRotate = app.ui.rotateFlat, savedAuto = app.ui.autoRotate,
               savedRotate3D = app.ui.rotate3D;
    app.ui.autoRotate = false;
    app.ui.rotateFlat = true;
    app.ui.rotate3D = false;
    app.ui.flat = false;
    checkGifPerspectiveDefault();
    checkGifPromptCancellation();
    app.ui.rotateFlat = savedRotate;
    app.ui.autoRotate = savedAuto;
    app.ui.rotate3D = savedRotate3D;
    app.ui.flat = savedFlat;
}

void Application::FileChecks::checkGifPerspectiveDefault() {
    for (bool dual : {false, true}) {
        app.setBothBoards(dual);
        app.performMenuAction(kActionsMenu, kExportGifItem);
        if (app.ui.alertId != kGifSideAlert || app.gifPromptDefaultBlack)
            throw std::runtime_error("GIF default should follow the visible 3D board");
        app.gifSidePromptKey(SDLK_ESCAPE);
    }
    app.ui.rotate3D = true;
    app.performMenuAction(kActionsMenu, kExportGifItem);
    if (app.ui.alertId != kGifSideAlert || !app.gifPromptDefaultBlack)
        throw std::runtime_error("GIF default should follow the rotated 3D board");
    app.gifSidePromptKey(SDLK_ESCAPE);
    app.setBothBoards(false);
}

void Application::FileChecks::checkGifPromptCancellation() {
    app.ui.flat = true;
    app.ui.rotate3D = false;
    app.performMenuAction(kActionsMenu, kExportGifItem);
    if (app.ui.alertId != kGifSideAlert || !app.gifPromptDefaultBlack || app.ui.fileWaiting)
        throw std::runtime_error("GIF side prompt did not open from Black's view");
    if (!app.options.screenshotPath.empty()) {
        app.render();
        Surface image(SDL_RenderReadPixels(app.rendererPtr, nullptr), SDL_DestroySurface);
        require(bool(image), "GIF side prompt screenshot");
        auto shot = app.options.screenshotPath.parent_path() / "gif-side-prompt.png";
        require(SDL_SavePNG(image.get(), shot.u8string().c_str()), "GIF side prompt save");
    }
    app.handlePointerPress(0, 30); // Outside the buttons: nothing happens.
    app.handlePointerRelease(0, 30);
    if (app.ui.alertId != kGifSideAlert)
        throw std::runtime_error("GIF side prompt closed on a stray click");
    {
        // Cancel is the leftmost of the three buttons (see sidePromptButton).
        const int boxX = (app.boardLayout.viewWidth() - 300) / 2, boxY = 20 + (320 - 92) / 2;
        const int cancelX = boxX + 300 - 14 - 3 * 64 - 2 * 12 + 10, cancelY = boxY + 92 - 12 - 10;
        app.handlePointerPress(cancelX, cancelY);
        app.handlePointerRelease(cancelX, cancelY);
    }
    if (app.ui.alertId || app.ui.fileWaiting)
        throw std::runtime_error("GIF side prompt Cancel failed");
    app.ui.rotateFlat = false;
    app.performMenuAction(kActionsMenu, kExportGifItem);
    if (app.ui.alertId != kGifSideAlert || app.gifPromptDefaultBlack)
        throw std::runtime_error("GIF side prompt did not default to White");
    SDL_Event escape{};
    escape.type = SDL_EVENT_KEY_DOWN;
    escape.key.key = SDLK_ESCAPE;
    app.handleEvent(escape);
    if (app.ui.alertId || app.ui.fileWaiting)
        throw std::runtime_error("GIF side prompt Escape failed");
}

void Application::FileChecks::checkBlackGifExport(const fs::path &directory,
                                                  const GifExport &whiteGif) {
    // From Black's side the export is a different, valid recording of the same game, and
    // the live state is again untouched.
    app.gifFromBlack = true;
    fs::path blackPath = app.options.screenshotPath.empty()
                             ? directory / "mate-black.gif"
                             : app.options.screenshotPath.parent_path() / "smoke-export-black.gif";
    const auto randomBefore = app.animation.sharedRandomState();
    const bool mirrorBefore = app.animation.mirror3D;
    const int blackFrames = app.exportGifFile(blackPath);
    app.gifFromBlack = false;
    std::string black = readBytes(blackPath);
    if (blackFrames < 40 || app.ui.alertId || black.compare(0, 6, "GIF89a") != 0 ||
        black == whiteGif.bytes)
        throw std::runtime_error("GIF export from Black's side failed");
    if (app.animation.sharedRandomState() != randomBefore || app.animation.busy() ||
        app.animation.mirror3D != mirrorBefore ||
        SDL_GetRenderTarget(app.rendererPtr) != whiteGif.target ||
        app.gameState.session.past.size() != 7)
        throw std::runtime_error("Black GIF export changed live state");
}

void Application::FileChecks::checkImportedHistory() {
    // The imported moves are ordinary history: Take Back reopens the game.
    app.performMenuAction(1, 1);
    if (app.gameState.session.past.size() != 6 || app.gameState.session.endingAnnounced)
        throw std::runtime_error("Take Back after PGN import failed");
    app.performMenuAction(1, 2);
    app.finishTurn();
    if (app.ui.alertId || app.animation.busy() || app.gameState.session.past.size() != 7 ||
        !app.gameState.session.endingAnnounced)
        throw std::runtime_error("Replay did not restore the imported ending");
}

void Application::FileChecks::checkInvalidPgn(const fs::path &directory) {
    // A bad file reports the move and leaves the current game alone.
    writeText(directory / "bad.pgn", "1. e4 e5 2. Ke3 *\n");
    app.receiveFileResult({FileOperation::importPgn, (directory / "bad.pgn").u8string(), {}});
    if (!app.ui.alertId || app.ui.message != "Unable to import PGN. Illegal move: 2. Ke3" ||
        app.gameState.session.past.size() != 7)
        throw std::runtime_error("Invalid PGN was not rejected");
    app.dismissAlert(1);
}

void Application::FileChecks::checkNewGameConfirmation() {
    app.performMenuAction(0, 0);
    assert(app.ui.alertId == 402);
    // Native regression for ModalDialog/TrackControl: Down must not commit.
    app.handlePointerPress(158, 174);
    assert(app.ui.alertId == 402 && app.gameState.session.game.position.board[0x34].piece == 6);
    app.handlePointerRelease(0, 0); // Releasing outside cancels the press, not the dialog.
    assert(app.ui.alertId == 402 && app.gameState.session.game.position.board[0x34].piece == 6);
    app.handlePointerPress(158, 174);
    app.handlePointerRelease(311, 174); // Dragging OK onto Cancel cannot activate Cancel.
    assert(app.ui.alertId == 402 && app.gameState.session.game.position.board[0x34].piece == 6);
    app.handlePointerPress(311, 174);
    app.menuBar.track(0, 0, app.boardLayout.viewWidth());
    app.handlePointerRelease(311, 174); // Leave and re-enter the captured button.
    assert(!app.ui.alertId && app.gameState.session.game.position.board[0x34].piece == 6);
    app.performMenuAction(0, 0);
    app.dismissAlert(2);
    assert(app.gameState.session.game.position.board[0x34].piece == 6);
    app.performMenuAction(0, 0);
    app.dismissAlert(1);
    assert(app.gameState.session.game.position.board[0x14].piece == 6);
}

void Application::FileChecks::writeText(const fs::path &path, const char *text) {
    std::ofstream out(path, std::ios::binary);
    require(bool(out << text), "Write import fixture");
}

std::string Application::FileChecks::readBytes(const fs::path &path) {
    std::ifstream in(path, std::ios::binary);
    return std::string(std::istreambuf_iterator<char>{in}, std::istreambuf_iterator<char>{});
}

void Application::checkPgnImportAndGifExport(const fs::path &directory) {
    FileChecks(*this).checkPgnAndGif(directory);
}

void Application::checkSavedGameDialogs(const fs::path &temporary) {
    FileChecks(*this).checkSavedGames(temporary);
}
