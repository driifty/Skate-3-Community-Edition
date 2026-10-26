//! Offline checker: the unchanged Rust world-contact query
//! (primitive_triangle_world_contacts) on the skate3_pair_tests corpus of
//! capsule / triangle / rounded-box GP words against a world triangle.
//! The GP words are mapped to the reference's own ContactPrimitive fields
//! exactly as its pack() stores them. Not Xbox evidence.
#![allow(dead_code, unused_imports)]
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
mod physics {
    pub(crate) mod native_arithmetic;
    pub(crate) mod reciprocal_sqrt;
    pub mod collision;
    pub mod world_contact;
}
use math::{Basis3, Vector3};
use physics::collision::{Triangle, TriangleFeature, WorldContactSettings};
use physics::world_contact::{ContactPrimitive, primitive_triangle_world_contacts};
use std::{env, fs};

fn triangle(w: &[u32]) -> Triangle {
    let f = f32::from_bits;
    let v = |i: usize| Vector3::new(f(w[i]), f(w[i + 1]), f(w[i + 2]));
    Triangle {
        vertices: [v(0), v(8), v(12)],
        feature: TriangleFeature { normal: v(4), edges: [v(16), v(20), v(24)], flags: w[37],
                                   edge_cosines: [f(w[38]), f(w[39]), f(w[40])] },
        edge_lengths: [f(w[28]), f(w[29]), f(w[30])],
        fatness: f(w[32]),
    }
}

fn run() -> Result<(), Box<dyn std::error::Error>> {
    let args: Vec<_> = env::args_os().collect();
    if args.len() != 3 { return Err("Usage: pair-rust-reference INPUT NEW_OUTPUT".into()); }
    if fs::metadata(&args[2]).is_ok() { return Err("Refusing existing output file".into()); }
    let bytes = fs::read(&args[1])?;
    if bytes.len() % 400 != 0 { return Err("Bad pair corpus length".into()); }
    let f = f32::from_bits;
    // Same constants the C++ skate3_pair_tests evaluator passes (fixed padding 0.5, zero velocity).
    let settings = WorldContactSettings { volume_padding: 0.5, maximum_separating_distance: 0.0,
        edge_cos_bend_normal_threshold: f(0x3f7f_be77), convexity_epsilon: f(0x3c23_d70a), is_object: false };
    let mut output = Vec::with_capacity(bytes.len());
    for case in bytes.chunks_exact(400) {
        let w: Vec<u32> = case.chunks_exact(4).map(|b| u32::from_le_bytes(b.try_into().unwrap())).collect();
        let (a, b) = (&w[..48], &w[48..96]);
        let v = |s: &[u32], i: usize| Vector3::new(f(s[i]), f(s[i + 1]), f(s[i + 2]));
        let primitive = match a[36] {
            2 => ContactPrimitive::Capsule { center: v(a, 0), axis: v(a, 16), half_length: f(a[28]), radius: f(a[32]) },
            3 => ContactPrimitive::Triangle(triangle(a)),
            4 => ContactPrimitive::RoundedBox {
                center: v(a, 0),
                basis: Basis3 { columns: [0, 1, 2].map(|i| [f(a[4 + 4 * i]), f(a[5 + 4 * i]), f(a[6 + 4 * i])]) },
                half_extents: Vector3::new(f(a[28]), f(a[29]), f(a[30])), radius: f(a[32]) },
            t => return Err(format!("Unsupported primitive type {t}").into()),
        };
        let mut out = [0u32; 100];
        if let Some(m) = primitive_triangle_world_contacts(primitive, triangle(b), Vector3::ZERO, settings) {
            out[0] = m.count as u32;
            out[1..4].copy_from_slice(&[m.normal.x, m.normal.y, m.normal.z].map(f32::to_bits));
            for (i, p) in m.points[..m.count].iter().enumerate() {
                out[4 + 6 * i..10 + 6 * i].copy_from_slice(&[p.a.x, p.a.y, p.a.z, p.b.x, p.b.y, p.b.z].map(f32::to_bits));
            }
        }
        for word in out { output.extend(word.to_le_bytes()); }
    }
    fs::write(&args[2], output)?;
    println!("Evaluated {} pair cases with unchanged Rust reference sources (not Xbox captures)", bytes.len() / 400);
    Ok(())
}

fn main() {
    if let Err(error) = run() { eprintln!("{error}"); std::process::exit(1); }
}
