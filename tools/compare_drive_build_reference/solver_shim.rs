// Data-only solver shim around the byte-identical packing.rs.
pub use super::drive_solver::RetailDriveRows;
pub use super::rigid_body::RetailReactionCorrections;
mod packing;
pub mod packed {
    #[derive(Clone, Debug)]
    pub struct Constraint<const WORDS: usize> { pub words: [u32; WORDS], pub reaction_a: usize, pub reaction_b: usize }
    pub type Contact = Constraint<64>;
    pub type Drive = Constraint<96>;
    pub type Reaction = [u32; 16];
}
pub struct RetailContactJacobian { pub words: [u32; 64], pub reaction_index_a: usize, pub reaction_index_b: usize }
impl RetailContactJacobian { pub fn words(&self) -> &[u32; 64] { &self.words } }
pub fn solve_constraints(_: &mut [RetailContactJacobian], _: &mut [()], _: &mut [RetailDriveRows],
                         _: &mut [RetailReactionCorrections], _: u32) { unreachable!("builder differential only") }
pub fn drive_words(d: &RetailDriveRows) -> [u32; 96] { packing::drive(d).words }
