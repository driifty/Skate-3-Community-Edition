"""Custom cosmetics: `cosmetics_texture` mods, your own textures on the game's clothes and boards as new Edit Skater items.

The Community Edition game reads unpacked packs (info.json + mod/) from the `cosmetics` folder beside skate 3.exe
(assets/include/skate3/assets/custom_cosmetics.hpp). At every launch the launcher makes the packs it manages there equal to the
active profile's enabled cosmetics mods. A folder in `cosmetics` without the launcher's marker is the player's own and is left
alone. Format and aliases: docs/MODDING.md "Custom cosmetics".
"""
from __future__ import annotations

import hashlib
import json
import os
import re
import shutil
import uuid
from dataclasses import dataclass, field
from pathlib import Path, PurePosixPath
from typing import Any, Callable, Iterable

from .errors import ValidationError
from .game_folder import gamedata_of

COSMETICS_TYPE = "cosmetics_texture"
COSMETICS_FOLDER = "cosmetics"          # in gamedata\ (cosmetics_folder), beside skate 3.exe in an older folder
MANAGED_MARKER = ".sce-launcher.json"   # in each pack folder the launcher put there
IMAGE_SUFFIXES = (".png", ".jpg", ".jpeg")
MAX_ITEMS = 256

# The model aliases the game knows: assets/src/custom_cosmetics.cpp kAliases (tests/test_cosmetics.py keeps the two lists equal).
MODEL_ALIASES: dict[str, str] = {
    "skateboard": "the stock deck (grip on top, graphic underneath)",
    "deck": "the same as skateboard",
    "wheels": "the stock wheels",
    "trucks": "the stock trucks",
    "shortsleeve_male": "short-sleeve T-shirt (male)",
    "shortsleeve_female": "short-sleeve T-shirt (female)",
    "longsleeve_male": "long-sleeve T-shirt (male)",
    "longsleeve_female": "long-sleeve T-shirt (female)",
    "tanktop_male": "tank top (male)",
    "tanktop_female": "tank top (female)",
    "polo_male": "polo shirt (male)",
    "polo_female": "polo shirt (female)",
    "buttonshirt_male": "short-sleeve button shirt (male)",
    "buttonshirt_female": "short-sleeve button shirt (female)",
    "longsleeve_buttonshirt_male": "long-sleeve button shirt (male)",
    "longsleeve_buttonshirt_female": "long-sleeve button shirt (female)",
    "hoodie_male": "pullover hoodie (male)",
    "hoodie_female": "pullover hoodie (female)",
    "zip_hoodie_male": "zip-up hoodie (male)",
    "zip_hoodie_female": "zip-up hoodie (female)",
    "sweater_male": "pullover sweater (male)",
    "sweater_female": "pullover sweater (female)",
    "jacket_male": "track jacket, closed (male)",
    "jacket_female": "track jacket, closed (female)",
    "windbreaker_male": "windbreaker, closed (male)",
    "jeans_male": "straight-leg jeans (male)",
    "jeans_female": "straight-leg jeans (female)",
    "skinny_jeans_male": "tight jeans (male)",
    "skinny_jeans_female": "tight jeans (female)",
    "baggy_jeans_male": "baggy low jeans (male)",
    "cargo_pants_male": "cargo pants (male)",
    "sweatpants_female": "wide sweatpants (female)",
    "shorts_male": "long shorts (male)",
    "shorts_female": "frayed denim shorts (female)",
    "cargo_shorts_male": "cargo shorts (male)",
    "cargo_shorts_female": "cargo shorts (female)",
    "cap_male": "fitted cap, forwards (male)",
    "cap_female": "fitted cap, forwards (female)",
    "cap_backwards_male": "fitted cap, backwards (male)",
    "cap_backwards_female": "fitted cap, backwards (female)",
    "snapback_male": "New Era cap (male)",
    "snapback_female": "New Era cap (female)",
    "trucker_hat_male": "trucker cap (male)",
    "trucker_hat_female": "trucker cap (female)",
    "beanie_male": "beanie (male)",
    "beanie_female": "beanie (female)",
    "bucket_hat_male": "bucket hat (male)",
    "bucket_hat_female": "bucket hat (female)",
    "helmet_male": "skate helmet (male)",
    "helmet_female": "skate helmet (female)",
    "shoes": "skate shoes (both)",
    "hightops": "high-top shoes (both)",
    "socks_male": "regular socks (male)",
    "socks_female": "regular socks (female)",
    "knee_socks_male": "knee-high socks (male)",
    "knee_socks_female": "knee-high socks (female)",
}
# cosmetic_category values (custom_cosmetic_category_slots): only a check that the model is that kind of item.
CATEGORIES = frozenset({
    "skateboard", "deck", "board", "wheels", "wheel", "trucks", "truck", "shirt", "tshirt", "t-shirt", "top", "hoodie", "jacket",
    "sweater", "longsleeve", "shortsleeve", "buttonshirt", "tanktop", "pants", "trousers", "jeans", "shorts", "hat", "hats", "cap",
    "beanie", "shoes", "feet", "shoe", "socks", "sock", "glasses", "gloves", "wrist", "accessory", "accessories",
})
MODEL_ID_RE = re.compile(r"^(0x[0-9a-fA-F]{1,16}|[0-9a-fA-F]{16})$")
MODEL_NAME_RE = re.compile(r"^[a-z0-9_]{2,96}$")
# ==== PBR maps ==== (custom_cosmetics.hpp CustomCosmeticMaps) an item's own surface maps: named in info.json, else found beside
# the image as <base>_normal / _roughness / _metallic / _ao / _emissive (<base>: the image name without a colour suffix). Any
# map present draws the item with the game's PBR shading (or "shading": "pbr"; "game" keeps the retail program).
MAP_FIELDS = {"normal": "normal_file", "roughness": "roughness_file", "metallic": "metallic_file", "ao": "ao_file", "emissive": "emissive_file"}
MAP_SUFFIXES = {
    "normal": ("_normal", "_normal_dx", "_normaldx", "_nrm", "_normal_directx", "_normal_gl", "_normalgl", "_normal_ogl", "_normal_opengl"),
    "roughness": ("_roughness", "_rough"),
    "metallic": ("_metallic", "_metalness", "_metal"),
    "ao": ("_ao", "_occlusion", "_ambientocclusion", "_ambient_occlusion"),
    "emissive": ("_emissive", "_emission"),
}
COLOUR_SUFFIXES = ("_basecolor", "_base_color", "_albedo", "_diffuse", "_color", "_colour", "_col")


def find_maps(image: str, names: Iterable[str]) -> dict[str, str]:
    """The maps beside `image` (an archive / folder path) by name, as the game finds them: kind -> path."""
    folder, stem = PurePosixPath(image).parent, PurePosixPath(image).stem.casefold()
    for colour in COLOUR_SUFFIXES:
        if len(stem) > len(colour) and stem.endswith(colour):
            stem = stem[: -len(colour)]
            break
    beside = {PurePosixPath(n).stem.casefold(): n for n in names
              if PurePosixPath(n).parent == folder and PurePosixPath(n).suffix.casefold() in IMAGE_SUFFIXES and n != image}
    found = {}
    for kind, suffixes in MAP_SUFFIXES.items():
        for suffix in suffixes:
            if stem + suffix in beside:
                found[kind] = beside[stem + suffix]
                break
    return found


@dataclass(frozen=True)
class CosmeticItem:
    name: str
    model: str
    image: str
    category: str = ""
    thumbnail: str = ""
    maps: tuple[str, ...] = ()  # the PBR maps it has (normal, roughness, metallic, ao, emissive)
    pbr: bool = False           # drawn with the game's PBR shading

    @property
    def shading_label(self) -> str:
        return f"PBR ({', '.join(self.maps) or 'base colour only'})" if self.pbr else "the game's own shading"

    @property
    def model_label(self) -> str:
        if self.model in MODEL_ALIASES:
            return f"{self.model}: {MODEL_ALIASES[self.model]}"
        return self.model if MODEL_ID_RE.fullmatch(self.model) else f"{self.model} (a model name)"


@dataclass
class CosmeticsCheck:
    items: list[CosmeticItem] = field(default_factory=list)
    warnings: list[str] = field(default_factory=list)


def _text(entry: dict[str, Any], key: str, where: str) -> str:
    value = entry.get(key, "")
    if value is None:
        return ""
    if not isinstance(value, str):
        raise ValidationError(f"{where}: {key!r} must be text.")
    return value.strip()


def _pack_file(name: str, names: set[str], where: str, what: str) -> str | None:
    """The archive / folder path of a file info.json names: under mod/ first (the game's order), then the pack root."""
    path = PurePosixPath(name.replace("\\", "/"))
    if not name or path.is_absolute() or ".." in path.parts or re.match(r"^[A-Za-z]:", name):
        raise ValidationError(f"{where}: {what} {name!r} must be a file inside the package.")
    if path.suffix.casefold() not in IMAGE_SUFFIXES:
        raise ValidationError(f"{where}: {what} {name!r} must be a .png or .jpg image.")
    lowered = {n.casefold(): n for n in names}
    for candidate in (f"mod/{path.as_posix()}", path.as_posix()):
        if candidate.casefold() in lowered:
            return lowered[candidate.casefold()]
    return None


def check_cosmetics(raw: dict[str, Any], names: Iterable[str], read: Callable[[str], bytes]) -> CosmeticsCheck:
    """Validates a cosmetics_texture package: `names` are its file paths ('/' separated, as in the .sce), `read` returns one
    file's bytes. Raises ValidationError for anything the game would refuse (it loads a pack whole or not at all)."""
    data = raw.get("cosmetic_data")
    if not isinstance(data, list) or not data:
        raise ValidationError("Cosmetics mods need a non-empty \"cosmetic_data\" list in info.json.")
    if len(data) > MAX_ITEMS:
        raise ValidationError(f"Cosmetics mods hold at most {MAX_ITEMS} items.")
    files = set(names)
    result = CosmeticsCheck()
    seen: set[str] = set()
    for index, entry in enumerate(data, 1):
        where = f"cosmetic_data item {index}"
        if not isinstance(entry, dict):
            raise ValidationError(f"{where} must be an object.")
        image = _text(entry, "image_file", where)
        model = _text(entry, "model", where).casefold()
        category = (_text(entry, "cosmetic_category", where) or _text(entry, "comsetic_category", where)).casefold()
        thumbnail = _text(entry, "thumbnail", where)
        material = _text(entry, "material", where)
        if not image:
            raise ValidationError(f"{where}: \"image_file\" is missing.")
        if not model:
            raise ValidationError(f"{where}: \"model\" is missing (an alias such as skateboard, a model name or 0x<model id>).")
        if not (model in MODEL_ALIASES or MODEL_ID_RE.fullmatch(model) or MODEL_NAME_RE.fullmatch(model)):
            raise ValidationError(f"{where}: \"model\" {model!r} is not an alias, a model name or a 0x model id.")
        if material and not MODEL_ID_RE.fullmatch(material):
            raise ValidationError(f"{where}: \"material\" {material!r} must be a 0x id.")
        if category and category not in CATEGORIES:
            raise ValidationError(f"{where}: unknown \"cosmetic_category\" {category!r}.")
        found = _pack_file(image, files, where, "image_file")
        if found is None:
            raise ValidationError(f"{where}: image_file {image!r} is not in the package (looked in mod/ and the root).")
        head = read(found)[:8]
        if not (head.startswith(b"\x89PNG\r\n\x1a\n") or head.startswith(b"\xff\xd8\xff")):
            raise ValidationError(f"{where}: {found} is not a PNG or JPEG image.")
        if thumbnail and _pack_file(thumbnail, files, where, "thumbnail") is None:
            result.warnings.append(f"{where}: thumbnail {thumbnail!r} is not in the package; the image is shown instead.")
        if model not in MODEL_ALIASES and not MODEL_ID_RE.fullmatch(model):
            result.warnings.append(f"{where}: {model!r} is not one of the aliases; the game looks it up as a model name.")
        key = (_text(entry, "id", where) or image).casefold() + "\n" + model
        if key in seen:
            raise ValidationError(f"{where}: the same image and model as an earlier item (give one an \"id\").")
        seen.add(key)
        # ==== PBR maps ==== named ones must be there; otherwise the game finds them beside the image by name
        maps: dict[str, str] = {}
        for kind, key_name in MAP_FIELDS.items():
            named = _text(entry, key_name, where)
            if not named:
                continue
            located = _pack_file(named, files, where, key_name)
            if located is None:
                raise ValidationError(f"{where}: {key_name} {named!r} is not in the package (looked in mod/ and the root).")
            maps[kind] = located
        if not maps:
            maps = find_maps(found, files)
        for kind, located in maps.items():
            head = read(located)[:8]
            if not (head.startswith(b"\x89PNG\r\n\x1a\n") or head.startswith(b"\xff\xd8\xff")):
                raise ValidationError(f"{where}: {located} ({kind} map) is not a PNG or JPEG image.")
        normal_format = _text(entry, "normal_format", where).casefold()
        if normal_format and normal_format not in ("directx", "dx", "opengl", "gl"):
            raise ValidationError(f"{where}: \"normal_format\" must be \"directx\" or \"opengl\".")
        shading = _text(entry, "shading", where).casefold()
        if shading and shading not in ("pbr", "game"):
            raise ValidationError(f"{where}: \"shading\" must be \"pbr\" or \"game\".")
        pbr = bool(maps) if not shading else shading == "pbr"
        name = _text(entry, "name", where) or PurePosixPath(image).stem
        result.items.append(CosmeticItem(name, model, image, category, thumbnail, tuple(k for k in MAP_FIELDS if k in maps), pbr))
    return result


def items_of(metadata_extra: dict[str, Any], installed: Path | None = None) -> list[CosmeticItem]:
    """The items of an installed cosmetics mod's metadata (for display; `installed`: its folder, to find its maps by name)."""
    names: list[str] = []
    if installed is not None and installed.is_dir():
        names = [p.relative_to(installed).as_posix() for p in installed.rglob("*") if p.is_file()]
    lowered = {n.casefold(): n for n in names}
    out = []
    for entry in metadata_extra.get("cosmetic_data", []) or []:
        if not isinstance(entry, dict):
            continue
        image = str(entry.get("image_file", ""))
        maps = [kind for kind, key_name in MAP_FIELDS.items() if entry.get(key_name)]
        if not maps and names:
            located = lowered.get(f"mod/{image}".casefold()) or lowered.get(image.casefold())
            if located:
                maps = [kind for kind in MAP_FIELDS if kind in find_maps(located, names)]
        shading = str(entry.get("shading") or "").casefold()
        out.append(CosmeticItem(str(entry.get("name") or PurePosixPath(image).stem), str(entry.get("model", "")).casefold(), image,
                                str(entry.get("cosmetic_category") or entry.get("comsetic_category") or "").casefold(),
                                str(entry.get("thumbnail", "")), tuple(maps), bool(maps) if not shading else shading == "pbr"))
    return out


# ------------------------------------------------------------------ the game's cosmetics folder
@dataclass(frozen=True)
class CosmeticsSync:
    staged: tuple[str, ...] = ()     # enabled cosmetics mods now in the game's cosmetics folder
    copied: tuple[str, ...] = ()     # of those, the ones copied this time (new or changed)
    removed: tuple[str, ...] = ()    # launcher packs taken out (disabled or uninstalled)
    blocked: tuple[str, ...] = ()    # enabled mods whose folder name is taken by a pack the player put there


def _signature(source: Path) -> str:
    digest = hashlib.sha256()
    for path in sorted(p for p in source.rglob("*") if p.is_file()):
        stat = path.stat()
        digest.update(f"{path.relative_to(source).as_posix()}\0{stat.st_size}\0{stat.st_mtime_ns}\n".encode())
    return digest.hexdigest()


def _marker(folder: Path) -> dict[str, Any] | None:
    try:
        value = json.loads((folder / MANAGED_MARKER).read_text(encoding="utf-8"))
    except (OSError, ValueError):
        return None
    return value if isinstance(value, dict) and value.get("schema_version") == 1 else None


def cosmetics_folder(game_dir: Path) -> Path:
    """The folder the game reads cosmetics from: gamedata\\cosmetics in a Community Edition game folder (the game's playtest layout
    passes it as --cosmetics-dir), else `cosmetics` beside skate 3.exe."""
    data = gamedata_of(game_dir)
    return (data if data is not None else game_dir) / COSMETICS_FOLDER


def sync_cosmetics(game_dir: Path, mods_root: Path, enabled: Iterable[tuple[str, str]]) -> CosmeticsSync:
    """Makes the game's cosmetics folder (cosmetics_folder) hold exactly the launcher's enabled cosmetics mods (`enabled`: (mod id, version) pairs, each
    installed under `mods_root/<id>`): copies new or changed ones (only info.json, thumb.png and mod/), removes launcher packs no
    longer enabled, and never touches a folder without the launcher's marker."""
    target = cosmetics_folder(game_dir)
    wanted = dict(enabled)
    staged, copied, removed, blocked = [], [], [], []
    if target.is_dir():
        for folder in sorted(p for p in target.iterdir() if p.is_dir()):
            marker = _marker(folder)
            if marker is not None and marker.get("mod") not in wanted:
                shutil.rmtree(folder, ignore_errors=True)
                removed.append(folder.name)
    for mod_id, version in sorted(wanted.items()):
        source = mods_root / mod_id
        if not (source / "info.json").is_file():
            continue
        destination = target / mod_id
        if destination.exists() and _marker(destination) is None:
            blocked.append(mod_id)
            continue
        signature = _signature(source)
        marker = _marker(destination) if destination.exists() else None
        if marker and marker.get("signature") == signature and marker.get("version") == version:
            staged.append(mod_id)
            continue
        stage = target / f".{mod_id}.stage-{uuid.uuid4().hex}"
        old = target / f".{mod_id}.old-{uuid.uuid4().hex}"
        try:
            stage.mkdir(parents=True)
            for name in ("info.json", "thumb.png"):
                if (source / name).is_file():
                    shutil.copy2(source / name, stage / name)
            if (source / "mod").is_dir():
                shutil.copytree(source / "mod", stage / "mod")
            (stage / MANAGED_MARKER).write_text(json.dumps(
                {"schema_version": 1, "mod": mod_id, "version": version, "signature": signature,
                 "note": "Managed by the Skate 3 Community Edition launcher: it is replaced or removed at the next launch."},
                indent=2) + "\n", encoding="utf-8")
            if destination.exists():
                os.replace(destination, old)
            os.replace(stage, destination)
        finally:
            shutil.rmtree(stage, ignore_errors=True)
            shutil.rmtree(old, ignore_errors=True)
        staged.append(mod_id)
        copied.append(mod_id)
    return CosmeticsSync(tuple(staged), tuple(copied), tuple(removed), tuple(blocked))
