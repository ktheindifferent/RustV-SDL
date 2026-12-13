// Compare every packed source and destination handled by SDL_CalculateBlitA.
#include "transfer_cases.h"

static const int flags[] = {
    SDL_COPY_BLEND, SDL_COPY_BLEND | SDL_COPY_MODULATE_ALPHA,
    SDL_COPY_BLEND | SDL_COPY_MODULATE_ALPHA | SDL_COPY_COLORKEY,
    SDL_COPY_BLEND | SDL_COPY_COLORKEY, SDL_COPY_BLEND | SDL_COPY_MODULATE_COLOR,
    SDL_COPY_BLEND | SDL_COPY_NEAREST, SDL_COPY_BLEND_PREMULTIPLIED, SDL_COPY_ADD, 0
};

int main(void)
{
    int id = 0;
    for (int src = 1; src < 26; ++src)
        for (int dst = 0; dst < 26; ++dst)
            for (int kind = 0; kind < (int)SDL_arraysize(flags); ++kind)
                for (int variant = 0; variant < (kind < 3 ? 16 : 1); ++variant)
                    compare_transfer(id++, src, dst, kind, variant, flags[kind], SDL_CalculateBlitA, true);
    SDL_Quit();
    return 0;
}
