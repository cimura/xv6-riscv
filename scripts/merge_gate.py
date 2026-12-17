#!/usr/bin/env python3
"""
Deterministic Merge Gate for xv6-riscv (inspired by Lauren Tan's Inverted Trust Pyramid).

Gates:
  1. Topology & Isolation: No unauthorized kernel/ diffs, no forbidden host headers.
  2. Static Build Gate: Clean riscv64 cross-compile (-Wall -Werror) of kernel + fs.img.
  3. Runtime Verification Gate: Headless QEMU execution of malloctest, minishell, and xv6 regression.
"""

import os
import re
import select
import shutil
import subprocess
import sys
import time

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))

FORBIDDEN_HEADERS = re.compile(
    r"^\s*#\s*include\s*<(pthread|sys/mman|sys/wait|sys/stat|signal|readline/readline|readline/history)\.h>",
    re.MULTILINE,
)


def run_cmd(cmd, cwd=ROOT, timeout=60):
    return subprocess.run(
        cmd,
        cwd=cwd,
        stdout=subprocess.PIPE,
        stderr=subprocess.STDOUT,
        text=True,
        timeout=timeout,
    )


def gate_topology():
    errors = []

    # 1. Ensure kernel/ has zero modifications vs origin/riscv
    diff = run_cmd(["git", "diff", "--name-only", "origin/riscv", "--", "kernel/"])
    if diff.returncode != 0:
        errors.append(f"git diff failed: {diff.stdout.strip()}")
    elif diff.stdout.strip():
        errors.append(f"Unauthorized kernel/ modifications:\n{diff.stdout.strip()}")

    # 2. Scan user/my_malloc and user/minishell for forbidden host headers
    for base in ("user/my_malloc", "user/minishell"):
        base_path = os.path.join(ROOT, base)
        if not os.path.isdir(base_path):
            errors.append(f"Missing directory: {base}")
            continue
        for dirpath, _, filenames in os.walk(base_path):
            for fn in filenames:
                if not fn.endswith((".c", ".h")):
                    continue
                fp = os.path.join(dirpath, fn)
                with open(fp, "r", encoding="utf-8", errors="ignore") as f:
                    content = f.read()
                for m in FORBIDDEN_HEADERS.finditer(content):
                    rel = os.path.relpath(fp, ROOT)
                    errors.append(f"Forbidden host header in {rel}: {m.group(0).strip()}")

    return (len(errors) == 0, "\n".join(errors) if errors else "kernel/ untouched, 0 forbidden host headers")


def gate_format():
    cf = shutil.which("clang-format")
    if not cf:
        if os.environ.get("CI"):
            return (False, "clang-format is required in CI but not installed")
        return (True, "clang-format not installed locally (enforced in CI)")

    # Check xv6-native C files modified or added in top-level kernel/ and user/
    targets = []
    diff = run_cmd(["git", "diff", "--name-only", "origin/riscv", "--", "kernel/", "user/"])
    if diff.returncode == 0:
        for rel in diff.stdout.splitlines():
            rel = rel.strip()
            # Keep 42 Norminette-formatted subtrees (my_malloc/minishell) excluded from xv6 clang-format
            if rel.startswith(("user/my_malloc/", "user/minishell/")):
                continue
            if rel.endswith((".c", ".h")) and os.path.isfile(os.path.join(ROOT, rel)):
                targets.append(rel)
    if "user/malloctest.c" not in targets and os.path.isfile(os.path.join(ROOT, "user/malloctest.c")):
        targets.append("user/malloctest.c")

    if not targets:
        return (True, "No xv6 C/H files to format-check")

    res = run_cmd([cf, "--dry-run", "--Werror"] + targets)
    if res.returncode != 0:
        tail = "\n".join(res.stdout.splitlines()[-20:])
        return (False, f"clang-format violations found (run `make fmt`):\n{tail}")
    return (True, f"clang-format passed ({len(targets)} file(s): {', '.join(targets)})")


def gate_build():
    res = run_cmd(["make", "kernel/kernel", "fs.img"], timeout=120)
    if res.returncode != 0:
        tail = "\n".join(res.stdout.splitlines()[-25:])
        return (False, f"Build failed:\n{tail}")
    return (True, "kernel/kernel and fs.img built cleanly with -Wall -Werror")


def read_until(proc, needle, timeout=15.0):
    buf = ""
    deadline = time.time() + timeout
    fd = proc.stdout.fileno()
    while time.time() < deadline:
        remaining = max(0.05, deadline - time.time())
        rlist, _, _ = select.select([fd], [], [], remaining)
        if not rlist:
            continue
        chunk = os.read(fd, 4096)
        if not chunk:
            break
        buf += chunk.decode("utf-8", errors="replace")
        if needle in buf:
            return (True, buf)
    return (False, buf)


def gate_runtime():
    qemu_cmd = [
        "qemu-system-riscv64",
        "-machine", "virt",
        "-bios", "none",
        "-kernel", "kernel/kernel",
        "-m", "128M",
        "-smp", "3",
        "-nographic",
        "-global", "virtio-mmio.force-legacy=false",
        "-drive", "file=fs.img,if=none,format=raw,id=x0",
        "-device", "virtio-blk-device,drive=x0,bus=virtio-mmio-bus.0",
    ]
    proc = subprocess.Popen(
        qemu_cmd,
        cwd=ROOT,
        stdin=subprocess.PIPE,
        stdout=subprocess.PIPE,
        stderr=subprocess.STDOUT,
    )
    checks = []
    try:
        ok, out = read_until(proc, "$ ", timeout=15.0)
        if not ok:
            return (False, f"xv6 failed to boot to shell prompt.\nOutput:\n{out[-500:]}")

        # 1. malloctest
        proc.stdin.write(b"malloctest\n")
        proc.stdin.flush()
        ok, out = read_until(proc, "$ ", timeout=10.0)
        if not ok or "MALLOCTEST PASS" not in out or "TINY :" not in out:
            return (False, f"malloctest failed.\nOutput:\n{out}")
        checks.append("malloctest (TINY/SMALL/LARGE/calloc/realloc/show_alloc_mem)")

        # 2. minishell
        proc.stdin.write(b"minishell\n")
        proc.stdin.flush()
        ok, out = read_until(proc, " $ ", timeout=10.0)
        if not ok:
            return (False, f"minishell failed to start.\nOutput:\n{out}")

        ms_tests = [
            ("echo hello-from-minishell\n", "hello-from-minishell", "echo builtin"),
            ("export FOO=xv6rocks\n", " $ ", "export builtin"),
            ("echo $FOO\n", "xv6rocks", "env expansion"),
            ("echo pipe test | wc\n", "1 2 10", "pipe"),
            ("echo redir-ok > ms_out.txt\n", " $ ", "redirect out"),
            ("cat < ms_out.txt\n", "redir-ok", "redirect in"),
            ("pwd\n", "/", "pwd builtin"),
        ]
        for cmd, expected, label in ms_tests:
            proc.stdin.write(cmd.encode("utf-8"))
            proc.stdin.flush()
            ok, out = read_until(proc, expected, timeout=10.0)
            if not ok:
                return (False, f"minishell test '{label}' failed (expected '{expected}').\nOutput:\n{out}")
            if expected != " $ ":
                read_until(proc, " $ ", timeout=5.0)
            checks.append(f"minishell:{label}")

        proc.stdin.write(b"exit\n")
        proc.stdin.flush()
        ok, out = read_until(proc, "$ ", timeout=10.0)
        if not ok:
            return (False, f"minishell failed to exit cleanly.\nOutput:\n{out}")

        # 3. Regression check
        proc.stdin.write(b"cat README\n")
        proc.stdin.flush()
        ok, out = read_until(proc, "xv6", timeout=10.0)
        if not ok:
            return (False, f"xv6 regression check (cat README) failed.\nOutput:\n{out}")
        checks.append("xv6 regression (cat README)")

        return (True, "Passed: " + ", ".join(checks))
    finally:
        proc.terminate()
        try:
            proc.wait(timeout=3)
        except subprocess.TimeoutExpired:
            proc.kill()


def main():
    gates = [
        ("Gate 1: Topology & Isolation", gate_topology),
        ("Gate 2: Code Format (clang-format)", gate_format),
        ("Gate 3: Static Build (-Wall -Werror)", gate_build),
        ("Gate 4: QEMU Runtime Verification", gate_runtime),
    ]
    all_pass = True
    print("=" * 64)
    print("xv6-riscv Deterministic Merge Gate Report")
    print("=" * 64)
    for name, fn in gates:
        ok, detail = fn()
        status = "PASS" if ok else "FAIL"
        print(f"[{status}] {name}")
        for line in detail.splitlines():
            print(f"       {line}")
        if not ok:
            all_pass = False
    print("=" * 64)
    print("DECISION:", "MERGE ALLOWED (ALL GATES PASSED)" if all_pass else "MERGE BLOCKED")
    sys.exit(0 if all_pass else 1)


if __name__ == "__main__":
    main()
