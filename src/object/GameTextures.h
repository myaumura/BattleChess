#ifndef BC_GAME_TEXTURES_H
#define BC_GAME_TEXTURES_H

#include "system/SDLHelpers.h"
#include <vector>

/* Piece and promotion artwork loaded once for the application. */
struct GameTextures {
    GameTextures(SDL_Renderer *, const fs::path &assets, bool check);
    std::vector<Texture> standing, flatPieces, promote;
};

#endif
