//! Read-only export of stock animation trees/clips for the C++ T_Ollie runner.
//! Uses the unchanged Skate 3 Rust `skate-data` loader as a decoder only.
//! Output (private): one record per line, float fields as raw hex bits.
//!   TREE PHASEBLEND <name> <parameter> <n> <child...>
//!   CLIP <name> <fps> <frames> <base_speed> <flags> <attribute count>
//!   ATTR <name> <kind> <begin> <end> <payload count> <word...>
use skate_data::animation_banks::AnimationBanks;
use skate_data::animation_metadata::{AnimationMetadata, TreeMetadata};
use std::fmt::Write;
fn walk(meta: &AnimationMetadata, name: &str, out: &mut String, seen: &mut Vec<String>) -> Result<(), String> {
    if seen.iter().any(|s| s == name) { return Ok(()); }
    seen.push(name.to_string());
    match meta.tree(name)? {
        TreeMetadata::Clip(c) => {
            writeln!(out, "CLIP {} {:08x} {:08x} {:08x} {:08x} {}", c.name, c.fps_bits, c.frames_bits, c.base_speed_bits, c.flags_word, c.attributes.len()).unwrap();
            for a in &c.attributes {
                let words: Vec<String> = a.payload_words.iter().map(|w| format!("{w:08x}")).collect();
                writeln!(out, "ATTR {} {} {:08x} {:08x} {} {}", a.name, a.type_id, a.begin_bits, a.end_bits, words.len(), words.join(" ")).unwrap();
            }
        }
        TreeMetadata::PhaseBlend(b) => {
            writeln!(out, "TREE PHASEBLEND {} {} {} {}", b.name, b.parameter, b.children.len(), b.children.join(" ")).unwrap();
            for c in &b.children { walk(meta, c, out, seen)?; }
        }
        _ => return Err(format!("{name}: tree kind not supported by this export")),
    }
    Ok(())
}
fn main() {
    let args: Vec<String> = std::env::args().collect();
    if args.len() < 4 { eprintln!("Usage: ollie-clip-export ASSET_ROOT NEW_OUT NAME..."); std::process::exit(2); }
    if std::path::Path::new(&args[2]).exists() { eprintln!("Refusing existing output"); std::process::exit(1); }
    let meta = AnimationBanks::load(std::path::Path::new(&args[1])).unwrap().metadata().unwrap();
    let mut out = String::from("S3CLIPS1\n");
    let mut seen = Vec::new();
    for name in &args[3..] { walk(&meta, name, &mut out, &mut seen).unwrap(); }
    std::fs::write(&args[2], out).unwrap();
    println!("Exported {} records", seen.len());
}
