#!/usr/bin/env python3
"""CI/local check: exit 1 if C++ files violate project format rules (vendor SDK excluded)."""

from __future__ import print_function

import importlib.util
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent
spec = importlib.util.spec_from_file_location(
    "audit_cpp_format",
    ROOT / "audit-cpp-format.py",
)
mod = importlib.util.module_from_spec(spec)
spec.loader.exec_module(mod)
sys.exit(mod.main())
