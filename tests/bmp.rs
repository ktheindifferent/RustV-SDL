// Exercise the SDK form of the same RustV sources with checked slices.
// Input records contain file bytes followed by independent RGBA pixels.
include!(env!("RUSTV_SLICES"));
use rustv::*;

fn main() {
    let path = std::env::args_os().nth(1).unwrap();
    let data = std::fs::read(path).unwrap();
    let mut records = data.as_slice();
    let mut index = 0;
    while !records.is_empty() {
        index += 1;
        let word = |i: usize| u32::from_ne_bytes(records[i..i + 4].try_into().unwrap()) as u64;
        let (w, h, n) = (word(0), word(4), word(8) as usize);
        let (file, rest) = records[16..].split_at(n);
        let (expected, tail) = rest.split_at((w * h * 4) as usize);
        records = tail;
        if w == 0 {
            let code = rv_sdl_bmp_decode(file, &mut [0; 4096], &mut [0; 4096]);
            assert_ne!(code, 0, "invalid case {index}");
            assert!(std::str::from_utf8(rv_sdl_bmp_message(code)).is_ok());
            continue;
        }
        let info = rv_sdl_bmp_open(file);
        assert_eq!((info.p_error, info.p_width, info.p_height), (0, w, h));
        assert!(rv_sdl_bmp_required(info) <= n as u64);
        let mut work = vec![0x86; rv_sdl_bmp_workspace(info) as usize];
        let mut rgba = vec![0x27; expected.len()];
        assert_eq!(rv_sdl_bmp_decode(file, &mut rgba, &mut work), 0);
        assert_eq!(rgba, expected, "decoded case {index}");
        let mut saved = vec![0x49; rv_sdl_bmp_save_plan(w, h, 32, 0, false).p_size as usize];
        assert!(rv_sdl_bmp_encode(w, h, &rgba, &mut saved));
        rgba.fill(0);
        assert_eq!(rv_sdl_bmp_decode(&saved, &mut rgba, &mut work), 0);
        assert_eq!(rgba, expected, "encoded case {index}");
    }
    println!("{index} cases passed using the SDK slice interface");
}
