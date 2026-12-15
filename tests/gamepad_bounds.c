// Exercise lengths for which the legacy parser can read past its local array.
#include "rustv_sdl.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

static RustV_View view(const char *word)
{
    RustV_View v = { (const uint8_t *)word, strlen(word) };
    return v;
}

static rv_SdlPadBinding decode(const char *element)
{
    return rv_sdl_pad_binding(0, -1, 0, view(element));
}

static void hints(void)
{
    uint8_t data[130];
    char mapping[192];
    RustV_Buffer name = { data + 1, 128 };
    for (size_t n = 0; n <= 144; ++n) {
        for (int negate = 0; negate < 2; ++negate) {
            for (int fallback = 0; fallback < 2; ++fallback) {
                memset(data, 0xee, sizeof(data));
                strcpy(mapping, "abc,Gamepad,hint:");
                if (negate) strcat(mapping, "!");
                const size_t start = strlen(mapping);
                memset(mapping + start, 'K', n);
                strcpy(mapping + start + n, fallback ? ":=-12,hint:OTHER," : ",hint:IGNORED,");
                const rv_SdlPadHint h = rv_sdl_pad_hint(view(mapping), name);
                assert(h.p_found && h.p_negate == (negate != 0));
                assert(h.p_fallback == (fallback && n <= 127 ? start + n + 2 : 0));
                assert(data[0] == 0xee && data[129] == 0xee);
                const size_t size = n < 127 ? n : 127;
                assert(!memcmp(data + 1, mapping + start, size));
                assert(data[size + 1] == 0);
            }
        }
    }
    memset(data, 0xee, sizeof(data));
    assert(!rv_sdl_pad_hint(view("name,HINT:CAPS"), name).p_found);
    assert(!rv_sdl_pad_hint(view("na,hint"), name).p_found);
    name.size = 127;
    assert(!rv_sdl_pad_hint(view("hint:!key:=1"), name).p_found);
    for (size_t i = 0; i < sizeof(data); ++i) assert(data[i] == 0xee);

    // The last 12 characters mark an old Windows GUID. Other IDs and
    // buffers with one byte too few or too many stay unchanged.
    uint8_t id[] = "!0134beef2345abcd9876504944564944?";
    RustV_Buffer guid = { id + 1, 32 };
    assert(rv_sdl_pad_windows_guid(guid));
    assert(!strcmp((const char *)id, "!030000000134abcdbeef000000000000?"));
    assert(!rv_sdl_pad_windows_guid(guid));
    for (size_t i = 0; i <= 33; ++i) {
        if (i == 32) continue;
        memcpy(id, "!0134beef2345abcd9876504944564944?", sizeof(id));
        guid.size = i;
        assert(!rv_sdl_pad_windows_guid(guid));
        assert(!strcmp((const char *)id, "!0134beef2345abcd9876504944564944?"));
    }
    puts("Gamepad hint decoding passed 580 field combinations and legacy GUID checks");
}

int main(void)
{
    hints();
    uint8_t key[23], value[131];
    RustV_Buffer output = { key + 1, 21 }, source = { value + 1, 129 };
    char words[162];
    const char *bad[] = {
        "", "-", "+", "a", "a~", "b", "h", "h0", "h0.", "h.2", "+.", "+a-1", "a+5",
        "h12.3", "b2147483648", "a9223372036854775808", "h0.999999999999999999999",
    };
    for (size_t i = 0; i < sizeof(bad) / sizeof(*bad); ++i) {
        assert(decode(bad[i]).p_kind == 0);
    }
    assert(decode("b2147483647").p_index == 2147483647);
    assert(decode("a07~").p_index == 7);
    assert(decode("-a0~").p_low == -32768 && decode("-a0~").p_high == 0);
    assert(decode("h2.12").p_index == 2 && decode("h2.12").p_low == 12);
    assert(rv_sdl_pad_binding(-1, -1, 0, view("a1")).p_kind == 0);
    rv_SdlPadBinding row = decode("a0");
    row.p_low = INT64_MIN;
    assert(rv_sdl_pad_value(row, INT64_MAX, true) == 0);
    row.p_low = -32768;
    row.p_last = INT64_MAX;
    assert(rv_sdl_pad_value(row, 0, false) == 0);
    assert(rv_sdl_pad_sample(view(""), UINT64_MAX, 0, true) == 0);
    assert(rv_sdl_pad_find(view(""), UINT64_MAX, true, 1, 0, 0, 0) == 0);
    for (int i = 0; i <= 22; ++i) {
        for (int j = 0; j <= 130; ++j) {
            memset(key, 0xa5, sizeof(key));
            memset(value, 0xa5, sizeof(value));
            memset(words, 'X', i);
            words[i] = ':';
            memset(words + i + 1, 'Y', j);
            strcpy(words + i + 1 + j, ",a:b3");
            rv_SdlPadEntry e = rv_sdl_pad_entry(view(words), 0, output, source);
            assert(key[0] == 0xa5 && key[22] == 0xa5 && value[0] == 0xa5 && value[130] == 0xa5);
            assert(key[21] == 0 && value[129] == 0);
            assert(e.p_issue == (i > 20 ? 1 : j > 128 ? 2 : 0));
            if (!e.p_issue) {
                assert(strlen((const char *)key + 1) == (size_t)i);
                assert(strlen((const char *)value + 1) == (size_t)j);
                assert(e.p_next == (size_t)(i + j + 2));
                e = rv_sdl_pad_entry(view(words), e.p_next, output, source);
                assert(!e.p_issue && e.p_next == strlen(words));
                assert(!strcmp((const char *)key + 1, "a") && !strcmp((const char *)value + 1, "b3"));
            }
        }
    }
    memset(key, 0xa5, sizeof(key));
    memset(value, 0xa5, sizeof(value));
    assert(rv_sdl_pad_entry(view("a:b1"), UINT64_MAX, output, source).p_issue == 3);
    output.size = 20;
    assert(rv_sdl_pad_entry(view("a:b1"), 0, output, source).p_issue == 3);
    output.size++;
    source.size = 128;
    assert(rv_sdl_pad_entry(view("a:b1"), 0, output, source).p_issue == 3);
    assert(key[1] == 0xa5 && value[1] == 0xa5);
    puts("Gamepad entry decoding passed 3013 size pairs, invalid indexes and truncated signs");
    return 0;
}
