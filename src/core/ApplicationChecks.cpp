#include "core/ApplicationInternal.h"
#include "system/AtomicFile.h"
#include <stdexcept>

namespace {
    struct SmokeDirectory {
        explicit SmokeDirectory(const char *prefix) : path(createTemporaryDirectory(prefix)) {
            require(!path.empty(), "Smoke directory");
        }
        ~SmokeDirectory() {
            std::error_code error;
            fs::remove_all(path, error);
        }

        fs::path path;
    };
} // namespace

void Application::checkSmoke() {
    if (!options.smoke)
        return;
    switch (rendered) {
    case 0: {
        if (options.both)
            break;
        // The first board frame should fill the window with the captured strip visible.
        int outputWidth, outputHeight;
        float scaleX, scaleY;
        require(SDL_GetRenderOutputSize(rendererPtr, &outputWidth, &outputHeight),
                "Read startup render size");
        require(SDL_GetRenderScale(rendererPtr, &scaleX, &scaleY), "Read startup canvas scale");
        if (boardLayout.viewWidth() * scaleX < outputWidth - 1 ||
            boardLayout.viewHeight() * scaleY < outputHeight - 1)
            throw std::runtime_error("Startup canvas is smaller than the window");
        break;
    }
    case 1:
        setBothBoards(false);
        checkCustomCursors();
        checkBoards();
        checkIdleAnimations();
        break;
    case 2:
        checkPromotionSelection();
        checkMenuTracking();
        checkGameDialogs();
        break;
    case 3:
        queueFocusLossEvents();
        break;
    case 4:
        checkFocusLossAndQueueAboutEvents();
        break;
    case 5:
        checkAboutAndPromotionWalk();
        break;
    case 6:
        checkThinkingTime();
        break;
    case 7:
        checkComputerPlay();
        break;
    }
}

void Application::checkGameDialogs() {
    const SmokeDirectory temporary("battlechess-ui");
    checkSavedGameDialogs(temporary.path);
    checkBoardSetup();
    checkCheckmateReset();
    checkStalemateReset();
    checkPgnImportAndGifExport(temporary.path);
    checkLichess(temporary.path);
    resetGame();
    performMenuAction(0, 4);
}
