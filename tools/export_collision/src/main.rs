//! Offline bridge only. The C++ runtime has no Rust/Bevy dependency.
use std::{io::{BufWriter, Write}, path::PathBuf};
fn main() -> Result<(), Box<dyn std::error::Error>> {
    let args: Vec<PathBuf> = std::env::args_os().skip(1).map(Into::into).collect();
    if args.len() != 2 { return Err("Usage: skate3-collision-bridge INPUT.skate OUTPUT.s3collision".into()); }
    let map = skate_data::skate_map::SkateMap::load(&args[0])?;
    let archive = map.extensions.iter().find(|e| e.tag == *b"RWCM" && e.schema == 1)
        .ok_or("Package has no original RWCM archive; refusing portable triangle fallback")?;
    let mut signature = 0xcbf29ce484222325u64;
    let count = skate_data::retail_collision::visit_clusters(&archive.payload, |_, triangles| {
        for t in triangles {
            for point in t.points { for lane in point { for byte in lane.to_bits().to_le_bytes() { signature ^= u64::from(byte); signature = signature.wrapping_mul(0x100000001b3); } } }
            for byte in t.edges.unwrap_or([0;3]).into_iter().chain(t.surface.to_le_bytes()).chain(t.group.to_le_bytes())
                .chain([u8::from(t.edges.is_some()), u8::from(t.has_surface), u8::from(t.one_sided)]) {
                signature ^= u64::from(byte); signature = signature.wrapping_mul(0x100000001b3);
            }
        }
        Ok(())
    })?;
    if let Some(parent) = args[1].parent() { std::fs::create_dir_all(parent)?; }
    let mut output = BufWriter::new(std::fs::File::create_new(&args[1])?);
    output.write_all(b"SK3COL01")?;
    output.write_all(&1u32.to_le_bytes())?;
    output.write_all(&(map.name.len() as u32).to_le_bytes())?;
    output.write_all(map.name.as_bytes())?;
    for value in map.spawn.into_iter().chain([map.heading]) { output.write_all(&value.to_le_bytes())?; }
    output.write_all(&(archive.payload.len() as u64).to_le_bytes())?;
    output.write_all(&(count as u64).to_le_bytes())?;
    output.write_all(&archive.payload)?; output.flush()?;
    println!("EXPORTED map={:?} triangles={count} archive_bytes={} decoded_fnv64={signature:016x}", map.name, archive.payload.len());
    Ok(())
}
