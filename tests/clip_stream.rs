// SPDX-License-Identifier: Zlib
// Exercise the same safe-slice entry points used by the browser SDK.
include!(env!("RUSTV_SLICES"));
use rustv::*;

fn main() {
    let mut checks = 0;
    for rate in [8000, 11025, 44100, 48000, 192000] {
        for hz in [8000, 11025, 44100, 48000, 192000] {
            let a = rv_SdlAudioSpec(0x8010, 2, rate);
            let b = rv_SdlAudioSpec(0x8120, 8, hz);
            let step = rv_sdl_resample_rate(rate, hz) as u64;
            let limit = if rate == hz { 1 } else { (6u64 << 32) + step };
            for cursor in [limit, u64::MAX] {
                assert!(!rv_sdl_audio_batch(4, a, b, cursor, false).p_output.p_valid);
            }
            for size in [1, 3, 5, 4 << 31, 1 << 63, u64::MAX] {
                assert!(!rv_sdl_audio_batch(size, a, b, 0, true).p_output.p_valid);
            }
            for cursor in [0, 1, step - 1, limit - 1] {
                if cursor >= limit {
                    continue;
                }
                for count in (0..64).chain([4095, 4096, 4097, 0x7fff_fffe, 0x7fff_ffff]) {
                    for finish in [false, true] {
                        let result = rv_sdl_audio_batch(count * 4, a, b, cursor, finish);
                        let plan = result.p_output;
                        assert!(plan.p_valid);
                        let padding = if finish || rate == hz { 0 } else { 7 };
                        let span = (count.saturating_sub(padding) << 32).saturating_sub(cursor);
                        let frames = span.div_ceil(step);
                        assert_eq!(plan.p_frames, frames);
                        assert_eq!(plan.p_size, frames * 32);
                        assert!(plan.p_work <= 400000);
                        assert!(result.p_next < limit);
                        assert_eq!(result.p_keep % 4, 0);
                        assert!(result.p_keep <= 4 * count.min(13));
                        if finish || rate == hz {
                            assert_eq!((result.p_keep, result.p_next), (0, 0));
                        } else {
                            let drop = count - result.p_keep / 4;
                            assert_eq!((drop << 32) + result.p_next, cursor + frames * step);
                            let empty =
                                rv_sdl_audio_batch(result.p_keep, a, b, result.p_next, false);
                            assert_eq!(empty.p_output.p_size, 0);
                            assert_eq!(
                                (empty.p_keep, empty.p_next),
                                (result.p_keep, result.p_next)
                            );
                        }
                        checks += 1;
                    }
                }
            }
        }
    }

    let a = rv_SdlAudioSpec(0x8010, 2, 8000);
    let b = rv_SdlAudioSpec(0x8120, 1, 192000);
    let plan = rv_sdl_audio_batch(16, a, b, 0, true).p_output;
    let mut out = vec![0x75; plan.p_size as usize];
    let mut scratch = vec![0x99; plan.p_work as usize];
    for n in [1, 1280, 1535, 1537] {
        assert!(!rv_sdl_push_audio(
            &mut out,
            &[0; 16],
            &mut scratch,
            a,
            b,
            0,
            true,
            &vec![0; n]
        ));
    }
    assert!(!rv_sdl_push_audio(
        &mut out,
        &[0; 15],
        &mut scratch,
        a,
        b,
        0,
        true,
        &[]
    ));
    assert!(!rv_sdl_push_audio(
        &mut out,
        &[0; 16],
        &mut scratch,
        a,
        b,
        0,
        false,
        &[]
    ));
    assert!(!rv_sdl_push_audio(
        &mut out,
        &[0; 16],
        &mut scratch,
        a,
        b,
        u64::MAX,
        true,
        &[]
    ));
    assert!(!rv_sdl_push_audio(
        &mut out[1..],
        &[0; 16],
        &mut scratch,
        a,
        b,
        0,
        true,
        &[]
    ));
    assert!(out.iter().all(|v| *v == 0x75));
    assert!(scratch.iter().all(|v| *v == 0x99));
    println!("{checks} stream plans passed, including 32.32 cursor limits, malformed buffers and atomic failures");
}
