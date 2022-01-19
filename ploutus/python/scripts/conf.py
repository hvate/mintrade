'''
2014 Zhenyu Wu
All rights reserved.
'''

from .c_mod import c_mod
from ctypes import *
import os

def reset(name, file_):
    conf_reset = c_mod.conf_reset
    conf_reset.restype = c_bool
    conf_reset.argtypes = [c_char_p, c_wchar_p]
    return conf_reset(
            str.encode(name.strip()),
            os.path.abspath(file_))

def add(name, file_):
    return reset(name, file_)

def merge(name, file_):
    conf_merge = c_mod.conf_merge
    conf_merge.restype = c_bool
    conf_merge.argtypes = [c_char_p, c_wchar_p]
    return conf_merge(
            str.encode(name.strip()),
            os.path.abspath(file_))

def dump(name, file_):
    conf_dump = c_mod.conf_dump
    conf_dump.restype = None
    conf_dump.argtypes = [c_char_p, c_wchar_p]
    conf_dump(
            str.encode(name.strip()),
            os.path.abspath(file_))
