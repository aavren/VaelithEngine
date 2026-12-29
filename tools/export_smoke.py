#!/usr/bin/env python3
"""Export a project with the current runtime and smoke-test the packaged player."""
import os
from pathlib import Path
import subprocess
import sys
import tempfile

ROOT = Path(__file__).resolve().parents[1]


def main():
    if len(sys.argv) != 2:
        print("Usage: export_smoke.py <vaelith_runtime>", file=sys.stderr)
        return 2
    player = Path(sys.argv[1]).resolve(strict=True)
    project = ROOT / "examples/GameplayDemo/GameplayDemo.vaelith"
    with tempfile.TemporaryDirectory(prefix="vaelith-export-smoke-") as tmp:
        destination = Path(tmp) / "game"
        export = subprocess.run(
            [sys.executable, str(ROOT / "tools/export.py"), str(project), str(destination),
             "--player", str(player)],
            capture_output=True, text=True, timeout=60)
        if export.returncode != 0:
            print(export.stdout + export.stderr, file=sys.stderr)
            print("Export smoke failed while staging the project.", file=sys.stderr)
            return 1
        environment = os.environ.copy()
        environment["ALSOFT_DRIVERS"] = "null"
        launch = subprocess.run(
            [str(destination / "play"), "--hidden", "--smoke", "--frames", "30"],
            cwd=destination, env=environment, capture_output=True, text=True, timeout=90)
        if launch.returncode != 0:
            print(launch.stdout + launch.stderr, file=sys.stderr)
            print("Export smoke failed while running the packaged player.", file=sys.stderr)
            return 1
        expected = destination / "assets" / "main.scene"
        if (not expected.is_file() or not (destination / "game.vaelith").is_file()
                or not (destination / ".vaelith-native" / "player.cpp.so").is_file()
                or "[error]" in launch.stderr):
            print("Export smoke: packaged assets are incomplete.", file=sys.stderr)
            return 1
        print("Export smoke passed: GameplayDemo exported and the packaged player ran 30 frames.")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
