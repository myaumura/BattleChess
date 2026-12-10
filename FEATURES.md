# Features

BattleChess runs the recovered 1991 Macintosh game logic in a C++17 application using SDL3. The native port includes the original move rules, opening book and computer search, perspective and flat boards, movement and combat animations, sound effects, board setup, the 78-byte save format, and serial modem play.

Turn on **View → Show Legal Moves** to see a selected piece's legal destinations in either board view. Dots mark moves to empty squares, and rings mark captures, including en passant. The setting is off by default. Press Escape to clear the selection.

**Lichess → Load Puzzle…** replaces the current local board with a tactical position. BattleChess plays the puzzle reply after a correct move and takes back an incorrect move so you can try again. **Move → Show Hint** highlights the next move's starting and destination squares. Signed-in attempts submit one result after the first wrong move or a clean solve. Using a hint before that result makes it unrated. Guest attempts stay local.

Puzzle sync uses the `puzzle:read` and `puzzle:write` token scopes. If your token predates puzzle sync, use **Lichess → Forget Lichess Token**, then reconnect with a newly created token. If you connect through `BC_LICHESS_TOKEN`, replace the token there.

## Native extensions

**Moritz Lindner (@linde9821)** authored the fork changes below. The controls describe the current port.

| Feature | How it works |
|---|---|
| PGN export | **Actions → Export PGN…** writes the recorded moves. Games started from a custom position include a FEN tag. |
| PGN import and GIF export | **Actions → Import PGN…** opens the first game's main line at its final position. Use Take Back and Replay to step through it. **Export GIF…** records the recovered move, combat and checkmate animations at 2× and shows export progress. |
| Click-to-open menus | Click a heading and then an item, or press, drag and release as in the Macintosh game. |
| Both boards and move list | **View → Show Both Boards** displays the perspective and flat boards together. Play on either board or click a move in the list to review that position. The perspective view can grow by whole multiples as the window grows. |
| Bishop idle animations | **View → Idle Animations** enables pose-matched bishop fidgets during quiet human turns. |
| Lichess | Play casual games, challenge another player, play the Lichess AI, or find an opponent. The lobby shows active games and challenges. The menu supports draw, resign, and leave actions. Analysis opens the game in the browser. The recovered engine and hints are disabled during online play. |
| Board aids and full screen | Coordinates and captured pieces with material totals can be toggled in **View**. The window supports whole-pixel scaling and **F11** toggles full screen. |
| Board rotation and GIF viewpoint | **View → Rotate Board** turns the flat board. **Rotate for Player to Move** follows the human player or online side, and **Rotate 3D Board Too** turns the perspective board and its animations as well. Choose either side for each GIF. |
