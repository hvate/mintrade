# RPM packaging

Ploutus can produce a Python 2 RPM via `distutils` `bdist_rpm` after a normal CMake build.

## Prerequisites (CentOS 7)

```bash
sudo bash scripts/bootstrap-centos7.sh   # once (yum packages, pip cmake, devtoolset-10)
scl enable devtoolset-10 bash            # C++17 compiler for build
yum install rpm-build python2-devel      # included in bootstrap; listed for manual installs
```

## Build

```bash
mkdir -p build && cd build
cmake .. -DPLOUTUS_BUILD_RPM=ON   # other options as usual
cmake --build . --target ploutus -j$(nproc)
cmake --build . --target ploutus_rpm
```

RPM artifacts land in **`build/dist/`** (`.rpm` and build tree from `bdist_rpm`).

## Manual (without CMake target)

```bash
# After: cmake --build build --target ploutus
STAGE=build/rpm-stage
rm -rf "$STAGE" build/dist
mkdir -p "$STAGE/ploutus"
cp -a build/ploutus/. "$STAGE/ploutus/"
cp build/setup.py "$STAGE/"
(cd "$STAGE" && python2 setup.py bdist_rpm --dist-dir ../dist)
```

`setup.py` is copied to the build directory at configure time; the staged tree mirrors the runtime layout under `build/ploutus/`.
