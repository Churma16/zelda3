// The game inside the launcher. The one-app build links the game into the launcher's
// program (launcher/build-app.sh, which defines GAME_INSIDE).
//
// Runs the game and returns its exit code. argv[1] is the argument that asked for the
// game; the game gets the arguments after it.
int GameMode_Run(int argc, char **argv);

// Reads the controllers with the game's own SDL2, so a button gets the name that the game
// knows it by. Open them, ask for a press again and again, then close them.
void GameMode_OpenPads(void);
void GameMode_ClosePads(void);
// The button pressed since the last call, by its name in [GamepadMap]. "Stick" for the left
// stick, "" for none, NULL with no controller or no game inside.
const char *GameMode_PadPress(void);
