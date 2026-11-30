#ifndef GFX_EXAMPLES_ANDROID_LAUNCH_EXTRAS_H
#define GFX_EXAMPLES_ANDROID_LAUNCH_EXTRAS_H

struct android_app;

#ifdef __cplusplus
extern "C" {
#endif

// The string extra `name` of the intent that started the activity (adb shell am start -e <name> <value>); NULL when
// absent. The caller frees it
char* launchExtra(struct android_app* app, const char* name);

#ifdef __cplusplus
}
#endif

#endif // GFX_EXAMPLES_ANDROID_LAUNCH_EXTRAS_H
