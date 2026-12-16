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

RPM artifacts land in **`build/dist/`** (`.rpm`, `.src.rpm`, and `bdist_rpm` build tree). CMake passes `--force-arch` (e.g. `x86_64`) because the bundle ships prebuilt `.so` files.

## Manual (without CMake target)

```bash
# After: cmake --build build --target ploutus
STAGE=build/rpm-stage
rm -rf "$STAGE" build/dist
mkdir -p "$STAGE/ploutus" build/dist
cp -a build/ploutus/. "$STAGE/ploutus/"
cp build/setup.py "$STAGE/"
(cd "$STAGE" && python2 setup.py bdist_rpm --dist-dir ../dist)
```

`setup.py` is copied to the build directory at configure time; the staged tree mirrors the runtime layout under `build/ploutus/`.

## CI smoke

GitHub Actions job **`build-centos7`** (`.github/workflows/ci.yml`) runs a smoke RPM build after the main compile:

```bash
bash scripts/build-rpm-smoke.sh   # reconfigures -DPLOUTUS_BUILD_RPM=ON, builds ploutus_rpm
```

Uses the same CentOS 7 container and **minimal vendor adapter set** as `scripts/build-centos7.sh` (gxmd/gxl2p/ustpl2/dcel2 OFF). Triggers on push/PR to `main` or `master`.

After a successful build:

1. **`build/dist/*.rpm`** is uploaded as GitHub Actions artifact `ploutus-rpm-centos7` (7-day retention).
2. **`scripts/verify-rpm-install.sh`** installs the binary RPM into a disposable root (`rpm -ivh --nodeps --root`) and runs Python import smoke tests. This step uses `continue-on-error: true` so a verify failure does not fail the job if the build itself succeeded.

### Install layout (RPM)

Binary packages install under the default Python 2.7 site-packages prefix:

| Path | Contents |
|------|----------|
| `/usr/lib/python2.7/site-packages/ploutus/` | Python package (`__init__.py`, `mkt.py`, …) |
| `/usr/lib/python2.7/site-packages/ploutus/libc_mod.so` | Native extension (loaded by `ploutus.c_mod`) |
| `/usr/lib/python2.7/site-packages/ploutus/*.so` | Bundled vendor / third-party `.so` copied from `build/ploutus/` |

### Local install verify

```bash
bash scripts/build-rpm-smoke.sh          # after a normal compile
bash scripts/verify-rpm-install.sh       # fake-root install + import smoke
```

Smoke commands (equivalent to what the script runs):

```bash
export PYTHONPATH=/usr/lib/python2.7/site-packages
export LD_LIBRARY_PATH=/usr/lib/python2.7/site-packages/ploutus:/opt/rh/devtoolset-10/root/usr/lib64
python2 -c "import ploutus; import ploutus.ver; print(ploutus.ver.VERSION)"
python2 -c "import ploutus.c_mod; print('OK: libc_mod loaded')"
```

### Known limitations

- **`bdist_rpm` drops versioned `.so` symlinks** (e.g. `libspdlog.so.1.15`); `verify-rpm-install.sh` recreates minimal symlinks before loading `libc_mod.so`. Production installs may need the same or a post-install script.
- **devtoolset `libstdc++.so.6`** is required at runtime when `libc_mod.so` was built with devtoolset-10; CI sets `LD_LIBRARY_PATH` accordingly. EL7 base `libstdc++` alone may be insufficient.
- Verify uses **`--nodeps`** and a **fake root** — it does not validate RPM dependencies or a full `yum`-style system install.
