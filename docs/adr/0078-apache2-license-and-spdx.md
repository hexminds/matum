---
title: Migrate License from MIT to Apache-2.0 and Enforce English SPDX Headers
adr_id: ADR-0078
version: 0.1
status: Accepted
owner: funnyddq
last_reviewed: 2027-01-01
source_of_truth: false
---

# ADR-0078 Migrate License from MIT to Apache-2.0 and Enforce English SPDX Headers

## Status

`Accepted` (2027-01-01 owner-approved Hexminds multi-repo governance plan D-02, executed via `TC-0348`).

## Context and Problem

Previously, `matum` was licensed under the MIT License with attribution to `Beijing Hexminds Technology Co., Ltd.`, had no root `NOTICE` file, carried no per-file SPDX license headers, and had no automated copyright/license gate in `tools/verify.py`.

Under the owner-approved Hexminds multi-repo governance plan (2027-01-01, D-02), the four C/Native repositories (`tatum`, `matum`, `atalanta`, `optix`) are standardized on **Apache-2.0** with unified English attribution **`Hexminds Technology Co., Ltd.`** (dropping the `Beijing` prefix).

## Alternatives Considered

| Option | Summary | Decision |
| --- | --- | --- |
| **A. Apache-2.0 + ASF `NOTICE` + two-line English SPDX headers + `tools/check_copyright.py` (excluding `tests/`)** | Verbatim Apache-2.0 `LICENSE`, ASF-template `NOTICE`, SPDX headers on production/tool source files, automated stdlib Python gate wired into `tools/verify.py`. | **Adopted** |
| **B. Keep MIT License** | No license text change. | Rejected — conflicts with cross-repo governance decision D-02 and lacks Apache-2.0's explicit patent grant. |
| **C. Add SPDX headers to `tests/**` fixtures as well** | Apply headers uniformly to all `.mtm`/`.py` files including the ~780 test files. | Rejected — prepending 2 lines to `tests/**/*.mtm` shifts line numbers and breaks `compile_error` diagnostic line-number assertions with no meaningful licensing value on tiny syntax fixtures. |

## Decision and Rationale

1. Replace root `LICENSE` with the verbatim **Apache License, Version 2.0** text.
2. Add root `NOTICE` following the official Apache Software Foundation `NOTICE` template:
   - Product name: `Matum`
   - Copyright notice: `Copyright 2026 Hexminds Technology Co., Ltd.`
   - Standard ASF attribution line.
3. Add `tools/check_copyright.py` (pure Python 3 stdlib, zero external dependencies) and wire it into `tools/verify.py` as a fast gate (`check_copyright`).
4. Enforce two-line English SPDX headers on tracked source/script files outside `tests/`:
   - `.c` / `.h` / `.cpp` / `.hpp`:
     ```c
     /*
      * Copyright (c) 2026 Hexminds Technology Co., Ltd.
      * SPDX-License-Identifier: Apache-2.0
      */
     ```
   - `.mtm`:
     ```matum
     // Copyright (c) 2026 Hexminds Technology Co., Ltd.
     // SPDX-License-Identifier: Apache-2.0
     ```
   - `.py` / `.sh` / `CMakeLists.txt` (placed **after** any `#!` shebang line):
     ```python
     #!/usr/bin/env python3
     # Copyright (c) 2026 Hexminds Technology Co., Ltd.
     # SPDX-License-Identifier: Apache-2.0
     ```
5. Synchronize all controlled references to the license: `README.md`, `docs/01-charter.md` §8, `docs/03-requirements.md` (`NFR-08`).

## Positive and Negative Examples

Good (`tools/example.py`):
```python
#!/usr/bin/env python3
# Copyright (c) 2026 Hexminds Technology Co., Ltd.
# SPDX-License-Identifier: Apache-2.0

def main() -> int:
    return 0
```

Bad (SPDX placed before shebang, breaks POSIX execution, rejected by `check_copyright.py`):
```python
# Copyright (c) 2026 Hexminds Technology Co., Ltd.
# SPDX-License-Identifier: Apache-2.0
#!/usr/bin/env python3
```

Bad (legacy attribution or MIT identifier):
```c
/*
 * Copyright (c) 2026 Beijing Hexminds Technology Co., Ltd.
 * SPDX-License-Identifier: MIT
 */
```

## Negative Consequences

- Every non-test source/script file in `matum` receives a small header diff in one commit.
- Downstream redistributors must retain both `LICENSE` and `NOTICE` per Apache-2.0 §4(d).
- Existing MIT-licensed git history prior to this commit remains MIT for historical snapshots.

## Review Triggers

- A future cross-repo governance decision supersedes Apache-2.0 or changes the legal entity name.
- A third-party dependency with its own notice obligations is introduced (must be appended to `NOTICE`).
- `tools/check_copyright.py` begins reporting false positives on newly introduced file types or generated artifacts.

## Invariant Compliance (`docs/01-charter.md` §5)

- `I-01`～`I-12`: **Compliant / Unchanged**. Adding comment headers does not alter compiler semantics, IR dialect independence, determinism, or test contracts.
- Related requirement: `NFR-08` (License compliance).
