'''
2026 Hvate
All rights reserved.
'''

import platform
from ploutus import ver
from distutils.core import setup

_ext = '*.so' if platform.system() == "Linux" else '*.dll'

setup(name='ploutus',
      version=ver.VERSION,
      description='Ploutus Stock Trade System',
      author='Hvate',
      author_email='neochinese@hotmail.com',
      packages=['ploutus', 'ploutus.protobuf', 'ploutus.strategy'],
      package_data={'ploutus': [_ext]},
     )
