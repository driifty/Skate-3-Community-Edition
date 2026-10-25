// Harness-only module wiring. Every arithmetic module is a byte-identical copy;
// record_shims.rs supplies only the two plain record types (see README).
#![allow(dead_code, unused_imports)]
pub mod constraint_frames;
pub mod joint_builder;
pub mod native_arithmetic;
pub mod point_force;
pub mod reciprocal_sqrt;
pub mod rigid_body;
mod record_shims;
pub mod joint_records { pub use super::record_shims::{RetailJointFramesRaw, RetailJointParametersRaw}; }
pub mod joint_solver { pub use super::record_shims::RetailJointJacobian; }
