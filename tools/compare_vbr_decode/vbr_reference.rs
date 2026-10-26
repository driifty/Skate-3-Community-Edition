//! Offline reference: the unchanged Skate 3 Rust VBR decoder on stock bank
//! parts. For each named clip/pose part writes the part's bank offsets and the
//! Rust-decoded words of every frame (10 words per channel: scale xyz,
//! quaternion xyzw, translation xyz). Consumed by vbr_differential (TU3 code).
//! Usage: vbr-reference BANK.abin NEW_OUT NAME...   (pose names prefixed "pose:")
use skate_core::animation::vbr::VbrDecoder;
use skate_data::abin::Bank;
use std::fmt::Write;
fn main() {
    let args: Vec<String> = std::env::args().collect();
    if args.len() < 4 { eprintln!("Usage: vbr-reference BANK.abin NEW_OUT NAME..."); std::process::exit(2); }
    if std::path::Path::new(&args[2]).exists() { eprintln!("Refusing existing output"); std::process::exit(1); }
    let bank = Bank::load(std::path::Path::new(&args[1])).expect("bank");
    let mut out = String::from("S3VBRREF01\n");
    for name in &args[3..] {
        let parts = if let Some(pose) = name.strip_prefix("pose:") { bank.pose(pose).expect("pose").1.parts.clone() }
            else if let Some((_, clip)) = bank.clip(name) { clip.parts.clone() } else { eprintln!("skip {name}: not in this bank"); continue };
        for (index, entry) in parts.iter().enumerate() {
            let Some(part) = entry.part.as_ref() else { continue };
            let mut decoder = VbrDecoder::new(bank.bytes(), part.offset, part.compression_header_relative as usize,
                part.compressed_data_relative as usize).expect("vbr");
            writeln!(out, "PART {} {} {} {} {} {} {}", name, index, part.offset, part.compression_header_relative,
                part.compressed_data_relative, decoder.channel_count(), decoder.frame_count()).unwrap();
            for frame in 0..decoder.frame_count() {
                let words = decoder.decode_frame(frame).expect("frame");
                let text: Vec<String> = words.iter().flatten().map(|w| format!("{w:08x}")).collect();
                writeln!(out, "F {} {}", frame, text.join(" ")).unwrap();
            }
        }
    }
    std::fs::write(&args[2], out).unwrap();
    println!("Wrote Rust VBR reference");
}
