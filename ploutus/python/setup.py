'''
2014 Zhenyu Wu
All rights reserved.
'''

from ploutus import ver
from distutils.core import setup
import platform

_ext = '*.so' if platform.system() == "Linux" else '*.dll'

setup(name='ploutus',
      version=ver.VERSION,
      description='Ploutus Stock Trade System',
      author='Zyan Wu',
      author_email='neochinese@hotmail.com',
      packages=['ploutus', 'ploutus.protobuf', 'ploutus.strategy'],
      package_data={'ploutus': [_ext]},
     )
