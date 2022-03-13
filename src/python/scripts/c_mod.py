'''
2014 Zhenyu Wu
All rights reserved.
'''

import os
import ctypes
import platform
from . import ver
from contextlib import contextmanager

_dirname = os.path.dirname(os.path.abspath(__file__))
(_path, _ext) = os.path.splitext(__file__)
_lib  = os.path.basename(_path)

_pre = "lib"
_ext = ".so"
if platform.system() != "Linux":
    _pre = ""
    _ext = ".dll"
    ctypes.CDLL(os.path.join(_dirname, "libeay32" + _ext))
    ctypes.CDLL(os.path.join(_dirname, "ssleay32" + _ext))
    ctypes.CDLL(os.path.join(_dirname, "rabbitmq.1" + _ext))
    ctypes.CDLL(os.path.join(_dirname, "L2mduserapi"+ _ext))
    ctypes.CDLL(os.path.join(_dirname, "thostmduserapi" + _ext))
    ctypes.CDLL(os.path.join(_dirname, "thosttraderapi" + _ext))
    ctypes.CDLL(os.path.join(_dirname, "securityqueryapi" + _ext))
    ctypes.CDLL(os.path.join(_dirname, "securitymduserapi" + _ext))
    ctypes.CDLL(os.path.join(_dirname, "securitytraderapi" + _ext))

@contextmanager
def pushd(newdir):
    olddir = os.getcwd()
    os.chdir(newdir)
    yield
    os.chdir(olddir)

with pushd(_dirname):
    c_mod = ctypes.CDLL(os.path.join(_dirname, _pre + _lib + _ext))
    print("Ploutus - " + ver.VERSION)
