#include "drawing/AnimationHost.h"
#include "animation_data.hpp"
#include "AnimationPlan.h"
#include "original.hpp"
#include "Presentation.h"
#include <algorithm>
#include <cstdio>
#include <fstream>
#include <iterator>
#include <stdexcept>
#include <string>
#include <cstring>

namespace {
    // Native platform adapter (no direct original address): report an SDL operation failure to the
    // host.
    void checkSDL(bool ok, const char *what) {
        if (!ok)
            throw std::runtime_error(std::string(what) + ": " + SDL_GetError());
    }

    // Native platform adapter (no direct original address): resolve a recovered animation group and
    // sequence in the generated catalog.
    animation::BCAnimClip lookupClip(const char *name, int sequence) {
        for (auto &groupData : animation_groups)
            if (std::strcmp(name, groupData.name) == 0) {
                if (sequence < 0 || unsigned(sequence) >= groupData.count)
                    throw std::runtime_error("Invalid sequence in " + std::string(name));
                auto clipData = animation_clips[groupData.first + sequence];
                return {clipData.first, uint16_t(clipData.count)};
            }
        throw std::runtime_error("Missing animation group " + std::string(name));
    }
} // namespace

// Native platform adapter (no direct original address): load an extracted binary asset from
// disk.
std::vector<uint8_t> AnimationHost::readAsset(const std::filesystem::path &path) {
    std::ifstream file(path, std::ios::binary);
    if (!file)
        throw std::runtime_error("Missing " + path.string());
    return {(std::istreambuf_iterator<char>(file)), {}};
}

// Native platform adapter (no direct original address): load extracted animation pixels and board
// textures, and validate their bounds.
AnimationHost::AnimationHost(SDL_Renderer *rendererPtr, const std::filesystem::path &assetsPath,
                             const std::filesystem::path &pixelFile, uint32_t &sharedRandomState)
    : renderer(rendererPtr), assets(assetsPath), randomState(sharedRandomState) {
    loadFramePixels(pixelFile);
    loadBackgrounds();
    for (int i = 0; i < 16; ++i)
        fadeMasks[i] = uint16_t(animation_fade_masks[i]);
}

void AnimationHost::loadFramePixels(const std::filesystem::path &pixelFile) {
    pixels = readAsset(pixelFile);
    textures.resize(std::size(animation_frames) * 2, nullptr);
    for (auto &frameData : animation_frames)
        if (frameData.width < 0 || frameData.height < 0 ||
            uint64_t(frameData.offset) + uint64_t(frameData.width) * frameData.height >
                pixels.size())
            throw std::runtime_error("Invalid animation pixel span");
}

void AnimationHost::loadBackgrounds() {
    for (int viewIndex = 0; viewIndex < 2; ++viewIndex) {
        auto path = assets / "external_graphics/screens" /
                    (viewIndex ? "flat_board.png" : "perspective_board.png");
        SDL_Surface *surface = SDL_LoadPNG(path.string().c_str());
        checkSDL(surface, "Board image");
        background[viewIndex] = SDL_CreateTextureFromSurface(renderer, surface);
        SDL_DestroySurface(surface);
        checkSDL(background[viewIndex], "Board texture");
        SDL_SetTextureScaleMode(background[viewIndex], SDL_SCALEMODE_NEAREST);
    }
}

// Native platform adapter (no direct original address): release SDL textures and the playback
// stream owned by this host.
AnimationHost::~AnimationHost() {
    for (auto *t : textures)
        SDL_DestroyTexture(t);
    for (auto *t : background)
        SDL_DestroyTexture(t);
    SDL_DestroyAudioStream(audio);
}

// Native platform adapter (no direct original address): translate runtime clip requests into
// generated catalog entries.
animation::BCAnimClip AnimationHost::clip(void *, int group, int sequence) {
    if (group == -1)
        return lookupClip("flat_pieces", sequence - 17);
    char name[24];
    std::snprintf(name, sizeof name, "move_%02d", group);
    return lookupClip(name, sequence);
}

// Native platform adapter (no direct original address): expose recovered movement timing bytes to
// the animation runtime.
const uint8_t *AnimationHost::timing(void *, int displayType, int stepIndex) {
    if (displayType < 1 || displayType > 6 || stepIndex < 0 || stepIndex >= 24)
        throw std::runtime_error("Invalid movement timing");
    return animation_script_bytes + move_timing[(displayType - 1) * 24 + stepIndex].offset;
}

// Native platform adapter (no direct original address): select the standing frame for a board byte
// and view mode.
uint32_t AnimationHost::standing(void *, uint8_t displayByte, int flat) {
    int shape = (flat ? flat_shapes : perspective_shapes)[displayByte & 63] - 17;
    return lookupClip(flat ? "flat_pieces" : "standing", shape).first;
}

// Native platform adapter (no direct original address): check whether the current scene can
// preserve its sprite state for a move.
bool AnimationHost::displays(const recoveredCore::Position &position, bool flat) const {
    bool mirrored = mirror3D && !flat;
    if (!ready || scene.flat != flat || sceneMirrored != mirrored)
        return false;
    uint8_t board[64];
    recoveredCore::Position shown = mirrored ? mirroredPosition(position) : position;
    recoveredCore::setupDisplayBoard(&shown, board);
    for (int i = 0; i < 64; ++i)
        if ((board[i] & 0x47) != (scene.board[i] & 0x47))
            return false;
    return true;
}

// Native platform adapter (no direct original address): initialize a move and split compound moves
// for sequential playback.
void AnimationHost::begin(const recoveredCore::Position &position, game::BCMove move, bool flat) {
    if (running)
        throw std::runtime_error("Animation already active");
    bool preserve = displays(position, flat);
    bool mirrored = mirror3D && !flat;
    if (!preserve) {
        animation::reset(&scene);
        scene.flat = flat;
        recoveredCore::Position shown = mirrored ? mirroredPosition(position) : position;
        recoveredCore::setupDisplayBoard(&shown, scene.board);
    }
    // Split in real board space: castling picks its rook by file, which mirroring changes.
    moveCount = animationPlan::splitMove(move, subMoves);
    if (!moveCount)
        throw std::runtime_error("Invalid animation move");
    if (mirrored)
        for (size_t i = 0; i < moveCount; ++i)
            subMoves[i] = mirroredMove(subMoves[i]);
    sceneMirrored = mirrored;
    moveIndex = 0;
    running = true;
    ready = true;
    originalMove = mirrored ? mirroredMove(move) : move;
    plan(preserve);
    previousHostTicks = scene.previousTicks;
    pendingTicks = 0;
}

// Native platform adapter (no direct original address): bind extracted assets and sprite state to
// the recovered animation graph.
void AnimationHost::plan(bool preserve) {
    animation::BCAnimation previous = scene;
    uint8_t board[64];
    std::memcpy(board, scene.board, 64);
    bool flat = scene.flat;
    animation::reset(&scene);
    scene.flat = flat;
    std::memcpy(scene.board, board, 64);
    bindRuntimeAssets(flat);
    initializeSprites(previous, board, flat, preserve);

    animationPlan::BCAnimationPlan graph{};
    if (!animationPlan::build(&graph, board, subMoves[moveIndex]))
        throw std::runtime_error("Original animation graph could not be built");
    static_assert(sizeof(graph.nodes) == sizeof(scene.nodes));
    std::memcpy(scene.nodes, graph.nodes, sizeof(scene.nodes));
    configureCombat(board);

    scene.previousTicks = fast ? 0 : uint32_t(SDL_GetTicks() * 60 / 1000);
    if (animation::activate(&scene, graph.root) < 0)
        throw std::runtime_error("Animation activation failed");
}

void AnimationHost::bindRuntimeAssets(bool flat) {
    scene.assets.context = this;
    scene.assets.clip = clip;
    scene.assets.timing = timing;
    scene.assets.standing = standing;
    scene.assets.sound = sound;
    scene.assets.fade = fade;
    for (int i = 0; i < 8; ++i) {
        scene.assets.offsetX[i] = int8_t(animation_offset_x[i]);
        scene.assets.offsetY[i] = int8_t(animation_offset_y[i]);
        scene.anchorsY[i] = int16_t((flat ? flat_y : perspective_y)[i]);
    }
}

void AnimationHost::initializeSprites(const animation::BCAnimation &previous, const uint8_t *board,
                                      bool flat, bool preserve) {
    if (preserve) {
        std::memcpy(scene.sprites, previous.sprites, sizeof(scene.sprites));
        std::memcpy(scene.spriteAt, previous.spriteAt, sizeof(scene.spriteAt));
        scene.order = previous.order;
    }
    unsigned spriteIndex = 0;
    for (int displaySquare = 0; displaySquare < 64; ++displaySquare) {
        scene.anchorsX[displaySquare] = int16_t((flat ? flat_x : perspective_x)[displaySquare]);
        if (preserve || !board[displaySquare])
            continue;
        scene.spriteAt[displaySquare] = spriteIndex;
        auto &sprite = scene.sprites[spriteIndex++];
        sprite.x = sprite.targetX = scene.anchorsX[displaySquare];
        sprite.y = sprite.targetY = scene.anchorsY[displaySquare >> 3];
        sprite.frame = standing(this, board[displaySquare], flat);
        sprite.color = (board[displaySquare] & 64) != 0;
        sprite.square = displaySquare;
        sprite.visible = 1;
        sprite.order = ++scene.order;
    }
}

void AnimationHost::configureCombat(const uint8_t *board) {
    int role0Type = 0, role1Type = 0;
    for (auto &node : scene.nodes)
        if (node.type == animation::kCombat) {
            if (node.dest == 0)
                role0Type = board[node.source] & 7;
            else
                role1Type = board[node.source] & 7;
        }
    if (role0Type && role1Type)
        for (int role = 0; role < 2; ++role)
            configureCombatRole(role, role0Type, role1Type);
}

void AnimationHost::configureCombatRole(int role, int role0Type, int role1Type) {
    int pieceType = role ? role1Type : role0Type;
    int selectionIndex =
        role ? 36 + (role1Type - 1) * 6 + role0Type - 1 : (role0Type - 1) * 6 + role1Type - 1;
    combat[role].clear();
    auto selection = combat_selection[selectionIndex];
    for (unsigned clipIndex = 0; clipIndex + 1 < selection.count; ++clipIndex)
        combat[role].push_back(lookupClip(animation_combat_groups[role * 6 + pieceType - 1],
                                          animation_script_bytes[selection.offset + clipIndex]));
    combat[role].push_back({0, 0});
    scene.assets.combat[role] = combat[role].data();
    scene.assets.combatTiming[role] = animation_script_bytes + combat_timing[selectionIndex].offset;
}

// Native platform adapter (no direct original address): advance the runtime, continue compound
// moves, and update promotion artwork.
void AnimationHost::tick(uint32_t ticks) {
    if (!running)
        return;
    // Native speed control: retain HANDLEAL's original six-tick gate at 1x.
    uint64_t passes = 1;
    const double rate = playbackSpeed();
    if (!fast && rate > 1) {
        pendingTicks += uint32_t(ticks - previousHostTicks) * rate;
        passes = uint64_t(pendingTicks / 6);
        pendingTicks -= passes * 6;
    }
    previousHostTicks = ticks;
    while (running && passes) {
        --passes;
        int result = animation::step(&scene, fast || rate == 1 ? ticks : scene.previousTicks + 6);
        if (result < 0)
            throw std::runtime_error("Original animation runtime rejected data");
        if (result == 1) {
            if (++moveIndex < moveCount)
                plan(true);
            else
                finishMove();
        }
    }
}

void AnimationHost::finishMove() {
    running = false;
    if (originalMove.special && originalMove.piece != 1 && originalMove.piece != 6) {
        int destination = presentation::engineToDisplay(originalMove.to);
        auto &sprite = scene.sprites[scene.spriteAt[destination]];
        recoveredCore::Position promoted{};
        recoveredCore::insertPiece(&promoted, originalMove.piece, sprite.color ? 0 : 1,
                                   originalMove.to);
        uint8_t board[64];
        recoveredCore::setupDisplayBoard(&promoted, board);
        scene.board[destination] = board[destination];
        sprite.frame = standing(this, board[destination], scene.flat);
        sprite.order = ++scene.order;
    }
}

// Native platform adapter (no direct original address): invalidate playback state and stop queued
// host audio.
void AnimationHost::cancel() {
    running = false;
    ready = false;
    moveCount = 0;
    SDL_DestroyAudioStream(audio);
    audio = nullptr;
}

// Native platform adapter (no direct original address): drive playback without delays for a bounded
// recording or verification run.
void AnimationHost::finishImmediately(const std::function<void()> &afterStep) {
    struct RestoreSpeed {
        bool &fast;
        bool previous;
        ~RestoreSpeed() {
            fast = previous;
        }
    } restore{fast, fast};
    fast = true;
    for (unsigned i = 0; running && i < 20000; ++i) {
        tick(scene.previousTicks + 6);
        if (afterStep)
            afterStep();
    }
    if (running)
        throw std::runtime_error("Animation did not terminate");
}

// Native platform adapter (no direct original address): convert indexed frames to SDL textures,
// applying the recovered fade masks before recoloring.
SDL_Texture *AnimationHost::getTexture(unsigned frame, unsigned color) {
    if (frame >= std::size(animation_frames))
        throw std::runtime_error("Animation frame outside catalog");
    unsigned textureKey = frame * 2 + (color != 0);
    if (textures[textureKey] && fadingSprite < 0)
        return textures[textureKey];
    auto frameData = animation_frames[frame];
    SDL_Surface *surface =
        SDL_CreateSurface(frameData.width, frameData.height, SDL_PIXELFORMAT_RGBA32);
    checkSDL(surface, "Animation surface");
    fillFrameSurface(surface, frame, color);
    SDL_Texture *texture = SDL_CreateTextureFromSurface(renderer, surface);
    SDL_DestroySurface(surface);
    checkSDL(texture, "Animation texture");
    SDL_SetTextureScaleMode(texture, SDL_SCALEMODE_NEAREST);
    if (fadingSprite < 0)
        textures[textureKey] = texture;
    return texture;
}

void AnimationHost::fillFrameSurface(SDL_Surface *surface, unsigned frame, unsigned color) {
    auto frameData = animation_frames[frame];
    // Original fade ORs 16-bit words in the padded 2-bit shape, before side recoloring.
    int stride = ((frameData.width + 7) >> 2) & ~1;
    for (int y = 0; y < frameData.height; ++y)
        for (int x = 0; x < frameData.width; ++x) {
            uint8_t pixel = pixels[frameData.offset + y * frameData.width + x];
            if (fadingSprite >= 0) {
                int wordIndex = (y * stride + x / 4) / 2;
                int bitShift = 14 - 2 * (x % 8);
                for (int phaseIndex = 0; phaseIndex <= fadePhase; ++phaseIndex)
                    pixel |= (uint16_t(~fadeMasks[(phaseIndex + wordIndex) & 15]) >> bitShift) & 3;
            }
            pixel = presentation::pixel(pixel, color ? 0 : 1);
            auto *rgba = static_cast<uint8_t *>(surface->pixels) + y * surface->pitch + 4 * x;
            rgba[0] = rgba[1] = rgba[2] = pixel == 1 ? 0 : 255;
            rgba[3] = pixel == 3 ? 0 : 255;
        }
}

// Native platform adapter (no direct original address): paint the board and visible sprites in
// their depth order.
void AnimationHost::draw(bool backdrop, int idleSquare, unsigned idleFrame) {
    SDL_Rect viewport{0, 20, 512, 330};
    checkSDL(SDL_SetRenderClipRect(renderer, &viewport), "Animation clipping");
    if (backdrop)
        drawBackdrop();
    for (unsigned spriteIndex : spriteDrawOrder()) {
        const auto &sprite = scene.sprites[spriteIndex];
        if (sprite.square == idleSquare)
            drawFrame(idleFrame, sprite.color, sprite.x, sprite.y);
        else
            drawSprite(spriteIndex);
    }
    checkSDL(SDL_SetRenderClipRect(renderer, nullptr), "Restore clipping");
}

void AnimationHost::drawBackdrop() {
    SDL_FRect src{0, 0, 512, 330}, dst{0, 20, 512, 330};
    checkSDL(SDL_RenderTexture(renderer, background[scene.flat], &src, &dst), "Animation backdrop");
}

std::vector<unsigned> AnimationHost::spriteDrawOrder() const {
    std::vector<unsigned> order;
    for (unsigned i = 0; i < 32; ++i)
        if (scene.sprites[i].visible)
            order.push_back(i);
    // Native platform adapter (no direct original address): compare sprite depth and preserve the
    // recovered overlap priority.
    std::stable_sort(order.begin(), order.end(), [&](unsigned leftIndex, unsigned rightIndex) {
        auto &leftSprite = scene.sprites[leftIndex];
        auto &rightSprite = scene.sprites[rightIndex];
        return leftSprite.y < rightSprite.y ||
               (leftSprite.y == rightSprite.y && leftSprite.order > rightSprite.order);
    });
    return order;
}

void AnimationHost::drawFrame(unsigned frame, bool white, int x, int y) {
    int savedFadingSprite = fadingSprite;
    fadingSprite = -1; // Cached, unfaded texture.
    auto *texture = getTexture(frame, white);
    fadingSprite = savedFadingSprite;
    auto frameData = animation_frames[frame];
    SDL_FRect destination{float(x - frameData.hx), float(20 + y - frameData.hy),
                          float(frameData.width), float(frameData.height)};
    checkSDL(SDL_RenderTexture(renderer, texture, nullptr, &destination), "Idle frame");
}

recoveredCore::Position AnimationHost::mirroredPosition(const recoveredCore::Position &position) {
    recoveredCore::Position mirrored{};
    for (unsigned square = 0; square < 0x78; ++square)
        if (!(square & 0x88)) {
            recoveredCore::Square cell = position.board[square];
            cell.side ^= 1;
            mirrored.board[0x77 - square] = cell;
        }
    mirrored.side = position.side ^ 1;
    mirrored.opponent = position.opponent ^ 1;
    return mirrored;
}

game::BCMove AnimationHost::mirroredMove(game::BCMove move) {
    move.to = uint16_t(0x77 - move.to);
    move.from = uint16_t(0x77 - move.from);
    return move;
}

int AnimationHost::mirrorFlatAxis(int value, bool vertical) {
    const int *anchors = vertical ? flat_y : flat_x; // First row of flat_x: the columns.
    int segment = 0;
    while (segment < 6 && value > anchors[segment + 1])
        ++segment;
    double t = double(value - anchors[segment]) / (anchors[segment + 1] - anchors[segment]);
    double mirrored = anchors[7 - segment] + t * (anchors[6 - segment] - anchors[7 - segment]);
    return int(mirrored < 0 ? mirrored - 0.5 : mirrored + 0.5);
}

void AnimationHost::drawSprite(unsigned spriteIndex) {
    auto &sprite = scene.sprites[spriteIndex];
    auto frameData = animation_frames[sprite.frame];
    int savedFadingSprite = fadingSprite;
    if (int(spriteIndex) != fadingSprite)
        fadingSprite = -1;
    // A mirrored scene swapped the sides for planning; draw each piece in its real color.
    auto *texture = getTexture(sprite.frame, sprite.color ^ unsigned(sceneMirrored && !scene.flat));
    bool temporaryTexture = fadingSprite >= 0;
    fadingSprite = savedFadingSprite;
    int x = sprite.x, y = sprite.y;
    if (mirrorFlat && scene.flat) {
        x = mirrorFlatAxis(x, false);
        y = mirrorFlatAxis(y, true);
    }
    SDL_FRect destination{float(x - frameData.hx), float(20 + y - frameData.hy),
                          float(frameData.width), float(frameData.height)};
    checkSDL(SDL_RenderTexture(renderer, texture, nullptr, &destination), "Animation sprite");
    if (temporaryTexture)
        SDL_DestroyTexture(texture);
}

// Native platform adapter (no direct original address): render the sixteen-step disappearance
// through SDL. Related FADESHAP starts at file offset 0xbc7a (tools/3rd-party/dump.log); host
// timing and presentation are native.
void AnimationHost::fade(void *context, unsigned sprite) {
    auto &self = *static_cast<AnimationHost *>(context);
    if (sprite >= 32)
        throw std::runtime_error("Invalid fade sprite");
    self.shuffleFadeMasks();
    self.fadingSprite = int(sprite);
    for (int fadePhase = 0; fadePhase < 16; ++fadePhase) {
        self.fadePhase = fadePhase;
        self.scene.sprites[sprite].order = ++self.scene.order;
        if (self.fadeFrame)
            self.fadeFrame();
        else if (!self.fast)
            self.presentFadeFrame();
    }
    self.scene.sprites[sprite].visible = 0;
    self.fadingSprite = -1;
    self.fadePhase = -1;
    // Fade playback already consumed its wall time; do not advance the graph again for it.
    if (!self.fast && self.playbackSpeed() > 1)
        self.previousHostTicks = uint32_t(SDL_GetTicks() * 60 / 1000);
}

void AnimationHost::shuffleFadeMasks() {
    for (unsigned maskIndex = 0; maskIndex < 15; ++maskIndex) {
        randomState = randomState * 0x41c64e6d + 0x3039;
        unsigned swapIndex = maskIndex + 1 + ((randomState >> 16) & 0x7fff) % (15 - maskIndex);
        std::swap(fadeMasks[maskIndex], fadeMasks[swapIndex]);
    }
}

void AnimationHost::presentFadeFrame() {
    auto begin = SDL_GetTicks();
    if (presentFrame)
        presentFrame();
    else {
        draw();
        checkSDL(SDL_RenderPresent(renderer), "Fade present");
    }
    auto elapsed = SDL_GetTicks() - begin;
    unsigned delay = unsigned(167 / playbackSpeed());
    if (elapsed < delay)
        SDL_Delay(delay - Uint32(elapsed));
}
