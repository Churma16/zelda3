// The start of the iPad app and the Apple TV app. SDL2 starts UIKit, then calls this main
// (SDL.h names it SDL_main).
#include <SDL.h>
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include "Host.h"

// Copies the settings template, zelda3.ini in the app, to the current folder.
static void CopyTemplate(void) {
  char path[4096];
  char *base = SDL_GetBasePath();
  snprintf(path, sizeof(path), "%szelda3.ini", base ? base : "");
  SDL_free(base);
  size_t size;
  void *data = SDL_LoadFile(path, &size);
  FILE *f = data ? fopen("zelda3.ini", "wb") : NULL;
  if (f) {
    fwrite(data, 1, size, f);
    fclose(f);
  }
  SDL_free(data);
}

// True while a finger or a pointer's button is down on the game. SDL2 gives a touch as the mouse.
bool Host_Touched(void) {
  return SDL_GetMouseState(NULL, NULL) != 0;
}

// The controller button that is down, by its name in [GamepadMap]. "" when none is down, NULL
// when no controller is connected. The settings screen asks while the game's loop stands still,
// so this reads the controllers itself.
const char *Host_ControllerButton(void) {
  // In the order of SDL_GameControllerButton.
  static const char *const kNames[] = { "A", "B", "X", "Y", "Back", "Guide", "Start", "L3", "R3", "Lb", "Rb",
                                        "DpadUp", "DpadDown", "DpadLeft", "DpadRight" };
  const char *name = NULL;
  SDL_GameControllerUpdate();
  for (int i = 0; i < SDL_NumJoysticks(); i++) {
    // The game opens a new controller in its loop, which stands still now.
    SDL_GameController *pad = SDL_GameControllerFromInstanceID(SDL_JoystickGetDeviceInstanceID(i));
    if (!pad && !(pad = SDL_GameControllerOpen(i)))
      continue;
    name = "";
    for (int b = 0; b < SDL_arraysize(kNames); b++)
      if (SDL_GameControllerGetButton(pad, b))
        return kNames[b];
    // The game takes a trigger as a button from this point on (HandleGamepadAxisInput in src/main.c).
    if (SDL_GameControllerGetAxis(pad, SDL_CONTROLLER_AXIS_TRIGGERLEFT) >= 16000)
      return "L2";
    if (SDL_GameControllerGetAxis(pad, SDL_CONTROLLER_AXIS_TRIGGERRIGHT) >= 16000)
      return "R2";
  }
  return name;
}

// The first controller's name, or NULL with no controller. `nintendo` gets true when the
// controller has Nintendo's letters: A at the right and X at the top.
const char *Host_Controller(bool *nintendo) {
  for (int i = 0; i < SDL_NumJoysticks(); i++) {
    if (!SDL_IsGameController(i))
      continue;
    SDL_GameControllerType type = SDL_GameControllerTypeForIndex(i);
    *nintendo = type == SDL_CONTROLLER_TYPE_NINTENDO_SWITCH_PRO || type == SDL_CONTROLLER_TYPE_NINTENDO_SWITCH_JOYCON_PAIR;
    return SDL_GameControllerNameForIndex(i);
  }
  return NULL;
}

// The game reads and writes its files in the current folder: the game's folder. Host.swift
// has the same folder as `gameFolder`.
#ifdef __TVOS__
// An Apple TV app has no Documents folder. Its caches folder is the only one that stays from
// one start to the next, and tvOS can empty it while the app does not run.
static const char kGameFolder[] = "Library/Caches";
#else
// It shows in the Files app, so the player can put files in it.
static const char kGameFolder[] = "Documents";
#endif

// Does the app's work and returns its exit code.
static int Run(char *program) {
  Host_WaitForScene();
  const char *home = getenv("HOME");
  if (!home || chdir(home) != 0 || chdir(kGameFolder) != 0) {
    SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "Zelda3", "The app has no folder for the game.", NULL);
    return 1;
  }
  CopyTemplate();
  if (access("zelda3_assets.dat", R_OK) != 0)
    Host_Setup();
  // The saves from the player's other devices. With a slow network the game starts without them.
  Host_SyncSaves(10);
  // The system can add arguments of its own. The game takes none here.
  char *args[] = { program, NULL };
  int result;
  // The settings screen ends the game to start it again with the new settings.
  do {
    // [GamepadMap] names a button by its place, as on an Xbox controller: B is at the right.
    // SDL2 names the buttons of a Switch controller by their letters (A is at the right) until
    // it has this hint, and SDL_Quit clears the hints.
    SDL_SetHint(SDL_HINT_GAMECONTROLLER_USE_BUTTON_LABELS, "0");
#ifdef __TVOS__
    // The Siri Remote is no controller of the game: it has too few buttons, and its Play/Pause
    // button opens the settings screen (Settings.swift).
    SDL_SetHint(SDL_HINT_TV_REMOTE_AS_JOYSTICK, "0");
#endif
    result = zelda3_main(1, args);
  } while (Zelda3_StartsAgain());
  return result;
}

int main(int argc, char **argv) {
  // SDL2 does not end the app when main returns: the app would stay open on a black screen.
  exit(Run(argv[0]));
}
