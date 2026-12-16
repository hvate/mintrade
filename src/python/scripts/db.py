# -*- coding: utf-8 -*-
'''
2026 Hvate
All rights reserved.

db — 文件系统 journal 落盘（对应 src/core/db/filesys/），如 FileSysDb。
'''

import os
from .c_mod import c_mod
from ctypes import *

class FileSysDb(object):
    def __init__(self, dir):
        new_file_db = c_mod.new_file_db
        new_file_db.restype = c_void_p
        new_file_db.argtypes = [c_wchar_p]
        self._as_parameter_ = new_file_db(os.path.abspath(dir))

    def __del__(self):
        del_file_db = c_mod.del_file_db
        del_file_db.restype = None
        del_file_db.argtypes = [c_void_p]
        del_file_db(self._as_parameter_)
