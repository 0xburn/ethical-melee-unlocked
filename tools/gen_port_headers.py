#!/usr/bin/env python3
"""Write the two generated headers the native Source Port host needs (hle_decls.h, guest_symbols.h) from the
symbol map and the HLE list alone, as port/recomp/recomp.py writes them, without the game's DOL.

The native host (port/linux/full, the Windows melee_source) runs melee_game, not translated code: it only needs
these declarations and the guest symbol addresses, which recomp.py derives from GALE01_symbols.txt and
hle_list.txt. That lets the Stage Builder fork's CI build the host with no game data.

Usage: python3 tools/gen_port_headers.py OUT_DIR [--windows-stubs]

--windows-stubs also writes an empty guest_sources.cmake, function_names.cpp and gecko_data.cpp: port/CMakeLists.txt
(the Windows build) declares the translated-code library from them at configure time. The Stage Builder fork builds
only the melee_source target, which links app/source_guest_boundary.cpp instead of that library, so it stays empty.
"""
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "port" / "recomp"))
from symbols import SymbolMap  # noqa: E402
from recomp import c_ident  # noqa: E402


def main():
    args = sys.argv[1:]
    stubs = "--windows-stubs" in args
    args = [a for a in args if a != "--windows-stubs"]
    if len(args) != 1:
        raise SystemExit(__doc__)
    out = Path(args[0])
    out.mkdir(parents=True, exist_ok=True)
    symbols = SymbolMap(str(ROOT / "port/recomp/GALE01_symbols.txt"))
    hle = set()
    for line in open(ROOT / "port/recomp/hle_list.txt", encoding="utf-8"):
        line = line.split("#", 1)[0].strip()
        if line:
            hle.add(line)
    hle_funcs = {n for n in hle if n in symbols.by_name}

    text = ["// Generated. HLE overrides referenced by generated code.\n#pragma once\n#include \"ppc.h\"\nnamespace hle {\n"]
    for name in sorted(hle_funcs):
        text.append("void %s(ppc::Context& c, uint8_t* m);\n" % name)
    text.append("}\n")
    (out / "hle_decls.h").write_text("".join(text))

    text = ["// Generated guest symbol addresses.\n#pragma once\n#include <cstdint>\nnamespace gs {\n"]
    used = set()
    for addr, name in sorted(symbols.names.items()):
        ident = c_ident(name)
        if ident in used:
            ident = "%s_%08X" % (ident, addr)
        used.add(ident)
        text.append("constexpr uint32_t %s = 0x%08Xu;\n" % (ident, addr))
    text.append("}\n")
    (out / "guest_symbols.h").write_text("".join(text))
    if stubs:
        (out / "guest_sources.cmake").write_text("# Generated stub: no translated code (melee_source only).\nset(GUEST_SOURCES \"\")\n")
        # port/CMakeLists.txt checks function_names.cpp defines name_table_count (guest_registry.h); empty
        # tables as app/source_guest_boundary.cpp has them.
        (out / "function_names.cpp").write_text(
            "// Generated stub: no translated code (melee_source only).\n#include \"guest_registry.h\"\n"
            "namespace guest {\nconst NameEntry name_table[] = {{0, \"\"}};\nconst size_t name_table_count = 0;\n}\n")
        (out / "gecko_data.cpp").write_text("// Generated stub: no translated code (melee_source only).\n")
        print("wrote the Windows guest library stubs")
    print("wrote %s/hle_decls.h (%d HLE functions) and guest_symbols.h (%d symbols)" % (out, len(hle_funcs), len(symbols.names)))


if __name__ == "__main__":
    main()
