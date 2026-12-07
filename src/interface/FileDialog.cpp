#include "interface/FileDialog.h"
#include "system/SDLHelpers.h"
#include <cstdint>

static Uint32 fileEvent;

/* Native SDL callback; no original entry point. Copy the picker result onto the
 * main event queue so a platform callback never mutates game state. */
static void SDLCALL fileSelected(void *operation, const char *const *files, int) {
    auto *result = new FileResult{static_cast<FileOperation>(reinterpret_cast<intptr_t>(operation)),
                                  {}, {}};
    if (!files)
        result->error = SDL_GetError();
    else if (files[0])
        result->path = files[0];
    SDL_Event event{};
    event.type = fileEvent;
    event.user.data1 = result;
    if (!SDL_PushEvent(&event))
        delete result;
}

Uint32 registerFileDialogEvent() {
    fileEvent = SDL_RegisterEvents(1);
    require(fileEvent != Uint32(-1), "File dialog event");
    return fileEvent;
}

/* Native OS picker; no original entry point. SDL retains the filters until completion. */
void showFileDialog(SDL_Window *window, FileOperation operation, const std::string &suggestedPath) {
    static const SDL_DialogFileFilter pgn{"PGN chess game", "pgn"};
    static const SDL_DialogFileFilter gif{"Animated GIF", "gif"};
    const SDL_DialogFileFilter *filter = nullptr;
    if (operation == FileOperation::importPgn || operation == FileOperation::exportPgn)
        filter = &pgn;
    else if (operation == FileOperation::exportGif)
        filter = &gif;
    void *userdata = reinterpret_cast<void *>(static_cast<intptr_t>(operation));
    const char *location = suggestedPath.empty() ? nullptr : suggestedPath.c_str();
    int filterCount = filter ? 1 : 0;
    if (operation == FileOperation::open || operation == FileOperation::importPgn)
        SDL_ShowOpenFileDialog(fileSelected, userdata, window, filter, filterCount, location, false);
    else
        SDL_ShowSaveFileDialog(fileSelected, userdata, window, filter, filterCount, location);
}
