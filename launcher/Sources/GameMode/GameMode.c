#include "GameMode.h"
#include <stdio.h>

#ifdef GAME_INSIDE
#include <SDL.h>

int zelda3_main(int argc, char **argv);  // the game: main() of src/main.c
#endif

int GameMode_Run(int argc, char **argv) {
#ifdef GAME_INSIDE
  argv[1] = argv[0];
  return zelda3_main(argc - 1, argv + 1);
#else
  fprintf(stderr, "This launcher has no game inside. launcher/build-app.sh builds the one that has.\n");
  return 1;
#endif
}

void GameMode_OpenPads(void) {
#ifdef GAME_INSIDE
  // Else SDL2 takes SIGTERM and SIGINT, and they no longer end the launcher.
  SDL_SetHint(SDL_HINT_NO_SIGNAL_HANDLERS, "1");
  SDL_Init(SDL_INIT_GAMECONTROLLER);
#endif
}

void GameMode_ClosePads(void) {
#ifdef GAME_INSIDE
  SDL_Quit();
#endif
}

const char *GameMode_PadPress(void) {
  const char *press = NULL;
#ifdef GAME_INSIDE
  // In the order of SDL_GameControllerButton and SDL_GameControllerAxis.
  static const char *const kButtons[] = { "A", "B", "X", "Y", "Back", "Guide", "Start", "L3", "R3", "Lb", "Rb",
                                          "DpadUp", "DpadDown", "DpadLeft", "DpadRight" };
  static const char *const kAxes[SDL_CONTROLLER_AXIS_MAX] = { "Stick", "Stick", NULL, NULL, "L2", "R2" };
  for (SDL_Event e; SDL_PollEvent(&e); ) {
    if (e.type == SDL_CONTROLLERDEVICEADDED)
      SDL_GameControllerOpen(e.cdevice.which);
    else if (e.type == SDL_CONTROLLERBUTTONDOWN && e.cbutton.button < SDL_arraysize(kButtons))
      press = kButtons[e.cbutton.button];
    else if (e.type == SDL_CONTROLLERAXISMOTION && SDL_abs(e.caxis.value) >= 16000 && !press)
      press = kAxes[e.caxis.axis];
  }
  for (int i = 0; i < SDL_NumJoysticks() && !press; i++)
    if (SDL_IsGameController(i))
      press = "";
#endif
  return press;
}
