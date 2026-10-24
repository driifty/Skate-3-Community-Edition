//! Offline differential checker only; no Rust runtime dependency in the C++ game.
//! Compile the existing Rust reference directly, without changing it or copying
//! its solver into another source tree. This is not a hardware oracle.
#[path = "../../../skate 3 recomp/crates/skate-core/src/physics/solver/contact.rs"]
mod reference_contact;
use std::{env, fs, io::Write};

fn run() -> Result<(), Box<dyn std::error::Error>> {
    let args: Vec<_> = env::args_os().collect();
    if args.len() != 3 { return Err("Usage: contact-rust-reference INPUT NEW_OUTPUT".into()); }
    let bytes = fs::read(&args[1])?;
    if bytes.len() < 12 || &bytes[..8] != b"SK3CTR01" { return Err("Bad synthetic corpus header".into()); }
    let count = u32::from_le_bytes(bytes[8..12].try_into()?) as usize;
    if count > 4096 || bytes.len() != 12 + count * 384 { return Err("Bad synthetic corpus length".into()); }
    let mut output = bytes[..12].to_vec();
    for case in bytes[12..].chunks_exact(384) {
        let words: Vec<u32> = case.chunks_exact(4).map(|b|u32::from_be_bytes(b.try_into().unwrap())).collect();
        let mut record: [u32;64] = words[..64].try_into()?;
        let mut a: [u32;16] = words[64..80].try_into()?;
        let mut b: [u32;16] = words[80..].try_into()?;
        reference_contact::solve(&mut record, &mut a, &mut b);
        for word in record.into_iter().chain(a).chain(b) { output.extend_from_slice(&word.to_be_bytes()); }
    }
    let mut file = fs::OpenOptions::new().write(true).create_new(true).open(&args[2])?;
    file.write_all(&output)?;
    println!("Evaluated {count} synthetic rows with existing Rust contact reference (not Xbox captures)");
    Ok(())
}
fn main() { if let Err(error)=run() { eprintln!("ERROR: {error}"); std::process::exit(1); } }
