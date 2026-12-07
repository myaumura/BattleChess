#include "core/Application.h"
#include "core/ApplicationInternal.h"
#include "drawing/BackgroundRenderer.h"
#include "drawing/LaunchScreen.h"
#include "ui/MacCursor.h"
#include "Adjudication.h"
#include <iostream>
#include <stdexcept>

/* Native application host; no single original entry point. Replace Toolbox
 * startup and event dispatch while calling the recovered core and resource UI. */
int runApplication(int argc, char **argv) {
    ApplicationOptions options;
    for (int i = 1; i < argc; ++i) {
        std::string a = argv[i];
        if ((a == "--data" || a == "--screenshot") && i + 1 < argc) {
            if (a == "--data")
                options.data = fs::u8path(argv[++i]);
            else
                options.screenshotPath = fs::u8path(argv[++i]);
        } else if (a == "--serial" && i + 1 < argc)
            options.serialPath = argv[++i];
        else if (a == "--animation-check")
            options.animationCheck = true;
        else if (a == "--modem-quit-window")
            options.modemQuitWindow = true;
        else if (a == "--modem-check")
            options.modemCheck = true;
        else if (a == "--smoke")
            options.smoke = true;
        else if (a == "--check-assets")
            options.check = true;
        else if (a == "--flat")
            options.flat = true;
        else if (a == "--both")
            options.both = true;
        else if (a == "--rotate-3d")
            options.rotate3D = true;
        else if (a == "--help") {
#ifdef _WIN32
            std::cout << "[--data PATH] ";
#else
            std::cout << "--data PATH ";
#endif
            std::cout << "[--flat] [--both] [--rotate-3d] [--smoke] [--check-assets] "
                         "[--screenshot FILE]"
#ifndef _WIN32
                         " [--serial DEVICE]"
#endif
                         "\nClick a piece, then its destination. File / New "
                         "Game; Move / Take "
                         "Back, Replay, Force Move or Suggest Move.\nOriginal computer search; "
                         "Human White and Mac Black by default.\n";
            return 0;
        } else
            throw std::runtime_error("Unknown argument: " + a);
    }
    const char *base = SDL_GetBasePath();
#ifdef _WIN32
    if (!options.serialPath.empty() || options.modemCheck || options.modemQuitWindow)
        throw std::runtime_error("Serial modem play requires a POSIX host");
    if (options.data.empty() && base) {
        const auto bundledData = fs::u8path(base) / "data";
        if (fs::is_directory(bundledData))
            options.data = bundledData;
    }
#endif
    if (options.data.empty())
        throw std::runtime_error("Specify the prepared data directory with --data PATH");
    const fs::path assets = options.data / "assets";
    require(SDL_Init(SDL_INIT_VIDEO | SDL_INIT_AUDIO), "SDL initialization");
    struct Quit {
        // Native lifetime guard; no original address. Release SDL even after an exception.
        ~Quit() {
            SDL_Quit();
        }
    } quit;
    // WIND400 (GetNewWindow at file0xffa8) defines the visible board port.
    // The native menu bar remains a separate twenty-pixel SDL adapter above it.
    const int logicalWidth = original_content_width;
    const int logicalHeight = 20 + original_content_height;
    Handle<SDL_Window, SDL_DestroyWindow> window(
        SDL_CreateWindow("Battle Chess", 2 * logicalWidth, 2 * logicalHeight,
                         SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY |
                             ((options.smoke || options.animationCheck || options.modemCheck)
                                  ? SDL_WINDOW_HIDDEN
                                  : 0)),
        SDL_DestroyWindow);
    require(bool(window), "Window");
    // Native window metadata; no original address. Use the project's original knight artwork.
    if (base) {
        Surface icon(SDL_LoadPNG((fs::u8path(base) / "battlechess-icon.png").u8string().c_str()),
                     SDL_DestroySurface);
        if (icon)
            SDL_SetWindowIcon(window.get(), icon.get());
    }
    Handle<SDL_Renderer, SDL_DestroyRenderer> renderer(SDL_CreateRenderer(window.get(), nullptr),
                                                       SDL_DestroyRenderer);
    require(bool(renderer), "Renderer");
    auto *rendererPtr = renderer.get();
    require(SDL_SetRenderLogicalPresentation(rendererPtr, logicalWidth, logicalHeight,
                                             SDL_LOGICAL_PRESENTATION_LETTERBOX),
            "Logical coordinates");
    if (!options.smoke && !options.animationCheck && !options.modemCheck &&
        !showLaunchScreen(rendererPtr, assets))
        return 0;
    BackgroundRenderer background(rendererPtr, assets);
    GameTextures textures(rendererPtr, assets, options.check);
    // Original initialized DATA 0xffd14; book, search and fades share one stream.
    uint32_t randomState = 1;
    AnimationHost animation(rendererPtr, background, assets, options.data / "animation_pixels.bin",
                            randomState);
    animation.fast = options.smoke || options.animationCheck;
    animation.mirror3D = options.rotate3D;
    if (options.animationCheck)
        return checkAnimation(animation, rendererPtr, options.screenshotPath);
    Application application(options, window.get(), rendererPtr, textures, background, animation,
                            randomState);
    return application.run();
}

Application::Application(const ApplicationOptions &options, SDL_Window *window,
                         SDL_Renderer *renderer, GameTextures &textures,
                         const BackgroundRenderer &background, AnimationHost &animation,
                         uint32_t &randomState)
    : options(options), window(window), rendererPtr(renderer), textures(textures),
      background(background), animation(animation), boardRenderer(renderer, background),
      figureRenderer(renderer, textures, animation), gameState(options.smoke), computer(randomState),
      modem(options.serialPath),
      blockedCursor(loadCursor(options.data / "assets/raw/System_CURS_4.bin")),
      thinkingCursor(loadCursor(options.data / "assets/raw/CURS_400.bin")),
      checkedCursor(loadCursor(options.data / "assets/raw/CURS_401.bin")), ui(options.flat),
      idle(options.smoke ? 1u : uint32_t(SDL_GetTicksNS())),
      lichess(options.smoke ? nullptr : SDL_getenv("BC_LICHESS_URL")) {
    require(options.serialPath.empty() || modem.connected(), "Open serial device");
    fileEvent = registerFileDialogEvent();
    require(SDL_SetRenderLogicalPresentation(rendererPtr, 0, 0, SDL_LOGICAL_PRESENTATION_DISABLED),
            "Use application canvas");
    lichess.connection.offline = options.smoke;
    // Fades redraw the whole window, so a zoomed 3D board and the panel stay in place.
    animation.presentFrame = [this] { render(false); };
    ui.rotate3D = options.rotate3D;
    if (options.both)
        setBothBoards(true);
    else
        applyLayout(true);
    SDL_SyncWindow(window);
    applyLayout(false);
    require(SDL_AddEventWatch(redrawOnLiveResize, this), "Watch live resize");
}

Application::~Application() {
    SDL_RemoveEventWatch(redrawOnLiveResize, this);
    animation.presentFrame = nullptr;
}

bool SDLCALL Application::redrawOnLiveResize(void *userdata, SDL_Event *event) {
    if (event->type != SDL_EVENT_WINDOW_EXPOSED || event->window.data1 != 1 || !SDL_IsMainThread())
        return true;
    auto &app = *static_cast<Application *>(userdata);
    if (event->window.windowID != SDL_GetWindowID(app.window) || app.resizeDrawError ||
        SDL_GetRenderTarget(app.rendererPtr))
        return true;

    // The OS can hold SDL_PollEvent inside its resize loop, so draw here without advancing play.
    try {
        app.render(false);
    } catch (...) {
        app.resizeDrawError = std::current_exception();
    }
    return true;
}

/* Quit 0x2cd4/0x3cbe: both native quit paths send the original modem line. */
void Application::requestQuit() {
    if (!quitting && modem.connected() &&
        (gameState.settings.whitePlayer == 2 || gameState.settings.blackPlayer == 2)) {
        quitting = true;
        quitDeadline = SDL_GetTicks() + 2000;
        modem.quit();
    } else if (!quitting)
        running = false;
}

/* Native idle gate: wait for a quiet human turn on the perspective board. */
bool Application::idleAllowed() const {
    const auto &session = gameState.session;
    // Idle clips are positioned for the White-side perspective.
    return !ui.flat && !boardLayout.rotated3D() && !ui.editing && !lichess.game.active &&
           !animation.busy() && !session.pending && !session.promotionWalk &&
           !session.mateAnimationDone && session.promotion.empty() && !menuBar.isOpen() &&
           !ui.alertId && !ui.textDialog.open && !ui.fileWaiting && !computer.busy() &&
           !modem.busy() && playerForSide(gameState.settings, session.game.position.side) == 0 &&
           adjudication::adjudicate(session.game) == adjudication::Outcome::ongoing;
}

/* Native over-the-board rotation; no original entry point. The 2D board faces the
 * player at the Mac, as does the 3D board when enabled. Use the side to move when
 * both sides are human, the human side against
 * the Mac, the player's colour on Lichess. It turns only between moves, never while a
 * move animates, and not during board setup. */
void Application::updateAutoRotate() {
    if (!ui.autoRotate || ui.editing || animation.busy() || gameState.session.pending ||
        gameState.session.promotionWalk)
        return;
    bool black;
    if (lichess.game.active)
        black = lichess.game.color == "black";
    else if (gameState.settings.whitePlayer == 0 && gameState.settings.blackPlayer == 0)
        black = gameState.session.game.position.side != 0;
    else
        black = gameState.settings.blackPlayer == 0 && gameState.settings.whitePlayer != 0;
    if (ui.rotateFlat != black) {
        ui.rotateFlat = black;
        gameState.session.selected = -1;
    }
}

void Application::updateIdle() {
    if (!idle.enabled())
        return;
    uint8_t display[64];
    recoveredCore::setupDisplayBoard(&gameState.session.game.position, display);
    idle.update(SDL_GetTicks(), idleAllowed(), display, animation.speed);
}

int Application::run() {
    modemCheckDeadline = SDL_GetTicks() + 45000;
    if (options.modemCheck) {
        require(modem.connected(), "--modem-check requires --serial DEVICE");
        gameState.settings.whitePlayer = gameState.settings.blackPlayer = 0;
        performMenuAction(2, 7);
    }
    while (running) {
        SDL_Event event;
        while (SDL_PollEvent(&event))
            handleEvent(event);
        if (resizeDrawError)
            std::rethrow_exception(resizeDrawError);
        updateModem();
        if (quitting && (modem.quitComplete() || SDL_GetTicks() >= quitDeadline))
            running = false;
        if (options.modemCheck)
            checkModem();
        syncAnimation();
        animation.tick(uint32_t(SDL_GetTicks() * 60 / 1000));
        finishTurn();
        updateComputer();
        updateIdle();
        updateLichess();
        updateAutoRotate();
        if (options.smoke)
            checkSmoke();
        render();
        if (options.smoke && ++rendered >= 8)
            running = false;
        SDL_Delay(16);
    }
    if (options.smoke)
        std::cout << "Native UI passed: both boards, undo/replay, promotion order, save/open, "
                     "setup, mate/stalemate, level/time controls, computer turn and hint\n";
    return 0;
}
