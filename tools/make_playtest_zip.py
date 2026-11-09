"""Zip a playtest folder (game_data / run.bat / run_with_living_world.bat / _internal layout) for testers.
Usage: python make_playtest_zip.py [PLAYTEST_DIR [ZIP_PATH]]
Defaults: build-dist/Skate3Native-playtest -> build-dist/Skate3Native-playtest.zip.
The game data goes in (game_data/installations/<id>: every map file, assets, maps.json, settings) so testers only unzip
and run; left out: the testers' saves (game_data/profile), this machine's save and career progress, controller settings
(_internal/input_configs/*.yml) and Vulkan pipeline caches, its own Create-A-Skater skater, the local recordings and its last run's
log."""
import sys
import zipfile
from pathlib import Path

repo = Path(r'M:\Skate 3 Modding and saves\Native build\skate 3 cpp')
dist = Path(sys.argv[1]) if len(sys.argv) > 1 else repo / 'build-dist/Skate3Native-playtest'
zip_path = Path(sys.argv[2]) if len(sys.argv) > 2 else dist.with_suffix('.zip')


def wanted(rel: Path) -> bool:
    parts = rel.parts
    if parts[0] == 'game_data':
        return rel.as_posix() == 'game_data/HOW_TO_ADD_GAME_DATA.txt' or parts[:2] == ('game_data', 'installations')
    if parts[:2] == ('_internal', 'recordings'):
        return False
    if parts[:2] == ('_internal', 'private') and len(parts) == 3 and rel.name.startswith('vulkan-') and rel.suffix == '.cache':
        return False  # this machine's driver pipeline caches (vulkan-pipeline.cache, vulkan-map-*.cache)
    # this machine's own Create-A-Skater skater and team (testers start from the default one, see DEFAULT_PROFILE) and the pre-CAS backups
    if parts[:3] == ('_internal', 'private', 'cas') and (
            rel.name in ('record.txt', 'profile.txt', 'team.txt') or rel.name.startswith('custom.') or 'preview' in parts):
        return False
    if parts[:3] == ('_internal', 'private', 'profile'):
        return False  # this machine's save (the testers' saves live in game_data\profile, launch.bat --profile-dir)
    if rel.as_posix() == '_internal/private/career-progress.s3host':
        return False  # this machine's mission progress (launch.bat passes no --career-progress-save; missing = the catalogue defaults)
    if rel.as_posix() == '_internal/last_run.log':
        return False  # this machine's last run (launch.bat writes a new one each run)
    if parts[:2] == ('_internal', 'input_configs') and rel.suffix in ('.yml', '.tmp'):
        return False  # this machine's controller settings (controller_config.bat / RPCS3 files); the folder's README.txt goes in
    if '.before-cas.' in rel.name:
        return False
    return True


# Create-A-Skater seeds a new record from private/cas/profile.txt (CasSession::ensure_loaded): the testers get the default
# skater's profile (kept as profile.before-cas.txt when this machine's skater was first edited), not this machine's skater.
DEFAULT_PROFILE = ('_internal/private/cas/profile.before-cas.txt', '_internal/private/cas/profile.txt')

installations = list((dist / 'game_data/installations').glob('*/maps/University.skate'))
if not installations:
    raise SystemExit(f'no game_data/installations/<id>/maps/University.skate under {dist}: the testers would have no game data')

count = size = 0
with zipfile.ZipFile(zip_path, 'w', zipfile.ZIP_DEFLATED, compresslevel=6) as z:
    for path in sorted(dist.rglob('*')):
        rel = path.relative_to(dist)
        if path.is_file() and wanted(rel):
            z.write(path, Path('Skate3Native-playtest') / rel)
            count += 1
            size += path.stat().st_size
    default = dist / DEFAULT_PROFILE[0]
    if not default.is_file():
        raise SystemExit(f'missing {default}: the testers would start Create-A-Skater with no skater')
    z.write(default, Path('Skate3Native-playtest') / DEFAULT_PROFILE[1])
    count += 1
print(f'{zip_path}: {count} files, {size / 1e6:.0f} MB before compression, {zip_path.stat().st_size / 1e6:.0f} MB zipped')
