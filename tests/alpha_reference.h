// When the reference library would hit one of the upstream edge cases,
// calculate the affected row using SDL's channel definitions. All other
// cases use the function returned by the original dispatcher directly.
static bool corrected_blend(SDL_BlitInfo *p)
{
    const SDL_PixelFormatDetails *s = p->src_fmt, *d = p->dst_fmt;
    const int mode = p->flags & ~SDL_COPY_RLE_MASK;
    const bool keyed = mode == (SDL_COPY_BLEND | SDL_COPY_COLORKEY | SDL_COPY_MODULATE_ALPHA) &&
                       s->bytes_per_pixel == 3 && p->dst_pal;
    bool sse = false;
#ifdef SDL_SSE2_INTRINSICS
    sse = mode == (SDL_COPY_BLEND | SDL_COPY_MODULATE_ALPHA) &&
          s->bytes_per_pixel == 4 && d->bytes_per_pixel == 4 &&
          s->Rmask == d->Rmask && s->Gmask == d->Gmask && s->Bmask == d->Bmask && SDL_HasSSE2();
#endif
    if (!keyed && !sse) return false;
    for (int y = 0; y < p->src_h; ++y) {
        for (int x = 0; x < p->src_w; ++x) {
            const Uint8 *input = p->src + y * p->src_pitch + x * s->bytes_per_pixel;
            Uint8 *out = p->dst + y * p->dst_pitch + x * d->bytes_per_pixel;
            Uint32 word;
            RETRIEVE_RGB_PIXEL(input, s->bytes_per_pixel, word);
            if (keyed && word == p->colorkey) continue;
            unsigned r, g, b, a, sr, sg, sb;
            RGB_FROM_PIXEL(word, s, sr, sg, sb);
            if (keyed) {
                const SDL_Color prior = p->dst_pal->colors[*out];
                r = prior.r;
                g = prior.g;
                b = prior.b;
                ALPHA_BLEND_RGB(sr, sg, sb, p->a, r, g, b);
                const Uint8 idx = (Uint8)((r & 224) | ((g & 224) >> 3) | (b >> 6));
                *out = p->table ? p->table[idx] : idx;
            } else {
                // Preserve SDL's high padding byte convention for XRGB.
                // For RGBX use the general mask-aware surface path.
                const bool high = (s->Rmask | s->Gmask | s->Bmask) == 0x00ffffff;
                if (!high && !p->a) continue;
                Uint32 target, packed;
                memcpy(&target, out, 4);
                RGBA_FROM_PIXEL(target, d, r, g, b, a);
                ALPHA_BLEND_RGBA(sr, sg, sb, p->a, r, g, b, a);
                PIXEL_FROM_RGBA(packed, d, r, g, b, a);
                if (high) packed |= 0xff000000;
                memcpy(out, &packed, 4);
            }
        }
    }
    return true;
}
