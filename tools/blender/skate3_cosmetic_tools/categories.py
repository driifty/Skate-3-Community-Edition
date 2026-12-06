# SPDX-License-Identifier: GPL-3.0-only
"""What an item can be in Edit Skater, and what each kind stands on in the game (docs/MODDING.md "Custom cosmetics").

model: the game model (an alias the game knows, per gender) the item stands in for: its Edit Skater list, its gender, the body parts
Edit Skater shows with it (a top on a tank top shows the arms), its skeleton binds and body shape (the item takes the nearest base
point's body-shape morphs). slot: an item with its own mesh moved to another list than its model's (props, belt, piercing).
body: the skater's parts the item sits on (its automatic weights and the other gender's fit are taken from them).
weights: the automatic weights a new item of this kind starts with (SKIN each point follows the body under it; PIECES each loose
piece moves as one; RIGID the whole item moves as one)."""

# key: (label, group, {gender: model alias}, slot, cosmetic_category, body parts, weights, description)
CATEGORIES = [
    ("TSHIRT", "T-shirt", "Tops", {"female": "shortsleeve_female", "male": "shortsleeve_male"}, "", "shirt",
     ("OuterTorso", "Arm"), "SKIN", "A top with short sleeves (stands on the short-sleeve tee)"),
    ("LONGSLEEVE", "Long-sleeve top", "Tops", {"female": "longsleeve_female", "male": "longsleeve_male"}, "", "shirt",
     ("OuterTorso", "Arm"), "SKIN", "A top with long sleeves"),
    ("TANKTOP", "Tank / crop top", "Tops", {"female": "tanktop_female", "male": "tanktop_male"}, "", "shirt",
     ("OuterTorso", "Arm"), "SKIN", "A top that leaves the arms bare (stands on the tank top)"),
    ("HOODIE", "Hoodie / sweater", "Tops", {"female": "hoodie_female", "male": "hoodie_male"}, "", "shirt",
     ("OuterTorso", "Arm"), "SKIN", "A pullover with long sleeves"),
    ("JACKET", "Jacket", "Tops", {"female": "jacket_female", "male": "jacket_male"}, "", "shirt",
     ("OuterTorso", "Arm"), "SKIN", "A closed jacket"),
    ("TROUSERS", "Trousers", "Bottoms", {"female": "jeans_female", "male": "jeans_male"}, "", "pants",
     ("Pants",), "SKIN", "Full-length legs (stands on the jeans)"),
    ("SHORTS", "Shorts / skirt", "Bottoms", {"female": "shorts_female", "male": "shorts_male"}, "", "pants",
     ("Pants",), "SKIN", "Shorts or a skirt: the legs show below it"),
    ("HAT", "Hat / cap", "Head", {"female": "cap_female", "male": "cap_male"}, "", "hat",
     ("Rostral", "Hair"), "RIGID", "Worn on the head (stands on the fitted cap)"),
    ("BEANIE", "Beanie", "Head", {"female": "beanie_female", "male": "beanie_male"}, "", "hat",
     ("Rostral", "Hair"), "RIGID", "A beanie (stands on the game's beanie)"),
    ("GLASSES", "Glasses", "Head", {"female": "glasses_female", "male": "glasses_male"}, "", "glasses",
     ("Rostral",), "RIGID", "Glasses or a mask on the face"),
    ("HEAD_PROP", "Prop on the head", "Props", {"female": "head_female", "male": "head_male"}, "props", "props",
     ("Rostral",), "RIGID", "Accessories > Props: headphones, earbuds, a headband (follows the face sliders)"),
    ("BODY_PROP", "Prop on the body", "Props", {"female": "shortsleeve_female", "male": "shortsleeve_male"}, "props", "props",
     ("OuterTorso", "Arm"), "SKIN", "Accessories > Props: a bag strap, a harness, a scarf"),
    ("PIERCING", "Piercing", "Props", {"female": "head_female", "male": "head_male"}, "piercing", "",
     ("Rostral",), "PIECES", "Body Modification > Piercings, at the place you pick"),
    ("NECKLACE", "Necklace", "Accessories", {"female": "necklace_female", "male": "necklace_male"}, "", "necklace",
     ("OuterTorso", "Rostral"), "PIECES", "Worn round the neck"),
    ("BELT", "Belt / wallet chain", "Accessories", {"female": "jeans_female", "male": "jeans_male"}, "belt", "",
     ("Pants",), "PIECES", "Accessories > Belts (follows the hips)"),
    ("WRIST", "Wrist item / gloves", "Accessories", {"female": "watch_female", "male": "watch_male"}, "", "wrist",
     ("Arm",), "SKIN", "A watch, a band or gloves (gloves hide the hand under them)"),
    ("RING", "Ring", "Accessories", {"female": "ring_female", "male": "ring_male"}, "", "ring",
     ("Arm",), "RIGID", "On a finger"),
    ("SHOES", "Shoes", "Feet", {"female": "shoes", "male": "shoes"}, "", "shoes",
     ("Feet", "Pants"), "SKIN", "Shoes (the game's skate shoes)"),
    ("SOCKS", "Socks", "Feet", {"female": "socks_female", "male": "socks_male"}, "", "socks",
     ("Feet", "Pants"), "SKIN", "Socks"),
]

BY_KEY = {c[0]: c for c in CATEGORIES}

PIERCING_LOCATIONS = [
    ("ear_left", "Left ear", ""), ("ear_right", "Right ear", ""), ("brow_left", "Left eyebrow", ""), ("brow_right", "Right eyebrow", ""),
    ("nose_left", "Left nostril", ""), ("nose_middle", "Septum", ""), ("nose_right", "Right nostril", ""), ("lip", "Lip", ""),
]


def enum_items():
    return [(c[0], c[1], c[8]) for c in CATEGORIES]


def model_of(key, gender):
    return BY_KEY[key][3][gender]


def slot_of(key):
    return BY_KEY[key][4]


def category_word(key):
    return BY_KEY[key][5]


def body_of(key):
    return BY_KEY[key][6]


def default_weights(key):
    return BY_KEY[key][7]
