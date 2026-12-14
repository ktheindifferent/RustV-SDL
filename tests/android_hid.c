/* Exercise both SDL Android HID drivers through the JNI methods registered
   by the real runtime. The device and its Java manager are simulated.
   SPDX-License-Identifier: Zlib */
#undef NDEBUG
#define SDL_MAIN_HANDLED
#include <SDL3/SDL.h>
#include <hidapi.h>
#include <assert.h>
#include <errno.h>
#include <jni.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

/* The platform log is unavailable under qemu-user. */
#undef assert
#define assert(condition) do {                                              \
    if (!(condition)) {                                                     \
        fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #condition);      \
        abort();                                                            \
    }                                                                       \
} while (0)

extern JNIEnv *AndroidTestEnvironment(void);
extern JNINativeMethod HIDDeviceManager_tab[8];
extern int PLATFORM_hid_init(void);
extern int PLATFORM_hid_exit(void);
extern struct hid_device_info *PLATFORM_hid_enumerate(unsigned short, unsigned short);
extern void PLATFORM_hid_free_enumeration(struct hid_device_info *);
extern hid_device *PLATFORM_hid_open_path(const char *);
extern struct hid_device_info *PLATFORM_hid_get_device_info(hid_device *);
extern int PLATFORM_hid_get_product_string(hid_device *, wchar_t *, size_t);
extern int PLATFORM_hid_get_serial_number_string(hid_device *, wchar_t *, size_t);
extern int PLATFORM_hid_get_manufacturer_string(hid_device *, wchar_t *, size_t);
extern int PLATFORM_hid_read_timeout(hid_device *, unsigned char *, size_t, int);
extern int PLATFORM_hid_read(hid_device *, unsigned char *, size_t);
extern int PLATFORM_hid_write(hid_device *, const unsigned char *, size_t);
extern int PLATFORM_hid_send_feature_report(hid_device *, const unsigned char *, size_t);
extern int PLATFORM_hid_get_feature_report(hid_device *, unsigned char *, size_t);
extern int PLATFORM_hid_get_input_report(hid_device *, unsigned char *, size_t);
extern void PLATFORM_hid_close(hid_device *);

static void (*register_manager)(JNIEnv *, jobject);
static void (*release_manager)(JNIEnv *, jobject);
static void (*connected)(JNIEnv *, jobject, jint, jstring, jint, jint, jstring, jint, jstring,
                         jstring, jint, jint, jint, jint, jboolean, jint);
static void (*pending)(JNIEnv *, jobject, jint);
static void (*opened)(JNIEnv *, jobject, jint, jboolean);
static void (*disconnected)(JNIEnv *, jobject, jint);
static void (*input)(JNIEnv *, jobject, jint, jbyteArray);
static void (*response)(JNIEnv *, jobject, jint, jbyteArray);
static JNIEnv *env;
static jobject manager = (jobject)"manager";
static jclass manager_class = (jclass)"device class";
static int globals, locals, method_count, initializations, opens, closes, writes;
static int permission, mode;
static pthread_t worker;
enum { DIRECT, DELAYED, DECLINE, CANCEL, TIMEOUT, EXCEPTION };
enum { USB = 10, BLE = 11 };

typedef struct {
    jsize size;
    jbyte bytes[64];
} Bytes;

static Bytes outgoing;
static int in_use;
static jboolean threw;

int __wrap___system_property_get(const char *name, char *buffer)
{
    if (!strcmp(name, "ro.build.version.sdk")) {
        strcpy(buffer, "21");
        return 2;
    }
    return 0;
}

static void *method(const char *name)
{
    for (int i = 0; i < 8; ++i) {
        if (!strcmp(HIDDeviceManager_tab[i].name, name)) {
            return HIDDeviceManager_tab[i].fnPtr;
        }
    }
    assert(!"unregistered HID method");
    return NULL;
}

static jclass get_class(JNIEnv *e, jobject object)
{
    assert(e == env && object == manager);
    ++locals;
    return manager_class;
}

static jmethodID lookup(JNIEnv *e, jclass owner, const char *name, const char *signature)
{
    static const char *const methods[][2] = {
        {"initialize", "(ZZ)Z"}, {"openDevice", "(I)Z"}, {"writeReport", "(I[BZ)I"},
        {"readReport", "(I[BZ)Z"}, {"closeDevice", "(I)V"}
    };
    assert(e == env && owner == manager_class);
    assert(!strcmp(name, methods[method_count % 5][0]));
    assert(!strcmp(signature, methods[method_count % 5][1]));
    ++method_count;
    return (jmethodID)name;
}

static jobject global_ref(JNIEnv *e, jobject obj)
{
    assert(e == env && (obj == manager || obj == manager_class));
    ++globals;
    return obj;
}

static void delete_global(JNIEnv *e, jobject obj)
{
    assert(e == env && (obj == manager || obj == manager_class));
    assert(--globals >= 0);
}

static jobject local_ref(JNIEnv *e, jobject obj)
{
    assert(e == env && obj == manager);
    ++locals;
    return obj;
}

static void delete_local(JNIEnv *e, jobject obj)
{
    assert(e == env && --locals >= 0);
    if (obj == (jobject)&outgoing) {
        assert(in_use);
        in_use = 0;
    } else {
        assert(obj == manager || obj == manager_class);
    }
}

static jboolean same(JNIEnv *e, jobject a, jobject b) { return a == b; }
static jboolean exception(JNIEnv *e) { return threw; }
static void clear_exception(JNIEnv *e) { threw = JNI_FALSE; }
static jsize utf_length(JNIEnv *e, jstring s) { return strlen((const char *)s); }
static const char *utf_chars(JNIEnv *e, jstring s, jboolean *copy) { return (const char *)s; }
static void release_utf(JNIEnv *e, jstring s, const char *c) { assert((const char *)s == c); }

static jsize length(JNIEnv *e, jstring s)
{
    const jchar *c = (const jchar *)s;
    jsize i = 0;
    while (c[i]) {
        ++i;
    }
    return i;
}

static const jchar *chars(JNIEnv *e, jstring s, jboolean *copy) { return (const jchar *)s; }
static void release_chars(JNIEnv *e, jstring s, const jchar *c) { assert((const jchar *)s == c); }

static jbyteArray new_array(JNIEnv *e, jsize n)
{
    assert(n >= 0 && n <= (jsize)sizeof(outgoing.bytes) && !in_use);
    outgoing.size = n;
    in_use = 1;
    ++locals;
    return (jbyteArray)&outgoing;
}

static jsize size(JNIEnv *e, jarray a) { return ((Bytes *)a)->size; }
static jbyte *elements(JNIEnv *e, jbyteArray a, jboolean *copy) { return ((Bytes *)a)->bytes; }
static void release(JNIEnv *e, jbyteArray a, jbyte *data, jint mode)
{
    assert(data == ((Bytes *)a)->bytes);
}

static void get_region(JNIEnv *e, jbyteArray a, jsize offset, jsize count, jbyte *dst)
{
    assert(offset == 0 && count == size(e, a));
    memcpy(dst, elements(e, a, NULL), count);
}

static void set_region(JNIEnv *e, jbyteArray a, jsize offset, jsize count, const jbyte *src)
{
    assert(offset == 0 && count == size(e, a));
    memcpy(elements(e, a, NULL), src, count);
}

static void *deliver(void *kind)
{
    Bytes reply = {3, {0x21, 0x42, 0x63}};
    if (kind != NULL) {
        usleep(15000);
    }
    if (mode == CANCEL) {
        disconnected(env, manager, USB);
    } else {
        response(env, manager, USB, (jbyteArray)&reply);
    }
    return NULL;
}

static jboolean boolean_v(JNIEnv *e, jobject obj, jmethodID id, va_list args)
{
    assert(e == env && obj == manager);
    if (!strcmp((const char *)id, "initialize")) {
        assert(va_arg(args, int) == 1);
        assert(va_arg(args, int) == 0);
        ++initializations;
    } else if (!strcmp((const char *)id, "openDevice")) {
        jint which = va_arg(args, jint);
        assert(which == USB || which == BLE);
        ++opens;
        if (permission) {
            pending(env, obj, which);
            return JNI_FALSE;
        }
    } else {
        assert(!strcmp((const char *)id, "readReport"));
        assert(va_arg(args, jint) == USB);
        assert(va_arg(args, jbyteArray) == (jbyteArray)&outgoing);
        assert(va_arg(args, int) == 0 || outgoing.bytes[0] != 0);
        if (mode == DECLINE) {
            return JNI_FALSE;
        } else if (mode == EXCEPTION) {
            threw = JNI_TRUE;
        } else if (mode == DELAYED || mode == CANCEL) {
            assert(!pthread_create(&worker, NULL, deliver, obj));
        } else if (mode == DIRECT) {
            deliver(NULL);
        }
    }
    return JNI_TRUE;
}

static jint int_v(JNIEnv *e, jobject obj, jmethodID id, va_list args)
{
    assert(e == env && obj == manager && !strcmp((const char *)id, "writeReport"));
    assert(va_arg(args, jint) == USB);
    assert(va_arg(args, jbyteArray) == (jbyteArray)&outgoing);
    assert(va_arg(args, int) == writes);
    assert(outgoing.size == 4 && !memcmp(outgoing.bytes, "\x05\x01\xFF\x7F", 4));
    ++writes;
    return outgoing.size;
}

static void void_v(JNIEnv *e, jobject obj, jmethodID id, va_list args)
{
    assert(e == env && obj == manager && !strcmp((const char *)id, "closeDevice"));
    jint which = va_arg(args, jint);
    assert(which == USB || which == BLE);
    ++closes;
}

#define METHOD(type, prefix)                                               \
    static type prefix##_method(JNIEnv *e, jobject o, jmethodID id, ...)    \
    {                                                                       \
        va_list args;                                                       \
        va_start(args, id);                                                 \
        type result = prefix##_v(e, o, id, args);                           \
        va_end(args);                                                       \
        return result;                                                      \
    }
METHOD(jboolean, boolean)
METHOD(jint, int)

static void void_method(JNIEnv *e, jobject obj, jmethodID id, ...)
{
    va_list args;
    va_start(args, id);
    void_v(e, obj, id, args);
    va_end(args);
}

static void install(void)
{
    env = AndroidTestEnvironment();
    static struct JNINativeInterface functions;
    functions = **env;
    functions.GetObjectClass = get_class;
    functions.GetMethodID = lookup;
    functions.NewGlobalRef = global_ref;
    functions.NewLocalRef = local_ref;
    functions.DeleteGlobalRef = delete_global;
    functions.DeleteLocalRef = delete_local;
    functions.IsSameObject = same;
    functions.ExceptionCheck = exception;
    functions.ExceptionClear = clear_exception;
    functions.GetStringUTFLength = utf_length;
    functions.GetStringUTFChars = utf_chars;
    functions.ReleaseStringUTFChars = release_utf;
    functions.GetStringLength = length;
    functions.GetStringChars = chars;
    functions.ReleaseStringChars = release_chars;
    functions.NewByteArray = new_array;
    functions.GetArrayLength = size;
    functions.GetByteArrayElements = elements;
    functions.ReleaseByteArrayElements = release;
    functions.GetByteArrayRegion = get_region;
    functions.SetByteArrayRegion = set_region;
    functions.CallBooleanMethodV = boolean_v;
    functions.CallBooleanMethod = boolean_method;
    functions.CallIntMethodV = int_v;
    functions.CallIntMethod = int_method;
    functions.CallVoidMethodV = void_v;
    functions.CallVoidMethod = void_method;
    *env = &functions;

    register_manager = method("HIDDeviceRegisterCallback");
    release_manager = method("HIDDeviceReleaseCallback");
    connected = method("HIDDeviceConnected");
    pending = method("HIDDeviceOpenPending");
    opened = method("HIDDeviceOpenResult");
    disconnected = method("HIDDeviceDisconnected");
    input = method("HIDDeviceInputReport");
    response = method("HIDDeviceReportResponse");
}

static void attach(int id)
{
    int ble = id == BLE;
    connected(env, manager, id, (jstring)(ble ? "wireless" : "wired"),
              ble ? 0x28de : 0x1234, ble ? 0x1106 : 0x5678,
              (jstring)u"ABC", 73, (jstring)u"Caf\u00E9", (jstring)u"Pad \u2605",
              2, 3, 4, 5, ble, 0x53);
}

static void check_info(const struct hid_device_info *info)
{
    assert(info && !strcmp(info->path, "wired") && info->bus_type == HID_API_BUS_USB);
    assert(info->vendor_id == 0x1234 && info->product_id == 0x5678 && info->release_number == 73);
    assert(info->interface_number == 2 && info->interface_class == 3);
    assert(info->interface_subclass == 4 && info->interface_protocol == 5);
    assert(!wcscmp(info->serial_number, L"ABC"));
    assert(!wcscmp(info->manufacturer_string, L"Caf\u00E9"));
    assert(!wcscmp(info->product_string, L"Pad \u2605"));
}

static hid_device *usb(void)
{
    attach(USB);
    assert(!PLATFORM_hid_enumerate(0x4321, 0));
    assert(!PLATFORM_hid_enumerate(0, 0x4321));
    struct hid_device_info *info = PLATFORM_hid_enumerate(0x1234, 0x5678);
    check_info(info);
    assert(!info->next);
    PLATFORM_hid_free_enumeration(info);
    permission = 1;
    assert(!PLATFORM_hid_open_path("wired"));
    assert(!PLATFORM_hid_open_path("wired") && opens == 1);
    assert(!PLATFORM_hid_enumerate(0, 0));
    opened(env, manager, USB, JNI_TRUE);
    assert(!PLATFORM_hid_enumerate(0, 0));
    info = PLATFORM_hid_enumerate(0, 0);
    check_info(info);
    PLATFORM_hid_free_enumeration(info);

    permission = 0;
    hid_device *device = PLATFORM_hid_open_path("wired");
    assert(device && PLATFORM_hid_open_path("wired") == device && opens == 1);
    PLATFORM_hid_close(device);
    assert(!closes);
    check_info(PLATFORM_hid_get_device_info(device));
    wchar_t s[16];
    assert(!PLATFORM_hid_get_product_string(device, s, 16) && !wcscmp(s, L"Pad \u2605"));
    assert(!PLATFORM_hid_get_serial_number_string(device, s, 16) && !wcscmp(s, L"ABC"));
    assert(!PLATFORM_hid_get_manufacturer_string(device, s, 16) && !wcscmp(s, L"Caf\u00E9"));
    return device;
}

static void reports(hid_device *device)
{
    Bytes packet = {3, {0, 12, 34}};
    unsigned char data[8] = {0};
    assert(!PLATFORM_hid_read_timeout(device, data, sizeof(data), 5));
    for (int i = 0; i < 20; ++i) {
        packet.bytes[0] = i;
        input(env, manager, USB, (jbyteArray)&packet);
    }
    for (int i = 4; i < 20; ++i) {
        assert(PLATFORM_hid_read(device, data, sizeof(data)) == 3);
        assert(data[0] == i && data[1] == 12 && data[2] == 34 && data[3] == 0);
    }
    assert(!PLATFORM_hid_read(device, data, sizeof(data)));
    const unsigned char output[4] = {5, 1, 255, 127};
    assert(PLATFORM_hid_write(device, output, 4) == 4);
    assert(PLATFORM_hid_send_feature_report(device, output, 4) == 4 && writes == 2);

    mode = DIRECT;
    data[0] = 0x21;
    assert(PLATFORM_hid_get_feature_report(device, data, sizeof(data)) == 3);
    assert(!memcmp(data, "\x21\x42\x63", 3));
    mode = DELAYED;
    data[0] = 9;
    assert(PLATFORM_hid_get_feature_report(device, data, sizeof(data)) == 4);
    assert(!pthread_join(worker, NULL));
    assert(!memcmp(data, "\x09\x21\x42\x63", 4));
    mode = DECLINE;
    assert(PLATFORM_hid_get_feature_report(device, data, sizeof(data)) < 0);
#ifdef TEST_RUSTV
    mode = DIRECT;
    assert(PLATFORM_hid_get_input_report(device, data, sizeof(data)) == 3);
    assert(!memcmp(data, "\x21\x42\x63", 3));
    data[0] = 0x31;
    data[1] = 0xAC;
    assert(PLATFORM_hid_get_feature_report(device, data, 1) == 1);
    assert(data[0] == 0x31 && data[1] == 0xAC);
    mode = EXCEPTION;
    assert(PLATFORM_hid_get_feature_report(device, data, sizeof(data)) == -1 && !threw);
    mode = TIMEOUT;
    assert(PLATFORM_hid_get_feature_report(device, data, sizeof(data)) == -ETIMEDOUT);
    response(env, manager, USB, (jbyteArray)&packet);
    mode = CANCEL;
    assert(PLATFORM_hid_get_feature_report(device, data, sizeof(data)) == -ECONNRESET);
    assert(!pthread_join(worker, NULL));
#else
    disconnected(env, manager, USB);
#endif
    assert(PLATFORM_hid_read(device, data, sizeof(data)) < 0);
    assert(PLATFORM_hid_write(device, output, 4) < 0);
    PLATFORM_hid_close(device);
    assert(!PLATFORM_hid_enumerate(0, 0));
}

static void bluetooth(void)
{
    attach(BLE);
    hid_device *device = PLATFORM_hid_open_path("wireless");
    assert(device && PLATFORM_hid_get_device_info(device)->bus_type == HID_API_BUS_BLUETOOTH);
    Bytes packet = {3, {7, 8, 9}};
    unsigned char data[5] = {0};
    input(env, manager, BLE, (jbyteArray)&packet);
    assert(PLATFORM_hid_read(device, data, sizeof(data)) == 4);
    assert(!memcmp(data, "\x53\x07\x08\x09\x00", sizeof(data)));
#ifdef TEST_RUSTV
    for (int capacity = 1; capacity < 4; ++capacity) {
        memset(data, 0xAC, sizeof(data));
        input(env, manager, BLE, (jbyteArray)&packet);
        assert(PLATFORM_hid_read(device, data, 0) < 0 && data[0] == 0xAC);
        assert(PLATFORM_hid_read(device, data, capacity) == capacity);
        assert(data[0] == 0x53 && data[capacity] == 0xAC);
    }
#endif
    PLATFORM_hid_close(device);
    disconnected(env, manager, BLE);
}

int main(void)
{
    install();
    register_manager(env, manager);
    assert(method_count == 5);
    assert(!PLATFORM_hid_init() && !PLATFORM_hid_init() && initializations == 1);
    assert(!PLATFORM_hid_open_path("absent"));
    reports(usb());
    bluetooth();
    assert(closes == 2);
    release_manager(env, (jobject)"different");
    assert(globals > 0);
    release_manager(env, manager);
    assert(!globals && !locals && !in_use);
    register_manager(env, manager);
    assert(!PLATFORM_hid_init() && initializations == 2 && method_count == 10);
    attach(USB);
    permission = 1;
    assert(!PLATFORM_hid_open_path("wired"));
    opened(env, manager, USB, JNI_FALSE);
    assert(!PLATFORM_hid_enumerate(0, 0) && !PLATFORM_hid_enumerate(0, 0));
    disconnected(env, manager, USB);
    release_manager(env, manager);
    assert(!globals && !locals && !in_use);
#ifdef TEST_RUSTV
    /* shutdown() can release a manager with active devices. The replacement
       may reuse the same numeric IDs while old handles are still open. */
    permission = 0;
    register_manager(env, manager);
    attach(USB);
    hid_device *old = PLATFORM_hid_open_path("wired");
    assert(old);
    release_manager(env, manager);
    assert(!PLATFORM_hid_enumerate(0, 0));
    jobject previous = manager;
    manager = (jobject)"restarted";
    register_manager(env, manager);
    attach(USB);
    hid_device *fresh = PLATFORM_hid_open_path("wired");
    assert(fresh && old != fresh);
    Bytes packet = {2, {9, 8}};
    unsigned char data[8];
    input(env, previous, USB, (jbyteArray)&packet);
    disconnected(env, previous, USB);
    assert(PLATFORM_hid_read(old, data, sizeof(data)) < 0);
    PLATFORM_hid_close(old);
    assert(!PLATFORM_hid_read(fresh, data, sizeof(data)));
    input(env, manager, USB, (jbyteArray)&packet);
    assert(PLATFORM_hid_read(fresh, data, sizeof(data)) == 2 && data[0] == 9);
    PLATFORM_hid_close(fresh);
    release_manager(env, manager);
    assert(!globals && !locals && !in_use);
#endif
    assert(!PLATFORM_hid_exit());
    puts("Android HID USB, BLE, permissions, queue and feature reports passed");
    return 0;
}
