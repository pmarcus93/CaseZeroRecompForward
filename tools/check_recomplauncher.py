#!/usr/bin/env python3
"""Check recomplauncher.json against the code and the packagers it describes.

WHY IT EXISTS. RecompLauncher (docs/recomplauncher.md) reads this file from our releases, and
nothing in the build does. A renamed setting, flag or archive would leave it wrong with every
other check passing: a settings row that changes nothing, or a Play button that does not start.

Checks, all offline:
  * every settings key it writes is one runtime/host/settings.cpp reads, and every default
    is among the row's choices;
  * every flag it passes is one the runtime parses;
  * the program names are the ones the packagers produce;
  * the title ID is the one the installer accepts.

With --schema FILE it also validates against RecompLauncher's own schema, which needs the
`jsonschema` package. Download the file first (it is theirs, so there is no copy here):
  curl -sLo schema.json https://recomplauncher.com/schema/recomplauncher.json

Usage:  tools/check_recomplauncher.py [--schema FILE]        exit 1 = a check failed
"""
import argparse
import json
import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent


def read(path):
    return (ROOT / path).read_text(encoding="utf-8")


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("--schema", type=Path)
    args = ap.parse_args()

    bad = []
    manifest = json.loads(read("recomplauncher.json"))

    known = set(re.findall(r'!strcmp\(key, "(\w+)"\)', read("runtime/host/settings.cpp")))
    if len(known) < 10:   # the emitter changed: finding nothing must not pass
        bad.append(f"only {len(known)} settings keys found in settings.cpp; fix this script")
    for row in manifest["settings"]:
        written = [c["set"] for c in row.get("choices", [])]
        keys = {k for s in written for k in s} | set(row["defaults"])
        if "slider" in row:
            keys.add(row["slider"]["key"])
        for key in sorted(keys - known):
            bad.append(f"setting '{row['id']}' writes '{key}', which settings.cpp does not read")
        if written and row["defaults"] not in written:
            bad.append(f"setting '{row['id']}': its default is not one of its choices")

    code = read("runtime/main.cpp") + read("runtime/host/prepare.cpp")
    for part in ("start", "prepare"):
        for arg in manifest[part]["args"]:
            flag = re.match(r"--[\w-]+=?", arg).group(0)
            if f'"{flag}"' not in code:
                bad.append(f"{part} passes {flag}, which the runtime does not parse")

    made = {
        "cz_runtime.exe": ("tools/release_package_windows.ps1", "cz_runtime.exe"),
        "cz_runtime": ("tools/release_package_linux.sh", "$STAGE/cz_runtime"),
        "CaseZeroRecompForward.app": ("tools/release_package_macos.sh", "$NAME.app"),
        "CaseZeroRecompForward-linux-x86_64.AppImage":
            ("tools/release_package_appimage.sh", "$NAME-linux-x86_64.AppImage"),
    }
    for part in ("start", "prepare"):
        if set(manifest[part]["program"]) != set(made):
            bad.append(f"{part}.program does not list exactly {sorted(made)}")
    for name, (script, text) in made.items():
        if text not in read(script):
            bad.append(f"{script} no longer makes {name}")

    title = manifest["inputs"][0]["check"]["ids"][0]
    if f"kTitleId = 0x{title};" not in read("runtime/host/package_install.cpp"):
        bad.append(f"title ID {title} is not the installer's")

    if args.schema:
        import jsonschema
        schema = json.loads(args.schema.read_text(encoding="utf-8"))
        for e in jsonschema.Draft7Validator(schema).iter_errors(manifest):
            bad.append(f"schema: {'/'.join(map(str, e.path))}: {e.message[:200]}")

    for b in bad:
        print("NO  ", b)
    print("recomplauncher.json:", f"{len(bad)} problem(s)" if bad else
          "ok" + (" (schema included)" if args.schema else ""))
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
