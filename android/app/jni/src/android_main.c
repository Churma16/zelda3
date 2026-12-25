#include <SDL.h>
#include <stdio.h>
#include <unistd.h>

int zelda3_main(int argc, char **argv);

int SDL_main(int argc, char *argv[]) {
  if (argc >= 2 && argv[1] && argv[1][0]) {
    if (chdir(argv[1]) != 0)
      fprintf(stderr, "Could not enter the game folder: %s\n", argv[1]);
  }
  char *args[] = { (char *)"zelda3", NULL };
  return zelda3_main(1, args);
}
