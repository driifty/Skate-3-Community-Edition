//! Offline checker: the unchanged Rust world-contact query
//! (primitive_triangle_world_contacts, sphere against a world triangle)
//! evaluated on the C++ SK3WQR01 corpus. Not Xbox evidence.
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
// stage_reference.py copies these byte-identical reference trees.
mod physics {
    pub(crate) mod native_arithmetic;
    pub(crate) mod reciprocal_sqrt;
    pub mod collision;
    pub mod world_contact;
    // Verbatim excerpt of skate-game/src/skate_world.rs decode_native_edges.
    pub mod edge_decode {
        use super::collision::TriangleFeature;
        include!("decode_native_edges.rs");
        pub fn decode(edges: [u8; 3]) -> Result<(u32, [f32; 3]), String> { decode_native_edges(edges) }
    }
}
use math::Vector3;
use physics::collision::{Sphere, TriangleFeature, WorldContactSettings};
use physics::world_contact::{ContactPrimitive, primitive_triangle_world_contacts, triangle_from_volume};
use std::{env, fs};

const IN: usize = 24;
const OUT: usize = 102;

fn run() -> Result<(), Box<dyn std::error::Error>> {
    let args: Vec<_> = env::args_os().collect();
    if args.len() != 3 { return Err("Usage: world-query-rust-reference INPUT NEW_OUTPUT".into()); }
    if fs::metadata(&args[2]).is_ok() { return Err("Refusing existing output file".into()); }
    let bytes = fs::read(&args[1])?;
    if bytes.len() < 12 || &bytes[..8] != b"SK3WQR01" { return Err("Bad world-query corpus header".into()); }
    let count = u32::from_le_bytes(bytes[8..12].try_into()?) as usize;
    if count > 65536 || bytes.len() != 12 + count * IN * 4 { return Err("Bad world-query corpus length".into()); }
    let mut output = bytes[..12].to_vec();
    let f = f32::from_bits;
    for case in bytes[12..].chunks_exact(IN * 4) {
        let w: Vec<u32> = case.chunks_exact(4).map(|b| u32::from_be_bytes(b.try_into().unwrap())).collect();
        let v = |i: usize| Vector3::new(f(w[i]), f(w[i + 1]), f(w[i + 2]));
        let edges = [w[9] as u8, (w[9] >> 8) as u8, (w[9] >> 16) as u8];
        let (has_edges, one_sided) = ((w[9] >> 24) & 1 != 0, (w[9] >> 25) & 1 != 0);
        // Same selection as skate_world.rs retail_collision_world (as in compare_feature_reference).
        let (flags, cosines) = if has_edges {
            let (mut flags, cosines) = physics::edge_decode::decode(edges)?;
            flags &= !TriangleFeature::ONE_SIDED;
            if one_sided { flags |= TriangleFeature::ONE_SIDED; }
            (flags, cosines)
        } else { (0x1e1, [-1.0; 3]) };
        let triangle = triangle_from_volume([v(0), v(3), v(6)], f(w[22]), cosines, flags);
        let settings = WorldContactSettings {
            volume_padding: f(w[17]), maximum_separating_distance: f(w[18]),
            edge_cos_bend_normal_threshold: f(w[19]), convexity_epsilon: f(w[20]), is_object: w[21] != 0,
        };
        let sphere = ContactPrimitive::Sphere(Sphere { center: v(10), radius: f(w[13]) });
        let manifold = primitive_triangle_world_contacts(sphere, triangle, v(14), settings);
        let mut out: Vec<u32> = Vec::with_capacity(OUT);
        match manifold {
            None => out.extend(std::iter::repeat(0).take(OUT - 1)),
            Some(m) => {
                out.push(1);
                out.push(m.count as u32);
                out.extend([m.normal.x, m.normal.y, m.normal.z].map(f32::to_bits));
                for (i, p) in m.points.iter().enumerate() {
                    if i < m.count { out.extend([p.a.x, p.a.y, p.a.z, p.b.x, p.b.y, p.b.z].map(f32::to_bits)); }
                    else { out.extend([0u32; 6]); }
                }
            }
        }
        out.push(physics::collision::world_separation_limit(v(14), triangle.feature.normal, f(w[17]), f(w[18])).to_bits());
        assert_eq!(out.len(), OUT);
        for word in out { output.extend(word.to_be_bytes()); }
    }
    fs::write(&args[2], output)?;
    println!("Evaluated {count} world-query cases with unchanged Rust reference sources (not Xbox captures)");
    Ok(())
}

fn main() {
    if let Err(error) = run() { eprintln!("{error}"); std::process::exit(1); }
}
