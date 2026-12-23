#!/usr/bin/env python3
"""Build the no-light-bake sector lighting demo with ericw-tools qbsp."""
import argparse
from pathlib import Path
import subprocess

from kvx_preview import brush, grid_wad


def room():
    walls = [
        ((-400, -208, -16), (400, 208, 0)),
        ((-400, -208, 160), (400, 208, 176)),
        ((-400, -208, 0), (-384, 208, 160)),
        ((384, -208, 0), (400, 208, 160)),
        ((-384, -208, 0), (384, -192, 160)),
        ((-384, 192, 0), (384, 208, 160)),
        ((-80, -192, 0), (80, -80, 160)),
        ((-80, 80, 0), (80, 192, 160)),
    ]
    data = ('{\n"classname" "worldspawn"\n"wad" "kvx_grid.wad"\n'
            + ''.join(brush(*box) for box in walls)
            + '}\n{\n"classname" "info_player_start"\n"origin" "-320 0 32"\n}\n')
    data += '{\n"classname" "item_armor1"\n"origin" "-152 104 32"\n}\n'
    for lo, hi, light, color, style, priority in [
        ((-384, -192, 0), (-80, 192, 160), 80, '255 255 255', 0, 0),
        ((80, -192, 0), (384, 192, 160), 240, '255 255 255', 0, 0),
        ((-80, -80, 0), (80, 80, 160), 170, '255 255 255', 10, 0),
        ((-220, 64, 0), (-80, 192, 160), 255, '255 45 20', 0, 1),
    ]:
        data += ('{\n"classname" "light_sector"\n'
                 f'"light" "{light}"\n"_color" "{color}"\n'
                 f'"style" "{style}"\n"priority" "{priority}"\n'
                 + brush(lo, hi) + '}\n')
    return data


def check(out):
    from PIL import Image, ImageStat

    def sample(mode, box):
        with Image.open(out / 'fte' / f'sector-{mode}.png') as shot:
            image = shot.convert('RGB').resize((400, 300))
            return ImageStat.Stat(image.crop(box)).mean

    red = (45, 65, 105, 145)
    dim = (285, 65, 345, 145)
    bright = (175, 123, 225, 142)
    armor = (60, 170, 88, 185)
    for mode in ('on', 'mixed', 'restart', 'doom'):
        r, g, b = sample(mode, red)
        if r < 2 * max(g, b) or r < 10:
            raise ValueError(f'{mode}: missing priority tint')
        if sample(mode, bright)[0] < 1.5 * sample(mode, dim)[0]:
            raise ValueError(f'{mode}: missing brightness difference')
    r, g, b = sample('off', red)
    if max(r, g, b) - min(r, g, b) > 3 or r < 2 * sample('on', dim)[0]:
        raise ValueError('Mode zero failed to restore the unlit grid')
    if sample('doom', bright)[0] >= 0.8 * sample('on', bright)[0]:
        raise ValueError('Missing distance darkening')
    r, g, b = sample('on', armor)
    if r < 2 * max(g, b) or r < 10:
        raise ValueError('Missing armor tint')
    print('Sector lighting capture checks passed')


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--qbsp', type=Path)
    parser.add_argument('--quake-data', type=Path)
    parser.add_argument('--out', type=Path, default=Path('build/sectors'))
    parser.add_argument('--check', action='store_true', help='Check captured images with Pillow')
    args = parser.parse_args()
    if args.check:
        return check(args.out)
    if not args.qbsp or not args.quake_data:
        parser.error('Preparing the map needs --qbsp and --quake-data')
    game = args.out.resolve() / 'id1'
    pak = (args.quake_data / 'id1/pak0.pak').resolve(strict=True)
    maps = game / 'maps'
    maps.mkdir(parents=True, exist_ok=True)
    if not (game / 'pak0.pak').exists():
        (game / 'pak0.pak').symlink_to(pak)
    config = Path(__file__).parent / 'tests/gpu_sectors.cfg'
    (game / 'gpu-sectors.cfg').write_text(config.read_text())
    (maps / 'kvx_grid.wad').write_bytes(grid_wad())
    (maps / 'sectors.map').write_text(room())
    subprocess.run([args.qbsp.resolve(), 'sectors.map'], cwd=maps, check=True)


if __name__ == '__main__':
    main()
