//! Offline checker: unchanged Skate 3 Rust `air::ground_jump::calculate` on the
//! SK3GJD01 corpus. Settings are read from the TU3 board-toolkit cache offsets
//! that 82D94C10 fills (research/OLLIE_PATH.md); hippy heights are not in that
//! cache, so cases with +2480 bit 0x1000 are reported separately by compare.py.
//! Not Xbox evidence.
use skate_core::air::ground_jump::{GroundJumpInput, GroundJumpMode, GroundJumpSettings, calculate};
use skate_core::point_graph::PointGraph;
use std::{env, fs};
const IN_WORDS: usize = 425 + 668 + 28;
fn main() {
    let args: Vec<_> = env::args_os().collect();
    if args.len() != 3 { eprintln!("Usage: skate3-ground-jump-reference IN NEW_OUT"); std::process::exit(2); }
    if fs::metadata(&args[2]).is_ok() { eprintln!("Refusing existing output"); std::process::exit(1); }
    let b = fs::read(&args[1]).expect("read");
    assert!(&b[..8] == b"SK3GJD01");
    let n = u32::from_le_bytes(b[8..12].try_into().unwrap()) as usize;
    assert_eq!(b.len(), 12 + n * IN_WORDS * 4);
    let mut out = b"SK3GJO01".to_vec();
    out.extend((n as u32).to_le_bytes());
    for case in b[12..].chunks_exact(IN_WORDS * 4) {
        let w: Vec<u32> = case.chunks_exact(4).map(|x| u32::from_be_bytes(x.try_into().unwrap())).collect();
        let (s, p, m) = (&w[..425], &w[425..425 + 668], &w[425 + 668..]);
        let fs_ = |byte: usize| f32::from_bits(s[byte / 4]);
        let fp = |byte: usize| f32::from_bits(p[byte / 4]);
        let vp = |byte: usize| [fp(byte), fp(byte + 4), fp(byte + 8), fp(byte + 12)];
        let g8 = |xs: usize, ys: usize| PointGraph::<8> { x: std::array::from_fn(|i| fs_(xs + 4 * i)), y: std::array::from_fn(|i| fs_(ys + 4 * i)) };
        let settings = GroundJumpSettings {
            vertical_response: PointGraph::<16> { x: std::array::from_fn(|i| fs_(1556 + 4 * i)), y: std::array::from_fn(|i| fs_(1620 + 4 * i)) },
            y_scalar_vs_normal_y: g8(1276, 1308),
            speed_scalar_vs_angle: g8(1356, 1388),
            minimum_height_vs_speed: g8(1424, 1456),
            maximum_height_vs_speed: g8(1488, 1520),
            speed_response_max_speed: fs_(1420),
            minimum_scalar: fs_(1684),
            maximum_y_bonus: fs_(1688),
            adjust_x_factor: fs_(1692),
            adjust_z_factor: fs_(1696),
            absolute_minimum_height: fs_(1552),
            hippy_minimum_height: 0.0,
            hippy_maximum_height: 0.0,
        };
        let mode = GroundJumpMode {
            minimum_height_64: f32::from_bits(m[16]),
            minimum_height_68: f32::from_bits(m[17]),
            maximum_height: f32::from_bits(m[18]),
        };
        let input = GroundJumpInput {
            flags_2468: p[2468 / 4], flags_2480: p[2480 / 4], flags_2484: p[2484 / 4], flags_2488: p[2488 / 4],
            effective_forward: vp(160), forward: vp(352), current_velocity: vp(400), ground_reference_position: vp(480),
            reference_up: vp(544), filtered_ground_normal: vp(576), animation_com_position: vp(592), prepared_velocity: vp(704),
            jump_strength: fp(2624), jump_controls: [fp(2628), fp(2632)], gravity_y: fp(2648), surface_speed: fp(2656),
        };
        let r = calculate(input, mode, &settings);
        for v in r.velocity { out.extend(v.to_bits().to_be_bytes()); }
        out.extend(r.scalar_16.to_bits().to_be_bytes());
        out.extend((r.active as u32).to_be_bytes());
    }
    fs::write(&args[2], out).expect("write");
    println!("Evaluated {n} ground jump cases with the unchanged Rust reference (not Xbox captures)");
}
