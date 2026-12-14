/* Exercise the NDK stat layout through both SDL's filesystem and IO paths.
   SPDX-License-Identifier: Zlib */
#undef NDEBUG
#define SDL_MAIN_HANDLED
#include <SDL3/SDL.h>
#include <assert.h>
#include <limits.h>
#include <stddef.h>
#include <stdio.h>
#include <sys/stat.h>
#include <unistd.h>
#include <stdlib.h>

#if defined(__aarch64__)
_Static_assert(sizeof(struct stat) == 128 && offsetof(struct stat, st_mode) == 16, "arm64 mode");
#elif defined(__x86_64__)
_Static_assert(sizeof(struct stat) == 144 && offsetof(struct stat, st_mode) == 24, "x86-64 mode");
#else
#error Expected a 64-bit Android target
#endif
_Static_assert(offsetof(struct stat, st_size) == 48 && offsetof(struct stat, st_mtim) == 88, "stat");

int main(void)
{
    char directory[PATH_MAX], path[PATH_MAX];
    assert(getcwd(directory, sizeof(directory)));
    int n = snprintf(path, sizeof(path), "%s/utf8-\xc3\xa9-XXXXXX", directory);
    assert(n > 0 && n < (int)sizeof(path));
    const off_t length = ((off_t)1 << 33) + 19;
    int fd = mkstemp(path);
    assert(fd >= 0);
    assert(ftruncate(fd, length) == 0);
    struct stat file;
    assert(fstat(fd, &file) == 0);
    assert(close(fd) == 0);

    SDL_PathInfo info;
    assert(SDL_GetPathInfo(directory, &info));
    assert(info.type == SDL_PATHTYPE_DIRECTORY && info.size == 0);
    assert(SDL_GetPathInfo(path, &info));
    assert(info.type == SDL_PATHTYPE_FILE && info.size == (Uint64)length);
    assert(info.modify_time == file.st_mtim.tv_sec * SDL_NS_PER_SECOND + file.st_mtim.tv_nsec);
    assert(info.access_time == file.st_atim.tv_sec * SDL_NS_PER_SECOND + file.st_atim.tv_nsec);
    assert(!SDL_IOFromFile(directory, "rb"));
    SDL_IOStream *io = SDL_IOFromFile(path, "rb");
    assert(io && SDL_GetIOSize(io) == length);
    assert(SDL_SeekIO(io, -19, SDL_IO_SEEK_END) == length - 19);
    assert(SDL_CloseIO(io) && SDL_RemovePath(path));
    puts("Android stat, directory, timestamps and 8 GiB + 19 sparse file passed");
    return 0;
}
