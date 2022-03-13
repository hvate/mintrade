import sys
import os

sys.path.append(sys.argv[1] if len(sys.argv) > 1 else "build/debug")
from ploutus import *

log.reset('', log.VERBOSE)

files = ["/shared/Downloads/shfe/20161111.new"];

md = mkt.MdReplayer(files);
db = db.FileSysDb("replayed_futures")
prc.TickDumper(md, db, "cu1701")


md.run()


