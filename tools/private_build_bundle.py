#!/usr/bin/env python3
"""Export/import ignored inputs for the current C++ viewer; never publishes them."""
import argparse
import hashlib
import json
from pathlib import Path, PurePosixPath
import shutil
import subprocess
import zipfile

GENERATED = ['joint_build_82AE3BC8.inc', 'drive_build_82AE1AE8.inc',
    'ground_jump_82D93618.inc', 'part_set_transform_82BD4318.inc',
    'hook_angular_only_82C05658.inc', 'hook_angular_soft_82C0D5C0.inc',
    'hook_animation_soft_82C04708.inc', 'hook_frame_82C00940.inc',
    'hook_frame_82C00AF0.inc', 'character_native.glsl', 'world_native.glsl', 'shadow_native.glsl']
RUNTIME = ['deck.s3deck', 'board.s3deck', 'board-jump.s3deck', 'board-v4.s3deck',
    'skater-drives.s3skel', 'skater-rig.s3rig', 'skater-parents.s3parents',
    'ollie.s3pose', 'ollie.s3clips', 'skater-skinned.s3skater',
    'skater-materials.s3matx', 'character-native.s3matx',
    'retail-board/board.s3skater', 'retail-sky/University.s3skater']
# Optional data for the features added since the first bundles (Free Play menus and missions, Edit Skater,
# pro skaters, parks, the living world, HUD trick names, startup audio): what the viewer loads at run time.
# Personal saves (profile/, cas profile / team / record / custom.*, parks/*.layout), previews, caches and the
# converters' work folders stay out.
FEATURE_FILES = ['character-native-programs.json', 'hud-data/tricks.csv',
    'retail-board/board-nativeframes.s3skater', 'retail-board/board-nativeframes.json',
    'mission-data/missions.csv', 'mission-data/progression.json', 'mission-data/challenge-rewards.json',
    'mission-data/character-unlocks.tsv', 'mission-data/world-mapinfo.tsv', 'cas/CreateSkater.skate', 'cas/CreateSkater.source.json',
    'livingworld/University.s3aipath', 'livingworld/University.s3census', 'livingworld/University.s3navmesh',
    'livingworld/University.s3rain']
FEATURE_GLOBS = ['cas/*.clip', 'cas/*.clip.json', 'cas/*.sqt',
    # every world (2026-11-03): the DLC worlds' converted maps (private/maps; base maps come from the recomp install), each world's
    # sky and frames sidecar, and the living world of each district that has one (missions/worlds.tsv rides in the missions tree).
    'maps/*.skate', 'retail-sky/*.s3skater', '*.s3frames',
    'livingworld/*.s3aipath', 'livingworld/*.s3census', 'livingworld/*.s3navmesh', 'livingworld/*.s3rain']
FEATURE_TREES = ['menu', 'missions', 'startup-audio', 'npcs/pros_f', 'parks/objects', 'parks/templates',
    'livingworld/peds', 'livingworld/vehicles', 'livingworld/aiskaters']
FEATURE_SKIP = {'menu/tu3-mapped.bin'}  # comes from --exe-image

def digest(stream):
    h = hashlib.sha256()
    for block in iter(lambda: stream.read(1024*1024), b''): h.update(block)
    return h.hexdigest()

def file_digest(path):
    with path.open('rb') as f: return digest(f)

def safe_name(name):
    p = PurePosixPath(name)
    if not name or '\\' in name or ':' in name or p.is_absolute() or any(x in ('', '.', '..') for x in name.split('/')):
        raise ValueError('Unsafe bundle path: ' + name)
    allowed = p.parts[0] == 'private' or p.parts[:2] == ('work', 'retail-ui') or (
        p.parts[:2] == ('src', 'generated') and p.suffix in ('.inc', '.glsl', '.json'))
    if not allowed: raise ValueError('Bundle cannot write repository source: ' + name)
    return p

def export(args):
    root, sources = args.repo.resolve(), {}
    def add(source, dest):
        safe_name(dest)
        source = Path(source)
        if not source.is_file() or source.is_symlink(): raise ValueError('Missing/invalid required input: ' + str(source))
        sources[dest] = source
    def tree(source, dest):
        source = Path(source)
        if not source.is_dir(): raise ValueError('Missing required input directory: ' + str(source))
        for f in sorted(source.rglob('*')):
            if f.is_symlink(): raise ValueError('Symlinks are not bundle inputs: ' + str(f))
            if f.is_file(): add(f, dest + '/' + f.relative_to(source).as_posix())
    for name in GENERATED: add(root/'src/generated'/name, 'src/generated/'+name)
    for name in RUNTIME: add(root/'private'/name, 'private/'+name)
    for name in ['University.s3collision','skater.s3skel','skater-joints.s3skel','retail-water.s3water','University.s3frames',
                 'retail-sky/DownTown.s3skater','retail-sky/Industrial.s3skater','retail-sky/SkateSchool.s3skater']: # optional: other districts' skies
        if (root/'private'/name).is_file(): add(root/'private'/name,'private/'+name)
    add(args.map, 'private/University.skate')
    add(args.exe_image, 'private/menu/tu3-mapped.bin')
    for name in ['db.big','miscboot.big']:
        add(args.game_data/'big'/name, 'private/game-data/big/'+name)
    tree(args.joystick, 'private/joystick')
    # Graph-driven skater: the stock animation banks and the ActionGraph /
    # MotionGraph stategraphs live beside the joystick PATs in the installed
    # assets (.../private/stock/data/{anim,state}); the viewer finds them under
    # the repository's private/stock/data when the installed tree is absent.
    stock = Path(args.joystick).parent
    for part in ['anim', 'state']:
        if (stock/part).is_dir(): tree(stock/part, 'private/stock/data/'+part)
        else: print(f'WARNING: no {stock/part}; the bundle will show the static skater pose')
    if (stock/'anim').is_dir(): tree(args.joystick, 'private/stock/data/joystick')  # the graph skater's PATs sit beside anim/state
    # Retail Low camera: profile from db.big, its field-name list, stock shake samples.
    for name in ['camera.s3cam', 'camera-names.txt', 'stock/data/camera/1.shk', 'stock/data/camera/2.shk']:
        if (root/'private'/name).is_file(): add(root/'private'/name, 'private/'+name)
    private = root/'private'
    features = [private/name for name in FEATURE_FILES]
    for pattern in FEATURE_GLOBS: features += sorted(private.glob(pattern))
    for name in FEATURE_TREES:
        if (private/name).is_dir(): features += sorted(f for f in (private/name).rglob('*') if f.is_file())
        else: print(f'WARNING: no private/{name}; that feature will be missing from the bundle')
    for f in features:
        name = f.relative_to(private).as_posix()
        if name in FEATURE_SKIP: continue
        if f.is_file(): add(f, 'private/'+name)
        elif name in FEATURE_FILES: print(f'WARNING: no private/{name}')
    tree(root/'work/retail-ui', 'work/retail-ui')
    if 'private/joystick/skater.pat' not in sources: raise ValueError('Joystick source lacks skater.pat')
    if 'work/retail-ui/core_menu.apt' not in sources: raise ValueError('Menu source lacks core_menu.apt')
    if args.zip.exists(): raise ValueError('Refusing to overwrite existing bundle')
    if 'private' not in {p.lower() for p in args.zip.resolve().parts}:
        raise ValueError('Store game-derived bundles under private/')
    commit = subprocess.run(['git','-C',str(root),'rev-parse','HEAD'],capture_output=True,text=True,check=True).stdout.strip()
    manifest = {'schema':1,'source_commit':commit,'files':[]}
    args.zip.parent.mkdir(parents=True,exist_ok=True)
    with zipfile.ZipFile(args.zip,'x',compression=zipfile.ZIP_DEFLATED,compresslevel=1,allowZip64=True) as z:
        for name, source in sorted(sources.items()):
            manifest['files'].append({'path':name,'size':source.stat().st_size,'sha256':file_digest(source)})
            z.write(source,name)
        z.writestr('build-inputs-manifest.json',json.dumps(manifest,indent=2)+'\n')
    print(f'Exported {len(sources)} inputs; {args.zip.stat().st_size:,} bytes: {args.zip}')

def import_bundle(args):
    root = args.repo.resolve()
    with zipfile.ZipFile(args.zip) as z:
        names = z.namelist()
        if len(set(names)) != len(names): raise ValueError('Duplicate ZIP members')
        manifest = json.loads(z.read('build-inputs-manifest.json'))
        if manifest.get('schema') != 1: raise ValueError('Unsupported bundle schema')
        entries = manifest['files']
        expected = {r['path'] for r in entries}
        required={'src/generated/'+n for n in GENERATED}|{'private/'+n for n in RUNTIME}|{'private/University.skate','private/menu/tu3-mapped.bin','private/game-data/big/db.big','private/game-data/big/miscboot.big','private/joystick/skater.pat','work/retail-ui/core_menu.apt'}
        if not required.issubset(expected): raise ValueError('Bundle is missing required playtest inputs')
        if len({n.casefold() for n in expected}) != len(expected): raise ValueError('Case-colliding paths')
        if len(expected) != len(entries) or set(names) != expected|{'build-inputs-manifest.json'}:
            raise ValueError('Bundle manifest does not match ZIP members')
        destinations = []
        # Validate all paths, hashes and existing-file conflicts before writing.
        for row in entries:
            name = row['path']; p = safe_name(name); dest = root.joinpath(*p.parts)
            if not dest.resolve().is_relative_to(root): raise ValueError('Path escapes destination: '+name)
            for parent in [dest,*dest.parents]:
                if parent == root: break
                if parent.is_symlink(): raise ValueError('Destination contains symlink: '+str(parent))
            if z.getinfo(name).file_size != row['size']: raise ValueError('Size mismatch: '+name)
            with z.open(name) as f:
                if digest(f) != row['sha256']: raise ValueError('Hash mismatch: '+name)
            if dest.exists() and file_digest(dest) != row['sha256'] and not args.replace:
                raise ValueError('Existing different input (use --replace deliberately): '+name)
            destinations.append((name,dest))
        for name,dest in destinations:
            dest.parent.mkdir(parents=True,exist_ok=True)
            if dest.is_file() and file_digest(dest) == next(r['sha256'] for r in entries if r['path']==name): continue
            with z.open(name) as source, dest.open('wb') as target: shutil.copyfileobj(source,target)
        report = root/'private/build-inputs-manifest.json'
        report.write_text(json.dumps(manifest,indent=2)+'\n')
    print(f'Imported/verified {len(destinations)} inputs from commit {manifest["source_commit"]}; run BUILD_VIEWER.cmd')

def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('--repo',type=Path,default=Path(__file__).resolve().parents[1])
    sub=p.add_subparsers(dest='command',required=True)
    e=sub.add_parser('export');e.add_argument('--zip',type=Path,required=True)
    for name in ['map','game-data','joystick','exe-image']:e.add_argument('--'+name,type=Path,required=True)
    i=sub.add_parser('import');i.add_argument('--zip',type=Path,required=True);i.add_argument('--replace',action='store_true')
    args=p.parse_args()
    try: export(args) if args.command=='export' else import_bundle(args)
    except (ValueError,OSError,zipfile.BadZipFile) as error:p.exit(1,'ERROR: '+str(error)+'\n')
if __name__=='__main__':main()
