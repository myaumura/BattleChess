#include "core/ApplicationInternal.h"
#include "util/GIFWriter.h"
#include "util/PGNExport.h"
#include "Adjudication.h"
#include "AnimationPlan.h"
#include <cstdlib>
#include <stdexcept>
#include <unistd.h>

namespace {
    constexpr int kGifScale = 2;
    // Hundredths of a second at twice the original playback speed.
    constexpr int kStepDelay = 5;
    constexpr double kFadeDelay = 25.0 / 3;
    constexpr int kOpeningHold = 80, kMoveHold = 30, kFinalHold = 300;
} // namespace

/* Native GIF export; no original entry point. Replay the session's moves offscreen
 * through the recovered movement, combat, fade and checkmate animations. */
int Application::exportGifFile(fs::path path) {
    if (path.extension().empty())
        path += ".gif";
    if (gameState.session.past.empty()) {
        showAlert("Play at least one move before exporting a GIF.");
        return 0;
    }

    try {
        // Publish only after the writer closes, so a failed recording leaves the destination intact.
        std::string temporary = (path.parent_path() / ".battlechess-gif-XXXXXX").string();
        if (!mkdtemp(temporary.data()))
            throw std::runtime_error("Unable to create GIF staging directory");
        struct RemoveTemporary {
            const std::string &directory;
            ~RemoveTemporary() {
                std::error_code error;
                fs::remove_all(directory, error);
            }
        } cleanup{temporary};
        const fs::path recordingPath = fs::path(temporary) / "recording.gif";

        const int width = logicalWidth, height = original_content_height;
        Texture target(SDL_CreateTexture(rendererPtr, SDL_PIXELFORMAT_RGBA32,
                                         SDL_TEXTUREACCESS_TARGET, width, 20 + height),
                       SDL_DestroyTexture);
        require(bool(target), "GIF target texture");
        struct RestoreTarget {
            SDL_Renderer *renderer;
            SDL_Texture *previous;
            ~RestoreTarget() {
                SDL_SetRenderTarget(renderer, previous);
            }
        } restore{rendererPtr, SDL_GetRenderTarget(rendererPtr)};
        require(SDL_SetRenderTarget(rendererPtr, target.get()), "GIF target");

        // The recording owns its scene and RNG, leaving the live animation and audio alone.
        uint32_t recordingRandomState = 1;
        AnimationHost recording(rendererPtr, options.data / "assets",
                                options.data / "animation_pixels.bin", recordingRandomState);
        GIFWriter gif;
        if (!gif.open(recordingPath, width * kGifScale, height * kGifScale))
            throw std::runtime_error("Unable to open temporary GIF");
        const int gifWidth = width * kGifScale, gifHeight = height * kGifScale;
        std::vector<uint8_t> gray(size_t(gifWidth) * gifHeight);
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
            recording.begin(before, move, ui.flat);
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
        }
        game::BCMove mate{};
        if (adjudication::adjudicate(gameState.session.game) == adjudication::Outcome::checkmate &&
            animationPlan::checkmateMove(&gameState.session.game, &mate))
            play(gameState.session.game.position, mate, kMoveHold);
        capture(kFinalHold);
        if (!gif.close())
            throw std::runtime_error("Unable to write GIF");
        fs::rename(recordingPath, path);
        return gif.framesWritten();
    } catch (const std::runtime_error &error) {
        SDL_Log("GIF export: %s", error.what());
        showAlert("Unable to export GIF.");
        return 0;
    }
}
