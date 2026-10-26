//! Offline checker compiling the existing Rust contact builder unchanged.
#![allow(dead_code)]
// Build-BuilderReference.ps1 stages byte-identical reference files next to
// this harness, preserving Rust's normal child-module lookup layout.
#[path = "native_arithmetic.rs"]
pub(crate) mod arithmetic_reference;
mod physics { pub(crate) use crate::arithmetic_reference as native_arithmetic; }
// Only the reference's plain XYZ value type is required; no Bevy/game runtime.
mod math {
    #[derive(Clone,Copy,Debug,PartialEq)]
    pub struct Vector3 {pub x:f32,pub y:f32,pub z:f32}
    impl Vector3 {
        pub const ZERO:Self=Self{x:0.0,y:0.0,z:0.0};
        pub fn new(x:f32,y:f32,z:f32)->Self {Self{x,y,z}}
    }
}
mod contact_build;
use std::{env,fs,io::Write};
fn run()->Result<(),Box<dyn std::error::Error>> {
    let args:Vec<_>=env::args_os().collect();
    if args.len()!=3 {return Err("Usage: contact-build-rust-reference INPUT NEW_OUTPUT".into());}
    let bytes=fs::read(&args[1])?;
    if bytes.len()<12 || &bytes[..8]!=b"SK3CBR01" {return Err("Bad synthetic builder corpus header".into());}
    let count=u32::from_le_bytes(bytes[8..12].try_into()?) as usize;
    if count>4096 || bytes.len()!=12+count*260 {return Err("Bad builder corpus length".into());}
    let mut output=bytes[..12].to_vec();
    for case in bytes[12..].chunks_exact(260) {
        let words:Vec<u32>=case.chunks_exact(4).map(|b|u32::from_be_bytes(b.try_into().unwrap())).collect();
        let mut record:[u32;64]=words[..64].try_into()?;
        let dt=f32::from_bits(words[64]);
        let prepared=contact_build::prepare_contact(&record,dt);
        let inverse=prepared.effective_mass.map(arithmetic_reference::reciprocal_estimate);
        contact_build::build(&mut record,dt);
        for word in record.into_iter().chain(prepared.effective_mass.map(f32::to_bits)).chain(inverse.map(f32::to_bits)) {
            output.extend_from_slice(&word.to_be_bytes());
        }
    }
    let mut file=fs::OpenOptions::new().write(true).create_new(true).open(&args[2])?;
    file.write_all(&output)?;
    println!("Evaluated {count} synthetic rows with unchanged Rust contact builder (not Xbox captures)");
    Ok(())
}
fn main(){if let Err(error)=run(){eprintln!("ERROR: {error}");std::process::exit(1);}}
