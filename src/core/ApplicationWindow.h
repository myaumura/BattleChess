#ifndef BC_APPLICATION_WINDOW_H
#define BC_APPLICATION_WINDOW_H

#include "interface/FileDialog.h"
#include "system/SDLHelpers.h"
#include <exception>
#include <functional>

class ApplicationWindow {
  public:
    ApplicationWindow(bool hidden, const char *basePath);
    ~ApplicationWindow();

    SDL_Renderer *renderer() const { return sdlRenderer.get(); }
    SDL_WindowID id() const { return SDL_GetWindowID(sdlWindow.get()); }
    bool resize(int width, int height) { return SDL_SetWindowSize(sdlWindow.get(), width, height); }
    bool sync() { return SDL_SyncWindow(sdlWindow.get()); }
    bool fullscreen() const;
    bool setFullscreen(bool on);
    bool usableDisplayBounds(SDL_Rect &bounds) const;
    void useApplicationCanvas();

    bool startTextInput() { return SDL_StartTextInput(sdlWindow.get()); }
    bool stopTextInput() { return SDL_StopTextInput(sdlWindow.get()); }
    void showFileDialog(FileOperation operation, const std::string &suggestedPath);

    void watchLiveResize(std::function<void()> redraw);
    void stopWatchingLiveResize();
    void rethrowLiveResizeError() const;

  private:
    static bool SDLCALL redrawOnLiveResize(void *userdata, SDL_Event *event);

    Handle<SDL_Window, SDL_DestroyWindow> sdlWindow{nullptr, SDL_DestroyWindow};
    Handle<SDL_Renderer, SDL_DestroyRenderer> sdlRenderer{nullptr, SDL_DestroyRenderer};
    std::function<void()> redraw;
    std::exception_ptr resizeDrawError;
};

#endif
