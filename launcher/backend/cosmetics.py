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
MESH_SUFFIXES = (".glb",)               # ==== meshes ==== an item's own shape: a glTF binary (custom_cosmetics.hpp mesh_file)
CLOTH_SWAY = 0.04                       # "cloth": true -> the hem may swing 4 cm (the game's default); a number is metres, 0 .. 0.3
ROPE_SWAY = 0.025                       # ==== props ==== "rope": true without "cloth" -> 2.5 cm (a chain, a wire: stiff)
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
    "cigarette": "Dan Drehobl's cigarette, at the lips (marquee prop)",
    "backpack": "Mike's backpack (marquee prop)",
    "wristband": "leather wristband (male)",
    "watch_male": "Nixon watch (male)",
    "watch_female": "plexi watch (female)",
    "bracelet_female": "bead bracelets (female)",
    "ring_male": "plain ring (male)",
    "ring_female": "ring (female)",
    "necklace_male": "leather necklace (male)",
    "necklace_female": "leather necklace (female)",
    "chain_male": "long silver chain (male)",
    "chain_female": "long silver chain (female)",
    "pendant_male": "dog tag pendant (male)",
    "pendant_female": "dog tag pendant (female)",
    "glasses_male": "full-frame glasses (male)",
    "glasses_female": "full-frame glasses (female)",
    "sunglasses_male": "aviator sunglasses (male)",
    "sunglasses_female": "aviator sunglasses (female)",
    "undershirt_male": "the tee under an open top (male)",
    "undershirt_female": "the tee under an open top (female)",
    "head_female": "the female head: lends a prop worn on the head its skeleton and face shape (with a mesh and a slot)",
    "head_male": "the male head: lends a prop worn on the head its skeleton and face shape (with a mesh and a slot)",
}
# cosmetic_category values (custom_cosmetic_category_slots): only a check that the model is that kind of item.
CATEGORIES = frozenset({
    "skateboard", "deck", "board", "wheels", "wheel", "trucks", "truck", "shirt", "tshirt", "t-shirt", "top", "hoodie", "jacket",
    "sweater", "longsleeve", "shortsleeve", "buttonshirt", "tanktop", "pants", "trousers", "jeans", "shorts", "hat", "hats", "cap",
    "beanie", "shoes", "feet", "shoe", "socks", "sock", "glasses", "gloves", "wrist", "accessory", "accessories", "prop", "props",
    "equipment", "sunglasses", "eyewear", "watch", "watches", "wristband", "bracelet", "bracelets", "ring", "rings", "necklace",
    "necklaces", "chain", "pendant", "jewellery", "jewelry", "undershirt", "belt", "belts",
})
# ==== props ==== (custom_cosmetic_target_slot) the lists an item with its own mesh may go in ("slot": a list word or the slot's name)
TARGET_SLOTS: dict[str, str] = {
    "piercing": "Piercings", "piercings": "Piercings", "equipment": "Equipment", "belt": "Belt", "belts": "Belt", "wristitem": "WristItem",
    "accessory": "Accessory", "accessories": "Accessory", "jewellery": "Jewellery", "jewelry": "Jewellery", "glasses": "Glasses",
    "prop": "Equipment", "props": "Equipment", "wrist": "WristItem", "gloves": "WristItem", "watch": "WristItem", "watches": "WristItem",
    "wristband": "WristItem", "bracelet": "WristItem", "bracelets": "WristItem", "ring": "Accessory", "rings": "Accessory",
    "necklace": "Jewellery", "necklaces": "Jewellery", "chain": "Jewellery", "pendant": "Jewellery", "sunglasses": "Glasses",
    "eyewear": "Glasses",
}
# ==== props ==== (custom_cosmetic_piercing_location) a piercing's place: its row under Edit Skater's Piercings
PIERCING_LOCATIONS = ("ear_left", "ear_right", "brow_left", "brow_right", "nose_left", "nose_middle", "nose_right", "lip")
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
    # ==== meshes ==== (docs/MODDING.md "Custom cosmetics") its own shape, a wear style of the game item, the game item under it,
    # its cloth sway in metres
    mesh: str = ""
    wear_style: bool = False
    base_under: bool = False
    cloth: float = 0.0
    # ==== props ==== the list it goes in when not its model's ("slot"), a piercing's place, the entry it is a wear style of, a rope
    slot: str = ""
    location: str = ""
    style_of: str = ""
    rope: bool = False
    over_clothes: bool = False # ==== props ==== moved out over the worn top and trousers
    character: str = ""        # ==== full characters ==== a whole skater in its .glb: the skeleton it is made on ("female" / "male")

    @property
    def shading_label(self) -> str:
        if self.character: # ==== full characters ====
            return f"a full character (its own model and skeleton, made on the {self.character} skeleton)"
        if self.wear_style:
            label = "a new wear style of every print of it (its own shape, each print's own textures)"
        else:
            label = f"PBR ({', '.join(self.maps) or 'base colour only'})" if self.pbr else "the game's own shading"
            if self.mesh:
                label = "its own shape, " + label
        if self.base_under:
            label += ", the game's item under it"
        if self.cloth > 0:
            label += f", {'rope' if self.rope else 'cloth'} (sways up to {self.cloth * 100:g} cm)"
        if self.slot:
            label += f", in the {self.slot} list" + (f" ({self.location.replace('_', ' ')})" if self.location else "")
        if self.style_of:
            label += f", a wear style of {self.style_of!r}"
        if self.over_clothes:
            label += ", worn over the clothes"
        return label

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


def _pack_file(name: str, names: set[str], where: str, what: str, suffixes: tuple[str, ...] = IMAGE_SUFFIXES,
               kind: str = "a .png or .jpg image") -> str | None:
    """The archive / folder path of a file info.json names: under mod/ first (the game's order), then the pack root."""
    path = PurePosixPath(name.replace("\\", "/"))
    if not name or path.is_absolute() or ".." in path.parts or re.match(r"^[A-Za-z]:", name):
        raise ValidationError(f"{where}: {what} {name!r} must be a file inside the package.")
    if path.suffix.casefold() not in suffixes:
        raise ValidationError(f"{where}: {what} {name!r} must be {kind}.")
    lowered = {n.casefold(): n for n in names}
    for candidate in (f"mod/{path.as_posix()}", path.as_posix()):
        if candidate.casefold() in lowered:
            return lowered[candidate.casefold()]
    return None


def _mesh_file(entry: dict[str, Any], key: str, files: set[str], read: Callable[[str], bytes], where: str) -> str:
    """==== meshes ==== a .glb info.json names (mesh_file, skin_mesh_file): in the package and a glTF binary; "" when not named."""
    named = _text(entry, key, where)
    if not named:
        return ""
    located = _pack_file(named, files, where, key, MESH_SUFFIXES, "a .glb (glTF binary)")
    if located is None:
        raise ValidationError(f"{where}: {key} {named!r} is not in the package (looked in mod/ and the root).")
    if read(located)[:4] != b"glTF":
        raise ValidationError(f"{where}: {located} is not a glTF binary (.glb).")
    return located


def _cloth(entry: dict[str, Any], where: str) -> float:
    """==== cloth ==== "cloth": true (4 cm), false, or the sway in metres (0 .. 0.3), as the game reads it."""
    value = entry.get("cloth")
    if value is None or value is False:
        return 0.0
    if value is True:
        return CLOTH_SWAY
    if isinstance(value, (int, float)) and 0 <= value <= 0.3:
        return float(value)
    raise ValidationError(f"{where}: \"cloth\" must be true / false or the sway in metres (0 .. 0.3).")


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
    ids: list[str] = [] # ==== props ==== each item's "id" (else its image), beside result.items' own (not wear_style) entries
    for index, entry in enumerate(data, 1):
        where = f"cosmetic_data item {index}"
        if not isinstance(entry, dict):
            raise ValidationError(f"{where} must be an object.")
        # ==== full characters ==== (the game's full_character.hpp) a whole skater in one .glb: no model, no image
        whole = entry.get("character", False)
        if not isinstance(whole, bool):
            raise ValidationError(f"{where}: \"character\" must be true or false.")
        if whole:
            mesh = _mesh_file(entry, "mesh_file", files, read, where)
            if not mesh:
                raise ValidationError(f"{where}: a \"character\" entry needs a \"mesh_file\" (the character's .glb).")
            gender = _text(entry, "gender", where).casefold()
            if gender not in ("female", "male"):
                raise ValidationError(f"{where}: a \"character\" entry needs \"gender\": \"female\" or \"male\" (the game skeleton it is made on).")
            thumbnail = _text(entry, "thumbnail", where)
            if thumbnail and _pack_file(thumbnail, files, where, "thumbnail") is None:
                raise ValidationError(f"{where}: thumbnail {thumbnail!r} is not in the package (looked in mod/ and the root).")
            key = "character:" + (_text(entry, "id", where) or _text(entry, "mesh_file", where)).casefold()
            if key in seen:
                raise ValidationError(f"{where}: another character of the pack has the same id.")
            seen.add(key)
            name = _text(entry, "name", where) or PurePosixPath(mesh).stem
            result.items.append(CosmeticItem(name, "", "", "character", thumbnail, (), True, mesh, character=gender))
            continue
        image = _text(entry, "image_file", where)
        model = _text(entry, "model", where).casefold()
        category = (_text(entry, "cosmetic_category", where) or _text(entry, "comsetic_category", where)).casefold()
        thumbnail = _text(entry, "thumbnail", where)
        material = _text(entry, "material", where)
        # ==== item codes ==== Edit Skater's Ctrl+C (developer mode) copies "0x<model>:0x<variant>"; the game splits it the same way
        if ":" in model:
            model, _, variant = model.partition(":")
            if not material:
                material = variant
        if not model:
            raise ValidationError(f"{where}: \"model\" is missing (an alias such as skateboard, a model name or 0x<model id>).")
        if not (model in MODEL_ALIASES or MODEL_ID_RE.fullmatch(model) or MODEL_NAME_RE.fullmatch(model)):
            raise ValidationError(f"{where}: \"model\" {model!r} is not an alias, a model name or a 0x model id.")
        if material and not MODEL_ID_RE.fullmatch(material):
            raise ValidationError(f"{where}: \"material\" {material!r} must be a 0x id.")
        # ==== mesh wear styles ==== (the game's parse_custom_cosmetic_pack) a mesh on the game item's UV layout: another wear style
        # of every variant of it, drawn with each one's own textures, so it has no image of its own
        wear_style = entry.get("wear_style", False)
        if not isinstance(wear_style, bool):
            raise ValidationError(f"{where}: \"wear_style\" must be true or false.")
        cloth = _cloth(entry, where)
        if model not in MODEL_ALIASES and not MODEL_ID_RE.fullmatch(model):
            result.warnings.append(f"{where}: {model!r} is not one of the aliases; the game looks it up as a model name.")
        if wear_style:
            mesh = _mesh_file(entry, "mesh_file", files, read, where)
            if not mesh:
                raise ValidationError(f"{where}: a \"wear_style\" entry needs a \"mesh_file\" (the style's shape).")
            _mesh_file(entry, "skin_mesh_file", files, read, where)
            if _text(entry, "shading", where).casefold() == "pbr":
                raise ValidationError(f"{where}: a \"wear_style\" is drawn with each variant's own maps (\"shading\": \"game\").")
            key = (_text(entry, "id", where) or _text(entry, "mesh_file", where)).casefold() + "\n" + model
            if key in seen:
                raise ValidationError(f"{where}: the same mesh and model as an earlier item (give one an \"id\").")
            seen.add(key)
            name = _text(entry, "name", where) or PurePosixPath(mesh).stem
            result.items.append(CosmeticItem(name, model, "", category, "", (), False, mesh, True, False, cloth))
            continue
        if not image:
            raise ValidationError(f"{where}: \"image_file\" is missing.")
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
        # ==== meshes ==== its own shape (always PBR: the game's maps fit only the game's model), a top's own torso skin, the game
        # item drawn under it ("base_under", or "base_under_material" picking one of its variants), cloth sway
        mesh = _mesh_file(entry, "mesh_file", files, read, where)
        _mesh_file(entry, "skin_mesh_file", files, read, where)
        if mesh:
            if shading == "game":
                raise ValidationError(f"{where}: an item with a \"mesh_file\" is drawn with \"shading\": \"pbr\".")
            pbr = True
        base_under = entry.get("base_under", False)
        if not isinstance(base_under, bool):
            raise ValidationError(f"{where}: \"base_under\" must be true or false.")
        under_material = _text(entry, "base_under_material", where)
        if under_material:
            if not MODEL_ID_RE.fullmatch(under_material):
                raise ValidationError(f"{where}: \"base_under_material\" {under_material!r} must be a 0x id.")
            base_under = True
        if base_under and not mesh:
            raise ValidationError(f"{where}: \"base_under\" draws the game item under an item's own mesh: it needs a \"mesh_file\".")
        rope = entry.get("rope", False) # ==== props ==== a chain's or a wire's cloth (2.5 cm unless "cloth" says)
        if not isinstance(rope, bool):
            raise ValidationError(f"{where}: \"rope\" must be true or false.")
        if rope and cloth <= 0:
            cloth = ROPE_SWAY
        if cloth > 0 and not mesh:
            raise ValidationError(f"{where}: \"cloth\" moves an item's own mesh: it needs a \"mesh_file\".")
        slot = ""
        slot_word = _text(entry, "slot", where)
        if slot_word:
            slot = TARGET_SLOTS.get(slot_word.casefold(), "")
            if not slot:
                raise ValidationError(f"{where}: \"slot\" {slot_word!r} is not a list an item can go in (props, belt, piercing, wrist, "
                                      "ring, necklace, glasses).")
            if not mesh:
                raise ValidationError(f"{where}: \"slot\" moves an item with its own mesh (\"mesh_file\").")
        location = _text(entry, "location", where).casefold()
        if location:
            if location not in PIERCING_LOCATIONS:
                raise ValidationError(f"{where}: \"location\" {location!r} is not a piercing's place ({', '.join(PIERCING_LOCATIONS)}).")
            if slot != "Piercings":
                raise ValidationError(f"{where}: \"location\" is a piercing's place: it needs \"slot\": \"piercing\".")
        style_of = _text(entry, "style_of", where)
        over_clothes = entry.get("over_clothes", False)
        if not isinstance(over_clothes, bool):
            raise ValidationError(f"{where}: \"over_clothes\" must be true or false.")
        if over_clothes and not mesh:
            raise ValidationError(f"{where}: \"over_clothes\" moves an item's own mesh: it needs a \"mesh_file\".")
        name = _text(entry, "name", where) or PurePosixPath(image).stem
        result.items.append(CosmeticItem(name, model, image, category, thumbnail, tuple(k for k in MAP_FIELDS if k in maps), pbr,
                                         mesh, False, base_under, cloth, slot, location, style_of, rope, over_clothes))
        ids.append(_text(entry, "id", where) or image)
    # ==== props ==== a "style_of" names the "id" of another entry that is an item of its own
    own_items = [i for i in result.items if not i.wear_style and not i.character] # (ids are kept for these only)
    for item, own in zip(own_items, ids):
        if not item.style_of:
            continue
        parents = [i for i, k in zip(own_items, ids) if k == item.style_of and k != own]
        if not parents:
            raise ValidationError(f"{item.name!r}: \"style_of\" {item.style_of!r} is not the \"id\" of another entry of the pack.")
        if parents[0].style_of:
            raise ValidationError(f"{item.name!r}: \"style_of\" {item.style_of!r} is itself a wear style (name the item they are styles of).")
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
        mesh = str(entry.get("mesh_file", ""))
        if entry.get("character") is True: # ==== full characters ====
            out.append(CosmeticItem(str(entry.get("name") or PurePosixPath(mesh).stem), "", "", "character", str(entry.get("thumbnail", "")), (), True,
                                    mesh, character=str(entry.get("gender") or "").casefold()))
            continue
        wear_style = entry.get("wear_style") is True
        maps = [] if wear_style else [kind for kind, key_name in MAP_FIELDS.items() if entry.get(key_name)]
        if not maps and names and not wear_style:
            located = lowered.get(f"mod/{image}".casefold()) or lowered.get(image.casefold())
            if located:
                maps = [kind for kind in MAP_FIELDS if kind in find_maps(located, names)]
        shading = str(entry.get("shading") or "").casefold()
        try:
            cloth = _cloth(entry, "")
        except ValidationError:
            cloth = 0.0
        pbr = False if wear_style else bool(mesh) or (bool(maps) if not shading else shading == "pbr")
        rope = entry.get("rope") is True # ==== props ====
        if rope and cloth <= 0:
            cloth = ROPE_SWAY
        out.append(CosmeticItem(str(entry.get("name") or PurePosixPath(image or mesh).stem), str(entry.get("model", "")).casefold(), image,
                                str(entry.get("cosmetic_category") or entry.get("comsetic_category") or "").casefold(),
                                str(entry.get("thumbnail", "")), tuple(maps), pbr, mesh, wear_style,
                                entry.get("base_under") is True or bool(entry.get("base_under_material")), cloth,
                                TARGET_SLOTS.get(str(entry.get("slot") or "").casefold(), ""), str(entry.get("location") or "").casefold(),
                                str(entry.get("style_of") or ""), rope, entry.get("over_clothes") is True))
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
    return sync_pack_folder(cosmetics_folder(game_dir), mods_root, enabled)


def sync_pack_folder(target: Path, mods_root: Path, enabled: Iterable[tuple[str, str]]) -> CosmeticsSync:
    """A game folder of unpacked packs (`target`: the cosmetics folder, the Replay Editor's FX packs, backend/replay_fx.py) made to
    hold exactly the enabled mods; see sync_cosmetics."""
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
