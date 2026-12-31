"""tests/modules/test.py — Module system tests (migrated from test.ps1, TC-0181)."""
import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent.parent
sys.path.insert(0, str(ROOT / "tests" / "scripts"))
import test_runner as tr  # noqa: E402

TEST_CASES = [{'ExpectOutput': '43\n8\n10\n2',
  'Name': 'modules/test_modules',
  'File': 'tests/modules/test_modules.mtm',
  'Type': 'run'},
 {'ExpectOutput': '3\n7\n11\n3\n9',
  'Name': 'modules/test_struct_by_value_module',
  'File': 'tests/modules/test_struct_by_value_module.mtm',
  'Type': 'run'},
 {'ExpectOutput': '3\n5\n7\n13\n11\n22',
  'Name': 'modules/test_struct_return_cross_module',
  'File': 'tests/modules/test_struct_return_cross_module.mtm',
  'Type': 'run'},
 {'ExpectOutput': '42\n16\n1\n24\n42',
  'Name': 'modules/test_generic_cross_module',
  'File': 'tests/modules/test_generic_cross_module.mtm',
  'Type': 'run'},
 {'ExpectErrors': "test_private_access.mtm:5: error: symbol 'private_offset' is private",
  'Name': 'modules/test_private_access',
  'File': 'tests/modules/test_private_access.mtm',
  'Type': 'compile_error'},
 {'ExpectErrors': 'cycle_b.mtm:3: error: circular import',
  'Name': 'modules/test_circular_import',
  'File': 'tests/modules/test_circular_import.mtm',
  'Type': 'compile_error'},
 {'ExpectErrors': "test_export_conflict.mtm:6: error: ambiguous symbol 'shared_value'",
  'Name': 'modules/test_export_conflict',
  'File': 'tests/modules/test_export_conflict.mtm',
  'Type': 'compile_error'},
 {'ExpectOutput': '3',
  'Name': 'modules/test_duplicate_module_name',
  'File': 'tests/modules/test_duplicate_module_name.mtm',
  'Type': 'run'},
 {'ExpectErrors': 'test_module_statement_order.mtm:3: error: namespace declaration must appear once',
  'Name': 'modules/test_module_statement_order',
  'File': 'tests/modules/test_module_statement_order.mtm',
  'Type': 'compile_error'},
 {'ExpectErrors': "error: expected ;, got '..'",
  'Name': 'modules/test_invalid_module_name',
  'File': 'tests/modules/test_invalid_module_name.mtm',
  'Type': 'compile_error'},
 {'ExpectOutput': '',
  'Name': 'modules/test_numeric_module_name',
  'File': 'tests/modules/test_numeric_module_name.mtm',
  'Type': 'run'},
 {'ExpectOutput': '1\n2\n10\n20\n11\n99',
  'Name': 'modules/test_namespace_alias',
  'File': 'tests/modules/test_namespace_alias.mtm',
  'Type': 'run'},
 {'ExpectOutput': '7\n30\n20\n30\n10\n40',
  'Name': 'modules/test_namespace_types',
  'File': 'tests/modules/test_namespace_types.mtm',
  'Type': 'run'},
 {'ExpectErrors': "test_namespace_private.mtm:7: error: symbol 'a.hidden' is private",
  'Name': 'modules/test_namespace_private',
  'File': 'tests/modules/test_namespace_private.mtm',
  'Type': 'compile_error'},
 {'ExpectErrors': "test_namespace_alias_conflict.mtm:5: error: ambiguous import alias 'x'",
  'Name': 'modules/test_namespace_alias_conflict',
  'File': 'tests/modules/test_namespace_alias_conflict.mtm',
  'Type': 'compile_error'},
 {'ExpectErrors': "undefined_ident.mtm:8: error: undefined symbol 'nosuchname'",
  'Name': 'modules/undefined_ident',
  'File': 'tests/modules/undefined_ident.mtm',
  'Type': 'compile_error'},
 {'ExpectErrors': "undefined_ident_expr.mtm:7: error: undefined symbol 'nosuch'",
  'Name': 'modules/undefined_ident_in_expr',
  'File': 'tests/modules/undefined_ident_expr.mtm',
  'Type': 'compile_error'},
 {'ExpectOutput': '1\n2\n10\n20\n11\n99',
  'Name': 'modules/test_scope_alias',
  'File': 'tests/modules/test_scope_alias.mtm',
  'Type': 'run'},
 {'ExpectOutput': '7\n30\n20\n30\n10\n40',
  'Name': 'modules/test_scope_types',
  'File': 'tests/modules/test_scope_types.mtm',
  'Type': 'run'},
 {'ExpectErrors': "error: 'a.Point' uses deprecated '.' for module alias; use 'a::Point' instead "
                  '(ADR-0017)',
  'Name': 'modules/test_compat_exit_base',
  'File': 'tests/modules/test_compat_exit_base.mtm',
  'Type': 'compile_error'},
 {'ExpectErrors': "error: 'a.Point' uses deprecated '.' for module alias; use 'a::Point' instead "
                  '(ADR-0017)',
  'Name': 'modules/test_compat_exit_new_type',
  'File': 'tests/modules/test_compat_exit_new_type.mtm',
  'Type': 'compile_error'},
 {'ExpectErrors': "error: 'Color.RED' uses deprecated '.' for enum variant; use 'Color::RED' instead "
                  '(ADR-0017)',
  'Name': 'modules/test_compat_exit_enum_dot',
  'File': 'tests/modules/test_compat_exit_enum_dot.mtm',
  'Type': 'compile_error'},
 {'ExpectOutput': '11\n22',
  'Name': 'modules/test_lib_module_clash',
  'File': 'tests/modules/test_lib_module_clash.mtm',
  'Type': 'run'},
 {'ExpectErrors': "error: unexpected token 'module' at top level",
  'Name': 'modules/err_retired_module_kw',
  'File': 'tests/modules/err_retired_module_kw.mtm',
  'Type': 'compile_error'},
 {'ExpectOutput': '13\n19',
  'Name': 'modules/test_cross_module_overload',
  'File': 'tests/modules/test_cross_module_overload.mtm',
  'Type': 'run'}]

if __name__ == "__main__":
    comp = tr.resolve_compiler()
    if "l2_stage3" in Path(comp).name.lower():
        for case in TEST_CASES:
            if case["Name"] == "modules/err_retired_module_kw":
                case["ExpectErrors"] = "error: unexpected top-level token"
    res = tr.invoke_test_cases(TEST_CASES, compiler=comp, category="Modules")

    # TC-0028: deprecated module alias '.' syntax rejected with exit != 0
    legacy_src = "tests/modules/test_legacy_dot_hint.mtm"
    legacy_file = ROOT / legacy_src
    work = tr.new_test_work_dir(ROOT, "Modules_legacy")
    legacy_exe = work / f"legacy_dot_hint{tr.EXE_EXT}"
    try:
        rc, legacy_err, _, _ = tr.run_cmd([comp, "-o", str(legacy_exe), str(legacy_file)], cwd=ROOT)
        want_err = "error: 'a.value' uses deprecated '.' for module alias; use 'a::value' instead (ADR-0017)"
        legacy_ok = (rc != 0) and (want_err.lower() in legacy_err.lower())
        tr.add_custom_result(
            res,
            "modules/legacy_dot_hint",
            "compile_error",
            f"exit != 0; stderr contains: {want_err}",
            f"exit={rc}; stderr='{legacy_err.replace(chr(10), ' | ')}'",
            legacy_ok,
            command=f"{comp} -o legacy_dot_hint{tr.EXE_EXT} {legacy_src}",
            output=legacy_err,
            source=legacy_file.read_text(encoding="utf-8", errors="replace") if legacy_file.is_file() else "",
        )
    finally:
        tr.remove_path_safe(work, recurse=True)

    # TC-0132: stdlib namespace declarations (ADR-0016 v0.4)
    expected_stdlib = {
        "core.mtm": "core",
        "memory.mtm": "core::memory",
        "byte_buffer.mtm": "core::bytebuffer",
        "alloc.mtm": "alloc",
        "alloc_heap.mtm": "alloc::heap",
        "buffer.mtm": "alloc::buffer",
        "jsonc.mtm": "alloc::jsonc",
        "sys.mtm": "std::sys",
        "stdio_intrinsics.mtm": "std::stdio_intrinsics",
        "stdio.mtm": "std::stdio",
        "stdio_linux.mtm": "std::stdio_linux",
        "stdio_win.mtm": "std::stdio_win",
        "stdio_darwin.mtm": "std::stdio_darwin",
        "fileio_intrinsics.mtm": "std::fileio_intrinsics",
        "fileio.mtm": "std::fileio",
    }
    decl_failures, decl_texts = [], []
    for fname in sorted(expected_stdlib):
        want = expected_stdlib[fname]
        lf = ROOT / "src" / "lib" / fname
        txt = lf.read_text(encoding="utf-8", errors="replace") if lf.is_file() else ""
        decl_texts.append(f"{fname}={want}")
        m = re.search(r"(?m)^\s*namespace\s+([A-Za-z0-9_:]+)\s*;", txt)
        if not m or m.group(1) != want:
            found = m.group(1) if m else "<none>"
            decl_failures.append(f"{fname}: expected '{want}', got '{found}'")
    tr.add_custom_result(
        res, "modules/stdlib_module_declarations", "compile_error",
        f"all {len(expected_stdlib)} src/lib/*.mtm files declare the expected core/alloc/std namespace",
        f"all {len(expected_stdlib)} matched" if not decl_failures else "; ".join(decl_failures),
        len(decl_failures) == 0, source="\n".join(decl_texts),
    )

    # TC-0133: core::memory must not contain L1 heap primitives; alloc::heap owns them
    cm_file = ROOT / "src" / "lib" / "memory.mtm"
    ah_file = ROOT / "src" / "lib" / "alloc_heap.mtm"
    cm_txt = cm_file.read_text(encoding="utf-8", errors="replace") if cm_file.is_file() else ""
    ah_txt = ah_file.read_text(encoding="utf-8", errors="replace") if ah_file.is_file() else ""
    reasons = []
    if re.search(r"(?m)^\s*extern\s+function\s+(malloc|realloc|free)\s*\(", cm_txt) or \
       re.search(r"(?m)^\s*export\s+(unsafe\s+)?function\s+(alloc|dealloc)\s*\(", cm_txt):
        reasons.append("core::memory still declares L1 heap primitives")
    if not re.search(r"(?m)^\s*namespace\s+alloc::heap\s*;", ah_txt):
        reasons.append("alloc_heap.mtm missing 'namespace alloc::heap;'")
    for sym in ("malloc", "realloc", "free"):
        if not re.search(rf"(?m)^\s*extern\s+function\s+{sym}\s*\(", ah_txt):
            reasons.append(f"alloc.heap missing extern {sym}")
    for sym in ("alloc", "dealloc"):
        if not re.search(rf"(?m)^\s*export\s+(unsafe\s+)?function\s+{sym}\s*\(", ah_txt):
            reasons.append(f"alloc.heap missing export function {sym}")
    tr.add_custom_result(
        res, "modules/core_memory_no_heap", "compile_error",
        "core.memory contains no malloc/realloc/free/alloc/dealloc; alloc.heap owns all L1 heap primitives",
        "L1 heap primitives isolated in alloc.heap" if not reasons else "; ".join(reasons),
        len(reasons) == 0, source=cm_txt + "\n" + ah_txt,
    )
    tr.emit_suite_result(res)
