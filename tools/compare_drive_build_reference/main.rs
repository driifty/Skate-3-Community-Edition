//! Offline checker: the unchanged Rust drive row builder plus its native row
//! packing on the SK3DBD01 corpus. Body words map to Rust fields by guest
//! offset (see README). Not Xbox evidence.
#![allow(dead_code)]
mod math;
mod physics;
use math::{Basis3, Vector3};
use physics::drive_frames::{RetailDriveFrame, RetailDriveFrames};
use physics::drive_parameters::{RetailDriveDynamics, RetailDriveParams, RetailDriveType};
use physics::drive_solver::{build_drive_rows, RetailDriveBodyState};
use physics::rigid_body::{RetailPackedWorldInverseInertia, RetailQuaternion};
use std::{env, fs};
const IN_WORDS: usize = 8 + 1 + 16 + 8 + 44 * 3;
fn body(w: &[u32], reaction_index: usize) -> RetailDriveBodyState {
    let f = |i: usize| f32::from_bits(w[i]);
    let v = |i: usize| Vector3::new(f(i), f(i + 1), f(i + 2));
    RetailDriveBodyState {
        reaction_index,
        state: w[35],                                       // +140
        orientation: RetailQuaternion { x: f(0), y: f(1), z: f(2), w: f(3) },
        basis: Basis3 { columns: [[f(16), f(17), f(18)], [f(20), f(21), f(22)], [f(24), f(25), f(26)]] },
        center_of_mass: v(4),
        linear_velocity: v(8),
        angular_velocity: v(12),
        force_acceleration: v(36),
        torque_acceleration: v(40),
        inverse_mass: f(31),                                // +124
        world_inverse_inertia: RetailPackedWorldInverseInertia { full: v(28), split: v(32) },
    }
}
fn params(w: &[u32]) -> RetailDriveParams {
    RetailDriveParams {
        spring_or_max_velocity: f32::from_bits(w[0]),
        damping: f32::from_bits(w[1]),
        max_strength: f32::from_bits(w[2]),
        drive_type: match w[3] {
            0 => RetailDriveType::NoDrive,
            1 => RetailDriveType::SoftDrive,
            2 => RetailDriveType::HardDrive,
            _ => panic!("corpus drive type outside 0..2"),
        },
    }
}
fn frame(w: &[u32]) -> RetailDriveFrame {
    let f = |i: usize| f32::from_bits(w[i]);
    RetailDriveFrame {
        orientation: RetailQuaternion { x: f(0), y: f(1), z: f(2), w: f(3) },
        translation: Vector3::new(f(4), f(5), f(6)),
    }
}
fn main() {
    let args: Vec<_> = env::args_os().collect();
    if args.len() != 3 { eprintln!("Usage: drive-build-rust-reference IN NEW_OUT"); std::process::exit(2); }
    if fs::metadata(&args[2]).is_ok() { eprintln!("Refusing existing output"); std::process::exit(1); }
    let bytes = fs::read(&args[1]).expect("read");
    assert!(&bytes[..8] == b"SK3DBD01");
    let n = u32::from_le_bytes(bytes[8..12].try_into().unwrap()) as usize;
    assert_eq!(bytes.len(), 12 + n * IN_WORDS * 4);
    let mut out = b"SK3DBO01".to_vec();
    out.extend((n as u32).to_le_bytes());
    for case in bytes[12..].chunks_exact(IN_WORDS * 4) {
        let w: Vec<u32> = case.chunks_exact(4).map(|b| u32::from_be_bytes(b.try_into().unwrap())).collect();
        let (frames, p) = (&w[9..25], &w[25..33]);
        let rows = build_drive_rows(
            body(&w[33..77], 0),
            body(&w[77..121], 1),
            RetailDriveFrames { body_a: frame(&frames[0..8]), body_b: frame(&frames[8..16]) },
            RetailDriveDynamics { linear: params(&p[0..4]), angular: params(&p[4..8]) },
            f32::from_bits(w[121 + 40]),
        );
        for x in physics::solver::drive_words(&rows) { out.extend(x.to_be_bytes()); }
    }
    fs::write(&args[2], out).expect("write");
    println!("Evaluated {n} drive build cases with unchanged Rust reference sources (not Xbox captures)");
}
