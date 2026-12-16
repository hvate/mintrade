# Generate ploutus/ver.py with a quoted Python VERSION string.
if(NOT VER_PY OR NOT VER_STR)
    message(FATAL_ERROR "WriteVerPy.cmake requires VER_PY and VER_STR")
endif()
file(WRITE "${VER_PY}" "VERSION = \"${VER_STR}\"\n")
