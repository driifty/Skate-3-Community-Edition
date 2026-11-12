#!/usr/bin/env python3
"""Export/import ignored inputs for the current C++ viewer; never publishes them."""
import argparse
import hashlib
import json
from pathlib import Path, PurePosixPath
import shutil
import subprocess
import zipfile

SCHEMA = 2  # 2 (2026-11-11): the retail game files under private/game-data, no converted maps / skies / clips
GENERATED = ['joint_build_82AE3BC8.inc', 'drive_build_82AE1AE8.inc',
    'ground_jump_82D93618.inc', 'part_set_transform_82BD4318.inc',
    'hook_angular_only_82C05658.inc', 'hook_angular_soft_82C0D5C0.inc',
    'hook_animation_soft_82C04708.inc', 'hook_frame_82C00940.inc',
    'hook_frame_82C00AF0.inc', 'character_native.glsl', 'world_native.glsl', 'shadow_native.glsl']
GENERATED_OPTIONAL = ['world_native.json', 'shadow_native.json']  # the generators' program tables beside the includes
# What the deck viewer reads from private/ at run time on current main (the access-time trace of the slim playtest,
# HANDOFF "PLAYTEST BUILD 236133", plus the code's own paths). Converted inputs the game no longer reads (University.skate
# and the other .skate maps, retail-sky, *.s3frames, the CAS clips / set map / thumbnails, parks, startup audio, the old
# deck / ollie profiles) stay out: the rule is to read the retail .bigs (AGENTS.md, research/RETAIL_DIRECT.md).
RUNTIME = ['board-v4.s3deck', 'skater-drives.s3skel', 'skater-rig.s3rig', 'skater-parents.s3parents',
    'skater-skinned.s3skater', 'skater-materials.s3matx', 'character-native.s3matx', 'character-native-programs.json',
    'camera.s3cam', 'retail-board/board.s3skater']
# The retail game files, copied unchanged from --game-data (the game's data folder) to private/game-data, where the viewer
# finds them from the repository root (debug_viewer find_district_stream, assets::find_cas_game_file): the worlds and their
# proxies, world objects, Edit Skater's set / parts / poses, the skater photo and CAS thumbnails, menus, missions, parks.
GAME_DATA = ['big/db.big', 'big/fedata.big', 'big/miscboot.big', 'big/miscload.big', 'big/scene.big', 'big/shaders_final.big', 'big/fedynamic.big',
    'content/createacharacter.big', 'content/livingworld.big', 'content/marquee.big', 'content/missions.big',
    'content/parkassets.big', 'content/worlddmo.big', 'anim/cac_edit_male.abin', 'anim/cac_edit_female.abin']
GAME_DATA_GLOBS = ['content/worldDIST_*.big', 'content/proxy*_100_Proxy.big']
GAME_DATA_TREES = ['content/global_locators', 'content/world']
# Optional private data of the features (missions, menus, pros, the living world, HUD trick names). Personal files
# (profile/, cas profile / team / record / custom.*, career-progress, parks/*.layout), previews, caches and the
# converters' work files (json / png sidecars) stay out.
FEATURE_FILES = ['retail-water.s3water', 'retail-board/board-nativeframes.s3skater', 'camera-names.txt', 'hud-data/tricks.csv',
    'mission-data/missions.csv', 'mission-data/progression.json', 'mission-data/challenge-rewards.json',
    'mission-data/character-unlocks.tsv', 'mission-data/world-mapinfo.tsv', 'missions/University.s3mission', 'missions/worlds.tsv']
FEATURE_GLOBS = ['menu/*.txt', 'menu/teamlogos/*', 'npcs/pros_f/*.s3skater',
    'livingworld/*.s3aipath', 'livingworld/*.s3census', 'livingworld/*.s3navmesh', 'livingworld/*.s3rain', 'livingworld/*.s3roads',
    'livingworld/peds/*.s3skater', 'livingworld/peds/*.s3matx', 'livingworld/vehicles/*.s3skater', 'livingworld/vehicles/*.s3matx',
    'livingworld/aiskaters/*.s3skater']  # the AI skaters have no .s3matx of their own
FEATURE_SKIP = {'menu/tu3-mapped.bin'}  # comes from --exe-image
LUA = 'private/third-party/lua-5.1.5'  # the missions runtime's Lua source (required: see export)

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
    for name in GENERATED_OPTIONAL:
        if (root/'src/generated'/name).is_file(): add(root/'src/generated'/name, 'src/generated/'+name)
    for name in RUNTIME: add(root/'private'/name, 'private/'+name)
    add(args.exe_image, 'private/menu/tu3-mapped.bin')
    game = Path(args.game_data)
    for name in GAME_DATA: add(game/name, 'private/game-data/'+name)
    for pattern in GAME_DATA_GLOBS:
        found = sorted(f for f in game.glob(pattern) if f.is_file())
        if not found: raise ValueError(f'No {pattern} under {game}')
        for f in found: add(f, 'private/game-data/'+f.relative_to(game).as_posix())
    for name in GAME_DATA_TREES: tree(game/name, 'private/game-data/'+name)
    # The DLC packs (Xenia's <title>/00000002 folder: one <hash> folder per pack, its .big beside a spa.bin) go to
    # private/game-data/dlc/<hash>/, where assets::dlc_root finds them: DLC worlds, clothing and Party Play.
    if args.dlc:
        packs = sorted(f for f in Path(args.dlc).glob('*/*.big') if f.is_file())
        if not packs: raise ValueError('No <hash>/*.big DLC packs under ' + str(args.dlc))
        for f in packs: add(f, 'private/game-data/dlc/' + f.parent.name + '/' + f.name)
    else: print('WARNING: no --dlc; the DLC worlds, clothing and Party Play will be missing from the bundle')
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
    # Retail Low camera's stock shake samples (the profile itself, camera.s3cam, is in RUNTIME).
    for name in ['1.shk', '2.shk']:
        shake = stock/'camera'/name if (stock/'camera'/name).is_file() else root/'private/stock/data/camera'/name
        if shake.is_file(): add(shake, 'private/stock/data/camera/'+name)
    private = root/'private'
    features = [private/name for name in FEATURE_FILES]
    for pattern in FEATURE_GLOBS:
        found = sorted(f for f in private.glob(pattern) if f.is_file())
        if not found: print(f'WARNING: no private/{pattern}; that feature will be missing from the bundle')
        features += found
    for f in features:
        name = f.relative_to(private).as_posix()
        if name in FEATURE_SKIP: continue
        if f.is_file(): add(f, 'private/'+name)
        elif name in FEATURE_FILES: print(f'WARNING: no private/{name}')
    tree(root/'work/retail-ui', 'work/retail-ui')
    # The missions runtime's Lua 5.1.5 source (MIT; missions/CMakeLists.txt): Build-Viewer.ps1 builds with missions when it
    # is there, as the source machine does; the deck viewer does not compile without them (SKATE3_HAS_MISSIONS).
    tree(root/LUA, LUA)
    if 'private/joystick/skater.pat' not in sources: raise ValueError('Joystick source lacks skater.pat')
    if 'work/retail-ui/core_menu.apt' not in sources: raise ValueError('Menu source lacks core_menu.apt')
    if args.zip.exists(): raise ValueError('Refusing to overwrite existing bundle')
    if 'private' not in {p.lower() for p in args.zip.resolve().parts}:
        raise ValueError('Store game-derived bundles under private/')
    commit = subprocess.run(['git','-C',str(root),'rev-parse','HEAD'],capture_output=True,text=True,check=True).stdout.strip()
    manifest = {'schema':SCHEMA,'source_commit':commit,'files':[]}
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
        if manifest.get('schema') != SCHEMA:
            raise ValueError(f'Unsupported bundle schema {manifest.get("schema")} (this importer reads {SCHEMA}: make a new pack with MAKE_PACK.cmd)')
        entries = manifest['files']
        expected = {r['path'] for r in entries}
        required={'src/generated/'+n for n in GENERATED}|{'private/'+n for n in RUNTIME}|{'private/game-data/'+n for n in GAME_DATA}|{
            'private/game-data/content/worldDIST_University.big','private/menu/tu3-mapped.bin','private/joystick/skater.pat','work/retail-ui/core_menu.apt',
            LUA+'/src/lua.h'}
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
    for name in ['game-data','joystick','exe-image']:e.add_argument('--'+name,type=Path,required=True)
    e.add_argument('--dlc',type=Path,help="the DLC packs' folder: one <hash> folder per pack holding its .big")
    i=sub.add_parser('import');i.add_argument('--zip',type=Path,required=True);i.add_argument('--replace',action='store_true')
    args=p.parse_args()
    try: export(args) if args.command=='export' else import_bundle(args)
    except (ValueError,OSError,zipfile.BadZipFile) as error:p.exit(1,'ERROR: '+str(error)+'\n')
if __name__=='__main__':main()
