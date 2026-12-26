#include <SDL.h>
#include <stdbool.h>
#include <stdio.h>
#include <unistd.h>

int zelda3_main(int argc, char **argv);
bool Zelda3_StartsAgain(void);

int SDL_main(int argc, char *argv[]) {
  if (argc >= 2 && argv[1] && argv[1][0]) {
    if (chdir(argv[1]) != 0)
      fprintf(stderr, "Could not enter the game folder: %s\n", argv[1]);
  }
  freopen("last_output.log", "w", stdout);
  freopen("last_output.log", "a", stderr);
  setvbuf(stdout, NULL, _IOLBF, 0);
  setvbuf(stderr, NULL, _IONBF, 0);
  fprintf(stderr, "Android start: argc=%d\n", argc);
  for (;;) {
    // [GamepadMap] names buttons by their place, as on an Xbox controller.
    SDL_SetHint(SDL_HINT_GAMECONTROLLER_USE_BUTTON_LABELS, "0");
    char *args[] = { (char *)"zelda3", NULL };
    int result = zelda3_main(1, args);
    if (!Zelda3_StartsAgain()) {
      fprintf(stderr, "zelda3_main returned %d\n", result);
      return result;
    }
    fprintf(stderr, "Android restart after settings change\n");
  }
}
