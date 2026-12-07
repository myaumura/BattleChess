#ifndef BC_FILE_DIALOG_H
#define BC_FILE_DIALOG_H

#include <SDL3/SDL.h>
#include <string>

enum class FileOperation : int {
    open = 1,
    save,
    exportPgn,
    importPgn,
    exportGif,
};

struct FileResult {
    FileOperation operation;
    std::string path;
    std::string error;
};

Uint32 registerFileDialogEvent();
void showFileDialog(SDL_Window *, FileOperation, const std::string &suggestedPath);

#endif
