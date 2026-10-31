"""Zip build-dist/Skate3Native-playtest (game_data / run.bat / run_with_living_world.bat / _internal layout) into
build-dist/Skate3Native-playtest.zip for testers. Left out: the game data (only game_data/HOW_TO_ADD_GAME_DATA.txt
goes in), this machine's Vulkan pipeline cache and the local recordings. Usage: python make_playtest_zip.py"""
import zipfile
from pathlib import Path

repo = Path(r'M:\Skate 3 Modding and saves\Native build\skate 3 cpp')
dist = repo / 'build-dist/Skate3Native-playtest'
zip_path = repo / 'build-dist/Skate3Native-playtest.zip'


def wanted(rel: Path) -> bool:
    parts = rel.parts
    if parts[0] == 'game_data':
        return rel.as_posix() == 'game_data/HOW_TO_ADD_GAME_DATA.txt'
    if parts[:2] == ('_internal', 'recordings'):
        return False
    if rel.as_posix() == '_internal/private/vulkan-pipeline.cache':
        return False
    return True


count = size = 0
with zipfile.ZipFile(zip_path, 'w', zipfile.ZIP_DEFLATED, compresslevel=6) as z:
    for path in sorted(dist.rglob('*')):
        rel = path.relative_to(dist)
        if path.is_file() and wanted(rel):
            z.write(path, Path('Skate3Native-playtest') / rel)
            count += 1
            size += path.stat().st_size
print(f'{zip_path}: {count} files, {size / 1e6:.0f} MB before compression, {zip_path.stat().st_size / 1e6:.0f} MB zipped')
