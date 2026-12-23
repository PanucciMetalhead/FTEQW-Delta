# Sector lighting

Delta can light Quake 1 BSP maps directly from invisible brush entities.
Use a solid brush texture and tie one or more brushes to `light_sector`.
Compile with qbsp so each entity retains its inline `model` key and solid
hull zero. No sidecar or lighting bake is needed. The renderer reads the
original BSP entities, so the volumes stay fixed in world space.

| `r_sectorlighting` | Appearance |
| --- | --- |
| 0 (default) | Normal rendering |
| 1 | Replace static lighting with sector RGB, white outside sectors |
| 2 | Multiply existing static lighting by sector RGB |
| 3 | Mode 1 with distance falloff and darker X-facing walls |

Maps without valid sectors keep their normal lighting in every mode.
Realtime lights and emissive overlays remain separate. The built-in wall,
skin, sprite and KVX paths test world position per fragment. Sky, water
effects and the HUD retain their usual rendering. Custom multipass materials
can have their own lighting behavior.

## Authoring

| Key | Default | Meaning |
| --- | --- | --- |
| `light` | 255 | Brightness from 0 to 255 |
| `_color` | `255 255 255` | Red, green and blue from 0 to 255 |
| `priority` | 0 | Highest integer wins. Ties use BSP entity order. |
| `style` | 0 | Static at zero, otherwise a Quake lightstyle number |

### Example room and alcove

Draw a brush that fills the room from floor to ceiling. Tie it to
`light_sector` and set `light` to `80`. Inside that volume, draw a second
brush around the alcove and give it these entity properties.

```text
"classname" "light_sector"
"light" "255"
"_color" "255 45 20"
"priority" "1"
"style" "0"
```

Compile the map with qbsp and enter `r_sectorlighting 1` in the console.
The alcove should be red and the rest of the room dim gray. A single
floor face can span both volumes. If the entire room looks unchanged,
run `gpu_info` and check that both sectors survived compilation.

### Animation and QuakeC

The aliases `flicker`, `pulse` and `strobe` select styles 1, 11 and 9.
Their patterns depend on the game code. For a switchable sector set
`style` to a free number such as 40 and call `lightstyle(40, "a")` from
server QuakeC to black it out or `lightstyle(40, "m")` to restore normal
brightness. A sequence such as `lightstyle(40, "mmama")` animates it.
All sectors using the same index change together. A spawn function is
optional. Leave the brush model invisible and nonsolid if supplying one.

### Geometry and limits

Sloped and disjoint brushes work through the BSP's solid leaves. Boundaries
include a 1/32 unit tolerance for coplanar walls. The shader tests pieces
in priority order, so use a few large volumes where possible. The renderer
accepts up to 1,024 entities and limits BSP traversal to 128 levels and
65,536 node visits. Each solid path uses three vectors plus one per plane
from a 65,536-vector budget. Exceeding the traversal or vector budget
disables sectors for that map with a warning. Use `gpu_info` to check the
entity count, vector usage and mode.

## Try the demo

From the repository root, supply an ericw-tools qbsp executable and a
Quake directory containing `id1/pak0.pak`. The generator links the local
pack into a separate test directory and builds only the BSP.

```sh
python3 tools/gpu_sectors.py --qbsp /path/to/qbsp --quake-data /path/to/Quake
./build/fteqw -nohome -basedir build/sectors -quake +r_sectorlighting 1 +map sectors
```

Walk from the dim room past the red armor alcove, through the flickering
corridor and into the bright room. For the scripted regression run, use
the default field of view and a 4:3 window.

```sh
./build/fteqw -nohome -basedir build/sectors -quake -window -width 800 -height 600 +exec gpu-sectors.cfg
python3 tools/gpu_sectors.py --check
```

The Pillow check samples the two rooms, priority tint, armor, mode changes
and video restart. The script finishes on the stock start map, where
`gpu_info` should report zero lighting sectors.
