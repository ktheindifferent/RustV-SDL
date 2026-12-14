// SPDX-License-Identifier: Zlib
// This probe uses only the private bus created by bus.py.
#undef NDEBUG
#include "core/linux/SDL_dbus.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

#define SERVICE DBUS_SERVICE_DBUS, DBUS_PATH_DBUS, DBUS_INTERFACE_DBUS
#define END DBUS_TYPE_INVALID

#ifdef PROBE_RUSTV
// Exercise the internal HID error formatting paths without a physical device.
struct hid_device {
    int handle, blocking, ble;
    wchar_t *last_error;
    void *info;
};
extern void RustV_register_device_error_format(void *, const char *, ...);
extern void RustV_register_global_error_format(const char *, ...);

static void check_hid(void)
{
    struct hid_device device = { .handle = -1 };
    char reference[256];
    for (unsigned int i = 0; i < 256; ++i) {
        snprintf(reference, sizeof(reference), "device %s:%04x, report %d, %.3f", "test", i, -1, i / 8.0);
        RustV_register_device_error_format(&device, "device %s:%04x, report %d, %.3f", "test", i, -1, i / 8.0);
        assert(!strcmp(SDL_GetError(), reference));
        RustV_register_global_error_format("%u %s %s %s %s %s %llu %.2f", i, "a", "b", "c", "d", "e", 42ULL, 3.5);
        snprintf(reference, sizeof(reference), "%u a b c d e 42 3.50", i);
        assert(!strcmp(SDL_GetError(), reference));
    }
    SDL_ClearError();
}
#endif

static void check_bus(void)
{
    SDL_DBusContext *context = SDL_DBus_GetContext();
    assert(context && context->session_conn && !context->system_conn);
    DBusConnection *conn = context->session_conn;
    DBusMessage *reply = NULL;
    const char *id = NULL;
    assert(SDL_DBus_CallMethod(&reply, SERVICE, "GetId", END, DBUS_TYPE_STRING, &id, END));
    assert(reply && id && strlen(id) == 32);
    SDL_DBus_FreeReply(&reply);
    assert(reply == NULL);
    SDL_DBus_FreeReply(&reply);
    assert(!SDL_DBus_CallMethodOnConnection(NULL, NULL, SERVICE, "GetId", END, END));
    assert(!SDL_DBus_CallVoidMethodOnConnection(NULL, SERVICE, "GetId", END));
    assert(!SDL_DBus_CallMethod(NULL, SERVICE, "NoSuchMethod", END, END));

    const char *match = "type='signal',interface='org.example.RustV'";
    assert(SDL_DBus_CallVoidMethod(SERVICE, "AddMatch", DBUS_TYPE_STRING, &match, END));
    assert(SDL_DBus_CallVoidMethodOnConnection(conn, SERVICE, "RemoveMatch", DBUS_TYPE_STRING, &match, END));

    for (int i = 0; i < 128; ++i) {
        char text[64];
        snprintf(text, sizeof(text), "org.example.RustV.Probe%d", i);
        const char *name = text;
        dbus_uint32_t flags = DBUS_NAME_FLAG_DO_NOT_QUEUE;
        dbus_uint32_t result = 0;
        dbus_bool_t owned = 0;
        assert(SDL_DBus_CallMethodOnConnection(conn, &reply, SERVICE, "RequestName",
            DBUS_TYPE_STRING, &name, DBUS_TYPE_UINT32, &flags, END, DBUS_TYPE_UINT32, &result, END));
        assert(reply && result == DBUS_REQUEST_NAME_REPLY_PRIMARY_OWNER);
        SDL_DBus_FreeReply(&reply);
        assert(SDL_DBus_CallMethod(NULL, SERVICE, "NameHasOwner",
            DBUS_TYPE_STRING, &name, END, DBUS_TYPE_BOOLEAN, &owned, END));
        assert(owned);
        result = 0;
        assert(SDL_DBus_CallMethod(NULL, SERVICE, "ReleaseName",
            DBUS_TYPE_STRING, &name, END, DBUS_TYPE_UINT32, &result, END));
        assert(result == DBUS_RELEASE_NAME_REPLY_RELEASED);
        assert(SDL_DBus_CallMethodOnConnection(conn, NULL, SERVICE, "NameHasOwner",
            DBUS_TYPE_STRING, &name, END, DBUS_TYPE_BOOLEAN, &owned, END));
        assert(!owned);
    }
    SDL_DBus_Quit();
}

int main(void)
{
    assert(SDL_Init(0));
    check_bus();
#ifdef PROBE_RUSTV
    check_hid();
#endif
    SDL_Quit();
    return 0;
}
