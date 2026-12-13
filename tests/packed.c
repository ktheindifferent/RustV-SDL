// Check the packed RGB handlers with a color key taken from the source,
// deliberately nonzero X bits and widths around common vector boundaries.
#include "transfer_cases.h"

static const int flags[] = {
    0, SDL_COPY_COLORKEY, SDL_COPY_MODULATE_ALPHA, SDL_COPY_MODULATE_COLOR,
    SDL_COPY_BLEND, SDL_COPY_NEAREST, SDL_COPY_ADD, SDL_COPY_BLEND_PREMULTIPLIED
};

int main(void)
{
    int id = 0;
    for (int src = 1; src < 26; ++src)
        for (int dst = 0; dst < 26; ++dst)
            for (int kind = 0; kind < (int)SDL_arraysize(flags); ++kind)
                for (int variant = 0; variant < (kind < 2 ? 16 : 1); ++variant)
                    compare_transfer(id++, src, dst, kind, variant, flags[kind], SDL_CalculateBlitN, false);
    SDL_Quit();
    return 0;
}
