//! Offline checker: unchanged Rust PAT parser + Recognizer on the SK3GST01
//! corpus. Per tick: held(), then sample() with maximum_misses 10 (retail
//! recognizer +33). Same output layout as skate3_gesture_tests. Not Xbox evidence.
#![allow(dead_code)]
mod gesture_patterns;
use skate_core::input::gesture::{Recognizer, Settings};
use std::{env, fs};
fn main() {
    let args: Vec<_> = env::args_os().collect();
    if args.len() != 3 { eprintln!("Usage: gesture-rust-reference IN NEW_OUT"); std::process::exit(2); }
    if fs::metadata(&args[2]).is_ok() { eprintln!("Refusing existing output"); std::process::exit(1); }
    let b = fs::read(&args[1]).expect("read");
    assert!(&b[..8] == b"SK3GST01");
    let mut at = 8usize;
    let mut word = || { let w = u32::from_be_bytes(b[at..at + 4].try_into().unwrap()); at += 4; w };
    let n = word() as usize;
    let start = 12usize;
    let pat = std::str::from_utf8(&b[start..start + n]).expect("utf8").to_owned();
    let mut at = start + n;
    let mut next = || { let w = u32::from_be_bytes(b[at..at + 4].try_into().unwrap()); at += 4; w };
    let patterns = gesture_patterns::parse(&pat).expect("parse");
    let (sequences, ticks) = (next(), next());
    let mut out = b"SK3GSO01".to_vec();
    let mut put = |out: &mut Vec<u8>, w: u32| out.extend(w.to_be_bytes());
    put(&mut out, sequences); put(&mut out, ticks);
    for _ in 0..sequences {
        let difficulty = next();
        let mut r = Recognizer::new(patterns.clone()).unwrap();
        for _ in 0..ticks {
            let s = [f32::from_bits(next()), f32::from_bits(next())];
            let h = r.held(s);
            put(&mut out, h.map_or(u32::MAX, |i| i as u32));
            match r.sample(s, Settings { maximum_misses: 10, difficulty }) {
                Some(x) => {
                    put(&mut out, x.pattern as u32);
                    put(&mut out, x.strength.to_bits()); put(&mut out, x.distance.to_bits()); put(&mut out, x.elapsed.to_bits());
                }
                None => { put(&mut out, u32::MAX); put(&mut out, 0); put(&mut out, 0); put(&mut out, 0); }
            }
        }
    }
    fs::write(&args[2], out).expect("write");
    println!("Evaluated {sequences} gesture sequences with unchanged Rust reference sources (not Xbox captures)");
}
