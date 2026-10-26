//! Read-only export of the initial RIG_TPOSE global transforms of the 24 PHYS_TPOSE
//! bones, i.e. the SkeletonData pose gathered by 82BD6F7C..6FC4 (B input of
//! GetPartFrame 82BD9878). Bind pose alone (no motion), sqt_to_matrix then
//! compose_hierarchy_in_place. Uses the unchanged Skate 3 Rust skate-data /
//! skate-core as reference DECODERS (not TU3-verified).
//! Output S3RIG01 (private), floats as raw hex bits:
//!   S3RIG01 / REFERENCE RIG_TPOSE / SOURCE <bank sha256>
//!   PART <part> <name> <hierarchy index> <16 words: rows X, Y, Z, translation>
use skate_core::animation::output::{Sqt, compose_hierarchy_in_place, sqt_to_matrix};
use skate_data::animation_banks::AnimationBanks;
use skate_data::animation_frames::AnimationFrames;
use skate_data::physics_skeleton::PhysicsSkeleton;
use std::fmt::Write;
fn main() {
    let args: Vec<String> = std::env::args().collect();
    if args.len() != 3 { eprintln!("Usage: skater-rig-export ASSET_ROOT NEW_OUT"); std::process::exit(2); }
    if std::path::Path::new(&args[2]).exists() { eprintln!("Refusing existing output"); std::process::exit(1); }
    let root = std::path::Path::new(&args[1]);
    let banks = AnimationBanks::load(root).unwrap();
    let frames = AnimationFrames::from_banks(&banks).unwrap();
    let skeleton = PhysicsSkeleton::load(&root.join("private/stock/physics-skeletons.json"), &frames.source_sha256, "PHYS_TPOSE").unwrap();
    assert_eq!(skeleton.bones.len(), 24);
    let bind = frames.named_pose("RIG_TPOSE").expect("RIG_TPOSE");
    assert_eq!(bind.samples.len(), frames.parents.len());
    let mut globals: Vec<_> = bind.samples.iter().map(|w| { let v = w.map(f32::from_bits);
        sqt_to_matrix(Sqt { scale: [v[0], v[1], v[2], 1.0], rotation: [v[3], v[4], v[5], v[6]], translation: [v[7], v[8], v[9], 1.0] }) }).collect();
    compose_hierarchy_in_place(globals.len() as i32, &frames.parents, 0, &mut globals).unwrap();
    let mut out = format!("S3RIG01\nREFERENCE RIG_TPOSE\nSOURCE {}\n", frames.source_sha256);
    for (part, bone) in skeleton.bones.iter().enumerate() {
        let index = frames.bone_names.iter().position(|n| n.eq_ignore_ascii_case(&bone.name)).expect("bone");
        let m = globals[index];
        let words: Vec<String> = m.iter().flatten().map(|v| format!("{:08x}", v.to_bits())).collect();
        writeln!(out, "PART {} {} {} {}", part, bone.name, index, words.join(" ")).unwrap();
    }
    std::fs::write(&args[2], out).unwrap();
    println!("Exported 24 RIG_TPOSE part transforms");
}
