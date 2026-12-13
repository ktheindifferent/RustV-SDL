// Exercise the same RustV sources through the SDK's checked slice interface.
// Record lengths and metadata are produced by the independent Python reader.
include!(env!("RUSTV_SLICES"));
use rustv::*;

fn limits() {
    for (offset, total, policy) in [
        (u64::MAX, 0, 0),
        (i64::MAX as u64 - 7, 0, 0),
        (0, u64::MAX, 0),
        (0, 0, 64),
    ] {
        assert_ne!(rv_sdl_wave_begin(offset, total, 12, policy).p_error, 0);
    }
    let last = rv_sdl_wave_begin(i64::MAX as u64 - 8, 0, 12, 0);
    let tag = rv_sdl_wave_step(last, b"RIFF\xff\xff\xff\xff");
    let end = rv_sdl_wave_step(tag, b"WAVE");
    assert_ne!(end.p_error, 0);
    assert_eq!(end.p_want, 0);
    assert_eq!(rv_sdl_wave_hints(b"", b"", b""), 0);
    assert_eq!(rv_sdl_wave_hints(b"maximum", b"verystrict", b"strict"), 63);
}

fn playback() {
    let data = std::fs::read(std::env::args_os().nth(2).unwrap()).unwrap();
    let mut left = data.as_slice();
    let (mut valid, mut bad) = (0, 0);
    while !left.is_empty() {
        let word = |n| u32::from_ne_bytes(left[n..n + 4].try_into().unwrap()) as usize;
        let (length, rate, size) = (word(0), word(4), word(8));
        let (file, rest) = left[12..].split_at(length);
        let (samples, remaining) = rest.split_at(size);
        left = remaining;
        let index = valid + bad + 1;
        let info = rv_sdl_wave_clip(file);
        let bytes = (info.p_frames * 8) as usize;
        assert!(bytes <= length * 32);
        let mut stereo = vec![0xaa; bytes + 16];
        let code = rv_sdl_wave_stereo(&mut stereo[7..7 + bytes], file);
        assert_eq!(stereo[..7], [0xaa; 7]);
        assert_eq!(stereo[7 + bytes..], [0xaa; 9]);
        if rate == 0 {
            assert_ne!(code, 0, "accepted bad clip {index}");
            bad += 1;
            continue;
        }
        assert_eq!(code, 0, "rejected clip {index}");
        assert_eq!(info.p_rate, rate as u64);
        assert_eq!(&stereo[7..7 + bytes], samples, "stereo samples {index}");
        stereo.fill(0x66);
        assert_eq!(rv_sdl_wave_stereo(&mut stereo[..bytes - 1], file), 22);
        assert_eq!(rv_sdl_wave_stereo(&mut stereo, file), 22);
        assert!(stereo.iter().all(|&byte| byte == 0x66));
        valid += 1;
    }
    println!("{valid} stereo playback comparisons and {bad} rejected game clips");
}

fn main() {
    limits();
    playback();
    let path = std::env::args_os().nth(1).unwrap();
    let data = std::fs::read(path).unwrap();
    let mut records = data.as_slice();
    let mut index = 0;
    while !records.is_empty() {
        index += 1;
        let word = |i: usize| u32::from_ne_bytes(records[i..i + 4].try_into().unwrap()) as u64;
        let (length, size, format) = (word(0) as usize, word(4) as usize, word(8));
        let (channels, rate, policy, limit) = (word(12), word(16), word(20), word(24));
        let (file, rest) = records[36..].split_at(length);
        let (expected, tail) = rest.split_at(size);
        records = tail;
        let plan = rv_sdl_wave_inspect(file, policy, limit);
        if plan.p_error != 0 {
            assert_eq!(format, 0, "rejected {index}");
            let code = rv_sdl_wave_unpack(&mut [], file, policy, limit);
            assert_eq!(code, plan.p_error, "inconsistent error {index}");
            assert!(!std::str::from_utf8(rv_sdl_wave_message(code))
                .unwrap()
                .is_empty());
            continue;
        }
        assert!(
            plan.p_size <= 16 * length as u64,
            "unexpected expansion {index}"
        );
        assert!(plan.p_offset + plan.p_source <= length as u64);
        let bytes = plan.p_size as usize;
        let mut output = vec![0x91u8; bytes + 16];
        let unpack = |dest: &mut [u8]| rv_sdl_wave_unpack(dest, file, policy, limit);
        assert_eq!(unpack(&mut output[7..8 + bytes]), 22);
        if bytes > 0 {
            assert_eq!(unpack(&mut output[8..7 + bytes]), 22);
        }
        assert!(output.iter().all(|&b| b == 0x91));
        let code = unpack(&mut output[7..7 + bytes]);
        assert_eq!(output[..7], [0x91; 7]);
        assert_eq!(output[7 + bytes..], [0x91; 9]);
        if format == 0 {
            assert_ne!(code, 0, "accepted invalid sample data {index}");
            continue;
        }
        assert_eq!(code, 0, "decode {index}");
        assert_eq!(
            (plan.p_format, plan.p_rate, plan.p_channels),
            (format, rate, channels)
        );
        assert_eq!(plan.p_frames * channels * (format & 255) / 8, size as u64);
        assert_eq!(bytes, size, "size {index}");
        assert_eq!(&output[7..7 + size], expected, "samples {index}");
    }
    println!("{index} WAVE files passed with the SDK slice interface");
}
