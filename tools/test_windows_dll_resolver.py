#!/usr/bin/env python3
"""Host-side tests for the temporary Stage 02.7.1 DLL resolver."""

from __future__ import annotations

import argparse
import importlib.util
import json
import os
import shutil
import subprocess
import sys
from pathlib import Path


def load_resolver(path: Path):
    spec = importlib.util.spec_from_file_location("nw_windows_dll_resolver", path)
    if spec is None or spec.loader is None:
        raise RuntimeError(f"cannot load resolver: {path}")
    module = importlib.util.module_from_spec(spec)
    sys.modules[spec.name] = module
    spec.loader.exec_module(module)
    return module


def check(condition: bool, message: str) -> None:
    if not condition:
        raise AssertionError(message)


def copy_payloads(probe_dir: Path, destination: Path, include_b: bool = True) -> None:
    destination.mkdir(parents=True, exist_ok=True)
    names = ["NeuralWorldProbe.exe", "A.dll", "C.dll"]
    if include_b:
        names.append("B.dll")
    for name in names:
        source = probe_dir / name
        check(source.is_file(), f"missing proof artifact: {source}")
        shutil.copy2(source, destination / name)


def make_fake_pe32(path: Path) -> None:
    data = bytearray(0x100)
    data[0:2] = b"MZ"
    data[0x3C:0x40] = (0x40).to_bytes(4, "little")
    data[0x40:0x44] = b"PE\0\0"
    data[0x44:0x46] = (0x014C).to_bytes(2, "little")
    data[0x58:0x5A] = (0x010B).to_bytes(2, "little")
    path.write_bytes(data)


def resolver_cli(
    args: argparse.Namespace,
    exe: Path,
    dist_root: Path,
    search_dirs: list[Path],
    cwd: Path | None = None,
    env: dict[str, str] | None = None,
    package_name: str = "windows-x64",
) -> subprocess.CompletedProcess[str]:
    command = [
        sys.executable,
        str(args.resolver),
        "--exe",
        str(exe),
        "--objdump",
        args.objdump,
        "--system-dlls",
        str(args.system_dlls),
        "--dist-root",
        str(dist_root),
        "--package-name",
        package_name,
    ]
    for directory in search_dirs:
        command.extend(["--search-dir", str(directory)])
    return subprocess.run(
        command,
        check=False,
        text=True,
        stdout=subprocess.PIPE,
        stderr=subprocess.PIPE,
        cwd=str(cwd) if cwd is not None else None,
        env=env,
    )


def assert_no_staging(dist_root: Path) -> None:
    leftovers = [
        p.name for p in dist_root.iterdir()
        if p.name.startswith(".probe-staging-") or
        p.name.startswith(".windows-x64-staging-")
    ]
    check(not leftovers, f"staging leftovers: {leftovers}")


def test_audit(args: argparse.Namespace, resolver) -> None:
    info = resolver.inspect_pe(args.probe, args.objdump)
    check(info.file_format in {"pei-x86-64", "pe-x86-64"}, "probe is not PE x86-64")
    check(info.machine == 0x8664, "probe machine is not 0x8664")
    check(info.magic == 0x20B, "probe is not PE32+")
    imports = {name.lower() for name in resolver.read_imports(args.probe, args.objdump)}
    check("a.dll" in imports and "c.dll" in imports, "probe imports A/C were not found")
    check("b.dll" not in imports, "probe should import B only transitively")
    a_imports = {n.lower() for n in resolver.read_imports(args.probe_dir / "A.dll", args.objdump)}
    c_imports = {n.lower() for n in resolver.read_imports(args.probe_dir / "C.dll", args.objdump)}
    b_imports = {n.lower() for n in resolver.read_imports(args.probe_dir / "B.dll", args.objdump)}
    check("b.dll" in a_imports, "A.dll does not import B.dll")
    check("b.dll" in c_imports, "C.dll does not import B.dll")
    check("libstdc++-6.dll" in b_imports, "B.dll does not import libstdc++ runtime")
    check("libgcc_s_seh-1.dll" in b_imports, "B.dll does not import libgcc runtime")
    print("PASS audit: PE32+ x86-64 and expected import graph")


def test_positive_and_stale(args: argparse.Namespace, work: Path) -> None:
    dist_root = work / "dist-positive"
    result = resolver_cli(
        args,
        args.probe,
        dist_root,
        [args.probe_dir, args.runtime_dir],
    )
    check(result.returncode == 0, f"positive packaging failed:\n{result.stderr}")
    published = dist_root / "windows-x64"
    expected = {
        "NeuralWorldProbe.exe",
        "A.dll",
        "B.dll",
        "C.dll",
        "libstdc++-6.dll",
        "libgcc_s_seh-1.dll",
        "libwinpthread-1.dll",
        "manifest.json",
    }
    actual = {p.name for p in published.iterdir()}
    check(actual == expected, f"unexpected package files: {sorted(actual)}")
    manifest = json.loads((published / "manifest.json").read_text(encoding="utf-8"))
    dependencies = manifest["dependencies"]
    check("A.dll" in dependencies["NeuralWorldProbe.exe"], "manifest missing probe->A")
    check("C.dll" in dependencies["NeuralWorldProbe.exe"], "manifest missing probe->C")
    check("B.dll" in dependencies["A.dll"], "manifest missing A->B")
    check("B.dll" in dependencies["C.dll"], "manifest missing C->B (shared transitive)")
    check(
        "libstdc++-6.dll" in dependencies["B.dll"],
        "manifest missing B->libstdc++",
    )
    check_no_system_copies = [
        name for name in actual
        if name.lower().startswith("api-ms-win-") or name.lower() == "kernel32.dll"
    ]
    check(not check_no_system_copies, "system/API-set DLL was copied into package")
    assert_no_staging(dist_root)

    stale = published / "stale-from-previous-build.dll"
    stale.write_bytes(b"stale")
    result = resolver_cli(
        args,
        args.probe,
        dist_root,
        [args.probe_dir, args.runtime_dir],
    )
    check(result.returncode == 0, f"repeat packaging failed:\n{result.stderr}")
    check(not stale.exists(), "stale file survived repeated packaging")
    check((published / "manifest.json").is_file(), "manifest missing after repackaging")
    print("PASS positive: recursive graph, dedup, runtime DLLs, stale cleanup")


def test_missing_and_search_restrictions(args: argparse.Namespace, work: Path) -> None:
    payload = work / "missing-payload"
    copy_payloads(args.probe_dir, payload, include_b=False)
    dist_root = work / "dist-missing"
    published = dist_root / "windows-x64"
    published.mkdir(parents=True)
    marker = published / "previous-package.marker"
    marker.write_text("keep", encoding="utf-8")

    hostile = work / "hostile-cwd"
    hostile.mkdir()
    shutil.copy2(args.probe_dir / "B.dll", hostile / "B.dll")
    env = os.environ.copy()
    env["PATH"] = str(hostile) + os.pathsep + env.get("PATH", "")

    result = resolver_cli(
        args,
        payload / "NeuralWorldProbe.exe",
        dist_root,
        [payload, args.runtime_dir],
        cwd=hostile,
        env=env,
    )
    check(result.returncode != 0, "missing B.dll was not rejected")
    check("missing dependency B.dll" in result.stderr, "missing diagnostic is unclear")
    check(marker.is_file(), "failed packaging modified the previous package")
    check(not (published / "NeuralWorldProbe.exe").exists(), "incomplete package was published")
    assert_no_staging(dist_root)
    print("PASS missing: fail-closed, no CWD/PATH search, previous package preserved")


def test_incompatible(args: argparse.Namespace, work: Path) -> None:
    payload = work / "incompatible-payload"
    copy_payloads(args.probe_dir, payload)
    make_fake_pe32(payload / "B.dll")
    dist_root = work / "dist-incompatible"
    published = dist_root / "windows-x64"
    published.mkdir(parents=True)
    marker = published / "previous-package.marker"
    marker.write_text("keep", encoding="utf-8")

    result = resolver_cli(
        args,
        payload / "NeuralWorldProbe.exe",
        dist_root,
        [payload, args.runtime_dir],
    )
    check(result.returncode != 0, "incompatible PE32 DLL was not rejected")
    check("incompatible PE architecture" in result.stderr, "architecture diagnostic is unclear")
    check(marker.is_file(), "failed packaging modified the previous package")
    assert_no_staging(dist_root)
    print("PASS incompatible: non-x86-64 DLL rejected before publication")


def test_symlink_published(args: argparse.Namespace, work: Path) -> None:
    for case_name, dangling in (("existing", False), ("dangling", True)):
        dist_root = work / f"dist-symlink-{case_name}"
        dist_root.mkdir(parents=True)
        published = dist_root / "windows-x64"
        target = work / f"symlink-target-{case_name}"
        if not dangling:
            target.mkdir()
            marker = target / "target-marker.txt"
            marker.write_text("do-not-touch", encoding="utf-8")
        os.symlink(target, published, target_is_directory=not dangling)
        check(published.is_symlink(), f"{case_name} symlink was not created")
        original_link = os.readlink(published)

        result = resolver_cli(
            args,
            args.probe,
            dist_root,
            [args.probe_dir, args.runtime_dir],
        )
        check(result.returncode != 0, f"{case_name} symlink was not rejected")
        check(
            "refusing symlink package path" in result.stderr,
            f"{case_name} symlink diagnostic is unclear:\n{result.stderr}",
        )
        check(published.is_symlink(), f"{case_name} symlink was modified or removed")
        check(
            os.readlink(published) == original_link,
            f"{case_name} symlink target string was modified",
        )
        if dangling:
            check(not target.exists(), "dangling symlink target was created")
        else:
            marker = target / "target-marker.txt"
            check(marker.is_file(), "symlink target contents were removed")
            check(
                marker.read_text(encoding="utf-8") == "do-not-touch",
                "symlink target contents were modified",
            )
            check(
                {p.name for p in target.iterdir()} == {"target-marker.txt"},
                "packaging wrote into the symlink target",
            )
        assert_no_staging(dist_root)
    print("PASS symlink: existing and dangling published symlinks rejected safely")


def test_cycle(args: argparse.Namespace, work: Path) -> None:
    dist_root = work / "dist-cycle"
    result = resolver_cli(
        args,
        args.cycle_a,
        dist_root,
        [args.cycle_a.parent, args.runtime_dir],
        package_name="cycle-package",
    )
    check(result.returncode == 0, f"cycle packaging failed:\n{result.stderr}")
    published = dist_root / "cycle-package"
    check((published / "CycleA.dll").is_file(), "CycleA.dll missing")
    check((published / "CycleB.dll").is_file(), "CycleB.dll missing")
    manifest = json.loads((published / "manifest.json").read_text(encoding="utf-8"))
    check("CycleA.dll" in manifest["dependencies"]["CycleB.dll"], "cycle edge missing")
    check("CycleB.dll" in manifest["dependencies"]["CycleA.dll"], "cycle edge missing")
    assert_no_staging(dist_root)
    print("PASS cycle: A.dll -> B.dll -> A.dll terminates and deduplicates")


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--resolver", required=True, type=Path)
    parser.add_argument("--objdump", required=True)
    parser.add_argument("--probe", required=True, type=Path)
    parser.add_argument("--probe-dir", required=True, type=Path)
    parser.add_argument("--cycle-a", required=True, type=Path)
    parser.add_argument("--cycle-b", required=True, type=Path)
    parser.add_argument("--runtime-dir", required=True, type=Path)
    parser.add_argument("--system-dlls", required=True, type=Path)
    parser.add_argument("--work-dir", required=True, type=Path)
    args = parser.parse_args(argv)

    resolver = load_resolver(args.resolver)
    if args.work_dir.exists():
        shutil.rmtree(args.work_dir)
    args.work_dir.mkdir(parents=True)
    try:
        test_audit(args, resolver)
        test_positive_and_stale(args, args.work_dir)
        test_missing_and_search_restrictions(args, args.work_dir)
        test_incompatible(args, args.work_dir)
        test_symlink_published(args, args.work_dir)
        test_cycle(args, args.work_dir)
    except AssertionError as error:
        print(f"FAIL: {error}", file=sys.stderr)
        return 1
    print("All temporary resolver tests passed.")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
