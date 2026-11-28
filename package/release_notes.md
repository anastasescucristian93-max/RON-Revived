The whole RON Revived mod pack for **Rise of Nations: Extended Edition** (Steam) in one zip.

## Install

1. Download `RON_Revived-{version}.zip` below and extract it anywhere.
2. Close the game and double-click `install.bat`. It finds the game through Steam and copies everything into place.
3. Start the game as usual.

`uninstall.bat` removes everything and puts back any game file it replaced. The game's own files are never modified.
In multiplayer, every player needs the same version.

## Updates

Once this version is installed, the game's launcher tells you when a new version is out: press **Update** on it, and it downloads only the parts that changed, installs them and starts the game again. No need to come back here.

The nation music and other optional content are downloaded from the launcher's **Extras** tray (on its left edge), only if you want them.

Want the **Community Balance Patch (CBP)** too? It is a separate mod by other authors, on the Steam Workshop, and it runs together with RON Revived. The Extras tray has a row for it: its button opens CBP's Workshop page in Steam, and the row shows whether you have it and whether it is turned on in the game's Mods menu.

The `-core`, `-art` and `-music` zips and `RON_Revived_update.txt` are for the updater and the Extras tray; you do not need to download them.

## New in this version

- **Fixed: multiplayer games went out of sync** a few minutes in when a player had an idle merchant (the automatic trading changed a counter the game compares between players), or when a player had already played a match in the same session. **Every player of a multiplayer game needs this version.**
- **A new game setup screen**: the rules sit right behind their labels with a picture of the chosen map style beside them, the rules under them are in two columns, and Teams & Allies sits at the top of the players list. In single player, a **+** on the first free row adds a computer player and an **X** on a computer's row removes it (instead of the Other Nations count).

Since 2026.11.26, a livelier picture (it changes only what you see):

- **Contact shadows**: a soft shade where things meet the ground, at the foot of buildings and walls, under and between units, along field edges and inside groups of trees.
- **Cloud shadows**: soft shadows of a few clouds drift slowly over the map with the wind, over the ground, buildings and units alike.
- **Trees sway in the wind**: the tops of the trees sway gently while the trunks stay rooted.
- **Softer light**: bright parts (snow, sand, white walls, fire) keep their colour instead of turning into flat patches, with a soft glow, even with the game's Bloom setting off.
- **The fog of war comes and goes gradually**: the fog on the ground and the darkening of trees no longer switch at once when your units' sight leaves an area.
- In a game, **Ctrl+F10** shows the game's own picture on the left half and the new one on the right; **Ctrl+F9** turns the new look off and on. Every effect has its own setting under `[graphics]` and `[fog]` in `ron_camera.ini`.

Also since 2026.11.26:

- **Queue as many missiles as you want in a Missile Silo**: the next one goes in, ready, as soon as you launch; with several silos selected, one click queues one in each. In multiplayer every player needs this version.
- **Selecting the whole army no longer moves the camera** (the Cycle Military key pressed twice).
- **Unit cards**: with several units selected, a button on the selection panel shows one card per unit with its own health bar.
- **Fixed: Aircraft Carrier planes looked like the Airdrop's Chinook.**

## What's in it

Everything the mods change is listed in [CHANGES.md](https://github.com/anastasescucristian93-max/RON-Revived/blob/main/CHANGES.md).

## Feedback

- Liked it? Give the repository a star ⭐ and leave a [review](https://github.com/anastasescucristian93-max/RON-Revived/discussions/1).
- Found a bug? [Report it](https://github.com/anastasescucristian93-max/RON-Revived/issues/new?template=bug_report.yml) and attach `ron_camera.log` from the game folder.
- Have an idea? [Share it](https://github.com/anastasescucristian93-max/RON-Revived/issues/new?template=idea.yml).
