#include "drawing/AnimationRenderer.h"
#include "drawing/BackgroundRenderer.h"
#include "Presentation.h"
#include "animation_data.hpp"
#include "original.hpp"
#include <algorithm>
#include <cassert>
#include <iterator>
#include <stdexcept>
#include <utility>

namespace {
    constexpr std::size_t kMaxCachedTextures = 512;
    constexpr SDL_Rect kAnimationClip{0, 20, 512, 330};

    SDL_Rect frameBounds(unsigned frame, int x, int y) {
        if (frame >= std::size(animation_frames))
            throw std::runtime_error("Animation frame outside catalog");
        const auto &data = animation_frames[frame];
        return {x - data.hx, 20 + y - data.hy, data.width, data.height};
    }

    std::vector<unsigned> spriteDrawOrder(const animation::BCAnimation &scene) {
        std::vector<unsigned> order;
        for (unsigned i = 0; i < 32; ++i)
            if (scene.sprites[i].visible)
                order.push_back(i);
        // Native platform adapter (no direct original address): compare sprite depth and preserve
        // the recovered overlap priority.
        std::stable_sort(order.begin(), order.end(), [&](unsigned leftIndex, unsigned rightIndex) {
            auto &leftSprite = scene.sprites[leftIndex];
            auto &rightSprite = scene.sprites[rightIndex];
            return leftSprite.y < rightSprite.y ||
                   (leftSprite.y == rightSprite.y && leftSprite.order > rightSprite.order);
        });
        return order;
    }
} // namespace

SDL_Rect AnimationRenderer::PerspectiveFrame::damageSince(const PerspectiveFrame &previous) const {
    // shortcut: one clip per frame, split disjoint areas if profiling shows excess repainting.
    SDL_Rect dirty{};
    auto include = [&](const animation::BCAnimSprite &sprite) {
        if (!sprite.visible)
            return;
        const SDL_Rect bounds = frameBounds(sprite.frame, sprite.x, sprite.y);
        SDL_Rect visible;
        if (SDL_GetRectIntersection(&kAnimationClip, &bounds, &visible)) {
            SDL_Rect joined;
            require(SDL_GetRectUnion(&dirty, &visible, &joined), "Join sprite damage");
            dirty = joined;
        }
    };
    for (int i = 0; i < int(sprites.size()); ++i) {
        const auto &old = previous.sprites[i];
        const auto &sprite = sprites[i];
        const int oldFade = i == previous.fadingSprite ? previous.fadePhase : -1;
        const int fade = i == fadingSprite ? fadePhase : -1;
        if (sprite.visible != old.visible || sprite.x != old.x || sprite.y != old.y ||
            sprite.frame != old.frame || sprite.order != old.order || sprite.color != old.color ||
            mirrored != previous.mirrored || fade != oldFade) {
            include(old);
            include(sprite);
        }
    }
    return dirty;
}

AnimationRenderer::AnimationRenderer(SDL_Renderer *renderer, const BackgroundRenderer &background,
                                     std::vector<uint8_t> pixels)
    : renderer(renderer), background(background), images(renderer), pixels(std::move(pixels)),
      textureByKey(std::size(animation_frames) * 2) {
    for (auto &frameData : animation_frames)
        if (frameData.width < 0 || frameData.height < 0 ||
            uint64_t(frameData.offset) + uint64_t(frameData.width) * frameData.height >
                this->pixels.size())
            throw std::runtime_error("Invalid animation pixel span");
}

SDL_Texture *AnimationRenderer::frameTexture(unsigned frame, unsigned color) {
    if (frame >= std::size(animation_frames))
        throw std::runtime_error("Animation frame outside catalog");
    const std::size_t key = std::size_t(frame) * 2 + (color != 0);
    auto &cached = textureByKey[key];
    if (cached) {
        assert((*cached)->key == key);
        textures.splice(textures.begin(), textures, *cached);
        return (*cached)->texture.get();
    }

    if (textures.size() == kMaxCachedTextures) {
        textureByKey[textures.back().key].reset();
        textures.pop_back();
    }
    textures.push_front({key, makeTexture(frame, color, nullptr)});
    cached = textures.begin();
    assert(textures.size() <= kMaxCachedTextures);
    return textures.front().texture.get();
}

// Native platform adapter (no direct original address): convert indexed frames to SDL textures,
// applying the recovered fade masks before recoloring.
Texture AnimationRenderer::makeTexture(unsigned frame, unsigned color, const Fade *fade) const {
    if (frame >= std::size(animation_frames))
        throw std::runtime_error("Animation frame outside catalog");
    const auto &data = animation_frames[frame];
    Surface surface(SDL_CreateSurface(data.width, data.height, SDL_PIXELFORMAT_RGBA32),
                    SDL_DestroySurface);
    require(bool(surface), "Animation surface");
    fillFrameSurface(surface.get(), frame, color, fade);
    Texture texture(SDL_CreateTextureFromSurface(renderer, surface.get()), SDL_DestroyTexture);
    require(bool(texture), "Animation texture");
    SDL_SetTextureScaleMode(texture.get(), SDL_SCALEMODE_NEAREST);
    return texture;
}

void AnimationRenderer::fillFrameSurface(SDL_Surface *surface, unsigned frame, unsigned color,
                                         const Fade *fade) const {
    auto frameData = animation_frames[frame];
    // Original fade ORs 16-bit words in the padded 2-bit shape, before side recoloring.
    int stride = ((frameData.width + 7) >> 2) & ~1;
    for (int y = 0; y < frameData.height; ++y)
        for (int x = 0; x < frameData.width; ++x) {
            uint8_t pixel = pixels[frameData.offset + y * frameData.width + x];
            if (fade) {
                int wordIndex = (y * stride + x / 4) / 2;
                int bitShift = 14 - 2 * (x % 8);
                for (int phaseIndex = 0; phaseIndex <= fade->phase; ++phaseIndex)
                    pixel |=
                        (uint16_t(~fade->masks[(phaseIndex + wordIndex) & 15]) >> bitShift) & 3;
            }
            pixel = presentation::pixel(pixel, color ? 0 : 1);
            auto *rgba = static_cast<uint8_t *>(surface->pixels) + y * surface->pitch + 4 * x;
            rgba[0] = rgba[1] = rgba[2] = pixel == 1 ? 0 : 255;
            rgba[3] = pixel == 3 ? 0 : 255;
        }
}

// Native platform adapter (no direct original address): paint the board and visible sprites in
// their depth order.
void AnimationRenderer::draw(const animation::BCAnimation &scene, const View &view,
                             const Fade &fade) {
    SDL_Rect clip = kAnimationClip;
    SDL_Rect previousClip;
    const bool clipped = SDL_RenderClipEnabled(renderer);
    if (clipped) {
        require(SDL_GetRenderClipRect(renderer, &previousClip), "Read animation clip");
        if (!SDL_GetRectIntersection(&kAnimationClip, &previousClip, &clip))
            return;
    }
    require(SDL_SetRenderClipRect(renderer, &clip), "Animation clipping");
    if (view.backdrop)
        background.drawBoard(scene.flat, "Animation backdrop");
    for (unsigned index : spriteDrawOrder(scene)) {
        const auto &sprite = scene.sprites[index];
        const bool idle = sprite.square == view.idleSquare;
        const unsigned frame = idle ? view.idleFrame : sprite.frame;
        const bool mirrorFlat = !idle && view.mirrorFlat && scene.flat;
        const int x = mirrorFlat ? mirrorFlatAxis(sprite.x, false) : sprite.x;
        const int y = mirrorFlat ? mirrorFlatAxis(sprite.y, true) : sprite.y;
        const auto bounds = frameBounds(frame, x, y);
        if (clipped && !SDL_HasRectIntersection(&clip, &bounds))
            continue;
        // A mirrored scene swapped the sides for planning; draw each piece in its real color.
        const unsigned color = sprite.color ^ unsigned(!idle && view.sceneMirrored && !scene.flat);
        drawSprite(frame, color, bounds, !idle && int(index) == fade.sprite ? &fade : nullptr);
    }
    require(SDL_SetRenderClipRect(renderer, clipped ? &previousClip : nullptr), "Restore clipping");
}

void AnimationRenderer::drawFrame(unsigned frame, bool white, int x, int y) {
    drawSprite(frame, white, frameBounds(frame, x, y), nullptr);
}

int AnimationRenderer::mirrorFlatAxis(int value, bool vertical) {
    const int *anchors = vertical ? flat_y : flat_x; // First row of flat_x: the columns.
    int segment = 0;
    while (segment < 6 && value > anchors[segment + 1])
        ++segment;
    double t = double(value - anchors[segment]) / (anchors[segment + 1] - anchors[segment]);
    double mirrored = anchors[7 - segment] + t * (anchors[6 - segment] - anchors[7 - segment]);
    return int(mirrored < 0 ? mirrored - 0.5 : mirrored + 0.5);
}

void AnimationRenderer::drawSprite(unsigned frame, unsigned color, const SDL_Rect &bounds,
                                   const Fade *fade) {
    Texture temporary(nullptr, SDL_DestroyTexture);
    if (fade)
        temporary = makeTexture(frame, color, fade);
    SDL_Texture *texture = fade ? temporary.get() : frameTexture(frame, color);
    const SDL_FRect destination{float(bounds.x), float(bounds.y), float(bounds.w), float(bounds.h)};
    images.draw(texture, destination, nullptr, "Animation sprite");
}
