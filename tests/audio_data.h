// Shared deterministic audio fixtures.
static const SDL_AudioFormat formats[] = {
    SDL_AUDIO_S8, SDL_AUDIO_U8, SDL_AUDIO_S16LE, SDL_AUDIO_S16BE,
    SDL_AUDIO_S32LE, SDL_AUDIO_S32BE, SDL_AUDIO_F32LE, SDL_AUDIO_F32BE
};

static Uint32 word(void)
{
    static Uint32 state = 0xa8b211f1;
    state ^= state << 13;
    state ^= state >> 17;
    state ^= state << 5;
    return state;
}

static void fill(Uint8 *src, int count, SDL_AudioFormat format, bool arbitrary)
{
    const int width = SDL_AUDIO_BYTESIZE(format);
    for (int i = 0; i < count; i++) {
        Uint32 bits = word();
        if (SDL_AUDIO_ISFLOAT(format)) {
            float sample = (float)(Sint32)bits / 1073741824.0f;
            if (arbitrary && i % 3 == 1) {
                // Clip at both ends, tie at half an integer, and handle
                // infinities, signed zero, subnormals and NaN payloads.
                const Uint32 edges[] = {0, 0x80000000, 0x7fffffff, 0x3f000000, 0x3f800000,
                    0xbf800000, 0xbf800001, 0x3f7fffff, 0x3b800000, 0x37800000,
                    1, 0xffffffff, 0x7f800000, 0xff800000, 0x7fc00000, 0xffc00000};
                bits = edges[(bits >> 8) % SDL_arraysize(edges)];
            } else if (!arbitrary || i % 3 == 2) {
                memcpy(&bits, &sample, sizeof(bits));
            }
            if (format != SDL_AUDIO_F32) {
                bits = SDL_Swap32(bits);
            }
        }
        memcpy(src + i * width, &bits, width);
    }
}
