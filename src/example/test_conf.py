import sys
import os

sys.path.insert(0, "/shared/Dev/ploutus/ploutus/build/debug")

#sys.path.append(sys.argv[1] if len(sys.argv) > 1 else "build/debug")
from ploutus import *

conf.add("vars", 'example/all_vars_list.conf')
conf.dump("vars", 'new.conf')

