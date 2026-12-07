// Recovered from Macintosh Battle Chess (1991).
// Advance recovered animation frames, motion, and timing events.

#include "AnimationNode.h"
#include "../Animation.h"

namespace animation::detail {
    namespace {
        /* Native helper (no direct original address).
         * Purpose: Mirror RENDERSH coordinates (0x9c74) and ANIMSHAP ordering (0x9bc4) in native
         * sprite state. */
        void position(BCAnimation *animation, BCAnimSprite *sprite, int x, int y, uint32_t frame) {
            sprite->x = sprite->targetX = (int16_t)x;
            sprite->y = sprite->targetY = (int16_t)y;
            sprite->frame = frame;
            sprite->visible = 1;
            sprite->color = sprite->color != 0;
            sprite->order = ++animation->order;
        }
    } // namespace

    /* Original: CHECKTIM, file offset 0x15956.
     * Purpose: Consume frame delays and dispatch embedded sound commands. */
    int AnimationNode::timed(BCAnimation *animation) {
        if (delay) {
            --delay;
            return 0;
        }
        if (animation->flat)
            return 1;
        if (!timingStream) {
            animation->error = 1;
            return 0;
        }
        while (*timingStream > 127 && *timingStream != 255) {
            if (animation->assets.sound)
                animation->assets.sound(animation->assets.context, *timingStream & 15,
                                        animation->sprites[spriteIndex].color,
                                        (int)timingStream[1] - 64);
            timingStream += 2;
        }
        if (*timingStream != 255)
            delay = *timingStream++;
        return 1;
    }

    /* Original: HANDLEST, file offset 0x1553c.
     * Purpose: Render the standing sprite and fade the displaced capture sprite. */
    int AnimationNode::handleStand(BCAnimation *animation, BCAnimSprite *sprite) {
        if (!animation->assets.standing) {
            animation->error = 1;
            return 0;
        }
        position(animation, sprite, sprite->targetX, sprite->targetY,
                 animation->assets.standing(animation->assets.context, animation->board[target],
                                            animation->flat));
        if (side != 255 && !animation->flat) {
            if (animation->assets.fade)
                animation->assets.fade(animation->assets.context, side);
            else
                animation->error = 1;
        }
        return 1;
    }

    /* Original: HANDLECO, file offset 0x155f2.
     * Purpose: Advance both combat roles through their shared completion gate. */
    int AnimationNode::handleCombat(BCAnimation *animation, BCAnimSprite *sprite) {
        if (animation->combatState == 1)
            return 0;
        if (finished) {
            if (animation->combatState != 4)
                return 0;
            if (side) {
                sprite->targetX = animation->anchorsX[sprite->square] + 15;
                sprite->targetY = animation->anchorsY[sprite->square >> 3] - 1;
            }
            return 1;
        }
        if (!timed(animation))
            return 0;
        if (!started) {
            clip = *combat++;
            if (!clip.count) {
                finished = 1;
                ++animation->combatState;
                return 0;
            }
            frame = 0;
            started = 1;
            position(animation, sprite, animation->anchorsX[sprite->square],
                     animation->anchorsY[sprite->square >> 3] + (side ? 0 : 1), clip.first);
        } else
            position(animation, sprite, sprite->x, sprite->y, clip.first + frame);
        if (++frame == clip.count)
            started = 0;
        return 0;
    }

    /* Original: HANDLETU, file offset 0x151bc.
     * Purpose: Advance turning clips while retaining original timing and orientation steps. */
    int AnimationNode::handleTurn(BCAnimation *animation, BCAnimSprite *sprite) {
        if (turn && !timed(animation))
            return 0;
        if (!started) {
            if (!turn) {
                if (target == orientation)
                    return 1;
                turn = ((target - orientation) & 4) ? -1 : 1;
                if (typeId == 1 || typeId == 3 || typeId == 6)
                    turn *= 2;
            } else {
                unsigned next = (orientation + turn) & 7;
                if (next == target)
                    return 1;
                orientation = next;
            }
            unsigned sequence = orientation + (turn < 0 ? 16 : 8);
            if (typeId == 1 || typeId == 3 || typeId == 6)
                sequence >>= 1;
            clip = resolveClip(animation, typeId - 1, sequence);
            frame = 0;
            started = 1;
            position(animation, sprite, turn && k ? sprite->x : sprite->targetX,
                     turn && k ? sprite->y : sprite->targetY, clip.first);
            k = 1;
            timingStream = resolveTiming(animation, typeId, 8 + orientation * 2 + (turn >= 0));
            delay = 0;
            timed(animation);
        } else
            position(animation, sprite, sprite->x, sprite->y, clip.first + frame);
        if (++frame == clip.count)
            started = 0;
        return 0;
    }

    /* Original: HANDLETR, file offset 0x1508c.
     * Purpose: Render transformation frames using persistent then current coordinates. */
    int AnimationNode::handleTransform(BCAnimation *animation, BCAnimSprite *sprite) {
        position(animation, sprite, started ? sprite->x : sprite->targetX,
                 started ? sprite->y : sprite->targetY, clip.first + frame);
        started = 1;
        return ++frame == clip.count;
    }

    /* Original: HANDLEWA/HANDLEHW/HANDLECP/HANDLESL, file offsets
     * 0x14244/0x14576/0x14e4a/0x147a2.
     * Purpose: Advance shared interpolation with each node type's original endpoints. */
    int AnimationNode::handleMotion(BCAnimation *animation, BCAnimSprite *sprite) {
        if (!started) {
            started = 1;
            frame = 0;
            if (type == kWalk) {
                n = animation->flat ? 16 : clip.count;
                k = 1;
                position(animation, sprite, sx, sy, clip.first);
                return 0;
            }
            sx = sprite->targetX;
            sy = sprite->targetY;
            if (type == kSlide || type == kHalfWalk) {
                tx += sx;
                ty += sy;
            }
            n = type == kSlide ? 6 : (whole ? clip.count : clip.count / 2);
            k = 0;
            if (!n) {
                animation->error = 1;
                return 0;
            }
            if (type == kHalfWalk) {
                k = 1;
                position(animation, sprite, sx, sy, clip.first);
                frame = 1;
                if (k == n + 1) {
                    sprite->targetX = tx;
                    sprite->targetY = ty;
                    return 1;
                }
                return 0;
            }
        }
        if (type == kWalk) {
            if (k >= n) {
                sprite->targetX = tx;
                sprite->targetY = ty;
                return 1;
            }
            ++frame;
        }
        uint32_t frameId =
            type == kSlide ? sprite->frame : clip.first + (animation->flat ? 0 : frame);
        int step = k++;
        position(animation, sprite, coordinate(sx, tx, n, step), coordinate(sy, ty, n, step),
                 frameId);
        if (type != kWalk)
            ++frame;
        if ((type == kSlide || type == kHalfWalk) && k == n + 1) {
            sprite->targetX = tx;
            sprite->targetY = ty;
            return 1;
        }
        if (type == kApproach && k == n) {
            sprite->targetX = tx;
            sprite->targetY = ty;
            return 1;
        }
        return 0;
    }

    /* Native helper (no direct original address).
     * Purpose: Dispatch translated HANDLEWA (0x14244), HANDLETU (0x151bc), HANDLEST (0x1553c),
     * HANDLEHW (0x14576), HANDLECO (0x155f2), HANDLETR (0x1508c), HANDLECP (0x14e4a), and
     * HANDLESL (0x147a2). */
    int AnimationNode::advance(BCAnimation *animation) {
        BCAnimSprite *sprite = &animation->sprites[spriteIndex];
        switch (type) {
        case kStand:
            return handleStand(animation, sprite);
        case kCombat:
            return handleCombat(animation, sprite);
        case kTurn:
            return handleTurn(animation, sprite);
        }
        if (type == kSlide || type == kTransform) {
            if (delay) {
                --delay;
                return 0;
            }
        } else if (!timed(animation))
            return 0;
        if (type == kTransform)
            return handleTransform(animation, sprite);
        return handleMotion(animation, sprite);
    }
} // namespace animation::detail
