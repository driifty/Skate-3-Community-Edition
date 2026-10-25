//! Offline checker: the unchanged Rust joint kernel on the SK3JNT01 corpus.
//! Harness adds only a plain Vector3 and I/O. Not Xbox evidence.
mod math {
    #[derive(Clone, Copy, Debug, PartialEq)]
    pub struct Vector3 { pub x: f32, pub y: f32, pub z: f32 }
    impl Vector3 { pub fn new(x: f32, y: f32, z: f32) -> Self { Self { x, y, z } } }
}
mod physics { pub mod solver; }
use std::{env, fs};
fn main() {
    let args: Vec<_> = env::args_os().collect();
    if args.len() != 3 && args.len() != 4 { eprintln!("Usage: joint-rust-reference IN NEW_OUT [--drive]"); std::process::exit(2); }
    let drive_mode = args.len() == 4 && args[3] == "--drive";
    if fs::metadata(&args[2]).is_ok() { eprintln!("Refusing existing output"); std::process::exit(1); }
    let bytes = fs::read(&args[1]).expect("read");
    assert!(&bytes[..8] == b"SK3JNT01");
    let n = u32::from_le_bytes(bytes[8..12].try_into().unwrap()) as usize;
    assert_eq!(bytes.len(), 12 + n * 128 * 4);
    let mut out = bytes[..12].to_vec();
    for case in bytes[12..].chunks_exact(128 * 4) {
        let mut w: Vec<u32> = case.chunks_exact(4).map(|b| u32::from_be_bytes(b.try_into().unwrap())).collect();
        let (record, rest) = w.split_at_mut(96);
        let (a, b) = rest.split_at_mut(16);
        physics::solver::run(record, a, b, drive_mode);
        for x in &w { out.extend(x.to_be_bytes()); }
    }
    fs::write(&args[2], out).expect("write");
    println!("Evaluated {n} {} cases with unchanged Rust reference sources (not Xbox captures)", if drive_mode { "drive" } else { "joint" });
}
