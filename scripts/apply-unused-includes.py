#!/usr/bin/env python3
"""Batch scan directories for unused includes and optionally apply removals."""

import json
import os
import re
import subprocess
import sys
import tempfile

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


def scan_file(db, filepath, build_dir):
    entry = find_entry(db, filepath)
    if not entry:
        return None

    with open(filepath) as f:
        original = f.read()

    lines = original.splitlines(keepends=True)
    removable_idxs = set()

    for line_idx, line_text, inc_path in get_includes(original):
        trial = lines[:line_idx] + lines[line_idx + 1 :]
        if try_compile(entry, "".join(trial), build_dir):
            removable_idxs.add(line_idx)

    return removable_idxs


def apply_removals(filepath, removable_idxs):
    with open(filepath) as f:
        lines = f.readlines()

    new_lines = [ln for i, ln in enumerate(lines) if i not in removable_idxs]
    if new_lines != lines:
        with open(filepath, "w") as f:
            f.writelines(new_lines)
        return True
    return False


def _skip_path(filepath):
    parts = filepath.replace("\\", "/").split("/")
    if "thirdparty" in parts:
        return True
    if "adapters" in parts and any(p.startswith("v") and len(p) > 1 and p[1:2].isdigit() for p in parts):
        return True
    return False


def collect_files(roots, exts=(".cpp", ".h")):
    out = []
    for root in roots:
        for dirpath, dirnames, filenames in os.walk(root):
            parts = dirpath.replace("\\", "/").split("/")
            if "thirdparty" in parts:
                continue
            if any(p.startswith("v") and p[1:2].isdigit() for p in parts):
                if "adapters" in parts:
                    continue
            for fn in sorted(filenames):
                if fn.endswith(exts):
                    out.append(os.path.join(dirpath, fn))
    return out


def main():
    import argparse

    p = argparse.ArgumentParser()
    p.add_argument("compile_db")
    p.add_argument("build_dir")
    p.add_argument("--apply", action="store_true")
    p.add_argument("paths", nargs="+")
    args = p.parse_args()

    db = load_compile_db(args.compile_db)
    files = []
    for path in args.paths:
        if os.path.isfile(path):
            files.append(os.path.abspath(path))
        elif os.path.isdir(path):
            files.extend(collect_files([path]))

    results = {}
    modified = []
    for i, fp in enumerate(files):
        if _skip_path(fp):
            continue
        entry = find_entry(db, fp)
        if not entry:
            continue
        print(f"[{i+1}/{len(files)}] scanning {fp}...", flush=True)
        removable = scan_file(db, fp, args.build_dir)
        if removable is None:
            continue
        if removable:
            results[fp] = sorted(removable)
            if args.apply:
                if apply_removals(fp, removable):
                    modified.append(fp)

    print("\n=== RESULTS ===")
    for fp, idxs in sorted(results.items()):
        with open(fp) as f:
            lines = f.readlines()
        print(f"\n{fp}:")
        for idx in idxs:
            print(f"  L{idx+1}: {lines[idx].rstrip()}")

    if args.apply:
        print(f"\n=== MODIFIED {len(modified)} files ===")
        for fp in modified:
            print(fp)


if __name__ == "__main__":
    main()
