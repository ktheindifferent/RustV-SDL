// SPDX-License-Identifier: Zlib
// Exercise the SDK's slice build without any SDL or C library adapters.
include!(env!("RUSTV_SLICES"));
use rustv::*;

fn seek() {
    for length in [0, 1, 31, 1 << 32, i64::MAX as u64] {
        for pos in [0, length / 2, length] {
            for offset in [i64::MIN, -200, -1, 0, 1, 77, i64::MAX] {
                for (origin, base) in [(0, 0), (1, pos), (2, length)] {
                    let expected = (base as i128 + offset as i128).clamp(0, length as i128);
                    assert_eq!(rv_sdl_io_seek(length, pos, offset, origin), expected as i64);
                }
            }
        }
    }
    assert_eq!(rv_sdl_io_seek(1, 2, 0, 0), -1);
    assert_eq!(rv_sdl_io_seek(1, 0, 0, 3), -1);
    assert_eq!(rv_sdl_io_seek(u64::MAX, 0, 1, 1), -1);
}

fn contents() {
    let mut bytes = *b"_______";
    let mut copy = [0xcc; 11];
    let update = rv_sdl_io_write(&mut bytes, 2, 1, b"rustv", true);
    assert_eq!(
        (
            update.p_position,
            update.p_length,
            update.p_count,
            update.p_status
        ),
        (6, 6, 5, 0)
    );
    let short = rv_sdl_io_read(&mut copy[1..10], &bytes[..6], 2);
    assert_eq!(
        (
            short.p_position,
            short.p_length,
            short.p_count,
            short.p_status
        ),
        (6, 6, 4, 2)
    );
    assert_eq!(&copy[1..5], b"ustv");
    assert_eq!(copy[0], 0xcc);
    assert_eq!(&copy[5..], &[0xcc; 6]);
    let over = rv_sdl_io_write(&mut bytes, 6, 5, b"XYZ", true);
    assert_eq!((over.p_count, over.p_status), (0, 1));
    assert_eq!(&bytes, b"_rustv_");
    let fixed = rv_sdl_io_write(&mut bytes, 6, 5, b"XYZ", false);
    assert_eq!((fixed.p_count, fixed.p_status), (1, 1));
    assert_eq!(&bytes, b"_rustX_");
    assert_eq!(rv_sdl_io_read(&mut copy, &bytes, u64::MAX).p_status, 1);
    assert_eq!(rv_sdl_io_write(&mut bytes, 0, 2, b"X", true).p_status, 1);
    assert_eq!(
        rv_sdl_io_write(&mut bytes, u64::MAX, 0, b"X", false).p_status,
        1
    );
    assert_eq!(&bytes, b"_rustX_");
}

fn words() {
    let mut value = 0xa4bfd2256e5417a8u64;
    for _ in 0..1024 {
        value = value.wrapping_mul(6364136223846793005).wrapping_add(1);
        for size in [1, 2, 4, 8] {
            for big in [true, false] {
                let mut bytes = [0xa5; 10];
                assert!(rv_sdl_io_put(&mut bytes[1..1 + size], value, big));
                let mut expected = value.to_le_bytes()[..size].to_vec();
                if big {
                    expected.reverse();
                }
                assert_eq!(bytes[1..1 + size], expected);
                assert_eq!(bytes[0], 0xa5);
                assert_eq!(bytes[1 + size], 0xa5);
                let word = rv_sdl_io_integer(&bytes[1..1 + size], big);
                assert_eq!(word, value & (u64::MAX >> (64 - size * 8)));
                let shift = 64 - size * 8;
                let signed = ((value << shift) as i64 >> shift) as u64;
                assert_eq!(rv_sdl_io_extend(word, size as u64, true), signed);
                assert_eq!(rv_sdl_io_extend(value, size as u64, true), signed);
                assert_eq!(rv_sdl_io_extend(value, size as u64, false), word);
            }
        }
    }
    let mut odd = [7; 3];
    for signed in [true, false] {
        for name in [
            "", "8", "u", "u08", "uint8", "i8be", "u16", "u16xe", "i24le", "i64bE", "u64le ",
        ] {
            assert_eq!(rv_sdl_io_word(name.as_bytes(), signed).p_width, 0);
        }
        for (name, width, big) in [
            ("8", 1, false),
            ("16le", 2, false),
            ("16be", 2, true),
            ("32le", 4, false),
            ("32be", 4, true),
            ("64le", 8, false),
            ("64be", 8, true),
        ] {
            let code = format!("{}{name}", if signed { "i" } else { "u" });
            let word = rv_sdl_io_word(code.as_bytes(), signed);
            assert_eq!((word.p_width, word.p_big), (width, big));
            assert_eq!(rv_sdl_io_word(code.as_bytes(), !signed).p_width, 0);
        }
    }
    assert!(!rv_sdl_io_put(&mut odd, 0, true));
    assert_eq!(odd, [7; 3]);
}

fn transfers() {
    let limit = i64::MAX as u64;
    assert_eq!(rv_sdl_io_capacity(0, 0, 1024, 0, limit), 2048);
    assert_eq!(rv_sdl_io_capacity(6, 5, 4, 3, limit), 12);
    assert_eq!(rv_sdl_io_capacity(12, 2, 11, 3, 15), 15);
    assert_eq!(rv_sdl_io_capacity(12, 2, 11, 3, 14), 0);
    assert_eq!(rv_sdl_io_capacity(12, 12, 1, 3, 18), 15);
    for chunk in [1, 3, 1024, 4097] {
        let mut capacity = 0;
        let mut allocations = 0;
        for pos in 0..100_000 {
            let next = rv_sdl_io_capacity(capacity, pos, 1, chunk, limit);
            if next > capacity {
                allocations += 1;
                assert!(next > pos + 1);
            }
            assert!(next > pos && next >= capacity);
            assert_eq!(next % chunk, 0);
            capacity = next;
        }
        assert!(
            allocations <= 30,
            "{allocations} allocations for chunk {chunk}"
        );
    }
    assert_eq!(rv_sdl_io_capacity(limit, limit, 1, 1, limit), 0);
    assert_eq!(rv_sdl_io_capacity(1, 2, 1, 1, limit), 0);
    assert_eq!(rv_sdl_io_capacity(1, 0, 2, u64::MAX, limit), 0);
    assert_eq!(
        rv_sdl_io_capacity(u64::MAX - 1, 0, u64::MAX, 1, u64::MAX),
        0
    );
    assert_eq!(rv_sdl_io_load(5, 4).p_operation, 3);
    assert_eq!(rv_sdl_io_load(-1, 0).p_operation, 3);
    assert_eq!(rv_sdl_io_step(rv_sdl_io_save(1), 2, 0).p_operation, 3);
    let mut flow = rv_sdl_io_load(-1, limit);
    let mut growth = 0;
    for i in 0..100_000 {
        let last = flow.p_capacity;
        flow = rv_sdl_io_step(flow, 1, 0);
        if last != flow.p_capacity {
            growth += 1;
        }
        assert_eq!(flow.p_total, i + 1);
        assert_eq!((flow.p_request, flow.p_operation), (1024, 1));
        assert!(flow.p_total + flow.p_request <= flow.p_capacity);
    }
    assert!(growth <= 7);
    assert_eq!(rv_sdl_io_step(flow, 0, 2).p_operation, 0);
    let pending = rv_sdl_io_step(rv_sdl_io_save(2), 0, 3);
    assert_eq!(
        (pending.p_operation, pending.p_request, pending.p_total),
        (2, 2, 0)
    );
    assert_eq!(rv_sdl_io_step(pending, 2, 0).p_operation, 0);
}

fn main() {
    seek();
    contents();
    words();
    transfers();
    println!("Checked extremes, cursor guards, 8192 integers and 100000 one-byte callbacks");
}
