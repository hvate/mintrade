#!/usr/bin/env python3
"""Test-remove each #include and compile to find unused headers."""

import json
import os
import re
import subprocess
import sys
import tempfile
from pathlib import Path

INCLUDE_RE = re.compile(r'^\s*#\s*include\s+[<"]([^>"]+)[>"]')


def load_compile_db(path):
    with open(path) as f:
        return json.load(f)


def find_entry(db, filepath):
    target = os.path.abspath(filepath)
    for entry in db:
        if os.path.abspath(entry["file"]) == target:
            return entry
    return None


def get_includes(source):
    includes = []
    for i, line in enumerate(source.splitlines()):
        m = INCLUDE_RE.match(line)
        if m:
            includes.append((i, line, m.group(1)))
    return includes


def try_compile(entry, source_text, build_dir):
    with tempfile.NamedTemporaryFile(
        mode="w", suffix=".cpp", delete=False, dir=build_dir
    ) as tmp:
        tmp.write(source_text)
        tmp_path = tmp.name

    cmd = entry["command"].replace(entry["file"], tmp_path)
    # syntax-only check (much faster than full compile)
    cmd = re.sub(r"-o\s+\S+\s+-c", "-fsyntax-only", cmd)
    if "-fsyntax-only" not in cmd:
        cmd = cmd.replace(" -c ", " -fsyntax-only ")

    try:
        r = subprocess.run(
            cmd,
            shell=True,
            stdout=subprocess.PIPE,
            stderr=subprocess.PIPE,
            universal_newlines=True,
            cwd=entry["directory"],
            timeout=120,
        )
        return r.returncode == 0
    except subprocess.TimeoutExpired:
        return False
    finally:
        try:
            os.unlink(tmp_path)
        except OSError:
            pass


def check_file(db, filepath, build_dir):
    entry = find_entry(db, filepath)
    if not entry:
        return None, f"no compile entry for {filepath}"

    with open(filepath) as f:
        original = f.read()

    lines = original.splitlines(keepends=True)
    removable = []

    for line_idx, line_text, inc_path in get_includes(original):
        trial = lines[:line_idx] + lines[line_idx + 1 :]
        trial_text = "".join(trial)
        if try_compile(entry, trial_text, build_dir):
            removable.append((line_idx + 1, inc_path, line_text.rstrip()))

    return removable, None


def main():
    if len(sys.argv) < 4:
        print("usage: check-unused-includes.py <compile_commands.json> <build_dir> <file>...")
        sys.exit(1)

    db_path = sys.argv[1]
    build_dir = sys.argv[2]
    files = sys.argv[3:]
    db = load_compile_db(db_path)

    for fp in files:
        removable, err = check_file(db, fp, build_dir)
        if err:
            print(f"SKIP {fp}: {err}")
            continue
        if removable:
            print(f"\n{fp}:", flush=True)
            for lineno, inc, _ in removable:
                print(f"  L{lineno}: {inc}", flush=True)
        else:
            print(f"\n{fp}: (none)", flush=True)


if __name__ == "__main__":
    main()
