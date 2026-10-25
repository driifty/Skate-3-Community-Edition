// Data-only shims: same names and layout as joint_records.rs (RetailJoint*Raw)
// and joint_solver.rs (RetailJointJacobian). No arithmetic lives here.
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
#[repr(C)]
pub struct RetailJointParametersRaw { pub words: [u32; 16] }
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
#[repr(C)]
pub struct RetailJointFramesRaw { pub words: [u32; 20] }
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
#[repr(C)]
pub struct RetailJointJacobian { pub words: [u32; 96] }
