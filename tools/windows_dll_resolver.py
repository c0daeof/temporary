#!/usr/bin/env python3
"""Temporary Stage 02.7.1 Windows DLL resolver proof.

This is deliberately smaller than the production packager: no lock, recovery,
delay-load parsing, or final system-DLL policy. It proves recursive ordinary
import discovery, x86-64 PE validation, deduplication, safe staging, and
publication only after validation.
"""

from __future__ import annotations

import argparse
import hashlib
import json
import os
import re
import shutil
import subprocess
import sys
import tempfile
from collections import deque
from dataclasses import dataclass
from pathlib import Path

API_SET_RE = re.compile(r"^(?:api|ext)-ms-win-[a-z0-9-]+\.dll$", re.IGNORECASE)
DLL_NAME_RE = re.compile(r"^\s*DLL Name:\s*(\S+)\s*$")
MACHINE_X86_64 = 0x8664
PE32_PLUS_MAGIC = 0x20B
PE32_MAGIC = 0x10B


class ResolverError(RuntimeError):
    pass


@dataclass(frozen=True)
class PEInfo:
    path: Path
    machine: int
    magic: int
    file_format: str

    @property
    def is_x86_64(self) -> bool:
        return self.machine == MACHINE_X86_64 and self.magic == PE32_PLUS_MAGIC


def _read_headers(path: Path) -> tuple[int, int]:
    data = path.read_bytes()
    if len(data) < 0x40 or data[:2] != b"MZ":
        raise ResolverError(f"not a PE file (missing MZ header): {path}")
    pe_offset = int.from_bytes(data[0x3C:0x40], "little")
    if pe_offset + 24 > len(data):
        raise ResolverError(f"truncated PE header: {path}")
    if data[pe_offset:pe_offset + 4] != b"PE\0\0":
        raise ResolverError(f"not a PE file (missing PE signature): {path}")
    machine = int.from_bytes(data[pe_offset + 4:pe_offset + 6], "little")
    optional_header = pe_offset + 24
    if optional_header + 2 > len(data):
        raise ResolverError(f"truncated PE optional header: {path}")
    magic = int.from_bytes(data[optional_header:optional_header + 2], "little")
    return machine, magic


def inspect_pe(path: Path, objdump: str) -> PEInfo:
    path = path.resolve()
    if not path.is_file():
        raise ResolverError(f"PE file not found: {path}")
    machine, magic = _read_headers(path)
    if machine != MACHINE_X86_64 or magic != PE32_PLUS_MAGIC:
        raise ResolverError(
            f"incompatible PE architecture: {path.name} "
            f"(machine=0x{machine:04x}, magic=0x{magic:03x}); "
            "expected machine=0x8664, PE32+ (0x20b)"
        )
    result = subprocess.run(
        [objdump, "-f", str(path)],
        check=False,
        text=True,
        stdout=subprocess.PIPE,
        stderr=subprocess.PIPE,
    )
    if result.returncode != 0:
        raise ResolverError(f"objdump failed for {path}: {result.stderr.strip()}")
    file_format = ""
    for line in result.stdout.splitlines():
        marker = "file format "
        if marker in line:
            file_format = line.split(marker, 1)[1].strip()
            break
    if not file_format:
        raise ResolverError(f"objdump did not report a file format for {path}")
    info = PEInfo(path=path, machine=machine, magic=magic, file_format=file_format)
    if not info.is_x86_64:
        raise ResolverError(
            f"incompatible PE architecture: {path.name} "
            f"(machine=0x{machine:04x}, magic=0x{magic:03x}); "
            "expected machine=0x8664, PE32+ (0x20b)"
        )
    if file_format not in {"pei-x86-64", "pe-x86-64"}:
        raise ResolverError(
            f"unexpected objdump format '{file_format}' for {path.name}; "
            "expected pei-x86-64"
        )
    return info


def read_imports(path: Path, objdump: str) -> list[str]:
    result = subprocess.run(
        [objdump, "-p", str(path)],
        check=False,
        text=True,
        stdout=subprocess.PIPE,
        stderr=subprocess.PIPE,
    )
    if result.returncode != 0:
        raise ResolverError(f"objdump -p failed for {path}: {result.stderr.strip()}")
    imports: list[str] = []
    for line in result.stdout.splitlines():
        match = DLL_NAME_RE.match(line)
        if match:
            imports.append(match.group(1))
    return imports


def load_system_dlls(path: Path) -> set[str]:
    names: set[str] = set()
    for raw_line in path.read_text(encoding="utf-8").splitlines():
        line = raw_line.strip()
        if not line or line.startswith("#"):
            continue
        names.add(line.lower())
    if not names:
        raise ResolverError(f"system DLL allowlist is empty: {path}")
    return names


def is_api_set(name: str) -> bool:
    return bool(API_SET_RE.match(name))


def _safe_dll_name(name: str) -> bool:
    return bool(name) and "/" not in name and "\\" not in name and ".." not in name


def _is_within(candidate: Path, root: Path) -> bool:
    try:
        candidate.relative_to(root)
        return True
    except ValueError:
        return False


def _find_in_allowed_dirs(name: str, search_dirs: list[Path]) -> Path | None:
    if not _safe_dll_name(name):
        raise ResolverError(f"unsafe DLL import name: {name!r}")
    for root in search_dirs:
        candidate = (root / name).resolve()
        if _is_within(candidate, root.resolve()) and candidate.is_file():
            return candidate
    return None


def _sha256(path: Path) -> str:
    digest = hashlib.sha256()
    with path.open("rb") as handle:
        for chunk in iter(lambda: handle.read(1024 * 1024), b""):
            digest.update(chunk)
    return digest.hexdigest()


@dataclass
class DependencyRecord:
    name: str
    source: Path
    chain: list[str]
    category: str


def resolve_into_staging(
    exe: Path,
    staging: Path,
    search_dirs: list[Path],
    system_dlls: set[str],
    objdump: str,
) -> dict[str, object]:
    exe = exe.resolve()
    root_info = inspect_pe(exe, objdump)
    root_dest = staging / exe.name
    shutil.copy2(exe, root_dest)

    discovered: dict[str, Path] = {exe.name.lower(): root_dest}
    source_to_dest: dict[Path, Path] = {exe: root_dest}
    dependencies: dict[str, list[str]] = {exe.name: []}
    system_imports: set[str] = set()
    api_set_imports: set[str] = set()
    records: list[DependencyRecord] = []
    queue: deque[tuple[Path, list[str]]] = deque([(root_dest, [exe.name])])

    while queue:
        current, chain = queue.popleft()
        dependencies.setdefault(chain[-1], [])
        for imported in read_imports(current, objdump):
            key = imported.lower()
            if key in system_dlls:
                system_imports.add(imported)
                dependencies[chain[-1]].append(f"system:{imported}")
                continue
            if is_api_set(imported):
                api_set_imports.add(imported)
                dependencies[chain[-1]].append(f"api-set:{imported}")
                continue

            chain_text = " -> ".join(chain + [imported])
            if key in discovered:
                dependencies[chain[-1]].append(imported)
                continue

            found = _find_in_allowed_dirs(imported, search_dirs)
            if found is None:
                raise ResolverError(
                    f"missing dependency {imported}\n"
                    f"  chain: {chain_text}\n"
                    f"  searched only: {', '.join(str(d) for d in search_dirs)}"
                )
            info = inspect_pe(found, objdump)
            if info.path in source_to_dest:
                discovered[key] = source_to_dest[info.path]
                dependencies[chain[-1]].append(imported)
                continue

            destination = staging / imported
            if destination.exists():
                raise ResolverError(
                    f"case-insensitive DLL name collision in staging: {imported}")
            shutil.copy2(found, destination)
            discovered[key] = destination
            source_to_dest[info.path] = destination
            records.append(
                DependencyRecord(
                    name=imported,
                    source=info.path,
                    chain=chain + [imported],
                    category="ordinary",
                )
            )
            dependencies[chain[-1]].append(imported)
            queue.append((destination, chain + [imported]))

    records.sort(key=lambda item: item.name.lower())
    return {
        "root": exe.name,
        "root_info": root_info,
        "records": records,
        "system_imports": sorted(system_imports, key=str.lower),
        "api_set_imports": sorted(api_set_imports, key=str.lower),
        "dependencies": {key: dependencies[key] for key in sorted(dependencies, key=str.lower)},
    }


def validate_package(
    staging: Path,
    root_name: str,
    system_dlls: set[str],
    objdump: str,
) -> None:
    root = staging / root_name
    if not root.is_file():
        raise ResolverError(f"package root missing: {root_name}")

    pe_files: dict[str, Path] = {}
    for path in sorted(staging.iterdir()):
        if not path.is_file():
            continue
        if path.suffix.lower() not in {".exe", ".dll"}:
            continue
        inspect_pe(path, objdump)
        pe_files[path.name.lower()] = path

    for name, path in pe_files.items():
        for imported in read_imports(path, objdump):
            key = imported.lower()
            if key in system_dlls or is_api_set(imported):
                continue
            if key not in pe_files:
                raise ResolverError(
                    f"unresolved dependency after staging: {imported} "
                    f"(imported by {name})"
                )


def write_manifest(
    staging: Path,
    manifest_name: str,
    resolution: dict[str, object],
) -> None:
    records = resolution["records"]
    assert isinstance(records, list)
    file_entries = []
    for path in sorted(staging.iterdir(), key=lambda p: p.name.lower()):
        if not path.is_file() or path.name == manifest_name:
            continue
        file_entries.append(
            {
                "name": path.name,
                "size": path.stat().st_size,
                "sha256": _sha256(path),
            }
        )
    manifest = {
        "schema": "neuralworld.stage-02.7.1-probe-package.v1",
        "root": resolution["root"],
        "files": file_entries,
        "ordinary_dependencies": [
            {
                "name": record.name,
                "category": record.category,
                "chain": record.chain,
            }
            for record in records
        ],
        "system_imports": resolution["system_imports"],
        "api_set_imports": resolution["api_set_imports"],
        "dependencies": resolution["dependencies"],
    }
    (staging / manifest_name).write_text(
        json.dumps(manifest, indent=2, sort_keys=True) + "\n",
        encoding="utf-8",
    )


def package(
    exe: Path,
    dist_root: Path,
    package_name: str,
    manifest_name: str,
    search_dirs: list[Path],
    system_dlls_path: Path,
    objdump: str,
) -> Path:
    if not package_name or "/" in package_name or "\\" in package_name:
        raise ResolverError(f"invalid package name: {package_name!r}")
    if not manifest_name or "/" in manifest_name or "\\" in manifest_name:
        raise ResolverError(f"invalid manifest name: {manifest_name!r}")

    system_dlls = load_system_dlls(system_dlls_path)
    dist_root = dist_root.resolve()
    dist_root.mkdir(parents=True, exist_ok=True)
    published = dist_root / package_name
    if published.is_symlink():
        try:
            link_target = os.readlink(published)
        except OSError:
            link_target = "<unreadable>"
        raise ResolverError(
            f"refusing symlink package path: {published} -> {link_target}")


    canonical_dirs = []
    for directory in search_dirs:
        resolved = directory.resolve()
        if not resolved.is_dir():
            raise ResolverError(f"search directory does not exist: {directory}")
        canonical_dirs.append(resolved)
    if not canonical_dirs:
        raise ResolverError("no allowed search directories were provided")

    staging = Path(tempfile.mkdtemp(prefix=".probe-staging-", dir=dist_root))
    backup: Path | None = None
    try:
        resolution = resolve_into_staging(
            exe=exe,
            staging=staging,
            search_dirs=canonical_dirs,
            system_dlls=system_dlls,
            objdump=objdump,
        )
        validate_package(staging, str(resolution["root"]), system_dlls, objdump)
        write_manifest(staging, manifest_name, resolution)

        if published.exists():
            backup = dist_root / f".probe-backup-{os.getpid()}"
            if backup.exists():
                shutil.rmtree(backup)
            if not published.is_dir():
                raise ResolverError(f"published package is not a directory: {published}")
            published.rename(backup)
        try:
            staging.rename(published)
        except Exception:
            if published.exists():
                shutil.rmtree(published)
            if backup is not None and backup.exists():
                backup.rename(published)
            raise
        if backup is not None and backup.exists():
            shutil.rmtree(backup)
        return published
    except Exception:
        if staging.exists():
            shutil.rmtree(staging)
        raise


def audit(exe: Path, objdump: str) -> dict[str, object]:
    info = inspect_pe(exe, objdump)
    return {
        "path": str(info.path),
        "file_format": info.file_format,
        "machine": f"0x{info.machine:04x}",
        "magic": f"0x{info.magic:03x}",
        "pe32_plus_x86_64": info.is_x86_64,
        "imports": read_imports(info.path, objdump),
    }


def _build_parser() -> argparse.ArgumentParser:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--exe", required=True, type=Path)
    parser.add_argument("--objdump", default="x86_64-w64-mingw32-objdump")
    parser.add_argument("--audit", action="store_true")
    parser.add_argument("--search-dir", action="append", default=[], type=Path)
    parser.add_argument("--system-dlls", type=Path)
    parser.add_argument("--dist-root", type=Path)
    parser.add_argument("--package-name", default="windows-x64")
    parser.add_argument("--manifest-name", default="manifest.json")
    return parser


def main(argv: list[str] | None = None) -> int:
    args = _build_parser().parse_args(argv)
    try:
        if args.audit:
            print(json.dumps(audit(args.exe, args.objdump), indent=2, sort_keys=True))
            return 0
        if args.system_dlls is None or args.dist_root is None:
            raise ResolverError(
                "--system-dlls and --dist-root are required for packaging")
        published = package(
            exe=args.exe,
            dist_root=args.dist_root,
            package_name=args.package_name,
            manifest_name=args.manifest_name,
            search_dirs=args.search_dir,
            system_dlls_path=args.system_dlls,
            objdump=args.objdump,
        )
        print(f"published: {published}")
        return 0
    except ResolverError as error:
        print(f"resolver error: {error}", file=sys.stderr)
        return 1


if __name__ == "__main__":
    raise SystemExit(main())
