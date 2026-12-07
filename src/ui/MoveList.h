#ifndef BC_MOVE_LIST_H
#define BC_MOVE_LIST_H

#include "Game.h"
#include <SDL3/SDL_rect.h>
#include <optional>
#include <string>
#include <vector>

struct SDL_Renderer;
struct GameSession;

class MoveList {
  public:
    struct Token {
        std::string text;
        int ply; // Move index, or -1 for a move number.
        int x, row, width;
    };

    const std::vector<std::string> &moves(const GameSession &session);

    // area is the move list in logical pixels, with a whole number of rows.
    std::vector<Token> tokens(const GameSession &session, SDL_Rect area);
    void draw(SDL_Renderer *renderer, const GameSession &session, SDL_Rect area);
    std::optional<size_t> moveCountAt(const GameSession &session, SDL_Rect area, int x, int y);

  private:
    std::vector<game::BCGame> line;
    std::vector<std::string> san;
};

#endif
