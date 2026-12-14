/* Test SDL's real JNI registration and activity startup without a Java VM.
   This file belongs to the headless Android probes only. SPDX-License-Identifier: Zlib */
#undef NDEBUG
#define SDL_MAIN_HANDLED
#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>
#include <assert.h>
#include <jni.h>
#include <android/asset_manager_jni.h>
#include <stdio.h>
#include <stdarg.h>
#include <stdlib.h>
#include <string.h>

typedef void (*ActivityCall)(JNIEnv *, jclass);
typedef jstring (*VersionCall)(JNIEnv *, jclass);
static struct {
    jclass owner;
    ActivityCall call;
} setup[3];
static int classes, entries, callbacks, setups;
static ActivityCall resume;
static VersionCall get_version;
static char version[24];

static jclass find_class(JNIEnv *env, const char *name)
{
    assert(env && name);
    if (!strcmp(name, "android/content/IntentFilter")) {
        return (jclass)name;
    }
    assert(!strncmp(name, "org/libsdl/app/", 15));
    ++classes;
    return (jclass)name;
}

static jint register_methods(JNIEnv *env, jclass owner, const JNINativeMethod *methods, jint count)
{
    assert(env && owner && count > 0);
    for (int i = 0; i < count; ++i) {
        const JNINativeMethod *m = methods + i;
        assert(m->name && m->signature && m->fnPtr);
        ++entries;
#ifdef PRINT_JNI
        printf("native %s %s %s\n", (const char *)owner, m->name, m->signature);
#endif
        if (!strcmp(m->name, "nativeSetupJNI")) {
            assert(setups < 3 && !strcmp(m->signature, "()V"));
            setup[setups].owner = owner;
            setup[setups++].call = (ActivityCall)m->fnPtr;
        } else if (!strcmp(m->name, "nativeResume")) {
            assert(!strcmp(m->signature, "()V"));
            resume = (ActivityCall)m->fnPtr;
        } else if (!strcmp(m->name, "nativeGetVersion")) {
            assert(!strcmp(m->signature, "()Ljava/lang/String;"));
            get_version = (VersionCall)m->fnPtr;
        }
    }
    return JNI_OK;
}

static jmethodID lookup(JNIEnv *env, jclass owner, const char *name, const char *signature)
{
    assert(env && owner && name && signature);
#ifdef PRINT_JNI
    printf("static %s %s %s\n", (const char *)owner, name, signature);
#endif
    ++callbacks;
    return (jmethodID)name;
}

static jboolean query(JNIEnv *env, jclass owner, jmethodID method, ...)
{
    assert(env && owner && method);
    assert(!strcmp((const char *)method, "getManifestEnvironmentVariables"));
    return JNI_TRUE;
}

/* No physical devices are connected to the headless activity. Virtual
   devices in testautomation are still enumerated by the real SDL driver. */
static void poll_devices(JNIEnv *env, jclass owner, jmethodID method, ...)
{
    assert(env && owner && method);
    const char *name = (const char *)method;
    assert(!strcmp(name, "pollInputDevices") || !strcmp(name, "pollHapticDevices"));
}

static jstring new_string(JNIEnv *env, const char *text)
{
    assert(env && text);
    if (!strcmp(text, "android.intent.action.BATTERY_CHANGED") ||
        !strcmp(text, "plugged") || !strcmp(text, "status") || !strcmp(text, "present") ||
        !strcmp(text, "level") || !strcmp(text, "scale")) {
        return (jstring)text;
    }
    assert(strlen(text) < sizeof(version));
    strcpy(version, text);
    return (jstring)version;
}

static jobject global_ref(JNIEnv *env, jobject object)
{
    assert(env && object);
    return object;
}

/* Supply an application-private files directory for the joystick database.
   The test runner sets HOME to a fresh directory for each invocation. */
static jint push_frame(JNIEnv *e, jint capacity) { return JNI_OK; }
static jobject pop_frame(JNIEnv *e, jobject result) { return result; }
static jboolean exception_check(JNIEnv *e) { return JNI_FALSE; }
static jthrowable no_exception(JNIEnv *e) { return NULL; }
static jobject context(JNIEnv *e, jclass owner, jmethodID method, ...)
{
    assert(!strcmp((const char *)method, "getContext"));
    return (jobject)"activity";
}

static jclass object_class(JNIEnv *e, jobject object) { return (jclass)object; }
static jmethodID method_lookup(JNIEnv *e, jclass owner, const char *name, const char *signature)
{
    assert((!strcmp(name, "getPackageResourcePath") && !strcmp(signature, "()Ljava/lang/String;")) ||
           (!strcmp(name, "<init>") && !strcmp(signature, "(Ljava/lang/String;)V")) ||
           (!strcmp(name, "registerReceiver") && !strcmp(signature,
            "(Landroid/content/BroadcastReceiver;Landroid/content/IntentFilter;)Landroid/content/Intent;")) ||
           (!strcmp(name, "getIntExtra") && !strcmp(signature, "(Ljava/lang/String;I)I")) ||
           (!strcmp(name, "getBooleanExtra") && !strcmp(signature, "(Ljava/lang/String;Z)Z")) ||
           (!strcmp(name, "getAssets") && !strcmp(signature, "()Landroid/content/res/AssetManager;")) ||
           (!strcmp(name, "getFilesDir") && !strcmp(signature, "()Ljava/io/File;")) ||
           (!strcmp(name, "getCanonicalPath") && !strcmp(signature, "()Ljava/lang/String;")));
    return (jmethodID)name;
}

static jobject object_call(JNIEnv *e, jobject owner, jmethodID method, ...)
{
    if (!strcmp((const char *)method, "getPackageResourcePath")) {
        return (jobject)"./headless.apk";
    }
    if (!strcmp((const char *)method, "registerReceiver")) {
        return (jobject)"battery";
    }
    if (!strcmp((const char *)method, "getAssets")) {
        return (jobject)"assets";
    }
    if (!strcmp((const char *)method, "getFilesDir")) {
        return (jobject)"files";
    }
    assert(!strcmp((const char *)method, "getCanonicalPath"));
    assert(getenv("HOME"));
    return (jobject)getenv("HOME");
}

/* The automation harness expects a remaining time on unplugged devices.
   Android always reports -1. Default to USB power here and test Android's
   unplugged behavior explicitly in android_power.c. */
static int plugged = 2, present = 1, status = 2, percentage = 75;
void AndroidTestBattery(int source, int installed, int state, int level)
{
    plugged = source;
    present = installed;
    status = state;
    percentage = level;
}
static jobject intent_filter(JNIEnv *e, jclass owner, jmethodID method, ...)
{
    assert(!strcmp((const char *)owner, "android/content/IntentFilter"));
    assert(!strcmp((const char *)method, "<init>"));
    va_list args;
    va_start(args, method);
    assert(!strcmp((const char *)va_arg(args, jstring), "android.intent.action.BATTERY_CHANGED"));
    va_end(args);
    return (jobject)"filter";
}

static jboolean battery_present(JNIEnv *e, jobject obj, jmethodID method, ...)
{
    assert(!strcmp((const char *)obj, "battery"));
    assert(!strcmp((const char *)method, "getBooleanExtra"));
    va_list args;
    va_start(args, method);
    assert(!strcmp((const char *)va_arg(args, jstring), "present"));
    va_end(args);
    return present ? JNI_TRUE : JNI_FALSE;
}

static jint battery_value(JNIEnv *e, jobject obj, jmethodID method, ...)
{
    assert(!strcmp((const char *)obj, "battery"));
    assert(!strcmp((const char *)method, "getIntExtra"));
    va_list args;
    va_start(args, method);
    const char *name = (const char *)va_arg(args, jstring);
    va_end(args);
    if (!strcmp(name, "level")) return percentage;
    if (!strcmp(name, "scale")) return 100;
    if (!strcmp(name, "status")) return status;
    assert(!strcmp(name, "plugged"));
    return plugged;
}

static const char *utf_chars(JNIEnv *e, jstring value, jboolean *copy)
{
    return (const char *)value;
}
static void release_utf(JNIEnv *e, jstring value, const char *result)
{
    assert((const char *)value == result);
}

/* This static executable has no APK. Lookups such as gamepad_map.txt
   fall back to the application's empty assets directory. */
AAssetManager *AAssetManager_fromJava(JNIEnv *e, jobject obj)
{
    assert(e && obj);
    return (AAssetManager *)obj;
}

AAsset *AAssetManager_open(AAssetManager *assets, const char *path, int mode)
{
    assert(assets && path);
    return NULL;
}

static void release_ref(JNIEnv *e, jobject obj) { assert(e && obj); }

static const struct JNINativeInterface functions = {
    .PushLocalFrame = push_frame,
    .PopLocalFrame = pop_frame,
    .ExceptionCheck = exception_check,
    .ExceptionOccurred = no_exception,
    .CallStaticObjectMethod = context,
    .GetObjectClass = object_class,
    .GetMethodID = method_lookup,
    .CallObjectMethod = object_call,
    .GetStringUTFChars = utf_chars,
    .ReleaseStringUTFChars = release_utf,
    .FindClass = find_class,
    .RegisterNatives = register_methods,
    .GetStaticMethodID = lookup,
    .NewStringUTF = new_string,
    .NewObject = intent_filter,
    .CallIntMethod = battery_value,
    .CallBooleanMethod = battery_present,
    .DeleteLocalRef = release_ref,
    .NewGlobalRef = global_ref,
    .DeleteGlobalRef = release_ref,
    .CallStaticBooleanMethod = query,
    .CallStaticVoidMethod = poll_devices,
};
static JNIEnv env = &functions;

/* Probes may supply additional callbacks after SDL finishes its registration. */
JNIEnv *AndroidTestEnvironment(void)
{
    return &env;
}

static jint get_env(JavaVM *vm, void **result, jint api)
{
    assert(vm && result && api == JNI_VERSION_1_4);
    *result = &env;
    return JNI_OK;
}

static jint attach(JavaVM *vm, JNIEnv **result, void *args)
{
    assert(vm && result && !args);
    *result = &env;
    return JNI_OK;
}

static jint detach(JavaVM *vm)
{
    assert(vm);
    return JNI_OK;
}

static const struct JNIInvokeInterface invoke = {
    .GetEnv = get_env,
    .AttachCurrentThread = attach,
    .DetachCurrentThread = detach,
};
static JavaVM vm = &invoke;

__attribute__((constructor)) static void launch(void)
{
    assert(JNI_OnLoad(&vm, NULL) == JNI_VERSION_1_4);
    assert(classes == 5 && setups == 3 && get_version && resume);
    assert(get_version(&env, setup[0].owner) == (jstring)version);
    assert(!strcmp(version, "3.4.14"));
    for (int i = 0; i < setups; ++i) {
        setup[i].call(&env, setup[i].owner);
    }
    resume(&env, setup[0].owner);
    assert(!setenv("SDL_APP_NAME", "RustV-SDL test", 1));
#ifdef PRINT_JNI
    printf("version %s classes %d registrations %d callbacks %d\n",
           version, classes, entries, callbacks);
#endif
}
