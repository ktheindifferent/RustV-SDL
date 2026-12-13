// SPDX-License-Identifier: Zlib
// The SDK slice build must work without the queue allocator or any SDL call.
include!(env!("RUSTV_SLICES"));
use rustv::*;

fn history() {
    let source: Vec<u8> = (0..129).collect();
    for width in 0..=65 {
        for n in 0..=source.len() {
            let mut data = vec![0xbb; width + 2];
            let span = &mut data[1..1 + width];
            assert!(rv_sdl_queue_reset(span, 8));
            assert!(span.iter().all(|x| *x == 128));
            assert!(rv_sdl_queue_remember(span, &source[..n]));
            let mut entire = vec![128; width];
            entire.extend_from_slice(&source[..n]);
            assert_eq!(span, &entire[entire.len() - width..]);
            assert!(rv_sdl_queue_remember(span, &source[n..]));
            assert_eq!(span, &source[source.len() - width..]);
            assert!(rv_sdl_queue_reset(span, 0x9120));
            assert!(span.iter().all(|x| *x == 0));
            assert_eq!([data[0], data[width + 1]], [0xbb; 2]);
        }
        for head in 0..=48 {
            let mut past = vec![0xce; width + 2];
            let dst = &mut past[1..1 + width];
            let possible = head + 16 >= width;
            assert_eq!(
                rv_sdl_queue_past(dst, &source[..16], &source[16..], head as u64),
                possible
            );
            if possible {
                assert_eq!(dst, &source[16 + head - width..16 + head]);
            } else {
                assert!(dst.iter().all(|x| *x == 0xce));
            }
            assert_eq!([past[0], past[width + 1]], [0xce; 2]);
        }
    }
    assert!(!rv_sdl_queue_past(&mut [0], &[], &[], u64::MAX));
}

fn chunks() {
    let chunk: Vec<u8> = (1..=65).collect();
    for head in 0..=chunk.len() {
        for length in 0..=71 {
            for flags in 0..8 {
                let (flushed, peek, direct) = (flags & 1 != 0, flags & 2 != 0, flags & 4 != 0);
                let mut target = [0xcc; 73];
                let dst = &mut target[1..1 + length];
                let part = rv_sdl_queue_part(dst, &chunk, head as u64, 8, flushed, peek, direct);
                let take = length.min(chunk.len() - head);
                let full = take == length;
                let op = if full && direct {
                    0
                } else if full {
                    1
                } else if !flushed {
                    2
                } else if peek {
                    1
                } else {
                    3
                };
                assert_eq!(part.p_operation, op);
                let copied = if op == 3 {
                    0
                } else if op == 2 {
                    take
                } else {
                    length
                };
                assert_eq!(part.p_count as usize, copied);
                assert_eq!(
                    part.p_head as usize,
                    if peek || op == 3 { head } else { head + take }
                );
                if op == 0 || op == 3 {
                    assert!(dst.iter().all(|x| *x == 0xcc));
                } else {
                    assert_eq!(&dst[..take], &chunk[head..head + take]);
                    let fill = if op == 2 { 0xcc } else { 128 };
                    assert!(dst[take..].iter().all(|x| *x == fill));
                }
                assert_eq!([target[0], target[length + 1]], [0xcc; 2]);
            }
        }
        let mut out = [0x99; 65];
        assert_eq!(rv_sdl_queue_append(&mut out, head as u64, true, &chunk), 0);
        assert_eq!(out, [0x99; 65]);
        assert_eq!(
            rv_sdl_queue_append(&mut out, head as u64, false, &chunk),
            65 - head as u64
        );
        assert_eq!(&out[head..], &chunk[..65 - head]);
        assert!(out[..head].iter().all(|x| *x == 0x99));
    }
    assert_eq!(
        rv_sdl_queue_part(&mut [0], &chunk, 66, 8, false, true, false).p_operation,
        3
    );
}

fn windows() {
    assert_eq!(rv_sdl_queue_ready(3, 2, 1, false, false), 0);
    assert_eq!(rv_sdl_queue_ready(2, 2, 1, true, true), 0);
    assert_eq!(rv_sdl_queue_ready(2, 2, 1, false, true), 1);
    assert_eq!(rv_sdl_queue_ready(2, 3, 0, false, false), 2);
    assert_eq!(rv_sdl_queue_ready(2, 3, 0, true, true), 3);
    assert_eq!(rv_sdl_queue_ready(2, 2, u64::MAX, false, false), 4);
    let stereo = rv_SdlChannels {
        p_format: 0x8120,
        p_count: 2,
    };
    let mono = rv_SdlChannels {
        p_format: 8,
        p_count: 1,
    };
    let n = rv_SdlQueueFrames {
        p_past: 2,
        p_present: 13,
        p_future: 7,
    };
    let map = [1u32.to_ne_bytes(), 0u32.to_ne_bytes()].concat();
    let limit = i64::MAX as u64;
    assert_eq!(rv_sdl_queue_rate(48000, 48000, 1.0, 0), 0);
    assert_eq!(rv_sdl_queue_rate(48000, 48000, 1.0, -1), 1 << 32);
    let half = rv_sdl_queue_rate(48000, 48000, 0.5, 0);
    assert_eq!(half, 1 << 31);
    assert_eq!(
        rv_sdl_queue_output(stereo, 56, false, half, 0, 7).p_frames,
        0
    );
    assert_eq!(
        rv_sdl_queue_output(stereo, 64, false, half, 0, 7).p_frames,
        2
    );
    assert_eq!(
        rv_sdl_queue_output(stereo, 64, true, half, 0, 7).p_frames,
        16
    );
    let last = rv_sdl_queue_output(stereo, 0, true, half, -half, 7);
    assert_eq!((last.p_frames, last.p_offset), (1, 0));
    assert_eq!(
        rv_sdl_queue_output(stereo, u64::MAX, false, half, 0, 7).p_frames,
        i32::MAX as i64
    );
    for head in 0..=205 {
        for tail in head..=215 {
            let plan = rv_sdl_queue_window(stereo, mono, &[], &[], n, head, tail, 1.0, limit);
            assert_eq!(plan.p_frames, 22);
            assert_eq!((plan.p_past, plan.p_present, plan.p_future), (16, 104, 56));
            assert_eq!((plan.p_left, plan.p_right), (2, 15));
            assert!(plan.p_convert);
            let direct = head >= 16 && tail >= head + 160;
            assert_eq!(plan.p_direct, direct);
            assert_eq!(plan.p_start, if direct { head - 16 } else { 0 });
        }
    }
    let plan =
        |a: &[u8], b: &[u8]| rv_sdl_queue_window(stereo, stereo, a, b, n, 16, 176, 1.0, limit);
    assert!(!plan(&[], &[]).p_convert && !plan(&map, &map).p_convert);
    assert!(plan(&map, &[]).p_convert && plan(&[], &map).p_convert);
    assert!(plan(&map, &[]).p_direct);
    assert_eq!(plan(&map[..7], &[]).p_frames, 0);
    assert_eq!(
        rv_sdl_queue_window(stereo, mono, &[], &[], n, 7, 6, 1.0, limit).p_frames,
        0
    );
    for value in [0x8000_0000, u64::MAX, 0x7fff_ffff] {
        let bad = rv_SdlQueueFrames {
            p_present: value,
            ..n
        };
        assert_eq!(
            rv_sdl_queue_window(stereo, mono, &[], &[], bad, 0, 1, 1.0, limit).p_frames,
            0
        );
    }
    assert_eq!(rv_sdl_queue_history_size(stereo, 8, 64), 64);
    assert_eq!(rv_sdl_queue_history_size(stereo, 8, 63), u64::MAX);
    assert_eq!(rv_sdl_queue_history_size(stereo, u64::MAX, limit), u64::MAX);
    for max in [0xffff_ffff, u64::MAX] {
        assert_eq!(rv_sdl_queue_count(3, 0, 17, max), 20);
        assert_eq!(rv_sdl_queue_count(3, 2, max, max), max);
        assert_eq!(rv_sdl_queue_count(0, 2, 1, max), max);
        assert_eq!(rv_sdl_queue_count(max - 7, 2, 8, max), max - 1);
    }
}

fn main() {
    history();
    chunks();
    windows();
    println!(
        "Verified queue windows, 38,016 partial reads, history, range guards and growth limits"
    );
}
