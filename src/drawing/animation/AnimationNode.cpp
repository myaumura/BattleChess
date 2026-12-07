// Recovered from Macintosh Battle Chess (1991).
// Prepare recovered animation nodes and resolve their assets.

#include "AnimationNode.h"
#include "../Animation.h"

namespace animation::detail {
    AnimationNode::Preparation AnimationNode::prepare(BCAnimation *animation, unsigned index) {
        *this = {};
        BCAnimNode *node = &animation->nodes[index];
        unsigned source = node->source;
        nodeIndex = index;
        type = node->type;
        spriteIndex = animation->spriteAt[source];
        typeId = animation->board[source] & 7;
        orientation = (animation->board[source] >> 3) & 7;
        target = node->dest;
        node->status = 1;
        if (skipFlatNode(animation, node))
            return Preparation::skipped;
        if (!prepareNode(animation, node))
            return Preparation::invalid;
        return Preparation::ready;
    }

    // Native decomposition of ACTIVATE (0x134cc); node preparation keeps callback order.
    bool AnimationNode::prepareWalk(BCAnimation *animation, BCAnimSprite *sprite,
                                    unsigned destination, bool halfOrientations) {
        if (destination >= 64)
            return false;
        sx = animation->anchorsX[sprite->square];
        sy = animation->anchorsY[sprite->square >> 3];
        tx = animation->anchorsX[destination];
        ty = animation->anchorsY[destination >> 3];
        sprite->square = destination;
        clip = resolveClip(animation, animation->flat ? -1 : typeId - 1,
                           animation->flat ? typeId + 16
                                           : (halfOrientations ? orientation >> 1 : orientation));
        timingStream = resolveTiming(animation, typeId, orientation);
        return true;
    }

    bool AnimationNode::prepareApproach(BCAnimation *animation, BCAnimSprite *sprite,
                                        const BCAnimNode *node, bool halfOrientations) {
        unsigned destination = node->dest;
        if (destination >= 64)
            return false;
        sprite->square = destination;
        tx = animation->anchorsX[destination];
        ty = animation->anchorsY[destination >> 3];
        if (node->arg == 1) {
            tx += 15;
            --ty;
            whole = orientation > 3 && orientation < 7;
        } else if (node->arg == 0) {
            tx -= 25;
            ty += 13;
        }
        clip =
            resolveClip(animation, typeId - 1, halfOrientations ? orientation >> 1 : orientation);
        timingStream = resolveTiming(animation, typeId, orientation);
        return true;
    }

    bool AnimationNode::prepareStand(BCAnimation *animation, unsigned source,
                                     unsigned destination) {
        if (destination >= 64)
            return false;
        side = 255;
        if (source != destination) {
            if (animation->combatState) {
                animation->combatState = 0;
                side = animation->spriteAt[destination];
                if (animation->flat && side < 32)
                    animation->sprites[side].visible = 0;
            }
            animation->board[destination] = animation->board[source];
            animation->board[source] = 0;
            animation->spriteAt[destination] = animation->spriteAt[source];
        }
        return true;
    }

    bool AnimationNode::prepareNode(BCAnimation *animation, const BCAnimNode *node) {
        unsigned source = node->source, destination = node->dest;
        BCAnimSprite *sprite = &animation->sprites[spriteIndex];
        int halfOrientations = typeId == 1 || typeId == 3 || typeId == 6;
        switch (type) {
        case kWalk:
            return prepareWalk(animation, sprite, destination, halfOrientations);
        case kHalfWalk:
        case kSlide:
            if (destination >= 8)
                return false;
            tx = animation->assets.offsetX[destination];
            ty = animation->assets.offsetY[destination];
            if (type == kHalfWalk) {
                clip = resolveClip(animation, typeId - 1,
                                   halfOrientations ? orientation >> 1 : orientation);
                timingStream = resolveTiming(animation, typeId, orientation);
            }
            break;
        case kApproach:
            return prepareApproach(animation, sprite, node, halfOrientations);
        case kTurn:
            animation->board[source] = (animation->board[source] & 0x47) | (destination << 3);
            break;
        case kStand:
            return prepareStand(animation, source, destination);
        case kTransform:
            clip = resolveClip(animation, typeId - 1, destination + 14);
            animation->board[source] =
                (animation->board[source] & 0x47) |
                (destination < 2 ? destination << 5 : (sprite->x < 161 ? 24 : 56));
            break;
        case kCombat:
            if (destination > 1)
                return false;
            side = destination;
            combat = animation->assets.combat[destination];
            timingStream = animation->assets.combatTiming[destination];
            if (!combat || !timingStream)
                return false;
            ++animation->combatState;
            break;
        }
        return true;
    }

    bool AnimationNode::skipFlatNode(BCAnimation *animation, const BCAnimNode *node) {
        if (!animation->flat)
            return false;
        if (type == kTurn || type == kHalfWalk || type == kTransform || type == kCombat) {
            if (type == kCombat)
                animation->combatState = 1;
            return true;
        }
        if (type == kApproach) {
            if (node->source == node->dest || node->arg < 2)
                return true;
            type = kWalk;
        }
        return false;
    }

    /* Native helper (no direct original address).
     * Purpose: Resolve a decoded animation clip through the host asset callback. */
    BCAnimClip AnimationNode::resolveClip(BCAnimation *animation, int group, int sequence) {
        BCAnimClip result = {0, 0};
        if (animation->assets.clip)
            result = animation->assets.clip(animation->assets.context, group, sequence);
        if (!result.count)
            animation->error = 1;
        return result;
    }
    /* Native helper (no direct original address).
     * Purpose: Resolve the timing stream selected by ACTIVATE (file offset 0x134cc). */
    const uint8_t *AnimationNode::resolveTiming(BCAnimation *animation, int type, int index) {
        const uint8_t *stream =
            animation->assets.timing
                ? animation->assets.timing(animation->assets.context, type, index)
                : 0;
        if (!stream && !animation->flat)
            animation->error = 1;
        return stream;
    }
} // namespace animation::detail
