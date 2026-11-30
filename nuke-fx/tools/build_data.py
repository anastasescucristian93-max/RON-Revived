r"""Build the nuke-fx data files into nuke-fx\mod_override\.

    python build_data.py

- Data\effects_graphics.xml: a copy of the game's file with
  - NUCLEAR SMOKE (the fires left burning after a blast) emitting 3 times as long (11 s -> 33 s);
  - two underlay types appended at the end of <UNDERLAYS> (the code uses the first 20 by index,
    so appending keeps them): NukeTarget (the radiation sign over a nuke's target) and NukeHaze
    (the green haze of a radiation zone), and NukeTargetGlow (the sign's glow, in the game's
    Shockwave Blend, which adds light), all drawn by the DLL (nukefx.c), and their textures
    appended after the last <TEXTURE> of that section.
- art\nuke_target.tga (from make_target_decal.py) and art\nuke_haze.tga (made here).
- The Interceptor, trained at the Missile Silo. The game refuses extra unit types, so a
  campaign-only slot is taken over: unit 337 "SAS" (type 0x183), with the Cruise Missile's
  fields, under GRAPH SCHWARZENBERG (a campaign hero's graphics entry, help and sounds, used by
  nobody else), whose graphics entry becomes a copy of the Cruise Missile's (its model), with an
  icon of its own (2026-11-08): icons\interceptor.png (cut from source\interceptor_icon_gemini.png)
  in the free cell (4, 11) of art\iface_units_03.tga (TEX_UNITS_2, + _half), built on the General's
  Heal version of that page, which holds the Heal and Entrench icons. The
  DLL (nukefx.c) takes every finished Interceptor out of its silo at once and keeps a count per
  silo (at most 2), which it fires at enemy nukes. Data\unitrules.xml, typenames.xml, help.xml
  and unit_graphics.xml are built on the other mods' newest versions (MOD_ORDER); citizen-icons
  and then Romania build on these, so build them again afterwards and install Romania last.
- The Cluster Missile (2026-11-30), also trained at the Missile Silo: unit 312 "Ptolemy" (type
  0x16A, a campaign hero) with the Cruise Missile's flight under GRAPH PTOLEMY, whose graphics entry
  becomes a copy of the Cruise Missile's with Ptolemy's own icon cell (5, 6) of TEX_UNITS_2
  (icons\cluster_missile.png, from make_cluster_icon.py) and whose soundtypes.xml block becomes the
  Cruise Missile's. The DLL (cluster.c) opens it over its target and drops the bomblets. An
  experimental unit (camera-smooth\tools\gen_unitbans.py EXPERIMENTAL): off unless the host turns
  it on in the game setup.
- Dataalance.xml (2026-11-30): the game's, with the Cluster Missile's row (Ptolemy) at 160 % against
  foot units (OBJ_MASK F) and 45 % against vehicles (V).
- Data\soundfiles.xml: the game's, with two sounds of the Interceptor at the end (the DLL finds them
  by tag): interceptorlaunch (sounds\interceptor_launch.wav, as it leaves the silo) and
  interceptorhit (sounds\interceptor_hit.wav, the nuke shot down). make_interceptor_sounds.py
  makes the candidates and copies the chosen ones into mod_override\sounds\ (run it first).
- Data\help.xml also gets SETUPCHECK14, the tooltip of the Nukes slider in the game setup
  (camera-smooth\src\nonukes.c, drawn over check box 14).
"""
import math
import os
import random
import re
import shutil

from PIL import Image, ImageDraw, ImageFilter

HERE = os.path.dirname(os.path.abspath(__file__))
MOD = os.path.dirname(HERE)
ROOT = os.path.dirname(MOD)
GAME = os.environ.get("RON_DIR", r"C:\Program Files (x86)\Steam\steamapps\common\Rise of Nations")
OUT = os.path.join(MOD, "mod_override")
MOD_ORDER = ["general-heal", "entrenchment", "paradrop", "data-center"]  # newest first
SMOKE_FACTOR = 3

INTERCEPTOR_UNIT = 337
INTERCEPTOR_GRAPH = "SCHWARZENBERG"
# its icon: a cell of TEX_UNITS_2 that is flat grey in the game's page and named by no data file
ICON = os.path.join(MOD, "icons", "interceptor.png")
ICON_ATLAS, ICON_CELL = "iface_units_03.tga", (4, 11)
INTERCEPTOR_FIELDS = {
    "GRAPH": INTERCEPTOR_GRAPH,
    "OBJ_MASK": "SBX32",      # the Cruise Missile's: a missile, kept inside the silo
    "FLAGS": "j",
    "WHERE": "Missile Silo",
    "ATTACK": "0",
    "HITS": "2",
    "MOVES": "115",
    "SUPPORT": "support",
    "COST": "20k/25o",        # tens: 200 knowledge, 250 oil (a Nuclear Missile 500 / 600)
    "JOB_TIME": "1500",       # 2.5 times a Nuclear Missile's 600 (the user: 2-3 times)
    "PREQ0": "Modern Age",
    "PREQ1": "none",
    "FROM": "none",
    "JUMP": "disable",
    "GRAFT": "none",
    "RANGE": "0-0rng",
    "LOS": "0",
    "SCIENCE_LOS": "0",
    "RECHARGE": "999",
    "DOMAIN": "Air",
    "CAT": "Air",
    "SPLASH": "0",
    "PROJ_SPEED": "450",
    "CARRY_SIZE": "1",
    "POP": "0",
    "MANA": "0",
    "GRID_X": "3",            # (2, 0) is the silo's launch button
    "GRID_Y": "0",
    "UBER_SIZE": "1",
}
# The Cluster Missile (2026-11-30): unit 312 "Ptolemy" (type 0x16A, a campaign hero, WHERE None; in
# the game only Conquer the World's Alexander campaign names him, as a bonus card), with the Cruise
# Missile's flight under its own GRAPH PTOLEMY (graphics entry, sounds and help taken over, used by
# nobody else). Every free campaign slot is named somewhere: Romania, paradrop, data-center and the
# Interceptor took the others. The DLL (cluster.c) opens it over its target and drops CLUSTER_BOMBLETS
# bomblets, each an Ammo of this type that deals ATTACK with SPLASH through the game's own damage.
# OBJ_MASK X32: the Cruise Missile's without S (x4.3 against buildings) and B (x2.5): 100 % against
# units and buildings alike (tools\emu_damage.py). Experimental: off unless the host turns it on.
CLUSTER_UNIT = 312
CLUSTER_GRAPH = "PTOLEMY"
CLUSTER_ICON = os.path.join(MOD, "icons", "cluster_missile.png")  # make_cluster_icon.py
CLUSTER_ICON_CELL = (5, 6)     # Ptolemy's own cell of TEX_UNITS_2, named by nothing else
CLUSTER_BOMBLETS = 12          # cluster.c's BOMBLETS, for the help text
CLUSTER_FIELDS = {
    "GRAPH": CLUSTER_GRAPH,
    "OBJ_MASK": "X32",
    "FLAGS": "j",
    "WHERE": "Missile Silo",
    "ATTACK": "108",          # per bomblet (an Infantry soldier has 54 hits and 4 armor, a Main Battle Tank 245 and 7)
    "HITS": "2",
    "MOVES": "115",
    "SUPPORT": "20o/20k support",
    "COST": "12o/12k",        # tens: 120 oil, 120 knowledge (a Cruise Missile 100 / 100)
    "JOB_TIME": "200",        # a Cruise Missile 170
    "PREQ0": "Information Age",
    "PREQ1": "none",
    "FROM": "none",
    "JUMP": "disable",
    "GRAFT": "none",
    "RANGE": "0-40rng",
    "LOS": "0",
    "SCIENCE_LOS": "0",
    "FLY_HIGH": "0",
    "FLY_LOW": "0",
    "RECHARGE": "999",
    "ARMOR": "0",
    "DOMAIN": "Air",
    "TO_HIT": "300",
    "ATTENUATE": "-3",
    "CAT": "Air",
    "PROGRESSION": "0",
    "SPLASH": "2",            # tiles, around each bomblet
    "SPLASH_PERCENT": "100",
    "AMMO_PER_ATT": "1",
    "TURN_SPEED": "9",
    "PROJ_SPEED": "450",
    "CARRY_SIZE": "4",
    "POP": "1",
    "MANA": "400",
    "JOB_EXTRA_TIME": "0/10tsx",
    "GUY_SPACING": "25",
    "X_SPACING": "25",
    "Y_SPACING": "25",
    "CIRCLE_RADIUS": "3",
    "BLOCK_RADIUS": "3",
    "TARGET_SIZE": "3",
    "UBER_SIZE": "1",
    "CREW_SIZE": "0",
    "GRID_X": "4",            # the silo's row: Nuclear Missile 0, Cruise Missile 1, launch 2, Interceptor 3
    "GRID_Y": "0",
    "PUSH_SIZE": "3",
    "PUSH_CIRCLES": "1",
}
NAMES = {"SAS": "Interceptor", "Ptolemy": "Cluster Missile"}
HELP = {
    INTERCEPTOR_GRAPH: "Shoots down enemy nuclear missiles. Each Missile Silo holds up to 2 and fires one "
                       "by itself at every enemy Nuclear Missile or ICBM that flies within reach, if it can "
                       "still catch it. A nuke shot down does no damage and does not count for Armageddon.",
    CLUSTER_GRAPH: f"{{Cluster Missile}}, Information Age - opens in the air above its target and scatters "
                   f"{CLUSTER_BOMBLETS} bomblets over a circle about 10 tiles across. Each one blows up on its own "
                   f"spot: deadly against massed infantry, weak against tanks and buildings. It never hurts your "
                   f"own or allied units. A Missile Shield stops it like a Cruise Missile.",
}
NO_NUKES_HELP = ("{NUKES}: How many nuclear weapons may go off in this game. Drag the slider:\n"
                 "<BULLET/>Far left, None: nobody can build Nuclear Missiles, ICBMs or Interceptors; Cruise Missiles stay.\n"
                 "<BULLET/>1 to 250: the Armageddon clock starts at that number. Once that many nuclear weapons have gone off or are in the air, no more can be launched. The steps get bigger towards the right.\n"
                 "<BULLET/>Far right, Unlimited: no Armageddon clock at all.\n"
                 "Right-click it to go back to the game's rule: 4, plus 1 per nation and 2 per team. In a multiplayer game only the host can change it.")

UNDERLAYS = (
    '    <UNDERLAY name="NukeTarget" tu="0" tv="0" twidth="512" renderstate="Interface Blend" growth="1" tex0="{t}" tex1="-1" passnum="0"/>\r\n'
    '    <UNDERLAY name="NukeHaze" tu="0" tv="0" twidth="256" renderstate="Interface Blend" growth="1" tex0="{h}" tex1="-1" passnum="0"/>\r\n'
    '    <UNDERLAY name="NukeTargetGlow" tu="0" tv="0" twidth="512" renderstate="Shockwave Blend" growth="1" tex0="{g}" tex1="-1" passnum="0"/>\r\n'
    '    <UNDERLAY name="NukeCore" tu="0" tv="0" twidth="512" renderstate="Interface Blend" growth="1" tex0="{c}" tex1="-1" passnum="0"/>\r\n'
    '    <UNDERLAY name="NukeCoreGlow" tu="0" tv="0" twidth="512" renderstate="Shockwave Blend" growth="1" tex0="{cg}" tex1="-1" passnum="0"/>\r\n'
    '    <UNDERLAY name="ClusterTarget" tu="0" tv="0" twidth="512" renderstate="Interface Blend" growth="1" tex0="{ct}" tex1="-1" passnum="0"/>\r\n'
    '    <UNDERLAY name="ClusterSpot" tu="0" tv="0" twidth="128" renderstate="Interface Blend" growth="1" tex0="{cs}" tex1="-1" passnum="0"/>\r\n'
)
TEXTURES = ('    <TEXTURE file="./art/nuke_target.tga"/>\r\n    <TEXTURE file="./art/nuke_haze.tga"/>\r\n'
            '    <TEXTURE file="./art/nuke_target_glow.tga"/>\r\n    <TEXTURE file="./art/nuke_core.tga"/>\r\n'
            '    <TEXTURE file="./art/nuke_core_glow.tga"/>\r\n'
            '    <TEXTURE file="./art/cluster_target.tga"/>\r\n    <TEXTURE file="./art/cluster_spot.tga"/>\r\n')


def read(path):
    with open(path, encoding="latin-1", newline="") as fh:
        return fh.read()


def write(path, text):
    os.makedirs(os.path.dirname(path), exist_ok=True)
    with open(path, "w", encoding="latin-1", newline="") as fh:
        fh.write(text)
    print(path)


def base(name):
    """The newest version of a data file among the mods this one builds on, else the game's."""
    for mod in MOD_ORDER:
        p = os.path.join(ROOT, mod, "mod_override", "Data", name)
        if os.path.exists(p):
            return p
    return os.path.join(GAME, "Data", name)


def set_fields(block, fields, what):
    for tag, value in fields.items():
        block, n = re.subn(rf"<{tag}>[^<]*</{tag}>|<{tag}/>", lambda m: f"<{tag}>{value}</{tag}>", block)
        if n != 1:
            raise SystemExit(f"{what}: {tag} found {n} times")
    return block


def unit_rules(text):
    spans = [m.span() for m in re.finditer(r"<UNIT>.*?</UNIT>", text, re.S)]
    if len(spans) != 364:
        raise SystemExit(f"unitrules.xml: {len(spans)} units, expected 364")
    s, e = spans[INTERCEPTOR_UNIT]
    block = text[s:e]
    if "<NAME>SAS</NAME>" not in block or "<WHERE>None</WHERE>" not in block:
        raise SystemExit(f"unitrules.xml: unit {INTERCEPTOR_UNIT} is no longer the free SAS slot (taken by another mod?)")
    mask = re.search(r"<TRIBE_MASK>(\d+)</TRIBE_MASK>", block).group(1)
    fields = dict(INTERCEPTOR_FIELDS, TRIBE_MASK="1" * len(mask))
    text = text[:s] + set_fields(block, fields, f"unit {INTERCEPTOR_UNIT}") + text[e:]

    spans = [m.span() for m in re.finditer(r"<UNIT>.*?</UNIT>", text, re.S)]
    s, e = spans[CLUSTER_UNIT]
    block = text[s:e]
    if "<NAME>Ptolemy</NAME>" not in block or "<WHERE>None</WHERE>" not in block:
        raise SystemExit(f"unitrules.xml: unit {CLUSTER_UNIT} is no longer the free Ptolemy slot (taken by another mod?)")
    fields = dict(CLUSTER_FIELDS, TRIBE_MASK="1" * len(mask))
    return text[:s] + set_fields(block, fields, f"unit {CLUSTER_UNIT}") + text[e:]


def type_names(text):
    # the hash is the game's hash of the internal name, so it stays; only the shown text changes
    for old, new in NAMES.items():
        text, n = re.subn(rf'(<STRING hash="\d+" needed="1">){re.escape(old)}(</STRING>)', rf"\g<1>{new}\g<2>", text)
        if n != 1:
            raise SystemExit(f"typenames.xml: {old} found {n} times")
    return text


def help_text(text):
    for graph, desc in HELP.items():
        new = f'<ENTRY name="{graph}">\r\n\t\t\t<STRING>\r\n\t\t\t\t<BULLET/>{desc}</STRING>\r\n\t\t</ENTRY>'
        text, n = re.subn(rf'<ENTRY name="{graph}">.*?</ENTRY>', lambda m: new, text, flags=re.S)
        if n != 1:
            raise SystemExit(f"help.xml: entry {graph} found {n} times")
    return text


def setup_help(text):
    """The tooltip of the Nukes slider of the game setup (camera-smooth\\src\\nonukes.c, box
    id 14: the game looks up SETUPCHECK<id>), after the game's last one."""
    m = re.search(r'(\s*)<ENTRY name="SETUPCHECK13">(\r?\n).*?</ENTRY>', text, re.S)
    if not m or 'name="SETUPCHECK14"' in text:
        raise SystemExit("help.xml: SETUPCHECK13 not found, or SETUPCHECK14 already there")
    ind, nl = m.group(1).lstrip("\r\n"), m.group(2)
    entry = (f"{nl}{ind}<ENTRY name=\"SETUPCHECK14\">{nl}{ind}\t<STRING>{nl}{NO_NUKES_HELP}{nl}"
             f"{ind}\t</STRING>{nl}{ind}</ENTRY>")
    return text[:m.end()] + entry + text[m.end():]


SOUNDS = [("interceptorlaunch", "interceptor_launch.wav"), ("interceptorhit", "interceptor_hit.wav")]


def sound_files(text):
    """The Interceptor's two sounds after the game's last SOUNDFILE (their place does not matter:
    the DLL and the game look sounds up by tag)."""
    for tag, wav in SOUNDS:
        if not os.path.exists(os.path.join(OUT, "sounds", wav)):
            raise SystemExit(f"mod_override\\sounds\\{wav} is missing: run tools\\make_interceptor_sounds.py use L<n> I<n>")
        if f'tag="{tag}"' in text:
            raise SystemExit(f"soundfiles.xml: {tag} is already there")
    end = "\t</SOUNDFILES>"
    if text.count(end) != 1:
        raise SystemExit("soundfiles.xml: </SOUNDFILES> not found once")
    nl = "\r\n" if "\r\n" in text else "\n"
    lines = "".join(f'\t\t<SOUNDFILE priority="100" tag="{tag}" file=".\\sounds\\{wav}"/>{nl}' for tag, wav in SOUNDS)
    return text.replace(end, lines + end)


def unit_graphics(text):
    """The interceptor's graphics entry becomes a copy of the Cruise Missile's (model, icon)."""
    def block(name):
        m = re.search(r'[ \t]*<UNIT name="%s".*?</UNIT>\r?\n' % re.escape(name), text, re.S)
        if not m:
            raise SystemExit(f"unit_graphics.xml: {name} not found")
        return m
    cruise = block("CRUISEMISSILE-DEFAULT-AGE0").group(0)
    old = block(f"{INTERCEPTOR_GRAPH}-DEFAULT-AGE0")
    new = cruise.replace('name="CRUISEMISSILE-DEFAULT-AGE0"', f'name="{INTERCEPTOR_GRAPH}-DEFAULT-AGE0"')
    tex = 'tex_id="TEX_UNITS_0" tex_col="5" tex_row="10"'
    if new.count(tex) != 1:
        raise SystemExit("unit_graphics.xml: the Cruise Missile's icon cell not found once")
    new = new.replace(tex, f'tex_id="TEX_UNITS_2" tex_col="{ICON_CELL[0]}" tex_row="{ICON_CELL[1]}"')
    text = text[:old.start()] + new + text[old.end():]

    # the Cluster Missile: the PTOLEMY entry becomes the Cruise Missile's too, with Ptolemy's icon cell
    old = block(f"{CLUSTER_GRAPH}-DEFAULT-AGE0")
    new = cruise.replace('name="CRUISEMISSILE-DEFAULT-AGE0"', f'name="{CLUSTER_GRAPH}-DEFAULT-AGE0"')
    new = new.replace(tex, f'tex_id="TEX_UNITS_2" tex_col="{CLUSTER_ICON_CELL[0]}" tex_row="{CLUSTER_ICON_CELL[1]}"')
    # its own ammo (effects_graphics.xml): the Cruise Missile's without the game's explosion model
    if new.count('ammo="CruiseMissile"') != 1:
        raise SystemExit("unit_graphics.xml: the Cruise Missile's ammo not found once")
    new = new.replace('ammo="CruiseMissile"', 'ammo="ClusterBomblet"')
    return text[:old.start()] + new + text[old.end():]


def sound_types(text):
    """The PTOLEMY block (the Cluster Missile's sounds) becomes the Cruise Missile's."""
    m = re.search(r"  <CRUISEMISSILE>\r?\n(.*?)  </CRUISEMISSILE>", text, re.S)
    if not m:
        raise SystemExit("soundtypes.xml: CRUISEMISSILE not found")
    inner = re.sub(r"    <CRUISEMISSILE-[^>]*>.*?</CRUISEMISSILE-[^>]*>\r?\n", "", m.group(1), flags=re.S)
    new, n = re.subn(rf"(  <{CLUSTER_GRAPH}>\r?\n).*?(  </{CLUSTER_GRAPH}>)", lambda k: k.group(1) + inner + k.group(2),
                     text, flags=re.S)
    if n != 1:
        raise SystemExit(f"soundtypes.xml: {CLUSTER_GRAPH} found {n} times")
    return new


def icon():
    """The Interceptor's icon into its cell of the unit icon page (61 x 39 cells 62 x 40 apart;
    _half: 30 x 19, 31 x 20 apart), on the newest version of the page among MOD_ORDER."""
    for name, step, size in ((ICON_ATLAS, (62, 40), (61, 39)),
                             (ICON_ATLAS.replace(".tga", "_half.tga"), (31, 20), (30, 19))):
        src = os.path.join(GAME, "art", name)
        for mod in MOD_ORDER:
            p = os.path.join(ROOT, mod, "mod_override", "art", name)
            if os.path.exists(p):
                src = p
                break
        atlas = Image.open(src).convert("RGBA")
        for file, (col, row) in ((ICON, ICON_CELL), (CLUSTER_ICON, CLUSTER_ICON_CELL)):
            cell = Image.open(file).convert("RGBA").resize(size, Image.LANCZOS)
            atlas.paste(cell, (col * step[0], row * step[1]))
        path = os.path.join(OUT, "art", name)
        os.makedirs(os.path.dirname(path), exist_ok=True)
        atlas.save(path)
        print(path)


# The Cluster Missile's own effects (camera-smooth\src\cluster.c starts them by name where it opens
# and where each bomblet lands): the game's explosion is gone in under a second, these linger. The
# textures and blends are the game's own (as EXPLOSION FLASH / DIRT, BUILDING FIRE / SMOKE): a large
# fireball that burns a while, then a little grey smoke that drifts with the wind. Times as the game's (NUCLEAR SMOKE: hold 30, fade 90),
# freq = the gap between particles while the emitter runs (game_frame_emit_time, ms).
CLUSTER_PARTICLES = [
    # name, sizes (start, hold start, hold end, end), timing (fade in, hold, fade out, freq, emit ms),
    # render, blend, physics (gravity z, speed, rotation, drag, pos noise, vel noise, wind, min wind height), colour
    ("CLUSTER FLASH", "60 300 380 440", "0 6 18 20 250", 'hold_alpha="255" tex_id="5" tu="0" tv="0" twidth="64"', "Fire Blend",
     "300 700 4 900 80 140 0 0", "255 225 190"),
    ("CLUSTER FIRE", "30 120 140 60", "1 16 30 30 2400", 'hold_alpha="235" tex_id="5" tu="0" tv="0" twidth="64"', "Fire Blend",
     "1800 1100 8 950 70 160 120 60", "255 200 150"),
    ("CLUSTER DIRT", "6 10 18 22", "0 14 20 6 100", 'hold_alpha="230" tex_id="3" tu="32" tv="32" twidth="32"', "Smoke Blend",
     "-10050 9000 6 984 45 90 0 100", "110 92 72"),
    ("CLUSTER DUST", "20 120 170 220", "1 20 45 20 140", 'hold_alpha="150" tex_id="11" tu="32" tv="0" twidth="32"', "Smoke Blend",
     "0 4000 2 900 60 255 120 0", "150 120 80"),
    ("CLUSTER SMOKE", "10 90 140 200", "10 30 70 180 1500", 'hold_alpha="140" tex_id="3" tu="32" tv="0" twidth="32"', "Smoke Blend",
     "1400 300 4 900 80 200 200 60", "70 66 62"),
]


def cluster_particles():
    out = []
    for name, size, timing, render, blend, phys, color in CLUSTER_PARTICLES:
        s0, s1, s2, s3 = size.split()
        fi, hold, fo, freq, emit = timing.split()
        gz, speed, rot, drag, pn, vn, wind, minw = phys.split()
        r, g, b = color.split()
        out += [f'    <PARTICLESYSTEM name="{name}">',
                f'      <PARTICLESIZE start_width="{s0}" start_hold_width="{s1}" end_hold_width="{s2}" end_width="{s3}" '
                f'start_height="{s0}" start_hold_height="{s1}" end_hold_height="{s2}" end_height="{s3}"/>',
                f'      <PARTICLETIMING fade_in_time="{fi}" hold_time="{hold}" fade_out_time="{fo}" freq="{freq}" '
                f'game_frame_emit_time="{emit}"/>',
                f'      <PARTICLERENDER {render} particle_shadow="0" blend="{blend}" above_water="1"/>',
                f'      <PARTICLEPHYSICS gravity_x="0" gravity_y="0" gravity_z="{gz}" start_speed="{speed}" rotation="{rot}" '
                f'drag_coef="{drag}" pos_noise="{pn}" vel_noise="{vn}" bounces="0" uses_wind="{wind}" min_wind_height="{minw}"/>',
                f'      <COLOR red="{r}" green="{g}" blue="{b}"/>',
                '    </PARTICLESYSTEM>']
    return "\r\n".join(out) + "\r\n"


def effects():
    src = read(os.path.join(GAME, "Data", "effects_graphics.xml"))
    end = src.index("  </PARTICLESYSTEMS>")
    src = src[:end] + cluster_particles() + src[end:]
    m = re.search(r'[ \t]*<AMMO name="CruiseMissile" .*?</AMMO>\r?\n', src, re.S)
    if not m:
        raise SystemExit("effects_graphics.xml: the CruiseMissile ammo not found")
    bomblet = m.group(0).replace('name="CruiseMissile"', 'name="ClusterBomblet"').replace('explosive="1"', 'explosive="0"')
    src = src[:m.end()] + bomblet + src[m.end():]

    def smoke(m):
        return re.sub(r'game_frame_emit_time="(\d+)"',
                      lambda t: f'game_frame_emit_time="{int(t.group(1)) * SMOKE_FACTOR}"', m.group(0), count=1)

    src, n = re.subn(r'<PARTICLESYSTEM name="NUCLEAR SMOKE">.*?</PARTICLESYSTEM>', smoke, src, flags=re.S)
    if n != 1:
        raise SystemExit("effects_graphics.xml: NUCLEAR SMOKE not found")

    start = src.index("<UNDERLAYS>")
    sec = src[start:src.index("</UNDERLAYS>")]
    textures = len(re.findall(r"<TEXTURE file=", sec))
    cut = start + sec.index("\n", sec.rindex("<UNDERLAY ")) + 1
    src = src[:cut] + UNDERLAYS.format(t=textures, h=textures + 1, g=textures + 2, c=textures + 3, cg=textures + 4,
                                       ct=textures + 5, cs=textures + 6) + src[cut:]
    end = src.index("</UNDERLAYS>")
    line = src.rindex("\n", 0, end) + 1
    src = src[:line] + TEXTURES + src[line:]
    write(os.path.join(OUT, "Data", "effects_graphics.xml"), src)
    print(f"  {len(CLUSTER_PARTICLES)} Cluster Missile particle systems")
    print(f"  smoke x{SMOKE_FACTOR}, underlays NukeTarget/NukeHaze/NukeTargetGlow/NukeCore/NukeCoreGlow/ClusterTarget/"
          f"ClusterSpot on textures {textures}..{textures + 6}")


# The Cluster Missile's ground sign while it flies (nukefx.c draws it): ClusterTarget, a ring at the
# edge of the circle the bomblets cover (its radius = 0.92 of the texture's half width) with dashes,
# ticks and a cluster bomb in the middle (a bomb ringed by six bomblets); ClusterSpot, a small
# reticle over each bomblet's spot. Warning orange on a dark outline, so it reads on any ground.
CLUSTER_ORANGE = (255, 120, 30)
CLUSTER_DARK = (40, 14, 4)


def cluster_decals():
    def finish(img, name, size):
        img = img.resize((size, size), Image.LANCZOS)
        out = os.path.join(OUT, "art", name)
        img.save(out)
        img.save(os.path.join(MOD, "work", name.replace(".tga", "_preview.png")))
        print(out)

    def ring(d, c, r, w, colour, start=0.0, end=360.0):
        d.arc([c - r, c - r, c + r, c + r], start, end, fill=colour, width=w)

    S = 2048  # drawn 4x, then scaled down (smooth edges)
    img = Image.new("RGBA", (S, S), (0, 0, 0, 0))
    d = ImageDraw.Draw(img)
    c, R = S / 2, S / 2 * 0.92
    o, dark = CLUSTER_ORANGE + (235,), CLUSTER_DARK + (170,)
    ring(d, c, R, 44, dark)                      # outline under the ring
    for k in range(24):                          # 24 dashes
        a0 = k * 15.0
        ring(d, c, R, 26, o, a0, a0 + 10.0)
    ring(d, c, R * 0.80, 18, dark)
    ring(d, c, R * 0.80, 8, CLUSTER_ORANGE + (150,))
    for k in range(4):                           # ticks pointing in
        a = math.radians(45 + 90 * k)
        p0 = (c + math.cos(a) * R * 0.97, c + math.sin(a) * R * 0.97)
        p1 = (c + math.cos(a) * R * 0.70, c + math.sin(a) * R * 0.70)
        d.line([p0, p1], fill=dark, width=46)
        d.line([p0, p1], fill=o, width=22)
    br = R * 0.11                                # the cluster bomb: a bomb ringed by six bomblets
    for k in range(6):
        a = math.radians(60 * k)
        x, y = c + math.cos(a) * R * 0.26, c + math.sin(a) * R * 0.26
        d.ellipse([x - br * 0.55 - 10, y - br * 0.55 - 10, x + br * 0.55 + 10, y + br * 0.55 + 10], fill=dark)
        d.ellipse([x - br * 0.55, y - br * 0.55, x + br * 0.55, y + br * 0.55], fill=o)
    d.ellipse([c - br - 14, c - br - 14, c + br + 14, c + br + 14], fill=dark)
    d.ellipse([c - br, c - br, c + br, c + br], fill=o)
    finish(img, "cluster_target.tga", 512)

    S = 512
    img = Image.new("RGBA", (S, S), (0, 0, 0, 0))
    d = ImageDraw.Draw(img)
    c, R = S / 2, S / 2 * 0.80
    ring(d, c, R, 40, dark)
    ring(d, c, R, 20, o)
    for k in range(4):                           # cross hairs
        a = math.radians(90 * k)
        p0 = (c + math.cos(a) * R * 1.18, c + math.sin(a) * R * 1.18)
        p1 = (c + math.cos(a) * R * 0.45, c + math.sin(a) * R * 0.45)
        d.line([p0, p1], fill=dark, width=34)
        d.line([p0, p1], fill=o, width=16)
    d.ellipse([c - 34, c - 34, c + 34, c + 34], fill=dark)
    d.ellipse([c - 20, c - 20, c + 20, c + 20], fill=o)
    finish(img, "cluster_spot.tga", 128)


def haze():
    """A soft green cloud: radial falloff times blurred noise, transparent at the edge."""
    S = 256
    rnd = random.Random(7)
    noise = Image.new("L", (S // 8, S // 8))
    noise.putdata([rnd.randint(90, 255) for _ in range(noise.width * noise.height)])
    noise = noise.resize((S, S), Image.BICUBIC).filter(ImageFilter.GaussianBlur(10))
    img = Image.new("RGBA", (S, S))
    px, nz = img.load(), noise.load()
    c = (S - 1) / 2
    for y in range(S):
        for x in range(S):
            d = math.hypot(x - c, y - c) / (S / 2 * 0.94)
            fall = max(0.0, 1.0 - d) ** 0.8
            px[x, y] = (90, 150 + int(70 * nz[x, y] / 255), 40, int(160 * fall * nz[x, y] / 255))
    out = os.path.join(OUT, "art", "nuke_haze.tga")
    os.makedirs(os.path.dirname(out), exist_ok=True)
    img.save(out)
    img.save(os.path.join(MOD, "work", "nuke_haze_preview.png"))
    print(out)


# The Cluster Missile against foot soldiers and vehicles (the user, 2026-11-30: deadlier against
# infantry than against vehicles). balance.xml has one row per attacking type (its NAME) and one
# column per target type, target group and target OBJ_MASK letter; Balance::compute_modifier
# multiplies every matching row x column (percent) and then type_damage. Ptolemy's row is the
# Cluster Missile's; F is every foot unit, V every vehicle (tanks also carry A, T, U, which stay 100).
CLUSTER_BALANCE = {"Flag_F_OBJMASK_FOOT": "160", "Flag_V_OBJMASK_VEHICLE": "45"}


def balance():
    src = read(os.path.join(GAME, "Data", "balance.xml"))
    m = re.search(r'<ENTRY name="Ptolemy" [^>]*>', src)
    if not m:
        raise SystemExit("balance.xml: the Ptolemy row not found")
    row = m.group(0)
    for col, val in CLUSTER_BALANCE.items():
        row, n = re.subn(rf'\b{col}="\d+"', f'{col}="{val}"', row)
        if n != 1:
            raise SystemExit(f"balance.xml: column {col} not found in the Ptolemy row")
    write(os.path.join(OUT, "Data", "balance.xml"), src[:m.start()] + row + src[m.end():])
    print("  balance.xml: Cluster Missile " + ", ".join(f"{k.split('_')[1]} {v}%" for k, v in CLUSTER_BALANCE.items()))


def main():
    data = os.path.join(OUT, "Data")
    write(os.path.join(data, "unitrules.xml"), unit_rules(read(base("unitrules.xml"))))
    write(os.path.join(data, "typenames.xml"), type_names(read(base("typenames.xml"))))
    write(os.path.join(data, "help.xml"), setup_help(help_text(read(base("help.xml")))))
    write(os.path.join(data, "unit_graphics.xml"), unit_graphics(read(base("unit_graphics.xml"))))
    write(os.path.join(data, "soundfiles.xml"), sound_files(read(base("soundfiles.xml"))))
    write(os.path.join(data, "soundtypes.xml"), sound_types(read(base("soundtypes.xml"))))
    effects()
    balance()
    haze()
    cluster_decals()
    icon()
    for name in ("nuke_target.tga", "nuke_target_glow.tga", "nuke_core.tga", "nuke_core_glow.tga"):
        shutil.copy(os.path.join(MOD, "art", name), os.path.join(OUT, "art", name))


if __name__ == "__main__":
    main()
