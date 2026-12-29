#!/usr/bin/env python3
"""Stage a Linux game in a fresh directory, retaining relative project paths."""
import argparse
import json
from pathlib import Path
import shutil
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[1]


def child(root, value):
    path = Path(value)
    if not value or path.is_absolute() or '..' in path.parts or not path.parts:
        raise ValueError(f'Expected a relative path inside {root}, got {value!r}')
    resolved = (root / path).resolve(strict=True)
    if not resolved.is_relative_to(root) or resolved == root:
        raise ValueError(f'Path outside {root}: {value!r}')
    return resolved


def export(project, destination, player):
    project = project.resolve(strict=True)
    metadata = json.loads(project.read_text())
    if metadata.get('format') != 'vaelith.project' or metadata.get('version') != 1:
        raise ValueError('Expected a Vaelith v1 project')
    assets = child(project.parent, metadata['assets'])
    start = child(assets, metadata['defaultScene'])
    scene = json.loads(start.read_text())
    if scene.get('format') != 'vaelith.scene' or scene.get('version') != 1:
        raise ValueError('Invalid default scene')
    destination = destination.absolute()
    if destination.exists() or destination.is_symlink():
        raise FileExistsError(f'Choose a new output directory. {destination} already exists.')
    if destination.resolve().is_relative_to(assets):
        raise ValueError('Export outside the project asset tree')
    for item in assets.rglob('*'):
        if item.is_symlink() or not (item.is_file() or item.is_dir()):
            raise ValueError(f'Only ordinary files and directories can be exported: {item}')

    destination.parent.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(dir=destination.parent) as tmp:
        stage = Path(tmp) / 'game'
        stage.mkdir()
        shutil.copy2(player, stage / 'play')
        shutil.copytree(assets, stage / 'assets', ignore=shutil.ignore_patterns('compile_commands.json'))
        if any(assets.rglob('*.cpp')):
            subprocess.run([player.resolve(), '--project', project, '--build-scripts',
                            stage / '.vaelith-native'], check=True)
        metadata['assets'] = 'assets'
        (stage / 'game.vaelith').write_text(json.dumps(metadata, indent=2)+'\n')
        for folder in ['shaders', 'fonts']:
            shutil.copytree(ROOT / folder, stage / folder)
        shutil.copytree(ROOT / 'third_party/licenses', stage / 'licenses')
        shutil.copy2(ROOT / 'third_party/glad/LICENSE', stage / 'licenses/glad.txt')
        (stage / 'docs').mkdir()
        shutil.copy2(ROOT / 'docs/vaelith.png', stage / 'docs/vaelith.png')
        shutil.copy2(ROOT / 'docs/architecture/Dependencies.md', stage / 'DEPENDENCIES.md')
        (stage / 'README.txt').write_text(
            f"{metadata['name']}\n\nRun ./play on Linux with OpenGL 4.6.\n"
            "Escape pauses or resumes. F5 restarts the default scene.\n"
            "System libraries must be installed. See DEPENDENCIES.md.\n"
            "Only open projects and scripts you trust.\n")
        stage.rename(destination)
    return destination / 'play'


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('project', type=Path, help='path to the .vaelith file')
    parser.add_argument('destination', type=Path, nargs='?', help='fresh output directory, default dist/PROJECT')
    parser.add_argument('--player', type=Path, default=ROOT/'build-release/vaelith_runtime')
    args = parser.parse_args()
    try:
        path = export(args.project, args.destination or ROOT/'dist'/args.project.stem, args.player)
        print(f'Launch {path}')
    except (OSError, KeyError, ValueError, TypeError, subprocess.CalledProcessError) as error:
        parser.exit(1, f'Export failed. {error}\n')
