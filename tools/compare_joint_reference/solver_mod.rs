// Harness-only module wiring: exposes the unchanged joint and drive kernels.
mod joint;
mod drive;
pub fn run(record: &mut [u32], a: &mut [u32], b: &mut [u32], drive_mode: bool) {
    if drive_mode { drive::solve(record, a, b) } else { joint::solve(record, a, b) }
}
