// Compare the SDK's safe slices, the freestanding library and a conversion
// assembled from complete frames, with and without a partial final strip.
include!(env!("RUSTV_SLICES"));
use rustv::*;

#[repr(C)]
struct Read(*const u8, u64);
#[repr(C)]
struct Write(*mut u8, u64);
fn input(b: &[u8]) -> Read {
    Read(b.as_ptr(), b.len() as u64)
}
fn buffer(b: &mut [u8]) -> Write {
    Write(b.as_mut_ptr(), b.len() as u64)
}
extern "C" {
    #[link_name = "rv_sdl_convert_frame"]
    fn standalone(
        data: Read,
        result: Write,
        w: u64,
        h: u64,
        from: Read,
        first: Read,
        to: Read,
        last: Read,
        work: Write,
        simd: bool,
    ) -> u8;
}

type Spec = (&'static str, &'static str);

fn bridge((name, space): Spec) -> Spec {
    if rv_sdl_video_format(name.as_bytes()) == 0 {
        return (name, space);
    }
    (
        if name == "p010" { "xbgr2101010" } else { "xrgb8888" },
        if space == "bt2020_full" { "hdr10" } else { "srgb" },
    )
}

fn complete(data: &[u8], width: u64, height: u64, from: Spec, to: Spec, simd: bool) -> Vec<u8> {
    let full = rv_SdlPlane { p_width: width, p_height: height, p_pitch: 0 };
    let packed = rv_SdlPlane { p_pitch: width * 4, ..full };
    let a = rv_sdl_video_format(from.0.as_bytes());
    let b = rv_sdl_video_format(to.0.as_bytes());
    let first = rv_sdl_video_space(from.1.as_bytes());
    let last = rv_sdl_video_space(to.1.as_bytes());
    let mut dst = vec![0x42; rv_sdl_pixel_bytes(to.0.as_bytes(), width, height) as usize];
    if a != 0 && b != 0 && first == last {
        assert!(rv_sdl_video_convert(a, data, full, b, &mut dst, full));
        return dst;
    }
    let (start, end) = (bridge(from), bridge(to));
    let mut src;
    let pixels = if a != 0 {
        src = vec![0; (width * height * 4) as usize];
        assert!(rv_sdl_video_decode(
            a,
            first,
            data,
            full,
            rv_sdl_rgb_format(start.0.as_bytes()),
            &mut src,
            packed
        ));
        &src[..]
    } else {
        data
    };
    let mut rgb = vec![0x42; rv_sdl_pixel_bytes(end.0.as_bytes(), width, height) as usize];
    assert!(rv_sdl_convert_pixels(
        pixels,
        &mut rgb,
        width,
        height,
        start.0.as_bytes(),
        start.1.as_bytes(),
        end.0.as_bytes(),
        end.1.as_bytes(),
        &mut [0; 1088],
        simd
    ));
    if b == 0 {
        return rgb;
    }
    assert!(rv_sdl_video_encode(&rgb, packed, b, last, &mut dst, full));
    dst
}

fn run(w: u64, h: u64, from: Spec, to: Spec, simd: bool) {
    let (a, first) = (from.0.as_bytes(), from.1.as_bytes());
    let (b, last) = (to.0.as_bytes(), to.1.as_bytes());
    let n = rv_sdl_pixel_bytes(a, w, h) as usize;
    let m = rv_sdl_pixel_bytes(b, w, h) as usize;
    let bytes = rv_sdl_frame_workspace(w, h, a, first, b, last) as usize;
    assert!(bytes <= 1088 + w as usize * 128);
    let mut work = vec![0xaa; bytes];
    let data: Vec<u8> = (0..n).map(|i| (i * 37 + i / 7 + 3) as u8).collect();
    // RGB X padding can retain the previous destination byte. Give both
    // outputs identical contents and vary the scratch bytes independently.
    let mut actual = vec![0x42; m];
    let mut dll = vec![0x42; m];
    let expected = complete(&data, w, h, from, to, simd);
    assert!(rv_sdl_convert_frame(&data, &mut actual, w, h, a, first, b, last, &mut work, simd));
    // The C entry point gets independent slices that stay alive for the call.
    work.fill(0x77);
    let result = unsafe {
        standalone(
            input(&data),
            buffer(&mut dll),
            w,
            h,
            input(a),
            input(first),
            input(b),
            input(last),
            buffer(&mut work),
            simd,
        )
    };
    assert_eq!(result, 1);
    for (name, row) in [("Rust", actual), ("C", dll)] {
        if let Some(i) = row.iter().zip(&expected).position(|(got, want)| got != want) {
            panic!("{name} {w}x{h} {from:?} to {to:?} byte {i} was {}, expected {}", row[i], expected[i]);
        }
    }
    let mut dst = vec![0x99; m];
    assert!(!rv_sdl_convert_frame(&data[1..], &mut dst, w, h, a, first, b, last, &mut work, simd));
    assert!(!rv_sdl_convert_frame(&data, &mut dst[1..], w, h, a, first, b, last, &mut work, simd));
    if bytes > 0 {
        assert!(!rv_sdl_convert_frame(&data, &mut dst, w, h, a, first, b, last, &mut work[1..], simd));
    }
    assert!(dst.iter().all(|v| *v == 0x99));
}

fn invalid() {
    let nv12 = rv_sdl_video_format(b"nv12");
    let p010 = rv_sdl_video_format(b"p010");
    let video = rv_SdlPlane { p_width: 5, p_height: 3, p_pitch: 5 };
    let deep = rv_SdlPlane { p_pitch: 10, ..video };
    let rgb = rv_SdlPlane { p_pitch: 20, ..video };
    assert_eq!(rv_sdl_pixel_bytes(b"nv12", 5, 3), 27);
    assert_eq!(rv_sdl_pixel_bytes(b"p010", 5, 3), 54);
    assert_eq!(rv_sdl_pixel_bytes(b"yuy2", 5, 3), 36);
    assert_eq!(rv_sdl_pixel_bytes(b"nope", 5, 3), 0);
    assert_eq!(rv_sdl_pixel_bytes(b"nv12", u64::MAX, 3), 0);
    assert_eq!(rv_sdl_pixel_bytes(b"nv12", 16384, 16384), 0);
    assert_eq!(rv_sdl_video_layout(p010, rv_SdlPlane { p_pitch: 11, ..video }).p_kind, 0);
    assert_eq!(
        rv_sdl_video_layout(p010, rv_SdlPlane { p_width: 1 << 30, p_height: 1, p_pitch: 0 }).p_kind,
        0
    );
    let large = rv_SdlPlane { p_width: 65537, p_height: 65537, p_pitch: 0 };
    assert_eq!(rv_sdl_video_layout(nv12, large).p_length, 65537 * 65537 + 2 * 32769 * 32769);
    let mut dst = [99; 60];
    let mut work = [0; 2048];
    let space = rv_sdl_video_space(b"bt709_full");
    assert!(!rv_sdl_video_convert(nv12, &[0; 26], video, p010, &mut dst, deep));
    assert!(!rv_sdl_video_convert(nv12, &[0; 27], video, p010, &mut dst[..53], deep));
    assert!(!rv_sdl_video_encode(&[0; 59], rgb, nv12, space, &mut dst, video));
    assert!(!rv_sdl_video_encode(&[0; 60], rgb, nv12, 0, &mut dst, video));
    assert!(!rv_sdl_video_encode(&[0; 60], rgb, p010, space, &mut dst[..53], deep));
    let short = rv_SdlPlane { p_pitch: 19, ..rgb };
    assert!(!rv_sdl_video_decode(nv12, space, &[0; 27], video, 0x16362004, &mut dst, short));
    assert!(!rv_sdl_video_decode(nv12, space, &[0; 27], video, 0x16362004, &mut dst[1..], rgb));
    assert!(!rv_sdl_video_decode(p010, space, &[0; 53], deep, 0x16572004, &mut dst, rgb));
    assert!(!rv_sdl_convert_frame(
        &[0; 27], &mut dst, 5, 3, b"nv12", b"srgb", b"rgba32", b"srgb", &mut work, true
    ));
    assert!(!rv_sdl_convert_frame(
        &[0; 60],
        &mut dst[..27],
        5,
        3,
        b"rgba32",
        b"srgb",
        b"nv12",
        b"hdr10",
        &mut work,
        true
    ));
    assert_eq!(dst, [99; 60]);
}

fn main() {
    invalid();
    let mut specs = vec![
        ("rgba32", "srgb"),
        ("rgb24", "srgb"),
        ("rgb565", "srgb"),
        ("rgba64", "linear"),
        ("xbgr2101010", "hdr10"),
        ("xrgb8888", "srgb"),
    ];
    for name in ["yv12", "iyuv", "nv12", "nv21", "yuy2", "uyvy", "yvyu", "p010"] {
        assert_ne!(rv_sdl_video_format(name.as_bytes()), 0);
        specs.push((name, "bt709"));
        specs.push((name, "bt2020_full"));
    }
    let mut count = 0;
    for (w, h) in [(1, 1), (3, 2), (18, 15), (17, 16), (7, 17), (16, 32), (33, 35)] {
        for &from in &specs {
            for &to in &specs {
                for simd in [true, false] {
                    run(w, h, from, to, simd);
                    count += 1;
                }
            }
        }
    }
    println!("{count} strip conversions matched whole frames using both native interfaces");
}
