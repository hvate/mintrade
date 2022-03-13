#!/bin/bash

mkdir .coverage
lcov -t "coverage" -o .coverage/coverage.info -c -d $*
genhtml -o .coverage .coverage/coverage.info
firefox .coverage/index.html
