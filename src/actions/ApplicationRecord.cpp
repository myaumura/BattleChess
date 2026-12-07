#include "core/ApplicationInternal.h"
#include "system/TextureRenderer.h"
#include "util/GIFWriter.h"
#include "util/PGNExport.h"
#include "Adjudication.h"
#include "AnimationPlan.h"
#include "ui/components/MacBitmapFont.h"
#include <stdexcept>

namespace {
    constexpr int kGifScale = 2;
    // Hundredths of a second at twice the original playback speed.
    constexpr int kStepDelay = 5;
    constexpr double kFadeDelay = 25.0 / 3;
    constexpr int kOpeningHold = 80, kMoveHold = 30, kFinalHold = 300;
    // Refresh the progress dialog at most this often, in milliseconds.
    constexpr Uint64 kProgressInterval = 50;
    constexpr int kProgressWidth = 260, kProgressHeight = 76, kBarWidth = 228, kBarHeight = 12;
    constexpr int kSideWidth = 300, kSideHeight = 92, kSideButtonWidth = 64, kSideButtonHeight = 20;

    SDL_Rect sidePromptBox(int viewWidth) {
        return {(viewWidth - kSideWidth) / 2, 20 + (320 - kSideHeight) / 2, kSideWidth,
                kSideHeight};
    }

    // Buttons left to right: Cancel, White, Black; index 0..2 matches chooseGifSide.
    SDL_Rect sidePromptButton(SDL_Rect box, int index) {
        const int right = box.x + box.w - 14;
        return {right - (3 - index) * kSideButtonWidth - (2 - index) * 12,
                box.y + box.h - kSideButtonHeight - 12, kSideButtonWidth, kSideButtonHeight};
    }
} // namespace

/* Native GIF export entry; no original entry point. First ask which side the 3D board is
 * shown from (the native save panel cannot carry the choice), defaulting to the side the
 * board is currently viewed from. */
void Application::openGifDialog() {
    ui.dialogButton.cancel();
    gifPromptDefaultBlack = ui.flat && !ui.bothBoards ? ui.rotateFlat : boardLayout.rotated3D();
    ui.alertId = kGifSideAlert;
    ui.confirmAction = 0;
}

/* Native side prompt, drawn in the window's Mac style like the Lichess prompts. */
void Application::renderGifSidePrompt() {
    SDL_Rect box = sidePromptBox(boardLayout.viewWidth());
    setGrayscale(rendererPtr, 0);
    drawRectangle(rendererPtr, box.x, box.y, box.w, box.h);
    setGrayscale(rendererPtr, 255);
    drawRectangle(rendererPtr, box.x + 1, box.y + 1, box.w - 2, box.h - 2);
    setGrayscale(rendererPtr, 0);
    drawRectangle(rendererPtr, box.x + 3, box.y + 3, box.w - 6, box.h - 6, false);
    drawRectangle(rendererPtr, box.x + 4, box.y + 4, box.w - 8, box.h - 8, false);
    const int offset = chicago_available ? 0 : 4;
    drawSystemText(rendererPtr, box.x + 14, box.y + 12 + offset, "Export the GIF from which side?");
    drawSystemText(rendererPtr, box.x + 14, box.y + 30 + offset,
                   "The 3D board is shown from that side.");
    const char *labels[] = {"Cancel", "White", "Black"};
    const int preferred = gifPromptDefaultBlack ? 2 : 1;
    for (int i = 0; i < 3; ++i) {
        SDL_Rect rect = sidePromptButton(box, i);
        drawRectangle(rendererPtr, rect.x, rect.y, rect.w, rect.h, false);
        if (i == preferred)
            drawRectangle(rendererPtr, rect.x - 3, rect.y - 3, rect.w + 6, rect.h + 6, false);
        drawSystemText(rendererPtr, rect.x + (rect.w - systemTextWidth(labels[i])) / 2,
                       rect.y + 2 + offset, labels[i]);
    }
}

void Application::gifSidePromptRelease(int x, int y) {
    SDL_Rect box = sidePromptBox(boardLayout.viewWidth());
    for (int i = 0; i < 3; ++i) {
        SDL_Rect r = sidePromptButton(box, i);
        if (x >= r.x && x < r.x + r.w && y >= r.y && y < r.y + r.h) {
            chooseGifSide(i);
            return;
        }
    }
}

/* Return picks the outlined button, Escape cancels, W and B pick a side. */
void Application::gifSidePromptKey(SDL_Keycode key) {
    if (key == SDLK_RETURN || key == SDLK_KP_ENTER)
        chooseGifSide(gifPromptDefaultBlack ? 2 : 1);
    else if (key == SDLK_ESCAPE)
        chooseGifSide(0);
    else if (key == SDLK_W)
        chooseGifSide(1);
    else if (key == SDLK_B)
        chooseGifSide(2);
}

/* Close the side prompt; on a side, open the native GIF picker with the saved game's name. */
void Application::chooseGifSide(int choice) {
    ui.dialogButton.cancel();
    ui.alertId = 0;
    if (choice == 0)
        return;
    gifFromBlack = choice == 2;
    openFileDialog(FileOperation::exportGif);
}

/* Native GIF export; no original entry point. Replay the session's moves offscreen
 * through the recovered 3D animations, with progress over the live board. */
int Application::exportGifFile(fs::path path) {
    if (path.extension().empty())
        path += ".gif";
    if (gameState.session.past.empty()) {
        showAlert("Play at least one move before exporting a GIF.");
        return 0;
    }

    try {
        const int width = logicalWidth, height = original_content_height;
        Texture target(SDL_CreateTexture(rendererPtr, SDL_PIXELFORMAT_RGBA32,
                                         SDL_TEXTUREACCESS_TARGET, width, 20 + height),
                       SDL_DestroyTexture);
        applyLayout(false);
        const int windowWidth = boardLayout.viewWidth(), windowHeight = boardLayout.viewHeight();
        Texture backdrop(SDL_CreateTexture(rendererPtr, SDL_PIXELFORMAT_RGBA32,
                                           SDL_TEXTUREACCESS_TARGET, windowWidth, windowHeight),
                         SDL_DestroyTexture);
        require(bool(target) && bool(backdrop), "GIF target textures");
        struct RestoreTarget {
            SDL_Renderer *renderer;
            SDL_Texture *previous;
            ~RestoreTarget() {
                SDL_SetRenderTarget(renderer, previous);
            }
        } restore{rendererPtr, SDL_GetRenderTarget(rendererPtr)};
        require(SDL_SetRenderTarget(rendererPtr, backdrop.get()), "GIF backdrop");
        renderBoard();
        renderBelowBoard();
        renderMenus();
        require(SDL_SetRenderTarget(rendererPtr, target.get()), "GIF target");

        // The recording owns its scene and RNG, leaving the live animation and audio alone.
        uint32_t recordingRandomState = 1;
        AnimationHost recording(rendererPtr, background, options.data / "assets",
                                options.data / "animation_pixels.bin", recordingRandomState);
        recording.mirror3D = gifFromBlack;
        GIFWriter gif;
        if (!gif.open(path, width * kGifScale, height * kGifScale))
            throw std::runtime_error("Unable to open temporary GIF");
        const int gifWidth = width * kGifScale, gifHeight = height * kGifScale;
        std::vector<uint8_t> gray(size_t(gifWidth) * gifHeight);
        game::BCMove mate{};
        const bool mated =
            adjudication::adjudicate(gameState.session.game) == adjudication::Outcome::checkmate &&
            animationPlan::checkmateMove(&gameState.session.game, &mate);
        const size_t totalMoves = gameState.session.past.size() + (mated ? 1 : 0);
        size_t movesDone = 0;
        Uint64 lastProgress = 0;
        gifProgressFrames = 0;
        // Native progress dialog; no original entry point. Drawn in the window's Mac style.
        auto showProgress = [&](size_t movesDone, bool force) {
            Uint64 now = SDL_GetTicks();
            if (!force && gifProgressFrames && now - lastProgress < kProgressInterval)
                return;
            lastProgress = now;
            require(SDL_SetRenderTarget(rendererPtr, restore.previous), "Progress target");
            setGrayscale(rendererPtr, 255);
            require(SDL_RenderClear(rendererPtr), "Progress backdrop clear");
            TextureRenderer(rendererPtr).draw(backdrop.get(),
                                              {0, 0, float(windowWidth), float(windowHeight)});
            const int left = (windowWidth - kProgressWidth) / 2;
            const int top = 20 + (height - kProgressHeight) / 2;
            setGrayscale(rendererPtr, 0);
            drawRectangle(rendererPtr, left, top, kProgressWidth, kProgressHeight);
            setGrayscale(rendererPtr, 255);
            drawRectangle(rendererPtr, left + 1, top + 1, kProgressWidth - 2, kProgressHeight - 2);
            setGrayscale(rendererPtr, 0);
            drawRectangle(rendererPtr, left + 3, top + 3, kProgressWidth - 6, kProgressHeight - 6,
                          false);
            drawRectangle(rendererPtr, left + 4, top + 4, kProgressWidth - 8, kProgressHeight - 8,
                          false);
            const int textOffset = chicago_available ? 0 : 4;
            const int barLeft = left + (kProgressWidth - kBarWidth) / 2;
            drawSystemText(rendererPtr, barLeft, top + 10 + textOffset, "Exporting GIF...");
            const int barTop = top + 32;
            drawRectangle(rendererPtr, barLeft, barTop, kBarWidth, kBarHeight, false);
            const int filled = int((kBarWidth - 2) * movesDone / totalMoves);
            drawRectangle(rendererPtr, barLeft + 1, barTop + 1, filled, kBarHeight - 2);
            std::string status = movesDone < totalMoves ? "Move " + std::to_string(movesDone + 1) +
                                                              " of " + std::to_string(totalMoves)
                                                        : std::string("Finishing...");
            drawSystemText(rendererPtr, barLeft, barTop + 16 + textOffset, status.c_str());
            // Kept beside the smoke screenshot for manual inspection of the dialog.
            if (options.smoke && !options.screenshotPath.empty() && movesDone * 2 >= totalMoves &&
                !gifProgressCaptured) {
                Surface image(SDL_RenderReadPixels(rendererPtr, nullptr), SDL_DestroySurface);
                require(bool(image), "Progress screenshot");
                auto shot = options.screenshotPath.parent_path() / "gif-export-progress.png";
                require(SDL_SavePNG(image.get(), shot.u8string().c_str()),
                        "Progress screenshot save");
                gifProgressCaptured = true;
            }
            require(SDL_RenderPresent(rendererPtr), "Progress present");
            ++gifProgressFrames;
            require(SDL_SetRenderTarget(rendererPtr, target.get()), "GIF target");
        };
        showProgress(movesDone, true);
        auto capture = [&](int delay) {
            setGrayscale(rendererPtr, 255);
            require(SDL_RenderClear(rendererPtr), "GIF clear");
            recording.draw();
            SDL_Rect content{0, 20, width, height};
            Surface pixels(SDL_RenderReadPixels(rendererPtr, &content), SDL_DestroySurface);
            require(bool(pixels), "GIF read pixels");
            Surface rgba(SDL_ConvertSurface(pixels.get(), SDL_PIXELFORMAT_RGBA32),
                         SDL_DestroySurface);
            require(bool(rgba), "GIF pixel format");
            for (int y = 0; y < gifHeight; ++y) {
                const auto *row =
                    static_cast<const uint8_t *>(rgba->pixels) + (y / kGifScale) * rgba->pitch;
                for (int x = 0; x < gifWidth; ++x) {
                    const uint8_t *pixel = row + 4 * (x / kGifScale);
                    gray[size_t(y) * gifWidth + x] =
                        uint8_t((pixel[0] * 299 + pixel[1] * 587 + pixel[2] * 114) / 1000);
                }
            }
            gif.addFrame(gray, delay);
            SDL_PumpEvents();
            showProgress(movesDone, false);
        };
        // Keep the fractional hundredths across fade frames.
        double pendingDelay = 0;
        recording.fadeFrame = [&] {
            pendingDelay += kFadeDelay;
            int delay = int(pendingDelay);
            pendingDelay -= delay;
            capture(delay);
        };
        auto play = [&](const recoveredCore::Position &before, game::BCMove move, int hold) {
            recording.begin(before, move, false);
            capture(hold);
            recording.finishImmediately([&] { capture(kStepDelay); });
        };

        for (size_t i = 0; i < gameState.session.past.size(); ++i) {
            const game::BCGame &before = gameState.session.past[i];
            const game::BCGame &after = i + 1 < gameState.session.past.size()
                                            ? gameState.session.past[i + 1]
                                            : gameState.session.game;
            game::BCMove move{};
            if (!PGNExport::recoverMove(before, after, move))
                throw std::runtime_error("Unable to recover move for GIF");
            play(before.position, move, i == 0 ? kOpeningHold : kMoveHold);
            ++movesDone;
        }
        if (mated) {
            play(gameState.session.game.position, mate, kMoveHold);
            ++movesDone;
        }
        capture(kFinalHold);
        showProgress(movesDone, true);
        if (!gif.close())
            throw std::runtime_error("Unable to write GIF");
        return gif.framesWritten();
    } catch (const std::runtime_error &error) {
        SDL_Log("GIF export: %s", error.what());
        showAlert("Unable to export GIF.");
        return 0;
    }
}
