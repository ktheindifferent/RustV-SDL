/* SDL HID field positions, allocation lifetime and bit packing.
   SPDX-License-Identifier: Zlib */
#undef NDEBUG
#define SDL_MAIN_HANDLED
#define SDL_MAIN_NOIMPL
#include "joystick/hidapi/SDL_report_descriptor.h"
#include <assert.h>
#include <stdio.h>
#include "report_samples.h"

static void transcript(const Uint8 *input, int count)
{
    SDL_ReportDescriptor *desc = SDL_ParseReportDescriptor(input, count);
    assert(desc);
    printf("fields %d\n", desc->field_count);
    for (int i = 0; i < desc->field_count; ++i) {
        const DescriptorInputField *field = &desc->fields[i];
        assert(SDL_DescriptorHasUsage(desc, (Uint16)(field->usage >> 16), (Uint16)field->usage));
        printf("%u %u %d %d\n", (unsigned)field->report_id, (unsigned)field->usage,
               field->bit_offset, field->bit_size);
    }
    SDL_DestroyDescriptor(desc);
}

#ifdef PROBE_RUSTV
static void check_bits(void)
{
    Uint8 data[8];
    Uint64 pattern = 0x9e3779b97f4a7c15ULL;
    for (int trial = 0; trial < 128; ++trial) {
        pattern ^= pattern << 13;
        pattern ^= pattern >> 7;
        pattern ^= pattern << 17;
        for (int i = 0; i < 8; ++i) {
            data[i] = (Uint8)(pattern >> (8 * i));
        }
        for (int width = 1; width <= 32; ++width) {
            for (int offset = 0; offset + width <= 64; ++offset) {
                Uint32 value = 0;
                int bytes = (offset + width + 7) / 8;
                assert(SDL_ReadReportData(data, bytes, offset, width, &value));
                assert(value == ((pattern >> offset) & ((1ULL << width) - 1)));
            }
        }
    }
    Uint32 value = 7;
    assert(!SDL_ReadReportData(data, 3, 1, 24, &value) && value == 0);
    assert(!SDL_ReadReportData(data, 8, -1, 8, &value));
    assert(!SDL_ReadReportData(data, 8, 2, 33, &value));
    assert(!SDL_ReadReportData(data, 8, 0, 8, NULL));
}

static void check_short_inputs(void)
{
    const Uint8 truncated[] = { 0x07, 1, 2, 3 };
    const Uint8 no_input[] = { 0xA0, 0xC0 };
    const Uint8 range[] = {
        0x75, 8, 0x95, 3,
        0x1B, 0xFE, 0xFF, 0xFF, 0xFF, 0x2B, 0xFF, 0xFF, 0xFF, 0xFF, 0x81, 2
    };
    assert(!SDL_ParseReportDescriptor(truncated, sizeof(truncated)));
    assert(!SDL_ParseReportDescriptor(NULL, 1));
    assert(!SDL_ParseReportDescriptor(truncated, -1));
    SDL_ReportDescriptor *desc = SDL_ParseReportDescriptor(no_input, sizeof(no_input));
    assert(desc && desc->field_count == 0);
    SDL_DestroyDescriptor(desc);
    desc = SDL_ParseReportDescriptor(range, sizeof(range));
    assert(desc && desc->field_count == 3);
    assert(desc->fields[0].usage == 0xFFFFFFFEu);
    assert(desc->fields[1].usage == 0xFFFFFFFFu);
    assert(desc->fields[2].usage == 0xFFFFFFFFu);
    SDL_DestroyDescriptor(desc);
}
#endif

int main(void)
{
    for (size_t i = 0; i < SDL_arraysize(samples); ++i) {
        transcript(samples[i].data, samples[i].count);
    }
    /* Two explicit usages, a repeated last usage, padding, a range,
       and a report ID resetting the bit offset. */
    Uint8 sample[] = {
        0x05, 1, 0x09, 0x30, 0x09, 0x31, 0x75, 1, 0x95, 3, 0x81, 2,
        0x75, 3, 0x95, 2, 0x81, 1, 0x05, 9, 0x19, 1, 0x29, 8, 0x81, 2,
        0x85, 2, 0x09, 1, 0x81, 2
    };
    for (int width = 1; width <= 32; ++width) {
        sample[7] = (Uint8)width;
        for (int count = 1; count <= 16; ++count) {
            sample[9] = (Uint8)count;
            transcript(sample, sizeof(sample));
        }
    }
#ifdef PROBE_RUSTV
    check_bits();
    check_short_inputs();
#endif
    return 0;
}
