// What the parts of the app give each other.
#include <stdbool.h>

// The game: src/main.c.
int zelda3_main(int argc, char **argv);
void Zelda3_Autosave(bool load);
bool Zelda3_StartsAgain(void);

// What main.c reads from SDL2 for the settings screen.
bool Host_Touched(void);
const char *Host_ControllerButton(void);
const char *Host_Controller(bool *nintendo);

// The app's own screens: Host.swift.
// Waits until the app has its scene: nothing shows before that.
void Host_WaitForScene(void);
// The setup before the game builds its data: the ROM screen when the game's folder has no
// zelda3.sfc, then the first settings.
void Host_Setup(void);
// Syncs the game's saves with iCloud, off the main thread, and waits up to `wait` seconds
// for the end. When the sync changed a save, the game loads its saves again.
void Host_SyncSaves(double wait);
// The settings screen: Settings.swift. The game's loop asks Host_WantsSettings each frame: on the
// iPad a touch on the game shows the gear button, and on the Apple TV the Siri Remote asks. The
// start menu's Settings entry asks the loop itself. Host_Settings shows the screen until the
// player closes it, and is true when the settings file changed.
bool Host_WantsSettings(void);
bool Host_Settings(void);
// The on-screen controls: TouchControls.swift. The joypad bits that are down, for each frame.
int Host_TouchButtons(void);
// The safe area at the left and the right of the game, in parts of the window's width.
void Host_SideInsets(float insets[2]);
// Vibrates the controllers: Rumble.swift. A strength from 0 to 1 for the heavy motor and for
// the light one, and a length. The game calls it from its loop, on the main thread.
void Host_Rumble(float low, float high, double seconds);
