import sys
import os

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import ploutus_env
ploutus_env.setup()
from ploutus import *

conf.add("vars", ploutus_env.config_path('all_vars_list.conf'))
conf.dump("vars", ploutus_env.config_path('new.conf'))
