#!/usr/bin/env python2
# -*- coding: utf-8 -*-
import os
import sys

_EXAMPLES_DIR = os.path.dirname(os.path.abspath(__file__))
_REPO_ROOT = os.path.normpath(os.path.join(_EXAMPLES_DIR, "..", "..", ".."))


def ploutus_home():
    override = os.environ.get("PLOUTUS_HOME") or os.environ.get("PLOUTUS_BUILD")
    if override:
        return os.path.abspath(override)
    return os.path.join(_REPO_ROOT, "build", "ploutus")


def examples_dir():
    return _EXAMPLES_DIR


def replay_dir():
    override = os.environ.get("PLOUTUS_REPLAY_DIR")
    if override:
        return os.path.abspath(override)
    return os.path.join(_EXAMPLES_DIR, "replayed_futures")


def replay_file(name=None):
    filename = name or os.environ.get("PLOUTUS_REPLAY_FILE", "20161111.new")
    return os.path.join(replay_dir(), filename)


def config_dir():
    """示例 conf 与 instrs.txt 所在目录：PLOUTUS_CONFIG_DIR，默认仓库根 config/。"""
    override = os.environ.get("PLOUTUS_CONFIG_DIR")
    if override:
        return os.path.abspath(override)
    return os.path.join(_REPO_ROOT, "config")


def config_path(name):
    return os.path.join(config_dir(), name)


def _toolset_root():
    override = os.environ.get("PLOUTUS_TOOLSET_ROOT")
    if override:
        return override
    for candidate in ("/opt/rh/devtoolset-10", "/opt/rh/devtoolset-7"):
        if os.path.isdir(candidate):
            return candidate
    return None


def _prepend_ld_library_path(*paths):
    extra = []
    for path in paths:
        if path and os.path.isdir(path):
            abspath = os.path.abspath(path)
            if abspath not in extra:
                extra.append(abspath)
    if not extra:
        return
    current = os.environ.get("LD_LIBRARY_PATH", "")
    parts = [p for p in current.split(":") if p]
    merged = extra + [p for p in parts if p not in extra]
    os.environ["LD_LIBRARY_PATH"] = ":".join(merged)


def _dir_has_shared_libs(path):
    try:
        for name in os.listdir(path):
            if name.endswith(".so") or ".so." in name:
                return True
    except OSError:
        pass
    return False


def _repo_root_for(home):
    override = os.environ.get("PLOUTUS_REPO_ROOT")
    if override:
        return os.path.abspath(override)
    if os.path.isdir(os.path.join(home, "src", "adapters")):
        return os.path.abspath(home)
    parent = os.path.dirname(home)
    if os.path.basename(home) == "ploutus" and os.path.basename(parent) == "build":
        candidate = os.path.normpath(os.path.join(home, "..", ".."))
        if os.path.isdir(os.path.join(candidate, "src", "adapters")):
            return candidate
    return _REPO_ROOT


def _runtime_lib_dirs(home, repo_root):
    dirs = []
    seen = set()

    def add(path):
        if not path:
            return
        abspath = os.path.abspath(path)
        if abspath in seen or not os.path.isdir(abspath):
            return
        seen.add(abspath)
        dirs.append(abspath)

    add(home)
    build_rt = os.path.join(repo_root, "build", "ploutus")
    add(build_rt)
    return dirs


def _adapter_vendor_lib_dirs(repo_root):
    adapters = os.path.join(repo_root, "src", "adapters")
    if not os.path.isdir(adapters):
        return []
    dirs = []
    seen = set()
    try:
        adapter_names = sorted(os.listdir(adapters))
    except OSError:
        return []
    for adapter in adapter_names:
        adapter_path = os.path.join(adapters, adapter)
        if not os.path.isdir(adapter_path):
            continue
        try:
            versions = sorted(os.listdir(adapter_path))
        except OSError:
            continue
        for version in versions:
            lib_dir = os.path.join(adapter_path, version, "lib")
            if not os.path.isdir(lib_dir):
                continue
            abspath = os.path.abspath(lib_dir)
            if abspath in seen:
                continue
            if not _dir_has_shared_libs(lib_dir):
                continue
            seen.add(abspath)
            dirs.append(abspath)
    return dirs


def _vendor_ld_library_paths(home):
    repo_root = _repo_root_for(home)
    paths = []
    paths.extend(_runtime_lib_dirs(home, repo_root))
    paths.extend(_adapter_vendor_lib_dirs(repo_root))
    ctp_override = os.environ.get("PLOUTUS_CTP_LIB")
    if ctp_override and os.path.isdir(ctp_override):
        abspath = os.path.abspath(ctp_override)
        if abspath not in paths:
            paths.append(abspath)
    return paths



def _protobuf_pb2_dir(home):
    """Directory containing generated *_pb2.py (protoc uses proto path, not package path)."""
    build_dir = os.path.dirname(home)
    candidates = [
        os.path.join(build_dir, "protobuf"),
        os.path.join(home, "protobuf"),
        os.path.join(home, "ploutus", "protobuf"),
    ]
    for path in candidates:
        if os.path.isfile(os.path.join(path, "market_data_t_pb2.py")):
            return os.path.abspath(path)
    return os.path.abspath(os.path.join(build_dir, "protobuf"))


def _wire_protobuf_package(home):
    """Allow `from ploutus.protobuf.<name>_pb2 import ...` when pb2 live under build/protobuf/."""
    pb2_dir = _protobuf_pb2_dir(home)
    if not os.path.isdir(pb2_dir):
        return pb2_dir
    try:
        import ploutus.protobuf as pb_pkg
    except ImportError:
        return pb2_dir
    if pb2_dir not in pb_pkg.__path__:
        pb_pkg.__path__.append(pb2_dir)
    # Generated *_pb2.py cross-import as `protobuf.<name>_pb2` (e.g. market_update_t_pb2).
    if "protobuf" not in sys.modules:
        import types

        top = types.ModuleType("protobuf")
        top.__path__ = [pb2_dir]
        sys.modules["protobuf"] = top
    return pb2_dir


def _warn_shadowing_ploutus(home):
    try:
        import imp
        found = imp.find_module('ploutus')
        shadow = os.path.abspath(found[1])
        want = os.path.abspath(os.path.join(os.path.dirname(home), 'ploutus', '__init__.py'))
        if shadow != want and 'site-packages' in shadow:
            sys.stderr.write(
                'ploutus_env: ignoring system ploutus at %s; using %s\n'
                '  Run from repo root: bash scripts/run-ploutus.sh python2 src/examples/python/<script>.py\n'
                % (os.path.dirname(shadow), home))
    except ImportError:
        pass

def setup():
    home = os.path.abspath(ploutus_home())
    os.environ["PLOUTUS_HOME"] = home
    # Python package is build/ploutus/; import ploutus needs build/ on sys.path, not build/ploutus/.
    pkg_root = os.path.dirname(home)
    _warn_shadowing_ploutus(home)
    while pkg_root in sys.path:
        sys.path.remove(pkg_root)
    sys.path.insert(0, pkg_root)
    toolset = _toolset_root()
    ts_lib = None
    if toolset:
        candidate = os.path.join(toolset, "root", "usr", "lib64")
        if os.path.isdir(candidate):
            ts_lib = candidate
    vendor_paths = _vendor_ld_library_paths(home)
    _prepend_ld_library_path(*(vendor_paths + ([ts_lib] if ts_lib else [])))
    _wire_protobuf_package(home)
    return home
