// Harness-only module wiring. Arithmetic modules and solver/packing.rs are
// byte-identical; drive_frames.rs and solver/mod.rs are data-only shims.
#![allow(dead_code, unused_imports)]
pub mod constraint_frames;
pub mod drive_frames;
pub mod drive_parameters;
pub mod drive_solver;
pub mod native_arithmetic;
pub mod point_force;
pub mod reciprocal_sqrt;
pub mod rigid_body;
pub mod solver;
