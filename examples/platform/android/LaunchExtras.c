#include "LaunchExtras.h"

#include <android_native_app_glue.h>
#include <jni.h>

#include <stdbool.h>
#include <stdlib.h>
#include <string.h>

char* launchExtra(struct android_app* app, const char* name)
{
    JavaVM* vm = app->activity->vm;
    JNIEnv* env = NULL;
    // A thread that was not attached yet is detached again afterwards
    const bool attaching = (*vm)->GetEnv(vm, (void**)&env, JNI_VERSION_1_6) == JNI_EDETACHED;
    if (attaching && (*vm)->AttachCurrentThread(vm, &env, NULL) != JNI_OK) {
        return NULL;
    }

    char* value = NULL;
    jobject activity = app->activity->clazz;
    jclass activityClass = (*env)->GetObjectClass(env, activity);
    jmethodID getIntent = (*env)->GetMethodID(env, activityClass, "getIntent", "()Landroid/content/Intent;");
    jobject intent = (*env)->CallObjectMethod(env, activity, getIntent);
    if (intent) {
        jclass intentClass = (*env)->GetObjectClass(env, intent);
        jmethodID getStringExtra = (*env)->GetMethodID(env, intentClass, "getStringExtra", "(Ljava/lang/String;)Ljava/lang/String;");
        jstring key = (*env)->NewStringUTF(env, name);
        jstring extra = (jstring)(*env)->CallObjectMethod(env, intent, getStringExtra, key);
        if (extra) {
            const char* chars = (*env)->GetStringUTFChars(env, extra, NULL);
            value = strdup(chars);
            (*env)->ReleaseStringUTFChars(env, extra, chars);
            (*env)->DeleteLocalRef(env, extra);
        }
        (*env)->DeleteLocalRef(env, key);
        (*env)->DeleteLocalRef(env, intentClass);
        (*env)->DeleteLocalRef(env, intent);
    }
    (*env)->DeleteLocalRef(env, activityClass);

    if (attaching) {
        (*vm)->DetachCurrentThread(vm);
    }
    return value;
}
