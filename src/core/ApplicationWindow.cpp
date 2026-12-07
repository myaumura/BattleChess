#include "core/ApplicationWindow.h"
#include "original.hpp"
#include <utility>

ApplicationWindow::ApplicationWindow(bool hidden, const char *basePath) {
    // WIND400 (GetNewWindow at file0xffa8) defines the visible board port.
    // The native menu bar remains a separate twenty-pixel SDL adapter above it.
    const int logicalWidth = original_content_width;
    const int logicalHeight = 20 + original_content_height;
    sdlWindow.reset(SDL_CreateWindow("Battle Chess", 2 * logicalWidth, 2 * logicalHeight,
                                    SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY |
                                        (hidden ? SDL_WINDOW_HIDDEN : 0)));
    require(bool(sdlWindow), "Window");
    // Native window metadata; no original address. Use the project's original knight artwork.
    if (basePath) {
        const auto iconPath = fs::u8path(basePath) / "battlechess-icon.png";
        Surface icon(SDL_LoadPNG(iconPath.u8string().c_str()), SDL_DestroySurface);
        if (icon)
            SDL_SetWindowIcon(sdlWindow.get(), icon.get());
    }
    sdlRenderer.reset(SDL_CreateRenderer(sdlWindow.get(), nullptr));
    require(bool(sdlRenderer), "Renderer");
    require(SDL_SetRenderLogicalPresentation(renderer(), logicalWidth, logicalHeight,
                                             SDL_LOGICAL_PRESENTATION_LETTERBOX),
            "Logical coordinates");
}

ApplicationWindow::~ApplicationWindow() {
    stopWatchingLiveResize();
}

bool ApplicationWindow::fullscreen() const {
    return SDL_GetWindowFlags(sdlWindow.get()) & SDL_WINDOW_FULLSCREEN;
}

/* Native window adapter; no original entry point. Toggle borderless desktop full screen. */
bool ApplicationWindow::setFullscreen(bool on) {
    if (!SDL_SetWindowFullscreen(sdlWindow.get(), on))
        return false;
    sync();
    return true;
}

bool ApplicationWindow::usableDisplayBounds(SDL_Rect &bounds) const {
    const SDL_DisplayID display = SDL_GetDisplayForWindow(sdlWindow.get());
    return display && SDL_GetDisplayUsableBounds(display, &bounds);
}

void ApplicationWindow::useApplicationCanvas() {
    require(SDL_SetRenderLogicalPresentation(renderer(), 0, 0, SDL_LOGICAL_PRESENTATION_DISABLED),
            "Use application canvas");
}

void ApplicationWindow::showFileDialog(FileOperation operation, const std::string &suggestedPath) {
    ::showFileDialog(sdlWindow.get(), operation, suggestedPath);
}

void ApplicationWindow::watchLiveResize(std::function<void()> redrawFrame) {
    require(SDL_AddEventWatch(redrawOnLiveResize, this), "Watch live resize");
    redraw = std::move(redrawFrame);
}

void ApplicationWindow::stopWatchingLiveResize() {
    if (redraw) {
        SDL_RemoveEventWatch(redrawOnLiveResize, this);
        redraw = nullptr;
    }
}

void ApplicationWindow::rethrowLiveResizeError() const {
    if (resizeDrawError)
        std::rethrow_exception(resizeDrawError);
}

bool SDLCALL ApplicationWindow::redrawOnLiveResize(void *userdata, SDL_Event *event) {
    if (event->type != SDL_EVENT_WINDOW_EXPOSED || event->window.data1 != 1 || !SDL_IsMainThread())
        return true;
    auto &window = *static_cast<ApplicationWindow *>(userdata);
    if (event->window.windowID != window.id() || window.resizeDrawError ||
        SDL_GetRenderTarget(window.renderer()))
        return true;

    // The OS can hold SDL_PollEvent inside its resize loop, so draw here without advancing play.
    try {
        window.redraw();
    } catch (...) {
        window.resizeDrawError = std::current_exception();
    }
    return true;
}
