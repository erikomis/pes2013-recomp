#!/usr/bin/env python3
"""Turn the face textures a texture dump caught into an HD texture pack.

    upscale_faces.py --dump DUMP_DIR --pack PACK_DIR --esrgan realesrgan-ncnn-vulkan[.exe]
                     [--model realesrgan-x4plus] [--detail 0.25] [--sizes 256x512:DXT1]

How it fits together:
- A run with PS3_MODS_DUMP=DUMP_DIR writes every colour texture the game loads
  as <key>.png, with DUMP_DIR/textures.txt (key, size, format, ...) and
  DUMP_DIR/textures-level0.txt (full key, level-0 key).
- A player's face is one 256x512 DXT1 atlas (face, ears, teeth). Each one the
  dump holds and the pack does not is enlarged 4x by Real-ESRGAN
  (realesrgan-ncnn-vulkan, https://github.com/xinntao/Real-ESRGAN, on the
  GPU), then mixed with a plain Lanczos enlargement of the original
  (--detail, 0..1): the network removes the DXT blocks and sharpens eyes,
  lips and brows but smooths skin, and the mix keeps some pores and stubble.
- The result is written as PACK_DIR/<level-0 key>_face.png. The engine looks
  a texture up by its full key and then by its level-0 key, so the level-0
  name covers the face whether or not its smaller levels were filled in when
  the game uploaded it.

Run it again after more matches: faces already in the pack are skipped.
Needs Pillow.
"""
import argparse
import os
import shutil
import subprocess
import sys
from pathlib import Path

from PIL import Image


def read_index(dump):
    """[(key, w, h, fmt)] from textures.txt, and {full key: level-0 key}."""
    entries = []
    for line in (dump / 'textures.txt').read_text(encoding='utf-8', errors='replace').splitlines():
        parts = line.split()
        if len(parts) < 3 or 'x' not in parts[1]:
            continue
        w, h = parts[1].split('x', 1)
        try:
            entries.append((parts[0].lower(), int(w), int(h), parts[2]))
        except ValueError:
            continue
    level0 = {}
    p = dump / 'textures-level0.txt'
    if p.exists():
        for line in p.read_text(encoding='utf-8', errors='replace').splitlines():
            parts = line.split()
            if len(parts) == 2:
                level0[parts[0].lower()] = parts[1].lower()
    return entries, level0


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('--dump', required=True, type=Path)
    ap.add_argument('--pack', required=True, type=Path)
    ap.add_argument('--esrgan', required=True, type=Path, help='realesrgan-ncnn-vulkan executable')
    ap.add_argument('--model', default='realesrgan-x4plus')
    ap.add_argument('--detail', type=float, default=0.25,
                    help='share of the plain enlargement mixed back in (0 = network only)')
    ap.add_argument('--sizes', default='256x512:DXT1',
                    help='comma-separated WxH:FORMAT of the textures to enlarge')
    args = ap.parse_args()

    wanted = set()
    for item in args.sizes.split(','):
        size, fmt = item.split(':')
        w, h = size.split('x')
        wanted.add((int(w), int(h), fmt.upper()))

    entries, level0 = read_index(args.dump)
    args.pack.mkdir(parents=True, exist_ok=True)
    have = {p.name[:16].lower() for p in args.pack.glob('*.png')}

    todo = {}
    for key, w, h, fmt in entries:
        if (w, h, fmt.upper()) not in wanted:
            continue
        name_key = level0.get(key, key)
        src = args.dump / f'{key}.png'
        if name_key in have or name_key in todo or not src.exists():
            continue
        todo[name_key] = src
    print(f'{len(todo)} new face texture(s); {len(have)} already in {args.pack}')
    if not todo:
        return 0

    work = args.pack.parent / (args.pack.name + '.work')
    inp, out = work / 'in', work / 'out'
    shutil.rmtree(work, ignore_errors=True)
    inp.mkdir(parents=True)
    out.mkdir()
    for name_key, src in todo.items():
        shutil.copyfile(src, inp / f'{name_key}.png')

    # The models sit next to the executable; run it from there.
    exe = args.esrgan.resolve()
    r = subprocess.run([str(exe), '-i', str(inp), '-o', str(out), '-n', args.model, '-f', 'png'],
                       cwd=str(exe.parent), stdout=subprocess.DEVNULL, stderr=subprocess.PIPE)
    if r.returncode != 0:
        sys.stderr.write(r.stderr.decode(errors='replace')[-2000:])
        return 1

    done = 0
    for name_key in todo:
        up_path = out / f'{name_key}.png'
        if not up_path.exists():
            print(f'  {name_key}: no output, skipped')
            continue
        orig = Image.open(inp / f'{name_key}.png').convert('RGBA')
        up = Image.open(up_path).convert('RGBA')
        if args.detail > 0:
            plain = orig.resize(up.size, Image.LANCZOS)
            up = Image.blend(up, plain, max(0.0, min(1.0, args.detail)))
        # Written under another name and renamed: a running game re-reads the
        # pack when it changes and must never find half a PNG.
        final = args.pack / f'{name_key}_face.png'
        tmp = final.with_name(final.name + '.tmp')
        up.save(tmp, format='PNG')
        os.replace(tmp, final)
        done += 1
    shutil.rmtree(work, ignore_errors=True)
    print(f'{done} written to {args.pack}')
    return 0


if __name__ == '__main__':
    sys.exit(main())
