//! Offline checker: unchanged Skate 3 Rust `SkeletonBodyDefinition::new` on the
//! private S3SKEL02 profile. Prints one SKATER_WORDS line per part in the same
//! format as skate3_skater_body_tests --words. Not Xbox evidence.
use skate_core::math::Vector3;
use skate_core::physics::skeleton_body::{BoneSettings, SkeletonBodyDefinition, SkeletonBodySettings};
use std::{env, fs};
// 82BE7C20..7EC0 (same table as include/skate3/skater_profile.hpp).
const OFFSETS: [usize; 24] = [96, 312, 336, 456, 480, 528, 408, 216, 240, 288, 168, 0,
    24, 48, 72, 384, 504, 432, 360, 144, 264, 192, 120, 552];
fn main() {
    let path = env::args_os().nth(1).expect("Usage: skate3-skater-body-reference PROFILE");
    let b = fs::read(path).expect("read");
    assert!(&b[..8] == b"S3SKEL02");
    let w: Vec<u32> = b[8..].chunks_exact(4).map(|x| u32::from_le_bytes(x.try_into().unwrap())).collect();
    assert_eq!(w[0], 24);
    let bone = |i: usize| &w[1 + i * 36 + 8..1 + i * 36 + 36]; // 32-byte name = 8 words
    let base = 1 + 24 * 36;
    let skel = &w[base..base + 56];
    let bones_layout = &w[base + 56..base + 200];
    let scalars = &w[base + 56 + 144 + 110 + 207 + 8..];
    let f = |x: u32| f32::from_bits(x);
    let sizes: [Vector3; 24] = std::array::from_fn(|i| { let r = bone(i); Vector3::new(f(r[8]), f(r[9]), f(r[10])) });
    let settings: [BoneSettings; 24] = std::array::from_fn(|i| {
        let d = &bones_layout[OFFSETS[i] / 4..OFFSETS[i] / 4 + 6];
        BoneSettings { mass_factor: f(d[0]), ragdoll_mass_factor: f(d[1]), has_collision: d[2] >> 24 != 0,
            use_root_drive: (d[2] >> 16) & 255 != 0, volume_type: d[3], volume_scalar: f(d[4]), num_parents: d[5] }
    });
    let body = SkeletonBodySettings { density: f(skel[180 / 4]), root_radius: f(skel[152 / 4]),
        root_half_length: f(skel[156 / 4]), capsule_radius_scalar: f(scalars[0]),
        capsule_length_scalar: f(skel[220 / 4]), ragdoll_inverse_mass_factor: f(scalars[1]),
        inertia_multiply_type: scalars[2], inertia_factor: f(scalars[3]) };
    let def = SkeletonBodyDefinition::new(sizes, settings, body, None).expect("definition");
    let m = &def.animation_masses;
    print!("SKATER_COM {:08x}", m.total.to_bits());
    for x in m.fractional { print!(" {:08x}", x.to_bits()); }
    println!();
    for (i, p) in def.parts.iter().enumerate() {
        let a = p.animated.dynamics; let r = p.ragdoll.dynamics;
        let (im_a, im_r) = if i < 24 { (p.inverse_mass_animated, p.inverse_mass_ragdoll) } else { (0.0, 0.0) };
        println!("SKATER_WORDS {i} {:08x} {:08x} {:08x} {:08x} {:08x} {:08x} {:08x} {:08x} {:08x} {:08x}",
            a.inverse_tensor.x.to_bits(), a.inverse_tensor.y.to_bits(), a.inverse_tensor.z.to_bits(),
            a.inverse_mass.to_bits(), a.spherical.to_bits(),
            r.inverse_tensor.x.to_bits(), r.inverse_tensor.y.to_bits(), r.inverse_tensor.z.to_bits(),
            im_a.to_bits(), im_r.to_bits());
    }
}
