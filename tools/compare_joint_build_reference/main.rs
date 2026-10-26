//! Offline checker: the unchanged Rust joint row builder on the SK3JBD01
//! corpus. Body words are mapped to the Rust snapshot fields by guest offset
//! (see README); the harness adds only I/O. Not Xbox evidence.
#![allow(dead_code)]
mod math;
mod physics;
use math::{Basis3, Vector3};
use physics::joint_builder::{build_retail_joint_jacobian, RetailJointBodyInput, RetailJointBuildInput};
use physics::joint_records::{RetailJointFramesRaw, RetailJointParametersRaw};
use physics::rigid_body::{RetailPackedWorldInverseInertia, RetailQuaternion};
use std::{env, fs};
const IN_WORDS: usize = 8 + 1 + 20 + 16 + 44 * 3;
fn body(w: &[u32]) -> RetailJointBodyInput {
    let f = |i: usize| f32::from_bits(w[i]);
    let v = |i: usize| Vector3::new(f(i), f(i + 1), f(i + 2));
    RetailJointBodyInput {
        reaction_guest_address: w[7],                       // +28 (position W)
        state: w[35],                                       // +140 (split W)
        orientation: RetailQuaternion { x: f(0), y: f(1), z: f(2), w: f(3) },
        center_of_mass: v(4),                               // +16
        basis: Basis3 { columns: [[f(16), f(17), f(18)], [f(20), f(21), f(22)], [f(24), f(25), f(26)]] },
        linear_velocity: v(8),                              // +32
        angular_velocity: v(12),                            // +48
        force_acceleration: v(36),                          // +144
        torque_acceleration: v(40),                         // +160
        inverse_mass: f(31),                                // +124 (full W)
        world_inverse_inertia: RetailPackedWorldInverseInertia { full: v(28), split: v(32) },
    }
}
fn main() {
    let args: Vec<_> = env::args_os().collect();
    if args.len() != 3 { eprintln!("Usage: joint-build-rust-reference IN NEW_OUT"); std::process::exit(2); }
    if fs::metadata(&args[2]).is_ok() { eprintln!("Refusing existing output"); std::process::exit(1); }
    let bytes = fs::read(&args[1]).expect("read");
    assert!(&bytes[..8] == b"SK3JBD01");
    let n = u32::from_le_bytes(bytes[8..12].try_into().unwrap()) as usize;
    assert_eq!(bytes.len(), 12 + n * IN_WORDS * 4);
    let mut out = b"SK3JBO01".to_vec();
    out.extend((n as u32).to_le_bytes());
    for case in bytes[12..].chunks_exact(IN_WORDS * 4) {
        let w: Vec<u32> = case.chunks_exact(4).map(|b| u32::from_be_bytes(b.try_into().unwrap())).collect();
        let (joint_address, frames, params) = (w[8], &w[9..29], &w[29..45]);
        let (a, b, ctx) = (&w[45..89], &w[89..133], &w[133..177]);
        let built = build_retail_joint_jacobian(RetailJointBuildInput {
            parameters: RetailJointParametersRaw { words: params.try_into().unwrap() },
            frames: RetailJointFramesRaw { words: frames.try_into().unwrap() },
            body_a: body(a),
            body_b: body(b),
            time_step: f32::from_bits(ctx[40]),
            joint_guest_address: joint_address,
        });
        for x in built.words { out.extend(x.to_be_bytes()); }
    }
    fs::write(&args[2], out).expect("write");
    println!("Evaluated {n} joint build cases with unchanged Rust reference sources (not Xbox captures)");
}
