#!/usr/bin/env python3
"""Install Vaelith's launcher and project file association for the current Linux user."""
import argparse
import os
from pathlib import Path
import shutil
import subprocess

root = Path(__file__).resolve().parents[1]
parser = argparse.ArgumentParser()
parser.add_argument('--editor', type=Path, default=root / 'build-release/vaelith_editor')
parser.add_argument('--clangd', type=Path, help='optional directory containing clangd')
args = parser.parse_args()
editor = args.editor.resolve(strict=True)
data = Path(os.environ.get('XDG_DATA_HOME', Path.home() / '.local/share'))
icon = data / 'icons/hicolor/scalable/apps/vaelith.svg'
entry = data / 'applications/vaelith.desktop'
mime = data / 'mime/packages/vaelith.xml'
for path in [icon, entry, mime]:
    path.parent.mkdir(parents=True, exist_ok=True)

def quote(path):
    value = str(path).replace('%', '%%')
    for char in ('\\', '"', '$', '`'):
        value = value.replace(char, '\\' + char)
    return '"' + value.replace('\\', '\\\\') + '"'

command = quote(editor)
if args.clangd:
    command = 'env ' + quote('PATH=' + str(args.clangd.resolve(strict=True)) + ':/usr/local/bin:/usr/bin') + ' ' + command
shutil.copyfile(root / 'docs/vaelith.svg', icon)
entry.write_text(f"""[Desktop Entry]
Type=Application
Name=Vaelith Editor
Comment=Create and edit Vaelith games
Exec={command} %f
Icon=vaelith
Terminal=false
Categories=Development;IDE;
MimeType=application/x-vaelith-project;
""")
mime.write_text("""<?xml version="1.0" encoding="UTF-8"?>
<mime-info xmlns="http://www.freedesktop.org/standards/shared-mime-info">
  <mime-type type="application/x-vaelith-project">
    <comment>Vaelith project</comment>
    <glob pattern="*.vaelith"/>
  </mime-type>
</mime-info>
""")
for program, directory in [('update-mime-database', 'mime'), ('update-desktop-database', 'applications')]:
    if shutil.which(program):
        subprocess.run([program, data / directory], check=True)
print(entry)
