#ifndef BC_GAME_TEXTURES_H
#define BC_GAME_TEXTURES_H

#include "system/SDLHelpers.h"
#include <vector>

/* Renderer-owned artwork, loaded once and shared by every host drawing path. */
struct GameTextures {
    GameTextures(SDL_Renderer *, const fs::path &assets, bool check);
    Texture perspective{nullptr, SDL_DestroyTexture}, flatBoard{nullptr, SDL_DestroyTexture};
    std::vector<Texture> standing, flatPieces, promote;
};

#endif
