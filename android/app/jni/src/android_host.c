#include <jni.h>
#include <SDL.h>
#include <stdbool.h>

static volatile int g_touch_buttons;

int Host_TouchButtons(void) {
  return g_touch_buttons;
}

bool Host_WantsSettings(void) {
  return false;
}

bool Host_Settings(void) {
  return false;
}

void Host_SideInsets(float insets[2]) {
  insets[0] = 0.0f;
  insets[1] = 0.0f;
}

void Host_Rumble(float low, float high, double seconds) {
  Uint16 low_speed = (Uint16)(low * 65535.0f);
  Uint16 high_speed = (Uint16)(high * 65535.0f);
  Uint32 duration = (Uint32)(seconds * 1000.0);
  for (int i = 0; i < SDL_NumJoysticks(); i++) {
    SDL_GameController *controller = SDL_GameControllerFromInstanceID(SDL_JoystickGetDeviceInstanceID(i));
    if (controller)
      SDL_GameControllerRumble(controller, low_speed, high_speed, duration);
  }
}

JNIEXPORT void JNICALL
Java_com_churma_zelda3_GameActivity_nativeSetTouchButtons(JNIEnv *env, jclass clazz, jint mask) {
  (void)env;
  (void)clazz;
  g_touch_buttons = mask;
}

extern void Android_RequestSaveState(int slot);
extern void Android_RequestLoadState(int slot);
extern void Android_RequestCheat(int code);
extern void Android_SetInvincible(int on);
extern void Android_SetPaused(int on);

JNIEXPORT void JNICALL
Java_com_churma_zelda3_GameActivity_nativeSaveState(JNIEnv *env, jclass clazz, jint slot) {
  (void)env;
  (void)clazz;
  Android_RequestSaveState(slot);
}

JNIEXPORT void JNICALL
Java_com_churma_zelda3_GameActivity_nativeLoadState(JNIEnv *env, jclass clazz, jint slot) {
  (void)env;
  (void)clazz;
  Android_RequestLoadState(slot);
}

JNIEXPORT void JNICALL
Java_com_churma_zelda3_GameActivity_nativeCheat(JNIEnv *env, jclass clazz, jint code) {
  (void)env;
  (void)clazz;
  Android_RequestCheat(code);
}

JNIEXPORT void JNICALL
Java_com_churma_zelda3_GameActivity_nativeSetInvincible(JNIEnv *env, jclass clazz, jboolean on) {
  (void)env;
  (void)clazz;
  Android_SetInvincible(on ? 1 : 0);
}

JNIEXPORT void JNICALL
Java_com_churma_zelda3_GameActivity_nativeSetPaused(JNIEnv *env, jclass clazz, jboolean on) {
  (void)env;
  (void)clazz;
  Android_SetPaused(on ? 1 : 0);
}
