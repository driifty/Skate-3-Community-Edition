// Data-only shim: same names and fields as drive_frames.rs.
use super::rigid_body::RetailQuaternion;
use crate::math::Vector3;
#[derive(Clone, Copy, Debug, PartialEq)]
pub struct RetailDriveFrame { pub orientation: RetailQuaternion, pub translation: Vector3 }
#[derive(Clone, Copy, Debug, PartialEq)]
pub struct RetailDriveFrames { pub body_a: RetailDriveFrame, pub body_b: RetailDriveFrame }
