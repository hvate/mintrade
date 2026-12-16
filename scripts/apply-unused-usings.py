#!/usr/bin/env python3
"""Find and optionally remove unused `using` / `using namespace` lines.

Default mode (fast, conservative):
  - For `using ns::name;` — remove only if the short name does not appear
    elsewhere in the file as an identifier token.
  - Skips `using namespace` (needs compile verification; see --namespaces).
  - Skips `using T = U;` aliases unless --aliases.

Optional compile verification (--compile-db + --build-dir):
  - Re-check each candidate by removing the line and running -fsyntax-only.
  - With --namespaces, also trial-remove `using namespace ...;` the same way.

Skips vendor SDK paths via cpp_format_common.should_skip.
Prefers .cpp; headers only with --headers.
"""

from __future__ import print_function

import argparse
import json
import os
import re
import subprocess
import sys
import tempfile
from pathlib import Path

SCRIPT_DIR = Path(__file__).resolve().parent
sys.path.insert(0, str(SCRIPT_DIR))
from cpp_format_common import should_skip  # noqa: E402

# `using ns::name;` or `using namespace ns::name;`
USING_RE = re.compile(
    r"^(\s*)using\s+(namespace\s+)?([A-Za-z_][\w:]*)\s*;\s*(?://.*)?$"
)
USING_ALIAS_RE = re.compile(
    r"^(\s*)using\s+([A-Za-z_][\w:]*)\s*=\s*.+;\s*(?://.*)?$"
)

# Identifier token (not preceded/followed by word char or `:`)
# Avoid matching inside `ploutus::msg_t` as `msg_t` when checking short name —
# we WANT to match bare `msg_t` and also `msg_t::FOO`, but not `other_msg_t`.
IDENT_PAT = r"(?<![A-Za-z0-9_]){name}(?![A-Za-z0-9_])"


def load_compile_db(path):
    with open(path) as f:
        return json.load(f)


def find_entry(db, filepath):
    target = os.path.abspath(filepath)
    for entry in db:
        if os.path.abspath(entry["file"]) == target:
            return entry
    return None


def short_name(qualified):
    return qualified.rsplit("::", 1)[-1]


def get_using_lines(source, include_aliases=False, include_namespaces=False):
    """Return list of (line_idx, kind, qualified_or_ns, short, line_text)."""
    out = []
    for i, line in enumerate(source.splitlines()):
        m = USING_RE.match(line)
        if m:
            is_ns = bool(m.group(2))
            if is_ns and not include_namespaces:
                continue
            qual = m.group(3)
            kind = "namespace" if is_ns else "decl"
            out.append((i, kind, qual, short_name(qual), line))
            continue
        if include_aliases:
            m = USING_ALIAS_RE.match(line)
            if m:
                name = m.group(2)
                out.append((i, "alias", name, name, line))
    return out


def name_used_elsewhere(source_lines, line_idx, name):
    """True if `name` appears as an identifier outside the using line."""
    pat = re.compile(IDENT_PAT.format(name=re.escape(name)))
    for i, line in enumerate(source_lines):
        if i == line_idx:
            continue
        # Strip line comments to reduce false "used" from docs, but keep
        # strings — false keep is safer than false remove.
        code = line.split("//", 1)[0]
        if pat.search(code):
            return True
    return False


def static_candidates(source, include_aliases=False):
    """Unused using-declarations / aliases by token search (not namespaces)."""
    lines = source.splitlines()
    rem = []
    for line_idx, kind, qual, short, line_text in get_using_lines(
        source, include_aliases=include_aliases, include_namespaces=False
    ):
        if not name_used_elsewhere(lines, line_idx, short):
            rem.append((line_idx, kind, qual, short, line_text.rstrip()))
    return rem


def try_compile(entry, source_text, build_dir):
    suffix = Path(entry["file"]).suffix or ".cpp"
    with tempfile.NamedTemporaryFile(
        mode="w", suffix=suffix, delete=False, dir=build_dir
    ) as tmp:
        tmp.write(source_text)
        tmp_path = tmp.name

    cmd = entry["command"].replace(entry["file"], tmp_path)
    cmd = re.sub(r"-o\s+\S+\s+-c", "-fsyntax-only", cmd)
    if "-fsyntax-only" not in cmd:
        cmd = cmd.replace(" -c ", " -fsyntax-only ")
    # Quoted includes resolve relative to the source file; temp files live in
    # build_dir, so re-add the original source directory.
    src_dir = str(Path(entry["file"]).resolve().parent)
    cmd = cmd.replace(tmp_path, f"-I{src_dir} {tmp_path}", 1)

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


def compile_filter(entry, source, candidates, build_dir):
    """Keep only candidates that still compile when removed."""
    lines = source.splitlines(keepends=True)
    kept = []
    for item in candidates:
        line_idx = item[0]
        trial = lines[:line_idx] + lines[line_idx + 1 :]
        if try_compile(entry, "".join(trial), build_dir):
            kept.append(item)
    return kept


def namespace_candidates_via_compile(entry, source, build_dir):
    """Trial-remove each `using namespace` line."""
    lines = source.splitlines(keepends=True)
    rem = []
    for line_idx, kind, qual, short, line_text in get_using_lines(
        source, include_aliases=False, include_namespaces=True
    ):
        if kind != "namespace":
            continue
        trial = lines[:line_idx] + lines[line_idx + 1 :]
        if try_compile(entry, "".join(trial), build_dir):
            rem.append((line_idx, kind, qual, short, line_text.rstrip()))
    return rem


def apply_removals(filepath, removable_idxs):
    with open(filepath) as f:
        lines = f.readlines()

    idx_set = set(removable_idxs)
    new_lines = [ln for i, ln in enumerate(lines) if i not in idx_set]

    # Avoid growing blank runs after deletions (keep at most one blank between
    # non-blank lines for consecutive using-block cleanup).
    collapsed = []
    prev_blank = False
    for ln in new_lines:
        is_blank = ln.strip() == ""
        if is_blank and prev_blank:
            continue
        collapsed.append(ln)
        prev_blank = is_blank

    if collapsed != lines:
        with open(filepath, "w") as f:
            f.writelines(collapsed)
        return True
    return False


def collect_files(roots, include_headers):
    exts = {".cpp"}
    if include_headers:
        exts |= {".h", ".hpp"}
    out = []
    for root in roots:
        root = Path(root)
        if root.is_file():
            if root.suffix in exts and not should_skip(root):
                out.append(root.resolve())
            continue
        if not root.is_dir():
            continue
        for path in sorted(root.rglob("*")):
            if path.suffix not in exts:
                continue
            if should_skip(path):
                continue
            out.append(path.resolve())
    seen = set()
    uniq = []
    for p in out:
        if p not in seen:
            seen.add(p)
            uniq.append(p)
    return uniq


def scan_file(
    filepath,
    db=None,
    build_dir=None,
    include_aliases=False,
    include_namespaces=False,
    verify_compile=False,
):
    with open(filepath) as f:
        source = f.read()

    rem = static_candidates(source, include_aliases=include_aliases)
    entry = find_entry(db, filepath) if db is not None else None

    if verify_compile and rem:
        if entry and build_dir:
            if not try_compile(entry, source, build_dir):
                return None, "baseline compile failed"
            rem = compile_filter(entry, source, rem, build_dir)
        # else: keep static candidates without compile confirm

    if include_namespaces:
        ns_lines = [
            x
            for x in get_using_lines(
                source, include_aliases=False, include_namespaces=True
            )
            if x[1] == "namespace"
        ]
        if ns_lines:
            if not entry or not build_dir:
                # Cannot verify namespaces without a compile entry; keep them.
                return rem, None
            if not try_compile(entry, source, build_dir):
                return None, "baseline compile failed"
            rem = list(rem) + namespace_candidates_via_compile(
                entry, source, build_dir
            )
            rem.sort(key=lambda x: x[0])

    return rem, None


def _scan_one(args_tuple):
    """Worker entry for parallel namespace/verify scans."""
    (
        filepath,
        compile_db,
        build_dir,
        include_aliases,
        include_namespaces,
        verify_compile,
    ) = args_tuple
    db = load_compile_db(compile_db) if compile_db else None
    rem, err = scan_file(
        filepath,
        db=db,
        build_dir=build_dir,
        include_aliases=include_aliases,
        include_namespaces=include_namespaces,
        verify_compile=verify_compile,
    )
    return filepath, rem, err


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument(
        "paths",
        nargs="+",
        help="files or directories (typically src/ tests/)",
    )
    p.add_argument("--apply", action="store_true", help="write removals")
    p.add_argument(
        "--headers",
        action="store_true",
        help="also scan .h/.hpp (default: .cpp only)",
    )
    p.add_argument(
        "--aliases",
        action="store_true",
        help="also consider `using T = U;` (default: skip)",
    )
    p.add_argument(
        "--namespaces",
        action="store_true",
        help="also trial-remove `using namespace` (requires compile db)",
    )
    p.add_argument("--compile-db", help="compile_commands.json for verify")
    p.add_argument("--build-dir", help="writable dir for temp sources")
    p.add_argument(
        "--verify",
        action="store_true",
        help="compile-verify each static candidate before reporting/applying",
    )
    p.add_argument(
        "-j",
        "--jobs",
        type=int,
        default=1,
        help="parallel workers for compile-backed scans (default: 1)",
    )
    args = p.parse_args()

    if args.namespaces and (not args.compile_db or not args.build_dir):
        print("--namespaces requires --compile-db and --build-dir", file=sys.stderr)
        return 2

    if args.verify and (not args.compile_db or not args.build_dir):
        print("--verify requires --compile-db and --build-dir", file=sys.stderr)
        return 2

    db = load_compile_db(args.compile_db) if args.compile_db else None
    files = collect_files(args.paths, args.headers)
    verify_compile = args.verify or args.namespaces

    results = {}
    modified = []
    skipped = []

    use_pool = verify_compile and args.jobs > 1
    if use_pool:
        from concurrent.futures import ProcessPoolExecutor, as_completed

        work = [
            (
                str(fp),
                args.compile_db,
                args.build_dir,
                args.aliases,
                args.namespaces,
                verify_compile,
            )
            for fp in files
        ]
        done = 0
        with ProcessPoolExecutor(max_workers=args.jobs) as ex:
            futs = {ex.submit(_scan_one, w): w[0] for w in work}
            for fut in as_completed(futs):
                done += 1
                fp, rem, err = fut.result()
                if done % 10 == 0 or rem or err:
                    print(
                        f"[{done}/{len(files)}] {fp}"
                        + (f" skip:{err}" if err else "")
                        + (f" unused:{len(rem)}" if rem else ""),
                        flush=True,
                    )
                if err:
                    skipped.append((fp, err))
                    continue
                if rem:
                    results[fp] = rem
    else:
        for i, fp in enumerate(files):
            rem, err = scan_file(
                str(fp),
                db=db,
                build_dir=args.build_dir,
                include_aliases=args.aliases,
                include_namespaces=args.namespaces,
                verify_compile=verify_compile,
            )
            if err:
                skipped.append((str(fp), err))
                continue
            if rem:
                results[str(fp)] = rem
                print(f"{fp}: {len(rem)} unused", flush=True)

    if args.apply:
        for fp, rem in sorted(results.items()):
            idxs = [r[0] for r in rem]
            if apply_removals(fp, idxs):
                modified.append(fp)

    print("\n=== RESULTS ===")
    total_lines = 0
    for fp, items in sorted(results.items()):
        print(f"\n{fp}:")
        for line_idx, kind, qual, short, text in items:
            total_lines += 1
            print(f"  L{line_idx + 1} [{kind}] {text}")

    print(
        f"\n=== SUMMARY: {len(results)} files, {total_lines} unused using lines "
        f"(scanned {len(files)}) ==="
    )
    if skipped:
        print(f"skipped {len(skipped)} files")
        for fp, err in skipped[:20]:
            print(f"  {fp}: {err}")

    if args.apply:
        print(f"\n=== MODIFIED {len(modified)} files ===")
        for fp in modified:
            print(fp)

    return 0


if __name__ == "__main__":
    sys.exit(main())
