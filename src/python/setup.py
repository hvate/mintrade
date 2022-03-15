'''
2014 Zhenyu Wu
All rights reserved.
'''
import platform
from ploutus import ver
from distutils.core import setup

_ext = '*.so' if platform.system() == "Linux" else '*.dll'

setup(name = 'ploutus',
      author = 'jack smith',
      author_email = 'itsposs@qq.com',
      version      = ver.VERSION,
      packages     = ['ploutus', 'ploutus.protobuf', 'ploutus.strategy'],
      package_data = {'ploutus': [_ext]},
      description  = 'Ploutus Stock Trade System',
     )
