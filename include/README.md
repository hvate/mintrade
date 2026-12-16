# mintrade — repo-level public headers

**Ploutus stable headers** live under [`include/ploutus/`](ploutus/) (`PLOUTUS_PUBLIC_INCLUDE_DIR`). Symlinks point at `src/core/<module>/`.

## What does not belong here

- **ploutus C++ core** sources live under [`src/core/`](../src/core/). See [`docs/NAMING.md`](../docs/NAMING.md).
- **Vendor SDK headers** stay next to each adapter (e.g. `src/adapters/ctp/<version>/include/`).

## Usage

Add installable or cross-package headers here when multiple top-level targets need a stable include path (e.g. `#include <ploutus/...>`).
