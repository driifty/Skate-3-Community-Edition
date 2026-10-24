//! Offline checker: unchanged Rust triangle construction, edge decoding and
//! FixUpTriangleResult evaluated on the C++ SK3FTR01 corpus. Not Xbox evidence.
#![allow(dead_code, unused_imports)]
// Harness-only value types; no Bevy/game runtime. Fields match the reference.
mod math {
    #[derive(Clone, Copy, Debug, PartialEq)]
    pub struct Vector3 { pub x: f32, pub y: f32, pub z: f32 }
    impl Vector3 {
        pub const ZERO: Self = Self { x: 0.0, y: 0.0, z: 0.0 };
        pub fn new(x: f32, y: f32, z: f32) -> Self { Self { x, y, z } }
    }
    #[derive(Clone, Copy, Debug, PartialEq)]
    pub struct Basis3 { pub columns: [[f32; 3]; 3] }
}
// Stage-FeatureReference copies these byte-identical reference files.
mod physics {
    pub(crate) mod native_arithmetic;
    pub(crate) mod reciprocal_sqrt;
    pub mod collision;
    pub mod world_contact {
        // Copied variant list of world_contact/projection.rs PrimitiveKind.
        #[derive(Clone, Copy, Debug, PartialEq, Eq)]
        pub enum PrimitiveKind { Sphere, Capsule, Triangle, Box }
        mod arithmetic;
        mod prism_math;
        pub mod primitive_query { pub mod geometry; }
    }
    // Verbatim excerpt of skate-game/src/skate_world.rs decode_native_edges.
    pub mod edge_decode {
        use super::collision::TriangleFeature;
        include!("decode_native_edges.rs");
        pub fn decode(edges: [u8; 3]) -> Result<(u32, [f32; 3]), String> { decode_native_edges(edges) }
    }
}
use math::Vector3;
use physics::collision::{ContactPair, TriangleFeature, TriangleFixup, fix_up_triangle, world_separation_limit};
use physics::world_contact::primitive_query::geometry::triangle_from_volume;
use std::{env, fs, io::Write};

const IN: usize = 47;
const OUT: usize = 48;
fn run() -> Result<(), Box<dyn std::error::Error>> {
    let args: Vec<_> = env::args_os().collect();
    if args.len() != 3 { return Err("Usage: feature-rust-reference INPUT NEW_OUTPUT".into()); }
    let bytes = fs::read(&args[1])?;
    if bytes.len() < 12 || &bytes[..8] != b"SK3FTR01" { return Err("Bad feature corpus header".into()); }
    let count = u32::from_le_bytes(bytes[8..12].try_into()?) as usize;
    if count > 65536 || bytes.len() != 12 + count * IN * 4 { return Err("Bad feature corpus length".into()); }
    let mut output = bytes[..12].to_vec();
    let f = f32::from_bits;
    for case in bytes[12..].chunks_exact(IN * 4) {
        let w: Vec<u32> = case.chunks_exact(4).map(|b| u32::from_be_bytes(b.try_into().unwrap())).collect();
        let v = |i: usize| Vector3::new(f(w[i]), f(w[i + 1]), f(w[i + 2]));
        let edges = [w[9] as u8, (w[9] >> 8) as u8, (w[9] >> 16) as u8];
        let (has_edges, one_sided) = ((w[9] >> 24) & 1 != 0, (w[9] >> 25) & 1 != 0);
        // Same selection as skate_world.rs retail_collision_world (not copied logic beyond this).
        let (flags, cosines) = if has_edges {
            let (mut flags, cosines) = physics::edge_decode::decode(edges)?;
            flags &= !TriangleFeature::ONE_SIDED;
            if one_sided { flags |= TriangleFeature::ONE_SIDED; }
            (flags, cosines)
        } else { (0x1e1, [-1.0; 3]) };
        let tri = triangle_from_volume([v(0), v(3), v(6)], 0.0, cosines, flags);
        let mut normal = v(10);
        let mut pairs = [ContactPair { a: Vector3::ZERO, b: Vector3::ZERO }; 4];
        for (i, p) in pairs.iter_mut().enumerate() { p.a = v(18 + i * 6); p.b = v(21 + i * 6); }
        let used = (w[17] as usize).min(4);
        let accepted = fix_up_triangle(tri.feature, &mut normal, &mut pairs[..used], TriangleFixup {
            reverse: w[13] != 0, edge_cos_bend_normal_threshold: f(w[14]), convexity_epsilon: f(w[15]), is_object: w[16] != 0,
        });
        let mut out: Vec<u32> = vec![tri.feature.flags];
        out.extend(tri.feature.edge_cosines.map(f32::to_bits));
        let n = tri.feature.normal; out.extend([n.x, n.y, n.z].map(f32::to_bits));
        for e in tri.feature.edges { out.extend([e.x, e.y, e.z].map(f32::to_bits)); }
        out.extend(tri.edge_lengths.map(f32::to_bits));
        out.push(accepted as u32);
        out.extend([normal.x, normal.y, normal.z].map(f32::to_bits));
        for p in pairs { out.extend([p.a.x, p.a.y, p.a.z, p.b.x, p.b.y, p.b.z].map(f32::to_bits)); }
        out.push(world_separation_limit(v(41), tri.feature.normal, f(w[44]), f(w[45])).to_bits());
        assert_eq!(out.len(), OUT);
        for word in out { output.extend_from_slice(&word.to_be_bytes()); }
    }
    let mut file = fs::OpenOptions::new().write(true).create_new(true).open(&args[2])?;
    file.write_all(&output)?;
    println!("Evaluated {count} feature cases with unchanged Rust reference sources (not Xbox captures)");
    Ok(())
}
fn main() { if let Err(error) = run() { eprintln!("ERROR: {error}"); std::process::exit(1); } }
