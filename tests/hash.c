// SPDX-License-Identifier: Zlib
// One deterministic transcript per collision pattern, followed by concurrent
// writers working on disjoint keys in the same table.
#include <SDL3/SDL.h>
#include "../upstream/src/SDL_hashtable.h"
#include <stdio.h>
#include <stdint.h>

#define CHECK(condition) do { \
    if (!(condition)) { \
        fprintf(stderr, "hash test line %d: %s (%s)\n", __LINE__, #condition, SDL_GetError()); \
        return 1; \
    } \
} while (0)

enum { KEYS = 513, OPERATIONS = 20000, WORKERS = 4 };

typedef struct {
    size_t visits, releases, limit;
    Uint64 digest;
    Uint32 mask;
} Trace;

static void record(Trace *t, const void *key, const void *value)
{
    t->digest = (t->digest ^ (uintptr_t)key) * 1099511628211ULL;
    t->digest = (t->digest ^ (uintptr_t)value) * 1099511628211ULL;
}

static Uint32 SDLCALL bucket(void *userdata, const void *key)
{
    const Trace *t = userdata;
    return 63 + ((Uint32)(uintptr_t)key & t->mask);
}

static void SDLCALL release(void *userdata, const void *key, const void *value)
{
    Trace *t = userdata;
    ++t->releases;
    record(t, key, value);
}

static bool SDLCALL visit(void *userdata, const SDL_HashTable *table,
                          const void *key, const void *value)
{
    Trace *t = userdata;
    (void)table;
    record(t, key, value);
    return ++t->visits < t->limit;
}

static int exercise(Uint32 mask, int initial, bool threaded)
{
    Trace t = { 0, 0, 0, 1, mask };
    const void *truth[KEYS] = { NULL };
    Uint32 random = 0x5eed;
    size_t inserts = 0;
    SDL_HashTable *table = SDL_CreateHashTable(initial, threaded, bucket, SDL_KeyMatchID,
                                                release, &t);
    CHECK(table && SDL_HashTableEmpty(table));
    CHECK(!SDL_IterateHashTable(table, NULL, NULL));
    for (uintptr_t i = 1; i <= OPERATIONS; ++i) {
        random = 1664525 * random + 1013904223;
        const uintptr_t k = (random >> 8) % KEYS;
        const void *key = (void *)k;
        const void *value = (void *)i;
        const void *found = &truth;
        const bool exists = truth[k] != NULL;
        CHECK(SDL_FindInHashTable(table, key, &found) == exists);
        CHECK(found == (exists ? truth[k] : (const void *)&truth));
        switch (random & 3) {
        case 0:
            CHECK(SDL_RemoveFromHashTable(table, key) == exists);
            truth[k] = NULL;
            break;
        case 1:
        case 2:
        case 3: {
            const bool replace = (random & 3) != 1;
            const bool inserted = SDL_InsertIntoHashTable(table, key, value, replace);
            CHECK(inserted == (replace || !exists));
            if (inserted) {
                ++inserts;
                truth[k] = value;
            }
            break;
        }
        }
        if (!(i % 197)) {
            size_t expected = 0;
            for (uintptr_t n = 0; n < KEYS; ++n) {
                expected += truth[n] != NULL;
                CHECK(SDL_FindInHashTable(table, (void *)n, NULL) == (truth[n] != NULL));
            }
            t.visits = 0;
            t.limit = (i % 2) ? 7 : KEYS;
            CHECK(SDL_IterateHashTable(table, visit, &t));
            CHECK(t.visits == SDL_min(t.limit, expected));
            CHECK(expected + t.releases == inserts);
        }
        if (!(i % 7111)) {
            SDL_ClearHashTable(table);
            CHECK(SDL_HashTableEmpty(table) && t.releases == inserts);
            SDL_zeroa(truth);
        }
    }
    SDL_DestroyHashTable(table);
    CHECK(t.releases == inserts);
    printf("mask %u estimate %d locked %d releases %zu digest %016llx\n",
           mask, initial, threaded, t.releases, (unsigned long long)t.digest);
    return 0;
}

typedef struct {
    SDL_HashTable *table;
    uintptr_t offset;
} Worker;

static int SDLCALL writer(void *userdata)
{
    Worker *worker = userdata;
    for (uintptr_t i = 0; i < 4096; ++i) {
        void *key = (void *)(worker->offset + i);
        const void *value = NULL;
        CHECK(SDL_InsertIntoHashTable(worker->table, key, worker, false));
        CHECK(SDL_FindInHashTable(worker->table, key, &value) && value == worker);
        CHECK(SDL_RemoveFromHashTable(worker->table, key));
    }
    return 0;
}

int main(void)
{
    const Uint32 masks[] = { 0, 7, 0xff, UINT32_MAX };
    const int estimates[] = { -1, 1, 9, 1024 };
    for (size_t i = 0; i < SDL_arraysize(masks); ++i) {
        CHECK(!exercise(masks[i], estimates[i], false));
        CHECK(!exercise(masks[i], estimates[i], true));
    }
    const char *utf8 = "Lantern \xc3\xa9";
    char copy[40];
    SDL_strlcpy(copy, utf8, sizeof(copy));
    CHECK(SDL_KeyMatchString(NULL, copy, utf8));
    CHECK(!SDL_KeyMatchString(NULL, copy, NULL));
    CHECK(SDL_KeyMatchString(NULL, NULL, NULL));
    CHECK(SDL_HashID(NULL, (void *)(uintptr_t)0x12345678) == 0x12345678);
    const void *address = (void *)(uintptr_t)0x3456;
    CHECK(SDL_HashPointer(NULL, address) == SDL_murmur3_32(&address, sizeof(address), 0));
    printf("string hash %u\n", SDL_HashString(NULL, copy));

    SDL_HashTable *table = SDL_CreateHashTable(1, true, SDL_HashID, SDL_KeyMatchID, NULL, NULL);
    CHECK(table);
    SDL_Thread *threads[WORKERS];
    Worker workers[WORKERS];
    for (size_t i = 0; i < WORKERS; ++i) {
        workers[i] = (Worker){ table, i * 4096 };
        threads[i] = SDL_CreateThread(writer, "dictionary", &workers[i]);
        CHECK(threads[i]);
    }
    for (size_t i = 0; i < WORKERS; ++i) {
        int result = -1;
        SDL_WaitThread(threads[i], &result);
        CHECK(result == 0);
    }
    CHECK(SDL_HashTableEmpty(table));
    SDL_DestroyHashTable(table);
    SDL_Quit();
    return 0;
}
