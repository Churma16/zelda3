#include <jni.h>
#include <SDL.h>
#include <stdbool.h>

static volatile int g_touch_buttons;
static volatile int g_request_settings;
static JavaVM *g_jvm;
static jclass g_game_class;
static jmethodID g_show_settings;

int Host_TouchButtons(void) {
  return g_touch_buttons;
}

void Android_RequestSettings(void) {
  g_request_settings = 1;
}

bool Host_WantsSettings(void) {
  if (g_request_settings) {
    g_request_settings = 0;
    return true;
  }
  return false;
}

// Runs on the SDL thread. The Java side starts SettingsActivity and blocks this call until
// the screen closes; true means a setting changed and the game should start again.
bool Host_Settings(void) {
  if (!g_jvm || !g_game_class || !g_show_settings)
    return false;
  JNIEnv *env = NULL;
  bool attached = false;
  jint result = (*g_jvm)->GetEnv(g_jvm, (void **)&env, JNI_VERSION_1_6);
  if (result == JNI_EDETACHED) {
    if ((*g_jvm)->AttachCurrentThread(g_jvm, (void **)&env, NULL) != 0)
      return false;
    attached = true;
  } else if (result != JNI_OK) {
    return false;
  }
  jboolean changed = (*env)->CallStaticBooleanMethod(env, g_game_class, g_show_settings);
  if ((*env)->ExceptionCheck(env)) {
    (*env)->ExceptionClear(env);
    changed = JNI_FALSE;
  }
  if (attached)
    (*g_jvm)->DetachCurrentThread(g_jvm);
  return changed == JNI_TRUE;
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

JNIEXPORT jint JNICALL JNI_OnLoad(JavaVM *vm, void *reserved) {
  (void)reserved;
  g_jvm = vm;
  return JNI_VERSION_1_6;
}

JNIEXPORT void JNICALL
Java_com_churma_zelda3_GameActivity_nativeInit(JNIEnv *env, jclass clazz) {
  if (g_jvm == NULL)
    (*env)->GetJavaVM(env, &g_jvm);
  if (g_game_class == NULL) {
    g_game_class = (jclass)(*env)->NewGlobalRef(env, clazz);
    if (g_game_class) {
      g_show_settings = (*env)->GetStaticMethodID(env, g_game_class, "showSettingsBlocking", "()Z");
      if ((*env)->ExceptionCheck(env)) {
        (*env)->ExceptionClear(env);
        g_show_settings = NULL;
      }
    }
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

JNIEXPORT void JNICALL
Java_com_churma_zelda3_GameActivity_nativeRequestSettings(JNIEnv *env, jclass clazz) {
  (void)env;
  (void)clazz;
  Android_RequestSettings();
}
