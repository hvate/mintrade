'''
2026 Hvate
All rights reserved.
'''

import os
from ctypes import *
from .c_mod import c_mod

NONE = 0
ERRO = 1
WARN = 2
INFO = 3
VERBOSE = 4

logger_print = c_mod.logger_print
logger_print.restype = None
logger_print.argtypes = [c_char_p, c_uint8]

def reset(file_, level):
    logger_reset = c_mod.logger_reset
    logger_reset.restype = None
    logger_reset.argtypes = [c_wchar_p, c_uint8]
    logger_reset(os.path.abspath(file_) if file_ else file_, level)

def verbose(str):
    logger_print(str, 0)

def erro(str):
    logger_print(str, 3)

def info(str):
    logger_print(str, 1)

def warn(str):
    logger_print(str, 2)

def flush():
    logger_print("", 4)
