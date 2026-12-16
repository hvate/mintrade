'''
2026 Hvate
All rights reserved.
'''

import os
import sys
import ctypes
import platform
from . import ver

_dirname = os.path.dirname(os.path.abspath(__file__))
(_path, _) = os.path.splitext(__file__)
_lib = os.path.basename(_path)


def _load_windows_dlls():
    """Preload legacy vendor DLLs before c_mod (Windows only)."""
    for name in (
        "libeay32", "ssleay32", "rabbitmq.1", "L2mduserapi",
        "thostmduserapi", "thosttraderapi", "securityqueryapi",
        "securitymduserapi", "securitytraderapi",
    ):
        ctypes.CDLL(os.path.join(_dirname, name + ".dll"))

def _library_path():
    if platform.system() == "Linux":
        name = "lib" + _lib + ".so"
        local = os.path.join(_dirname, name)
        if os.path.isfile(local):
            return local
        home = os.environ.get("PLOUTUS_HOME")
        if home:
            candidate = os.path.join(os.path.abspath(home), name)
            if os.path.isfile(candidate):
                return candidate
        return local
    _load_windows_dlls()
    return os.path.join(_dirname, _lib + ".dll")


# Uncaught OSError from a failed dlopen can SIGSEGV in ld.so while Python prints
# the traceback (partial relocate of vendor .so that need GLIBCXX_3.4.21).
try:
    c_mod = ctypes.CDLL(_library_path())
except OSError as err:
    sys.stderr.write(
        'c_mod: failed to load %s\n  %s\n'
        '  On CentOS 7, gxmd/dcel2/ustpl2/cffexl2 .so need GLIBCXX_3.4.21;\n'
        '  rebuild without them: bash scripts/build-minimal.sh\n'
        '  then: bash scripts/run-ploutus.sh python2 src/examples/python/live/test_ctp.py\n'
        % (_library_path(), err)
    )
    os._exit(1)

_logger_print = c_mod.logger_print
_logger_print.restype = None
_logger_print.argtypes = [ctypes.c_char_p, ctypes.c_uint8]
_logger_print("Ploutus - " + ver.VERSION, 1)
