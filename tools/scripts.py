#!/usr/bin/env python3
"""Inspect ScriptText or CppText exports in the supplied SA2 UE3 packages."""

import argparse
import hashlib
from pathlib import Path
import re
import struct
import sys

if __package__:
    from .level import Package
else:
    from level import Package


DEFAULT_PACKAGE = Path(__file__).resolve().parents[1] / 'work/SuddenAttack2/SA2Game/Script/SA2Game.u'


def iter_texts(package, classes=(), *, cpp=False):
    """Yield export number, declaring class and text for uncooked 870/109 packages."""
    name = 'CppText' if cpp else 'ScriptText'
    selected = {c.casefold() for c in classes}
    for index, obj in package.exports.items():
        if obj.kind != 'TextBuffer' or obj.name != name:
            continue
        owner = package.exports[obj.outer].name
        if selected and owner.casefold() not in selected:
            continue
        # FTextBuffer contains a net index, an empty tagged property list,
        # two editor positions, and an ANSI or UTF-16LE FString.
        if obj.size < 24 or package.name(obj.offset + 4) != 'None':
            raise ValueError(f'Unsupported TextBuffer header in export {index}')
        text, end = package.string(obj.offset + 20)
        if end != obj.offset + obj.size:
            raise ValueError(f'TextBuffer length mismatch in export {index}')
        yield index, owner, text


def game_modes(manifest):
    """Resolve GameInfo descendants from the indentation depth column."""
    base = None
    for number, line in enumerate(manifest.read_text(encoding='ascii').splitlines(), 1):
        fields = line.split()
        if len(fields) < 3:
            continue
        depth = int(fields[0])
        if base is None:
            if fields[1:3] == ['GameInfo', 'Engine']:
                base = depth
        elif depth <= base:
            return
        else:
            yield number, depth - base, f'{fields[2]}.{fields[1]}'
    if base is None:
        raise ValueError(f'No Engine.GameInfo in {manifest}')


def line_range(value):
    match = re.fullmatch(r'([1-9][0-9]*):([1-9][0-9]*)', value)
    if not match or int(match[1]) > int(match[2]):
        raise argparse.ArgumentTypeError('expected positive, inclusive FIRST:LAST')
    return int(match[1]), int(match[2])


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('package', nargs='?', type=Path, default=DEFAULT_PACKAGE,
                        help='path to an uncooked .u package, defaults to SA2Game.u')
    parser.add_argument('--modes', action='store_true',
                        help='only read the sibling Manifest.txt and list game classes')
    parser.add_argument('--cpp', action='store_true', help='inspect CppText instead of ScriptText')
    parser.add_argument('--class', dest='classes', action='append', default=[],
                        help='filter by exact class name, repeatable')
    parser.add_argument('--lines', type=line_range, metavar='FIRST:LAST',
                        help='show lines in this inclusive range, starting at 1')
    parser.add_argument('--find', help='show lines matching a case-insensitive regular expression')
    args = parser.parse_args()
    if args.modes:
        if args.cpp or args.classes or args.lines or args.find is not None:
            parser.error('--modes reads the manifest separately from the text filters')
        for number, depth, mode in game_modes(args.package.with_name('Manifest.txt')):
            print(f'{number:4} {"  " * (depth - 1)}{mode}')
        return 0
    try:
        pattern = re.compile(args.find, re.IGNORECASE) if args.find is not None else None
    except re.error as exc:
        parser.error(str(exc))
    package = Package(args.package)
    print(f'{args.package.name} SHA256 {hashlib.sha256(package.data).hexdigest()}', file=sys.stderr)
    hits = 0
    for index, owner, text in iter_texts(package, args.classes, cpp=args.cpp):
        obj = package.exports[index]
        lines = text.splitlines()
        if not (args.lines or pattern):
            print(f'{owner}\t#{index}\t{obj.offset:#x}\t{obj.size} bytes\t{len(lines)} lines')
            hits += 1
            continue
        first, last = args.lines or (1, len(lines))
        for number in range(first, min(last, len(lines)) + 1):
            line = lines[number - 1]
            if pattern is None or pattern.search(line):
                print(f'{owner}:{number}: {line}')
                hits += 1
    if not hits:
        print('No matching exports or lines.', file=sys.stderr)
        return 1
    return 0


if __name__ == '__main__':
    try:
        sys.exit(main())
    except BrokenPipeError:
        sys.exit(0)
    except (OSError, ValueError, KeyError, struct.error) as exc:
        sys.exit(f'Unable to inspect package or manifest ({exc})')
