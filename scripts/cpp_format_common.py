"""Shared paths and skip rules for C++ format/audit scripts."""

from __future__ import print_function

import re
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]

# 构建产物、依赖树
SKIP_DIR_NAMES = {"thirdparty", "node_modules", ".git", "build", "build-ut"}

# 第三方 /  vendored 单文件（Catch2 fake 等）
SKIP_FILES = {"fakeit.hpp"}

# 额外路径片段（vendor 示例源码等）
SKIP_PATH_FRAGMENTS = ("/sample.cpp",)


def is_vendor_sdk(path):
    """True for third-party / vendor SDK trees — never format or audit these."""
    s = str(path)
    if "/adapters/" in s and "/include/" in s:
        return True
    for part in path.parts:
        if part.startswith("sipui_"):
            return True
        if re.match(r"^v\d", part) or re.match(r"^x1v\d", part) or re.match(r"^l2v\d", part):
            return True
    return False


def should_skip(path):
    """Skip third-party SDK, build dirs, and vendored test helpers."""
    if path.name in SKIP_FILES:
        return True
    for part in path.parts:
        if part in SKIP_DIR_NAMES:
            return True
    if is_vendor_sdk(path):
        return True
    s = str(path)
    for frag in SKIP_PATH_FRAGMENTS:
        if frag in s:
            return True
    return False


def iter_cpp_sources(*bases):
    if not bases:
        bases = (ROOT / "src", ROOT / "tests")
    seen = set()
    for base in bases:
        base = Path(base)
        if not base.is_dir():
            continue
        for path in sorted(base.rglob("*")):
            if path.suffix not in {".cpp", ".h", ".hpp"}:
                continue
            if should_skip(path) or path in seen:
                continue
            seen.add(path)
            yield path


def iter_headers(*bases):
    for path in iter_cpp_sources(*bases):
        if path.suffix in {".h", ".hpp"}:
            yield path
