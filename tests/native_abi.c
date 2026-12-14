// SPDX-License-Identifier: Zlib
// Exercise the C ABI outside Rust, including internal FIFO functions.
#include <SDL3/SDL.h>
#include "../upstream/src/SDL_list.h"
#include <stdio.h>
#include <string.h>

#define CHECK(expr) do { \
    if (!(expr)) { \
        fprintf(stderr, "native ABI failure at line %d: %s\n", __LINE__, #expr); \
        return 1; \
    } \
} while (0)

static int SDLCALL by_key(const void *a, const void *b)
{
    return (int)*(const Uint8 *)a - (int)*(const Uint8 *)b;
}

static int SDLCALL descending(void *userdata, const void *a, const void *b)
{
    ++*(unsigned *)userdata;
    return by_key(b, a);
}

static int atomic_operations(void)
{
    SDL_AtomicInt counter = { 0 };
    SDL_AtomicU32 serial = { 0 };
    SDL_SpinLock lock = 0;
    int a, b;
    void *pointer = NULL;
    CHECK(SDL_TryLockSpinlock(&lock));
    CHECK(!SDL_TryLockSpinlock(&lock));
    SDL_UnlockSpinlock(&lock);
    SDL_LockSpinlock(&lock);
    SDL_UnlockSpinlock(&lock);
    CHECK(SDL_SetAtomicInt(&counter, SDL_MAX_SINT32) == 0);
    CHECK(SDL_AddAtomicInt(&counter, 1) == SDL_MAX_SINT32);
    CHECK(SDL_GetAtomicInt(&counter) == SDL_MIN_SINT32);
    CHECK(!SDL_CompareAndSwapAtomicInt(&counter, 0, 128));
    CHECK(SDL_CompareAndSwapAtomicInt(&counter, SDL_MIN_SINT32, -1));
    CHECK(SDL_GetAtomicInt(&counter) == -1);
    CHECK(SDL_SetAtomicU32(&serial, SDL_MAX_UINT32) == 0);
    CHECK(SDL_AddAtomicU32(&serial, 1) == SDL_MAX_UINT32);
    CHECK(SDL_GetAtomicU32(&serial) == 0);
    CHECK(!SDL_CompareAndSwapAtomicU32(&serial, 1, 10));
    CHECK(SDL_CompareAndSwapAtomicU32(&serial, 0, SDL_MAX_UINT32));
    CHECK(SDL_GetAtomicU32(&serial) == SDL_MAX_UINT32);
    CHECK(SDL_SetAtomicPointer(&pointer, &a) == NULL);
    CHECK(!SDL_CompareAndSwapAtomicPointer(&pointer, NULL, &b));
    CHECK(SDL_CompareAndSwapAtomicPointer(&pointer, &a, &b));
    SDL_MemoryBarrierReleaseFunction();
    SDL_MemoryBarrierAcquireFunction();
    CHECK(SDL_GetAtomicPointer(&pointer) == &b);
    CHECK(SDL_SetAtomicPointer(&pointer, NULL) == &b);
    return 0;
}

static int ordering(void)
{
    // Seven-byte records start at an odd address. Unused bytes and guards
    // expose moves that accidentally round up the element width.
    Uint8 data[2 + 127 * 7];
    unsigned calls = 0;
    for (int n = 0; n <= 127; ++n) {
        memset(data, 0xa5, sizeof(data));
        Uint8 *base = data + 1;
        for (int i = 0; i < n; ++i) {
            const int value = (i * 137 + 37) % n;
            for (int b = 0; b < 7; ++b) {
                base[i * 7 + b] = (Uint8)(value + b);
            }
        }
        SDL_qsort(base, n, 7, by_key);
        for (int i = 0; i < n; ++i) {
            const Uint8 key = (Uint8)i;
            for (int b = 0; b < 7; ++b) {
                CHECK(base[i * 7 + b] == i + b);
            }
            CHECK(SDL_bsearch(&key, base, n, 7, by_key) == base + i * 7);
        }

        SDL_qsort_r(base, n, 7, descending, &calls);
        for (int i = 0; i < n; ++i) {
            const Uint8 key = (Uint8)(n - i - 1);
            CHECK(SDL_bsearch_r(&key, base, n, 7, descending, &calls) == base + i * 7);
        }
        const Uint8 missing = 255;
        CHECK(SDL_bsearch_r(&missing, base, n, 7, descending, &calls) == NULL);
        CHECK(data[0] == 0xa5 && base[n * 7] == 0xa5);
    }
    CHECK(calls > 0);
    Uint8 equal[6] = { 1, 1, 1, 1, 1, 1 };
    CHECK(SDL_bsearch(equal, equal, 6, 1, by_key) == equal + 3);
    return 0;
}

static int memory(void)
{
    Uint8 data[83];
    Uint8 expected[83];
    for (int offset = 0; offset < 8; ++offset) {
        for (int n = 0; n < 64; ++n) {
            for (size_t i = 0; i < sizeof(data); ++i) {
                data[i] = expected[i] = (Uint8)(i * 13);
            }
            CHECK(SDL_memmove(data + offset, data, n) == data + offset);
            memmove(expected + offset, expected, n);
            CHECK(!memcmp(data, expected, sizeof(data)));
            CHECK(SDL_memmove(data, data + offset, n) == data);
            memmove(expected, expected + offset, n);
            CHECK(!memcmp(data, expected, sizeof(data)));
            CHECK(SDL_memset(data + offset, 0x1ff, n) == data + offset);
            memset(expected + offset, 0xff, n);
            CHECK(!memcmp(data, expected, sizeof(data)));
            const Uint32 word = 0x19be3074;
            CHECK(SDL_memset4(data + offset, word, n / 4) == data + offset);
            for (int i = 0; i < n / 4; ++i) {
                memcpy(expected + offset + i * 4, &word, 4);
            }
            CHECK(!memcmp(data, expected, sizeof(data)));
            CHECK(SDL_memcpy(data, expected + offset, n) == data);
            CHECK(!memcmp(data, expected + offset, n));
        }
    }
    const size_t alignments[] = { 0, 1, 4, 8, 13, 16, 64, 256 };
    for (size_t i = 0; i < SDL_arraysize(alignments); ++i) {
        const size_t alignment = SDL_max(sizeof(void *), alignments[i]);
        for (size_t n = 0; n < 257; ++n) {
            Uint8 *p = (Uint8 *)SDL_aligned_alloc(alignments[i], n);
            CHECK(p && (uintptr_t)p % alignment == 0);
            memset(p, 0xff, n);
            for (size_t j = 0; j < alignment - n % alignment; ++j) {
                CHECK(!p[n + j]);
            }
            SDL_aligned_free(p);
        }
    }
    CHECK(SDL_aligned_alloc(32, SIZE_MAX) == NULL);
    SDL_aligned_free(NULL);
    return 0;
}

static int lists(void)
{
    SDL_ListNode *head = NULL;
    int a, b, c;
    void *out = &c;
    SDL_ListPop(&head, &out);
    CHECK(out == &c);
    CHECK(SDL_ListAdd(&head, &a));
    CHECK(SDL_ListAdd(&head, &b));
    CHECK(SDL_ListAdd(&head, &c));
    SDL_ListRemove(&head, &b);
    SDL_ListPop(&head, &out);
    CHECK(out == &a && head && head->entry == &c);
    SDL_ListPop(&head, NULL);
    CHECK(head == NULL);
    CHECK(SDL_ListAdd(&head, &a));
    CHECK(SDL_ListAdd(&head, &a));
    SDL_ListRemove(&head, &a);
    CHECK(head && !head->next);
    SDL_ListClear(&head);
    CHECK(head == NULL);
    return 0;
}

static int strings(void)
{
    char first[] = ",:a,b,c,";
    char second[] = "..d.ef";
    char *left = NULL, *right = NULL;
    CHECK(SDL_strtok_r(first, ",:", &left) == first + 2);
    CHECK(SDL_strtok_r(second, ".", &right) == second + 2);
    CHECK(SDL_strtok_r(NULL, ",", &left) == first + 4);
    CHECK(SDL_strtok_r(NULL, ".", &right) == second + 4);
    CHECK(SDL_strtok_r(NULL, "", &left) == first + 6);
    CHECK(!strcmp(first + 6, "c,"));
    CHECK(!SDL_strtok_r(NULL, ".", &right));
    CHECK(!SDL_strtok_r(NULL, ",", &left));

    const char *hex = "0123456789abcdef0123456789abcdef";
    const SDL_GUID guid = SDL_StringToGUID("0123456789ABCDEF0123456789abcdef00");
    for (int capacity = -1; capacity <= 36; ++capacity) {
        char bytes[37];
        memset(bytes, '!', sizeof(bytes));
        SDL_GUIDToString(guid, bytes, capacity);
        const int n = SDL_min(32, ((capacity - 1) / 2) * 2);
        if (capacity > 0) {
            CHECK(!memcmp(bytes, hex, n) && bytes[n] == 0 && bytes[n + 1] == '!');
        } else {
            CHECK(bytes[0] == '!');
        }
    }
    const SDL_GUID bad = SDL_StringToGUID("4Gz12");
    CHECK(bad.data[0] == 0x40 && bad.data[1] == 1 && bad.data[2] == 0);
    return 0;
}

// A C long has a different width on the desktop and the browser. Exercise
// formatting at the signed 64-bit limits and parsing beyond the 32-bit range.
static int property_numbers(void)
{
    const SDL_PropertiesID properties = SDL_CreateProperties();
    const char *text;
    CHECK(properties != 0);
    CHECK(SDL_SetNumberProperty(properties, "n", SDL_MAX_SINT64));
    text = SDL_GetStringProperty(properties, "n", NULL);
    CHECK(text && !strcmp(text, "9223372036854775807"));
    CHECK(SDL_SetNumberProperty(properties, "n", SDL_MIN_SINT64));
    text = SDL_GetStringProperty(properties, "n", NULL);
    CHECK(text && !strcmp(text, "-9223372036854775808"));
    CHECK(SDL_SetStringProperty(properties, "n", "-8589934593"));
    CHECK(SDL_GetNumberProperty(properties, "n", 0) == -8589934593LL);
    SDL_DestroyProperties(properties);
    return 0;
}

typedef struct ThreadValue
{
    int calls;
} ThreadValue;

static void SDLCALL count_cleanup(void *data)
{
    ++((ThreadValue *)data)->calls;
}

static int thread_storage(void)
{
    SDL_TLSID ids[17] = { 0 };
    char message[16385];
    memset(message, 'x', sizeof(message) - 1);
    message[sizeof(message) - 1] = '\0';
    for (int cycle = 0; cycle < 5; ++cycle) {
        ThreadValue values[SDL_arraysize(ids)] = { 0 };
        CHECK(SDL_Init(0));
        for (size_t i = 0; i < SDL_arraysize(ids); ++i) {
            CHECK(SDL_GetTLS(&ids[i]) == NULL);
            CHECK(SDL_SetTLS(&ids[i], &values[i], count_cleanup));
        }
        // Growing the array must leave earlier slots intact.
        for (size_t i = 0; i < SDL_arraysize(ids); ++i) {
            CHECK(SDL_GetTLS(&ids[i]) == &values[i]);
        }
        CHECK(!SDL_SetError("%s", message));
        CHECK(!strcmp(SDL_GetError(), message));
        // The previous error can be an argument to the next formatting call.
        CHECK(!SDL_SetError("%s-%d", SDL_GetError(), cycle));
        CHECK(strlen(SDL_GetError()) == sizeof(message) + 1);
        CHECK(!memcmp(SDL_GetError(), message, sizeof(message) - 1));
        CHECK(SDL_GetError()[sizeof(message)] == '0' + cycle);
        CHECK(SDL_ClearError() && !*SDL_GetError());
        SDL_Quit();
        for (size_t i = 0; i < SDL_arraysize(ids); ++i) {
            CHECK(values[i].calls == 1);
        }
    }
    return 0;
}

int main(void)
{
    CHECK(!atomic_operations());
    CHECK(!ordering());
    CHECK(!memory());
    CHECK(!lists());
    CHECK(!strings());
    CHECK(!property_numbers());
    CHECK(!thread_storage());
    puts("Native RustV callback, memory, list, string and thread storage ABI checks passed");
    return 0;
}
