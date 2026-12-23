#!/usr/bin/env python3
"""Display a lab's C and Rust kernel module sources side-by-side in the terminal.

Supports both 2-way comparison (Linux C vs Rust for Linux) and 3-way comparison
(xv6-riscv C vs Linux C vs Rust for Linux) via --three-way.
"""

import argparse
import pathlib
import shutil
import sys
import textwrap

LAB_MAP = {
    "01": {
        "folder": "01_lifecycle",
        "c": "c/c_lifecycle.c",
        "rs": "rust/rust_lifecycle.rs",
        "title": "Lab 01: Lifecycle, Allocation & Error Unwinding",
        "xv6": [
            ("kernel/kalloc.c", 47, 82),
            ("kernel/exec.c", 115, 150),
        ],
    },
    "02": {
        "folder": "02_pin_sync",
        "c": "c/c_pin_sync.c",
        "rs": "rust/rust_pin_sync.rs",
        "title": "Lab 02: Pin-Init & Synchronisation",
        "xv6": [
            ("kernel/spinlock.c", 11, 76),
            ("kernel/sleeplock.c", 12, 45),
            ("kernel/bio.c", 35, 52),
        ],
    },
    "03": {
        "folder": "03_miscdev",
        "c": "c/c_vault.c",
        "rs": "rust/rust_vault.rs",
        "title": "Lab 03: MiscDevice (/dev/c_vault vs /dev/rust_vault)",
        "xv6": [
            ("kernel/file.h", 1, 40),
            ("kernel/file.c", 47, 83),
            ("kernel/file.c", 108, 149),
            ("kernel/console.c", 121, 138),
        ],
    },
    "04": {
        "folder": "04_concurrency_ffi",
        "c": "c/c_inspector.c",
        "rs": "rust/rust_inspector.rs",
        "title": "Lab 04: 3-Layer FFI, AsBytes & SMP Contention",
        "xv6": [
            ("kernel/stat.h", 1, 11),
            ("kernel/file.c", 88, 103),
            ("kernel/trap.c", 167, 180),
        ],
    },
}


def wrap_numbered_lines(numbered_lines: list[tuple[str, str]], width: int, num_w: int = 3) -> list[str]:
    result: list[str] = []
    text_w = max(16, width - num_w - 1)
    for label, raw in numbered_lines:
        line = raw.rstrip("\n").expandtabs(4)
        chunks = textwrap.wrap(
            line,
            width=text_w,
            replace_whitespace=False,
            drop_whitespace=False,
            break_long_words=True,
            break_on_hyphens=False,
        ) or [""]
        for part_idx, chunk in enumerate(chunks):
            prefix = f"{label:>{num_w}} " if part_idx == 0 else " " * (num_w + 1)
            result.append(f"{prefix}{chunk:<{text_w}}")
    return result


def load_numbered_file(path: pathlib.Path) -> list[tuple[str, str]]:
    return [(str(i), line) for i, line in enumerate(path.read_text(encoding="utf-8").splitlines(), start=1)]


def load_xv6_snippets(repo_root: pathlib.Path, specs: list[tuple[str, int, int]]) -> list[tuple[str, str]]:
    items: list[tuple[str, str]] = []
    for idx, (rel_path, start, end) in enumerate(specs):
        if idx > 0:
            items.append(("", ""))
        items.append(("", f"=== {rel_path}:{start}-{end} ==="))
        full_path = repo_root / rel_path
        if not full_path.is_file():
            items.append(("!", f"(missing: {rel_path})"))
            continue
        lines = full_path.read_text(encoding="utf-8").splitlines()
        for line_no in range(start, min(end, len(lines)) + 1):
            items.append((str(line_no), lines[line_no - 1]))
    return items


def render_columns(title: str, headers: list[str], columns: list[list[str]], col_widths: list[int]) -> None:
    sep = " │ "
    hline = "─┼─".join("─" * w for w in col_widths)
    print(f"=== {title} ===")
    print(hline)
    print(sep.join(f"{h[:w]:<{w}}" for h, w in zip(headers, col_widths)))
    print(hline)

    total = max(len(c) for c in columns)
    for i in range(total):
        row = []
        for col, w in zip(columns, col_widths):
            row.append(col[i] if i < len(col) else " " * w)
        print(sep.join(row))
    print(hline)


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--three-way", action="store_true", help="Include xv6-riscv kernel C snippets as column 1")
    parser.add_argument("lab", choices=sorted(LAB_MAP.keys()), help="Lab number (01, 02, 03, or 04)")
    parser.add_argument("width", nargs="?", type=int, help="Optional total terminal width override")
    args = parser.parse_args()

    meta = LAB_MAP[args.lab]
    scripts_dir = pathlib.Path(__file__).resolve().parent
    lab_root = scripts_dir.parent
    repo_root = lab_root.parent
    lab_dir = lab_root / "labs" / meta["folder"]

    c_lines = load_numbered_file(lab_dir / meta["c"])
    rs_lines = load_numbered_file(lab_dir / meta["rs"])

    if args.three_way:
        if args.width is not None:
            total_width = args.width
        elif sys.stdout.isatty():
            total_width = shutil.get_terminal_size((180, 40)).columns
        else:
            total_width = max(150, shutil.get_terminal_size((150, 40)).columns)
        col_w = max(44, (total_width - 6) // 3)
        widths = [col_w, col_w, col_w]
        xv6_lines = load_xv6_snippets(repo_root, meta["xv6"])
        headers = [
            "xv6-riscv (C)",
            f"Linux v7.4 C: {meta['c']}",
            f"Rust v7.4: {meta['rs']}",
        ]
        cols = [
            wrap_numbered_lines(xv6_lines, col_w, num_w=3),
            wrap_numbered_lines(c_lines, col_w, num_w=3),
            wrap_numbered_lines(rs_lines, col_w, num_w=3),
        ]
        render_columns(f"{meta['title']} [3-Way]", headers, cols, widths)
    else:
        if args.width is not None:
            total_width = args.width
        else:
            total_width = shutil.get_terminal_size((140, 40)).columns
        col_w = max(44, (total_width - 3) // 2)
        widths = [col_w, col_w]
        headers = [
            f"C: {meta['c']}",
            f"Rust: {meta['rs']}",
        ]
        cols = [
            wrap_numbered_lines(c_lines, col_w, num_w=3),
            wrap_numbered_lines(rs_lines, col_w, num_w=3),
        ]
        render_columns(meta["title"], headers, cols, widths)

    return 0


if __name__ == "__main__":
    try:
        raise SystemExit(main())
    except BrokenPipeError:
        sys.stderr.close()
        raise SystemExit(0)
