"""Reuse the existing byte-identical staging workflow, with a capsule-only harness."""
import runpy,shutil,sys
from pathlib import Path
root,stage=map(Path,sys.argv[1:])
tool=Path(__file__).resolve().parents[1]/'compare_world_query_reference'
sys.argv=[str(tool/'stage_reference.py'),str(root),str(stage)]
runpy.run_path(str(tool/'stage_reference.py'),run_name='__main__')
original=(stage/'main.rs').read_text()
prefix=original[:original.index('use math::Vector3;')]
(stage/'main.rs').write_text(prefix+Path(__file__).with_name('capsule_reference.rs').read_text())
