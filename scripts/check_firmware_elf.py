#!/usr/bin/env python3
"""
check_firmware_elf.py

Cross-platform static audit tool for the Cortex-M4F ELF firmware:
  1. Verifies zero dynamic heap symbols (malloc, calloc, realloc, free,
     pvPortMalloc, vPortFree, _sbrk, and wrapped heap stubs).
  2. Parses exact section sizes via arm-none-eabi-size -A and outputs JSON.
  3. Enforces Flash (768 KiB code + 256 KiB dual NVM = 1024 KiB) and
     SRAM (128 KiB) + CCMRAM (64 KiB) budgets.
"""
from __future__ import annotations

import argparse
import json
import re
import subprocess
import sys
from pathlib import Path
from typing import Dict, List

FORBIDDEN_SYMBOLS = {
    "malloc",
    "calloc",
    "realloc",
    "free",
    "pvPortMalloc",
    "vPortFree",
    "_sbrk",
    "_malloc_r",
    "_calloc_r",
    "_realloc_r",
    "_free_r",
    "__wrap_malloc",
    "__wrap_calloc",
    "__wrap_realloc",
    "__wrap_free",
    "__wrap__malloc_r",
    "__wrap__calloc_r",
    "__wrap__realloc_r",
    "__wrap__free_r",
    "__forbidden_dynamic_heap_call",
}

FLASH_CODE_LIMIT = 768 * 1024
SRAM_LIMIT = 128 * 1024
CCMRAM_LIMIT = 64 * 1024


def run_cmd(cmd: List[str]) -> str:
    proc = subprocess.run(cmd, check=True, stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True)
    return proc.stdout


def parse_sections(size_out: str) -> Dict[str, int]:
    sections: Dict[str, int] = {}
    pat = re.compile(r"^(\.[A-Za-z0-9_.-]+)\s+(\d+)\s+(\d+)")
    for line in size_out.splitlines():
        m = pat.match(line.strip())
        if m:
            sections[m.group(1)] = int(m.group(2))
    return sections


def find_forbidden_heap_symbols(nm_out: str) -> List[str]:
    hits: List[str] = []
    for line in nm_out.splitlines():
        parts = line.strip().split()
        if not parts:
            continue
        sym_name = parts[-1]
        if sym_name in FORBIDDEN_SYMBOLS:
            hits.append(line.strip())
    return hits


def main() -> int:
    parser = argparse.ArgumentParser(description="Audit Cortex-M4F ELF for zero-heap compliance and section sizes.")
    parser.add_argument("--elf", type=Path, required=True, help="Path to built ELF binary.")
    parser.add_argument("--size-tool", default="arm-none-eabi-size", help="Path to arm-none-eabi-size.")
    parser.add_argument("--nm-tool", default="arm-none-eabi-nm", help="Path to arm-none-eabi-nm.")
    parser.add_argument("--output-json", type=Path, default=None, help="Optional JSON report path.")
    args = parser.parse_args()

    if not args.elf.is_file():
        print(f"[ERROR] ELF not found: {args.elf}", file=sys.stderr)
        return 2

    size_out = run_cmd([args.size_tool, "-A", str(args.elf)])
    nm_out = run_cmd([args.nm_tool, "--defined-only", "-n", str(args.elf)])

    sections = parse_sections(size_out)
    heap_hits = find_forbidden_heap_symbols(nm_out)

    # Also verify no undefined references to heap functions remain.
    nm_undef = run_cmd([args.nm_tool, "-u", str(args.elf)])
    undef_heap_hits = find_forbidden_heap_symbols(nm_undef)

    text_b = sections.get(".isr_vector", 0) + sections.get(".text", 0)
    rodata_b = sections.get(".rodata", 0)
    data_b = sections.get(".data", 0)
    bss_b = sections.get(".bss", 0)
    noinit_b = sections.get(".noinit", 0)
    stack_b = sections.get(".stack", 0)
    ccmram_b = sections.get(".ccmram", 0)

    flash_used = text_b + rodata_b + data_b
    sram_used = data_b + bss_b + noinit_b + stack_b

    report = {
        "elf": args.elf.name,
        "sections_bytes": {
            "isr_vector": sections.get(".isr_vector", 0),
            "text": sections.get(".text", 0),
            "rodata": rodata_b,
            "data": data_b,
            "bss": bss_b,
            "noinit": noinit_b,
            "stack": stack_b,
            "ccmram": ccmram_b,
        },
        "flash_code_used_bytes": flash_used,
        "flash_code_limit_bytes": FLASH_CODE_LIMIT,
        "flash_code_pct": round(100.0 * flash_used / FLASH_CODE_LIMIT, 2),
        "flash_total_chip_bytes": 1024 * 1024,
        "flash_nvm_reserved_bytes": 256 * 1024,
        "sram_used_bytes": sram_used,
        "sram_limit_bytes": SRAM_LIMIT,
        "sram_pct": round(100.0 * sram_used / SRAM_LIMIT, 2),
        "ccmram_used_bytes": ccmram_b,
        "ccmram_limit_bytes": CCMRAM_LIMIT,
        "ccmram_pct": round(100.0 * ccmram_b / CCMRAM_LIMIT, 2),
        "defined_heap_symbols": heap_hits,
        "undefined_heap_symbols": undef_heap_hits,
        "zero_heap_pass": (len(heap_hits) == 0 and len(undef_heap_hits) == 0),
    }

    text_out = json.dumps(report, indent=2)
    if args.output_json is not None:
        args.output_json.parent.mkdir(parents=True, exist_ok=True)
        args.output_json.write_text(text_out + "\n", encoding="utf-8")
    print(text_out)

    if not report["zero_heap_pass"]:
        print("[FAIL] Forbidden dynamic heap symbol detected!", file=sys.stderr)
        return 1
    if flash_used > FLASH_CODE_LIMIT or sram_used > SRAM_LIMIT or ccmram_b > CCMRAM_LIMIT:
        print("[FAIL] Firmware exceeds STM32F407VG memory budget!", file=sys.stderr)
        return 1
    print("[PASS] Zero dynamic heap symbols & memory budgets verified.")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
