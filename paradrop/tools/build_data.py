r"""Builds the Airdrop mod's data files into mod_override\.

    python build_data.py <game folder> <out mod_override folder> [--test]

The game refuses extra unit types, so two campaign-only units are taken over (like the Data
Center's upgrades):
  - unit 330 "Guerilla Fighters" (type 0x17C) becomes the Paratroopers: elite stats, Assault
    Infantry's model, animations and sounds in a black uniform, under GRAPH FOUCHE (the campaign-only
    "Advisor Fouche"'s graphics entry, sounds and help, taken over: new graphics families cannot be
    added safely, and every family is in use);
  - unit 338 "Harrier Jet" (type 0x184) becomes the Transport Helicopter: GRAPH CHINOOK, a graphics
    family of its own (a new unit_graphics entry, soundtypes block and help entry). Until 2026-11-26
    it took over FIGHTERBOMBER, which is not campaign-only: the Carrier's Build Aircraft makes the
    Fighter Bomber line, so the Carrier's planes looked like the Chinook.
  - unit 344 "Greek Mercenaries" (type 0x18A) becomes the Radar Truck: trained at the Factory from
    the Modern Age, no weapon; its graphics entry, sounds and help (GREEKMERCS) are taken over, its
    model is radar_truck.py's (the Supply Truck with a radar on its bed). What it shows is drawn by
    the DLL (radar.c).
  - unit 343 "Barbarian Phalanx" (type 0x189) becomes the Kamikaze Drone: an FPV quadcopter from the
    Factory in the Information Age that flies like a helicopter and is destroyed when it attacks
    (FLAGS n, as the Fire Ships); GRAPH BARBARIANPHALANX's graphics entry, sounds and help taken
    over, model drone_model.py's.
The first two are not trained anywhere: the mod's winmm.dll creates them. With --test both can be trained
(Paratroopers at the Barracks, the helicopter at the Airbase) to look at them in game.

Files that the Data Center mod also changes (unitrules, typenames, help) are built on top of its
versions in data-center\mod_override\ when they are there, so both mods' changes are in them.

The Airbase's button is the game's own unfinished "Paradrop" craft (type 0x284), switched on in
craftrules.xml (PREQ0 None; FROM stays None, so no unit gets it) and renamed "Airdrop"; the DLL
puts it on the Airbase and carries it out. Its icon is cell (4, 4) of art\iface_unit_orders.tga.

Writes Data\unitrules.xml, typenames.xml, help.xml, unit_graphics.xml, anim_graphics.xml,
soundtypes.xml, craftrules.xml and art\iface_unit_orders.tga.
"""
import os
import re
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import drone_model  # noqa: E402
import radar_truck  # noqa: E402
DATA_CENTER = os.path.join(HERE, "..", "..", "data-center", "mod_override", "Data")

PARA_UNIT, HELI_UNIT = 330, 338
RADAR_UNIT = 344
RADAR_GRAPH = "GREEKMERCS"  # the campaign-only Greek Mercenaries' graphics, sounds and help, taken over
DRONE_UNIT = 343
DRONE_GRAPH = "BARBARIANPHALANX"  # the campaign-only Barbarian Phalanx's graphics, sounds and help
# Their icons (make_icons.py) take the slots' own cells on the unit icon page TEX_UNITS_2
# (art\iface_units_03.tga, + _half): no other graphics entry names them. The Entrenchment builds
# its version of the page on this one.
UNIT_ICONS = [("radar_truck.png", RADAR_GRAPH, (2, 8)), ("drone_swarm.png", DRONE_GRAPH, (1, 9))]
UNITS_ATLAS = "iface_units_03.tga"
HELI_GRAPH = "CHINOOK"  # a new family; the game finds a type's graphics by its GRAPH name
ALL_TRIBES = "1" * 24

PARA_FIELDS = {
    "GRAPH": "FOUCHE",        # Assault Infantry's model, animations and sounds, in black (para_graphics)
    "FLAGS": "lmji",          # garrisons, infantry family; the guerillas' stealth (s) dropped
    "WHERE": "None",
    "ATTACK": "30",           # Assault Infantry: 25
    "HITS": "230",            # 180
    "MOVES": "38",            # 34
    "ARMOR": "5",             # 4
    "RANGE": "0-13rng",
    "LOS": "16",
    "TO_HIT": "300",
    "SUPPORT": "support",
    "COST": "8f/7t",
    "PREQ0": "Information Age",
    "FROM": "none",
    "JUMP": "disable",
    "GRAFT": "none",
    "TRIBE_MASK": ALL_TRIBES,
    # TYPENAME keeps the game's "South American Guerilla Fighters": scenarios find types by it
    # (Types::get_type_index); the shown name comes from NAME's typenames.xml string
}

HELI_FIELDS = {
    "GRAPH": HELI_GRAPH,
    "OBJ_MASK": "3T",         # air, war machine; no weapon
    "FLAGS": "fh",            # flies like a helicopter
    "WHERE": "None",
    "ATTACK": "0",
    "HITS": "300",
    "MOVES": "75",
    "ARMOR": "3",
    "RANGE": "0-0rng",
    "LOS": "12",
    "FLY_HIGH": "10%",
    "FLY_LOW": "20%",
    "AMMO_PER_ATT": "2",      # never 0: Object::do_damage divides by it when the unit is hit (crash 2026-10-25)
    "TURN_SPEED": "65",
    "SUPPORT": "support",
    "COST": "9g/9o",
    "PREQ0": "Information Age",
    "FROM": "none",
    "JUMP": "disable",
    "GRAFT": "none",
    "MANA": "0",
    "CARRY_SIZE": "6",
    "TRIBE_MASK": ALL_TRIBES,
}

# 2026-11-29 (the user): a radar truck from the Factory in ages 7-8 that marks enemy units and
# buildings in the fog inside its range; every player sees the range. Stats are a first guess.
RADAR_FIELDS = {
    "OBJ_MASK": "VC",         # ground vehicle, civilian
    "FLAGS": "hjc",           # no research needed, comes with its age; the computer builds very few
    "WHERE": "Siege Factory",
    "ATTACK": "0",
    "HITS": "150",
    "MOVES": "30",
    "SUPPORT": "10m/10o support",
    "COST": "8m/6o",
    "JOB_TIME": "250",
    "PREQ0": "Modern Age",
    "PREQ1": "none",
    "FROM": "none",
    "JUMP": "disable",
    "GRAFT": "none",
    "RANGE": "0-0rng",
    "LOS": "12",
    "RECHARGE": "60",
    "ARMOR": "1",
    "TO_HIT": "0",
    "ATTENUATE": "0",
    "CAT": "Civilian",
    "SPLASH": "0",
    "SPLASH_PERCENT": "100",
    "AMMO_PER_ATT": "1",      # never 0 (see HELI_FIELDS)
    "TURN_SPEED": "16",
    "PROJ_SPEED": "0",
    "CARRY_SIZE": "4",
    "POP": "1",
    "MANA": "0",
    "TRIBE_MASK": ALL_TRIBES,
    "GUY_SPACING": "45",
    "X_SPACING": "45",
    "Y_SPACING": "45",
    "CIRCLE_RADIUS": "4",
    "BLOCK_RADIUS": "3",
    "UBER_SIZE": "1",
    "CREW_SIZE": "0",
    "GRID_X": "3",            # the Factory's menu: free between Anti-Aircraft (1) and Supply Wagon (4)
    "GRID_Y": "0",
    "PUSH_SIZE": "6",
    "PUSH_CIRCLES": "2",
}

# 2026-11-29 (the user): drones for the modern age. A cheap FPV drone with a warhead: flies at its
# target and blows up on it. An air unit (anti-aircraft, fighters and, less often, any gun hit it).
# Then (the user, the same day): a swarm, 4 to a squad, at a fifth of the size, against infantry.
DRONE_FIELDS = {
    "GRAPH": DRONE_GRAPH,
    "OBJ_MASK": "3G",         # air; a gun-class weapon (the hard-coded counters favour it against infantry)
    "FLAGS": "fhn",           # flies like a helicopter, no research, destroyed when it attacks
    "WHERE": "Siege Factory",
    "ATTACK": "30",
    "HITS": "15",
    "MOVES": "60",               # slower than the helicopters (75): 95 flew like planes (the user, 2026-11-29)
    "SUPPORT": "1m/1o support",
    "COST": "6m/5o",
    "JOB_TIME": "90",
    "PREQ0": "Information Age",
    "PREQ1": "none",
    "FROM": "none",
    "JUMP": "disable",
    "GRAFT": "none",
    "RANGE": "0-3rng",            # 0-1 never attacked from the air (2026-11-29): it dives in from 3/4 of a tile
    "LOS": "10",
    "FLY_HIGH": "10%",
    "FLY_LOW": "20%",
    "RECHARGE": "30",
    "ARMOR": "0",
    "DOMAIN": "Air",
    "TO_HIT": "300",
    "ATTENUATE": "0",
    "CAT": "Air",
    "PROGRESSION": "0",
    "SPLASH": "1",
    "SPLASH_PERCENT": "100",
    "AMMO_PER_ATT": "1",
    "TURN_SPEED": "90",
    "PROJ_SPEED": "300",
    "CARRY_SIZE": "1",
    "POP": "1",
    "MANA": "0",
    "TRIBE_MASK": ALL_TRIBES,
    "GUY_SPACING": "12",      # close together, as infantry squads (was 20 until 2026-11-29)
    "X_SPACING": "12",
    "Y_SPACING": "12",
    "CIRCLE_RADIUS": "2",
    "BLOCK_RADIUS": "0",
    "UBER_SIZE": "4",         # four drones to a squad
    "CREW_SIZE": "0",
    "GRID_X": "2",            # the Factory's menu: free next to Anti-Aircraft (1)
    "GRID_Y": "0",
    "PUSH_SIZE": "0",
    "PUSH_CIRCLES": "1",
}

NAMES = {"Guerilla Fighters": "Paratroopers", "Harrier Jet": "Transport Helicopter", "Paradrop": "Airdrop",
         "Greek Mercenaries": "Radar Truck", "Barbarian Phalanx": "Drone Swarm"}

HELP = {
    HELI_GRAPH: "Flies an elite squad of Paratroopers from an Airbase to the spot you choose, lands them "
                "and flies home. Part of the price comes back when it lands at its Airbase again.",
    "FOUCHE": "Elite infantry dropped by a transport helicopter from an Airbase (Airdrop). Tougher, faster "
              "and better armored than Assault Infantry; can capture cities.",
    "PARADROP": "A transport helicopter flies 2 squads of elite Paratroopers from this Airbase to the spot you click, "
                "lands them and flies back. A third of the price comes back when the helicopter is home again. "
                "Each Airbase can send one every 45 seconds. From the Information Age.",
    RADAR_GRAPH: "{Radar Truck}, Modern Age - an unarmed truck with a radar. Enemy units and buildings hidden "
                 "in the fog of war inside its range show as red marks to you and your allies. Every player "
                 "sees its range, fog or not.",
    DRONE_GRAPH: "{Drone Swarm}, Information Age - four small FPV drones with warheads. Each flies at its target "
                 "and blows up on it, hitting everything close by: deadly against infantry, weak against tanks and "
                 "buildings. Anti-aircraft and fighters shoot them down best, infantry can hit them too.",
}

# FROM stays None: no unit casts it, the DLL puts it on the Airbase. COST2 (the price to cast,
# in tens) is only for the tooltip's resource icons: the DLL charges it, not the game, whose own
# casting code is never reached. Keep it equal to airdrop.ini's cost_food / cost_oil.
CRAFT_FIELDS = {"PREQ0": "None", "COST2": "40f/35o"}
ICON = os.path.join(HERE, "..", "icons", "airdrop.png")
ICON_CELL = (4, 4)  # the craft's TEX_COL / TEX_ROW in TEX_ORDERS_0; no other icon uses it
CELL_STEP, CELL_SIZE = (62, 40), (61, 39)

# The game may not take more animations than it was built with (it refuses extra buildings), so
# the rotor spin takes over an animation nothing uses: "LightBomber Default" is named nowhere
# else, in no data file, scenario or the exe (names compare without case).
ANIM_SLOT = "LightBomber Default"


def read(path):
    with open(path, encoding="latin-1", newline="") as fh:
        return fh.read()


def write(path, text):
    os.makedirs(os.path.dirname(path), exist_ok=True)
    with open(path, "w", encoding="latin-1", newline="") as fh:
        fh.write(text)
    print(path)


def base(game, name):
    """The Data Center's version of a file when it has one, else the game's."""
    dc = os.path.join(DATA_CENTER, name)
    return dc if os.path.exists(dc) else os.path.join(game, "Data", name)


def set_fields(block, fields, what):
    for tag, value in fields.items():
        block, n = re.subn(rf"<{tag}>[^<]*</{tag}>|<{tag}/>", f"<{tag}>{value}</{tag}>" if value else f"<{tag}/>",
                           block)
        if n != 1:
            sys.exit(f"{what}: {tag} found {n} times")
    return block


def unit_rules(text, test):
    spans = [m.span() for m in re.finditer(r"<UNIT>.*?</UNIT>", text, re.S)]
    if len(spans) != 364:
        sys.exit(f"unitrules.xml: {len(spans)} units, expected 364")
    edits = {PARA_UNIT: dict(PARA_FIELDS), HELI_UNIT: dict(HELI_FIELDS), RADAR_UNIT: dict(RADAR_FIELDS),
             DRONE_UNIT: dict(DRONE_FIELDS)}
    if test:
        edits[PARA_UNIT]["WHERE"] = "Barracks"
        edits[HELI_UNIT]["WHERE"] = "Airbase"
    for unit in sorted(edits, reverse=True):
        s, e = spans[unit]
        block = text[s:e]
        if "<WHERE>None</WHERE>" not in block:
            sys.exit(f"unitrules.xml: unit {unit} is no longer a free campaign slot (taken by another mod?)")
        text = text[:s] + set_fields(block, edits[unit], f"unit {unit}") + text[e:]
    return text


def type_names(text):
    # the hash is the game's hash of the internal name, so it stays; only the shown text changes
    for old, new in NAMES.items():
        text, n = re.subn(rf'(<STRING hash="\d+" needed="1">){re.escape(old)}(</STRING>)', rf"\g<1>{new}\g<2>", text)
        if n != 1:
            sys.exit(f"typenames.xml: {old} found {n} times")
    return text


def help_text(text):
    for graph, desc in HELP.items():
        new = f'<ENTRY name="{graph}">\r\n\t\t\t<STRING>\r\n\t\t\t\t<BULLET/>{desc}</STRING>\r\n\t\t</ENTRY>'
        if graph == HELI_GRAPH:  # a new entry, after the helicopter's
            if f'<ENTRY name="{graph}">' in text:
                sys.exit(f"help.xml: entry {graph} already there")
            m = re.search(r'<ENTRY name="HELICOPTER">.*?</ENTRY>', text, re.S)
            if not m:
                sys.exit("help.xml: entry HELICOPTER not found")
            text = text[:m.end()] + "\r\n\t\t" + new + text[m.end():]
            continue
        text, n = re.subn(rf'<ENTRY name="{graph}">.*?</ENTRY>', lambda m: new, text, flags=re.S)
        if n != 1:
            sys.exit(f"help.xml: entry {graph} found {n} times")
    return text


def unit_block(text, name):
    m = re.search(r'    <UNIT name="%s".*?</UNIT>\r?\n' % re.escape(name), text, re.S)
    if not m:
        sys.exit(f"unit_graphics.xml: {name} not found")
    return m


def unit_graphics(text):
    """A new CHINOOK-DEFAULT-AGE0 entry after the gunship's, with its icon, shadow and events, drawn as
    the Chinook, with the main rotor's disc on both hubs (nodes 2 and 3) and the reused spin."""
    block = unit_block(text, "HELICOPTER-DEFAULT-AGE0").group(0)
    block = block.replace('name="HELICOPTER-DEFAULT-AGE0"', f'name="{HELI_GRAPH}-DEFAULT-AGE0"')
    block = re.sub(r'model="[^"]*"', r'model=".\\art\\chinook.bh3"', block, count=1)
    block = re.sub(r'texture="[^"]*"', r'texture=".\\art\\chinook.tga"', block, count=1)
    block = re.sub(r'scale="[^"]*"', 'scale="1"', block, count=1)
    block = re.sub(r'shadowwidth="[^"]*" shadowheight="[^"]*"', 'shadowwidth="90" shadowheight="160"', block)
    block = block.replace('file="Helicopter Propspin"', f'file="{ANIM_SLOT}"')
    block = block.replace('file="Helicopter Attack"', f'file="{ANIM_SLOT}"')  # the same .bha in the game
    block = block.replace('type="B-25Prop0" node="3"', 'type="CopterBlade" node="3"')
    # no weapon: no rockets, no muzzle smoke
    block = re.sub(r'\s*<(RELEASEEVENT|PARTICLEEVENT)[^>]*anim="CHAR_ATTACK2"[^>]*/>', "", block)
    if f'<UNIT name="{HELI_GRAPH}-' in text:
        sys.exit(f"unit_graphics.xml: {HELI_GRAPH} already there")
    m = unit_block(text, "HELICOPTER-DEFAULT-AGE0")
    return text[:m.end()] + block + text[m.end():]


def anim_graphics(text):
    old = f'<ANIM name="{ANIM_SLOT}" file=".\\art\\lightbomber.BHa"/>'
    if old not in text:
        sys.exit("anim_graphics.xml: anim slot not found")
    text = text.replace(old, f'<ANIM name="{ANIM_SLOT}" file=".\\art\\chinook_propspin.bha"/>')
    old = f'<ANIM name="{drone_model.ANIM_SLOT}" file=".\\art\\mediumtank_idle5.bha"/>'
    if old not in text:
        sys.exit("anim_graphics.xml: the drone's anim slot not found")
    return text.replace(old, f'<ANIM name="{drone_model.ANIM_SLOT}" file=".\\art\\drone_propspin.bha"/>')


def sound_types(text):
    """A new CHINOOK block with the helicopter's sounds, after the HELICOPTER block."""
    m = re.search(r"  <HELICOPTER>\r?\n.*?  </HELICOPTER>\r?\n", text, re.S)
    if not m or f"<{HELI_GRAPH}>" in text:
        sys.exit(f"soundtypes.xml: HELICOPTER not found, or {HELI_GRAPH} already there")
    block = m.group(0).replace("<HELICOPTER>", f"<{HELI_GRAPH}>").replace("</HELICOPTER>", f"</{HELI_GRAPH}>")
    return text[:m.end()] + block + text[m.end():]


PARA_GRAPH = "FOUCHE"  # campaign-only "Advisor Fouche" (unit 321): one graphics entry, on foot
PARA_TEX = "paratrooper.tga"


def dark_uniform(game, out):
    """assault_infantry.tga with the uniform, gear and gun turned charcoal black. Skin (faces,
    arms) and the player-colour pixels (alpha under 255) stay as they are."""
    import numpy as np
    from PIL import Image
    a = np.asarray(Image.open(os.path.join(game, "art", "assault_infantry.tga")).convert("RGBA")).astype(np.float64)
    r, g, b, al = a[..., 0], a[..., 1], a[..., 2], a[..., 3]
    # skin colours only where the texture has skin (the tan camouflage is the same colour):
    # the two faces at the top left and the arms at the bottom left (128 x 128 texture)
    where = np.zeros(r.shape, bool)
    s = r.shape[0] / 128.0
    for x0, y0, x1, y1 in ((0, 0, 17, 15), (32, 0, 49, 15), (0, 64, 49, 99)):
        where[int(y0 * s):int(y1 * s), int(x0 * s):int(x1 * s)] = True
    skin = where & (r > 110) & (r > g + 12) & (g > b + 4) & (r - b > 35)
    keep = skin | (al < 255)
    lum = 0.30 * r + 0.59 * g + 0.11 * b
    dark = 14 + lum * 0.30  # 14 .. ~90: black with the camouflage still visible
    out_rgb = np.stack([dark * 0.95, dark * 0.97, dark * 1.05], axis=-1)  # a hint of blue-grey
    res = a.copy()
    res[..., :3] = np.where(keep[..., None], a[..., :3], out_rgb)
    path = os.path.join(out, "art", PARA_TEX)
    os.makedirs(os.path.dirname(path), exist_ok=True)
    Image.fromarray(np.clip(res, 0, 255).astype(np.uint8), "RGBA").save(path)
    print(path, "(%d skin pixels kept)" % int(skin.sum()))


def para_graphics(text):
    """The FOUCHE entry becomes Assault Infantry's (model, animations, events) in black."""
    block = unit_block(text, "ASSAULTINFANTRY-DEFAULT-AGE0").group(0)
    block = block.replace('name="ASSAULTINFANTRY-DEFAULT-AGE0"', f'name="{PARA_GRAPH}-DEFAULT-AGE0"')
    block = re.sub(r'texture="[^"]*"', rf'texture=".\\art\\{PARA_TEX}"', block, count=1)
    m = unit_block(text, f"{PARA_GRAPH}-DEFAULT-AGE0")
    return text[:m.start()] + block + text[m.end():]


def para_sounds(text):
    inf = re.search(r"  <ASSAULTINFANTRY>\r?\n(.*?)  </ASSAULTINFANTRY>", text, re.S).group(1)
    new, n = re.subn(rf"(  <{PARA_GRAPH}>\r?\n).*?(  </{PARA_GRAPH}>)", lambda m: m.group(1) + inf + m.group(2),
                     text, flags=re.S)
    if n != 1:
        sys.exit(f"soundtypes.xml: {PARA_GRAPH} found {n} times")
    return new


def radar_graphics(text):
    """The GREEKMERCS entry becomes the Supply Truck's (animations, shadow, icon) with the radar model."""
    block = unit_block(text, "SUPPLYWAGON-DEFAULT-AGE5").group(0)
    block = block.replace('name="SUPPLYWAGON-DEFAULT-AGE5"', f'name="{RADAR_GRAPH}-DEFAULT-AGE0"')
    block = re.sub(r'model="[^"]*"', r'model=".\\art\\radartruck.bh3"', block, count=1)
    block = unit_icon_cell(block, RADAR_GRAPH)
    m = unit_block(text, f"{RADAR_GRAPH}-DEFAULT-AGE0")
    return text[:m.start()] + block + text[m.end():]


def drone_graphics(text):
    """The BARBARIANPHALANX entry becomes the helicopter's (flying animations, shadow, icon) with the
    drone's model and texture, without the rotor discs, rockets and muzzle smoke."""
    block = unit_block(text, "HELICOPTER-DEFAULT-AGE0").group(0)
    block = block.replace('name="HELICOPTER-DEFAULT-AGE0"', f'name="{DRONE_GRAPH}-DEFAULT-AGE0"')
    block = re.sub(r'model="[^"]*"', r'model=".\\art\\drone.bh3"', block, count=1)
    block = re.sub(r'texture="[^"]*"', r'texture=".\\art\\drone.tga"', block, count=1)
    block = re.sub(r'scale="[^"]*"', 'scale="0.49"', block, count=1)  # small: a swarm of four (0.24, +60% then +30%, 2026-11-29)
    block = re.sub(r'shadowwidth="[^"]*" shadowheight="[^"]*"', 'shadowwidth="25" shadowheight="25"', block)
    block = re.sub(r'file="Helicopter (Propspin|Attack)"', f'file="{drone_model.ANIM_SLOT}"', block)
    block = re.sub(r'\s*<(EXISTEVENT|RELEASEEVENT|PARTICLEEVENT)[^>]*/>', "", block)
    # the warhead: one explosive shot at the attack's start (Unit::fight fires only when the type has an
    # ammo piece; without a release event the drone never attacked), then FLAGS n destroys the drone
    block = block.replace('<SOUNDEVENT starttime="500" anim="CHAR_ATTACK2" file="ATTACK"/>',
                          '<RELEASEEVENT starttime="0" anim="CHAR_ATTACK2" type="Tankshell" node="0"/>', 1)
    block = unit_icon_cell(block, DRONE_GRAPH)
    m = unit_block(text, f"{DRONE_GRAPH}-DEFAULT-AGE0")
    return text[:m.start()] + block + text[m.end():]


def drone_sounds(text):
    """The BARBARIANPHALANX block becomes the helicopter's."""
    heli = re.search(r"  <HELICOPTER>\r?\n(.*?)  </HELICOPTER>", text, re.S)
    if not heli:
        sys.exit("soundtypes.xml: HELICOPTER not found")
    inner = re.sub(r"    <HELICOPTER-[^>]*>.*?</HELICOPTER-[^>]*>\r?\n", "", heli.group(1), flags=re.S)
    new, n = re.subn(rf"(  <{DRONE_GRAPH}>\r?\n).*?(  </{DRONE_GRAPH}>)", lambda k: k.group(1) + inner + k.group(2),
                     text, flags=re.S)
    if n != 1:
        sys.exit(f"soundtypes.xml: {DRONE_GRAPH} found {n} times")
    return new


def radar_sounds(text):
    """The GREEKMERCS block becomes the Supply Wagon's, with the truck's own sounds (its AGE5 part)
    as the radar's (AGE0); the wagons' other age and nation parts are left out."""
    m = re.search(r"  <SUPPLYWAGON>\r?\n(.*?)  </SUPPLYWAGON>", text, re.S)
    if not m:
        sys.exit("soundtypes.xml: SUPPLYWAGON not found")
    inner = m.group(1)
    truck = re.search(r"    <SUPPLYWAGON-DEFAULT-AGE5>.*?</SUPPLYWAGON-DEFAULT-AGE5>\r?\n", inner, re.S)
    if not truck:
        sys.exit("soundtypes.xml: SUPPLYWAGON-DEFAULT-AGE5 not found")
    inner = re.sub(r"    <SUPPLYWAGON-[^>]*>.*?</SUPPLYWAGON-[^>]*>\r?\n", "", inner, flags=re.S)
    inner += truck.group(0).replace("SUPPLYWAGON-DEFAULT-AGE5", f"{RADAR_GRAPH}-DEFAULT-AGE0")
    new, n = re.subn(rf"(  <{RADAR_GRAPH}>\r?\n).*?(  </{RADAR_GRAPH}>)", lambda k: k.group(1) + inner + k.group(2),
                     text, flags=re.S)
    if n != 1:
        sys.exit(f"soundtypes.xml: {RADAR_GRAPH} found {n} times")
    return new


def unit_icon_cell(block, graph):
    """The graphics entry's icon: its own cell of TEX_UNITS_2 (UNIT_ICONS)."""
    col, row = next(cell for _, g, cell in UNIT_ICONS if g == graph)
    block, n = re.subn(r'tex_id="[^"]*" tex_col="\d+" tex_row="\d+"',
                       f'tex_id="TEX_UNITS_2" tex_col="{col}" tex_row="{row}"', block, count=1)
    if n != 1:
        sys.exit(f"unit_graphics.xml: {graph}'s icon not found")
    return block


def unit_icons(game, out):
    from PIL import Image
    for name, step, size in ((UNITS_ATLAS, (62, 40), (61, 39)),
                             (UNITS_ATLAS.replace(".tga", "_half.tga"), (31, 20), (30, 19))):
        atlas = Image.open(os.path.join(game, "art", name)).convert("RGBA")
        for file, _, (col, row) in UNIT_ICONS:
            icon = Image.open(os.path.join(HERE, "..", "icons", file)).convert("RGBA").resize(size, Image.LANCZOS)
            atlas.paste(icon, (col * step[0], row * step[1]))
        path = os.path.join(out, "art", name)
        os.makedirs(os.path.dirname(path), exist_ok=True)
        atlas.save(path)
        print(path)


def craft_rules(text):
    m = re.search(r"<CRAFT>\s*<NAME>Paradrop</NAME>.*?</CRAFT>", text, re.S)
    if not m:
        sys.exit("craftrules.xml: Paradrop not found")
    return text[:m.start()] + set_fields(m.group(0), CRAFT_FIELDS, "Paradrop") + text[m.end():]


def order_icons(game, out):
    from PIL import Image
    atlas = Image.open(os.path.join(game, "art", "iface_unit_orders.tga"))
    icon = Image.open(ICON).convert("RGBA").resize(CELL_SIZE, Image.LANCZOS)
    if atlas.mode == "RGBA":
        icon.putalpha(255)
    else:
        icon = icon.convert(atlas.mode)
    atlas.paste(icon, (ICON_CELL[0] * CELL_STEP[0], ICON_CELL[1] * CELL_STEP[1]))
    path = os.path.join(out, "art", "iface_unit_orders.tga")
    os.makedirs(os.path.dirname(path), exist_ok=True)
    atlas.save(path)
    print(path)


def main():
    args = [a for a in sys.argv[1:] if a != "--test"]
    if len(args) != 2:
        sys.exit(__doc__)
    game, out = args
    test = "--test" in sys.argv
    data, out_data = os.path.join(game, "Data"), os.path.join(out, "Data")
    write(os.path.join(out_data, "unitrules.xml"), unit_rules(read(base(game, "unitrules.xml")), test))
    write(os.path.join(out_data, "typenames.xml"), type_names(read(base(game, "typenames.xml"))))
    write(os.path.join(out_data, "help.xml"), help_text(read(base(game, "help.xml"))))
    write(os.path.join(out_data, "unit_graphics.xml"),
          drone_graphics(radar_graphics(para_graphics(unit_graphics(read(os.path.join(data, "unit_graphics.xml")))))))
    write(os.path.join(out_data, "anim_graphics.xml"), anim_graphics(read(os.path.join(data, "anim_graphics.xml"))))
    write(os.path.join(out_data, "soundtypes.xml"), drone_sounds(radar_sounds(para_sounds(sound_types(read(os.path.join(data, "soundtypes.xml")))))))
    dark_uniform(game, out)
    radar_truck.build(game, out)
    drone_model.build(game, out)
    unit_icons(game, out)  # icons\*.png from make_icons.py (run it after a model changes)
    write(os.path.join(out_data, "craftrules.xml"), craft_rules(read(os.path.join(data, "craftrules.xml"))))
    order_icons(game, out)
    if test:
        print("TEST: Paratroopers trainable at the Barracks, Transport Helicopter at the Airbase")


if __name__ == "__main__":
    main()
