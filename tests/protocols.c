// SPDX-License-Identifier: Zlib
// Inspect the linked descriptors using libwayland's real public structures.
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <wayland-util.h>

#define INTERFACE(name) extern const struct wl_interface name##_interface;
#include "protocols.inc"
#undef INTERFACE

#define INTERFACE(name) &name##_interface,
static const struct wl_interface *const interfaces[] = {
#include "protocols.inc"
};
#undef INTERFACE

static int index_of(const struct wl_interface *type)
{
    if (!type) {
        return -1;
    }
    for (size_t i = 0; i < sizeof(interfaces) / sizeof(*interfaces); ++i) {
        if (type == interfaces[i]) {
            return (int)i;
        }
    }
    fprintf(stderr, "Unrecognized protocol reference\n");
    exit(1);
}

static void messages(const struct wl_message *entries, int count, char kind)
{
    if (!!count != !!entries || count < 0) {
        exit(1);
    }
    for (int i = 0; i < count; ++i) {
        const struct wl_message *message = &entries[i];
        int arg = 0;
        printf("%c %s %s", kind, message->name, message->signature);
        for (const char *c = message->signature; *c; ++c) {
            if (!strchr("0123456789?", *c)) {
                printf(" %d", index_of(message->types[arg++]));
            }
        }
        putchar('\n');
    }
}

int main(void)
{
    for (size_t i = 0; i < sizeof(interfaces) / sizeof(*interfaces); ++i) {
        const struct wl_interface *iface = interfaces[i];
        printf("I %s %d %d %d\n", iface->name, iface->version, iface->method_count, iface->event_count);
        messages(iface->methods, iface->method_count, 'R');
        messages(iface->events, iface->event_count, 'E');
    }
    return 0;
}
