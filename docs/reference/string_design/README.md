---
title: Systems String Prototype (C11 Design Sketch)
doc_id: REF-STRING-DESIGN
version: 0.1
status: Accepted
owner: funnyddq
last_reviewed: 2026-12-31
source_of_truth: false
---

# Systems string prototype

Files:
- `sys_string.h`: public API and type declarations
- `sys_string.c`: implementation
- `example.c`: usage example

Compile with a C11 compiler:
```sh
cc -std=c11 -Wall -Wextra -Wpedantic -Wconversion -Wshadow sys_string.c example.c -o example
```

Important prototype limitations:
- Borrowed views do not own storage; callers must keep backing storage alive.
- `String` stores valid UTF-8 but is not NUL-terminated.
- `ByteBuffer` stores arbitrary bytes.
- `CStr` does not imply UTF-8.
- `string_append` intentionally rejects a source view into the destination string to avoid relocation/overlap hazards.
- The API is a design prototype, not a hardened production library. In a real implementation, specify allocator contracts, aliasing, thread-safety, and error/panic policy as part of the language/library specification.
