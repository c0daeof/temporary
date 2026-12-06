#!/usr/bin/env python3
"""Windows x64 DLL resolver and production package publisher.

The packager discovers ordinary and delay-load imports recursively, resolves
ordinary DLLs only from approved search directories, validates PE32+ x86-64
architecture and closure, and publishes a validated staging directory using a
persistent flock lock with backup/recovery. ZIP creation is intentionally not
provided.
"""

from __future__ import annotations

import argparse
import fcntl
import hashlib
import json
import os
import re
import shutil
import stat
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


def _rva_to_offset(rva: int, sections: list[tuple[int, int, int, int]],
                   file_size: int) -> int:
    for virtual_address, virtual_size, raw_pointer, raw_size in sections:
        span = max(virtual_size, raw_size)
        if virtual_address <= rva < virtual_address + span:
            offset = raw_pointer + (rva - virtual_address)
            if offset >= file_size:
                raise ResolverError(f"RVA 0x{rva:x} points past EOF")
            return offset
    raise ResolverError(f"RVA 0x{rva:x} is not mapped by any PE section")


def read_delay_imports(path: Path) -> list[str]:
    data = path.read_bytes()
    if len(data) < 0x40 or data[:2] != b"MZ":
        raise ResolverError(f"not a PE file (missing MZ header): {path}")
    pe_offset = int.from_bytes(data[0x3C:0x40], "little")
    if pe_offset + 24 > len(data):
        raise ResolverError(f"truncated PE header: {path}")
    if data[pe_offset:pe_offset + 4] != b"PE\0\0":
        raise ResolverError(f"not a PE file (missing PE signature): {path}")
    number_of_sections = int.from_bytes(data[pe_offset + 6:pe_offset + 8], "little")
    size_of_optional_header = int.from_bytes(
        data[pe_offset + 20:pe_offset + 22], "little")
    optional = pe_offset + 24
    if optional + 2 > len(data):
        raise ResolverError(f"truncated PE optional header: {path}")
    magic = int.from_bytes(data[optional:optional + 2], "little")
    if magic != PE32_PLUS_MAGIC:
        raise ResolverError(f"delay-load parser requires PE32+: {path}")
    data_directory = optional + 112
    entry = data_directory + 13 * 8
    if entry + 8 > optional + size_of_optional_header:
        raise ResolverError(f"PE delay-import directory is not present: {path}")
    delay_rva = int.from_bytes(data[entry:entry + 4], "little")
    delay_size = int.from_bytes(data[entry + 4:entry + 8], "little")
    if delay_rva == 0 or delay_size == 0:
        return []

    section_table = optional + size_of_optional_header
    sections: list[tuple[int, int, int, int]] = []
    for index in range(number_of_sections):
        base = section_table + index * 40
        if base + 40 > len(data):
            raise ResolverError(f"truncated PE section table: {path}")
        virtual_size = int.from_bytes(data[base + 8:base + 12], "little")
        virtual_address = int.from_bytes(data[base + 12:base + 16], "little")
        raw_size = int.from_bytes(data[base + 16:base + 20], "little")
        raw_pointer = int.from_bytes(data[base + 20:base + 24], "little")
        sections.append((virtual_address, virtual_size, raw_pointer, raw_size))

    descriptor_offset = _rva_to_offset(delay_rva, sections, len(data))
    names: list[str] = []
    seen: set[int] = set()
    for _ in range(4096):
        if descriptor_offset in seen:
            raise ResolverError(f"cyclic PE delay-import descriptors: {path}")
        seen.add(descriptor_offset)
        if descriptor_offset + 32 > len(data):
            raise ResolverError(f"truncated PE delay-import descriptor: {path}")
        descriptor = data[descriptor_offset:descriptor_offset + 32]
        fields = [int.from_bytes(descriptor[i:i + 4], "little")
                  for i in range(0, 32, 4)]
        if all(field == 0 for field in fields):
            return names
        attributes = fields[0]
        name_value = fields[1]
        if attributes & 1:
            name_rva = name_value
        else:
            image_base = int.from_bytes(data[optional + 24:optional + 32],
                                        "little")
            if name_value < image_base:
                raise ResolverError(
                    f"invalid VA-based delay-import name: {path}")
            name_rva = name_value - image_base
        name_offset = _rva_to_offset(name_rva, sections, len(data))
        end = data.find(b"\0", name_offset, min(len(data), name_offset + 4096))
        if end < 0:
            raise ResolverError(f"unterminated delay-import DLL name: {path}")
        name = data[name_offset:end].decode("ascii", errors="strict")
        if not _safe_dll_name(name):
            raise ResolverError(f"unsafe delay-import DLL name: {name!r}")
        names.append(name)
        descriptor_offset += 32
    raise ResolverError(f"delay-import descriptor table is not terminated: {path}")


def read_all_imports(path: Path, objdump: str) -> list[tuple[str, str]]:
    imports = [(name, "import") for name in read_imports(path, objdump)]
    imports.extend((name, "delay-load") for name in read_delay_imports(path))
    return imports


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
    output_name: str | None = None,
) -> dict[str, object]:
    exe = exe.resolve()
    root_name = output_name or exe.name
    if not _safe_dll_name(root_name):
        raise ResolverError(f"unsafe output executable name: {root_name!r}")
    root_info = inspect_pe(exe, objdump)
    root_dest = staging / root_name
    shutil.copy2(exe, root_dest)

    discovered: dict[str, Path] = {root_name.lower(): root_dest}
    source_to_dest: dict[Path, Path] = {exe: root_dest}
    dependencies: dict[str, list[str]] = {root_name: []}
    system_imports: set[str] = set()
    api_set_imports: set[str] = set()
    records: list[DependencyRecord] = []
    queue: deque[tuple[Path, list[str]]] = deque([(root_dest, [root_name])])

    while queue:
        current, chain = queue.popleft()
        dependencies.setdefault(chain[-1], [])
        for imported, import_kind in read_all_imports(current, objdump):
            key = imported.lower()
            if key in system_dlls:
                system_imports.add(imported)
                dependencies[chain[-1]].append(f"system:{imported}")
                continue
            if is_api_set(imported):
                api_set_imports.add(imported)
                dependencies[chain[-1]].append(f"api-set:{imported}")
                continue

            chain_text = " -> ".join(chain + [f"{imported} ({import_kind})"])
            if key in discovered:
                dependencies[chain[-1]].append(imported)
                continue

            found = _find_in_allowed_dirs(imported, search_dirs)
            if found is None:
                raise ResolverError(
                    f"missing dependency {imported} ({import_kind})\n"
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
                    chain=chain + [f"{imported} ({import_kind})"],
                    category=import_kind,
                )
            )
            dependencies[chain[-1]].append(imported)
            queue.append((destination, chain + [imported]))

    records.sort(key=lambda item: item.name.lower())
    return {
        "root": root_name,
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
        for imported, import_kind in read_all_imports(path, objdump):
            key = imported.lower()
            if key in system_dlls or is_api_set(imported):
                continue
            if key not in pe_files:
                raise ResolverError(
                    f"unresolved {import_kind} dependency after staging: "
                    f"{imported} (imported by {name})"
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
        "schema": "neuralworld.windows-package.v1",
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


def _acquire_lock(dist_root: Path) -> int:
    lock_path = dist_root / ".package-windows.lock"
    if lock_path.is_symlink():
        raise ResolverError(f"refusing symlink lock path: {lock_path}")
    try:
        descriptor = os.open(lock_path,
                             os.O_CREAT | os.O_RDWR | os.O_NOFOLLOW, 0o600)
    except OSError as error:
        raise ResolverError(f"cannot open packaging lock {lock_path}: {error}") from error
    try:
        fcntl.flock(descriptor, fcntl.LOCK_EX | fcntl.LOCK_NB)
    except BlockingIOError as error:
        os.close(descriptor)
        raise ResolverError(
            f"packaging lock is held by another process: {lock_path}") from error
    except Exception:
        os.close(descriptor)
        raise
    try:
        if not stat.S_ISREG(os.fstat(descriptor).st_mode):
            raise ResolverError(f"packaging lock is not a regular file: {lock_path}")
        os.ftruncate(descriptor, 0)
        os.write(descriptor, f"pid={os.getpid()}\n".encode("ascii"))
    except Exception:
        os.close(descriptor)
        raise
    return descriptor


def _release_lock(descriptor: int) -> None:
    try:
        fcntl.flock(descriptor, fcntl.LOCK_UN)
    finally:
        os.close(descriptor)


def _remove_generated_dir(path: Path) -> None:
    if path.is_symlink():
        raise ResolverError(f"refusing to remove symlink: {path}")
    if not path.is_dir():
        raise ResolverError(f"generated path is not a directory: {path}")
    shutil.rmtree(path)


def _recover_published(
    dist_root: Path,
    published: Path,
    root_name: str,
    system_dlls: set[str],
    objdump: str,
) -> None:
    staging_entries = sorted(
        path for path in dist_root.iterdir()
        if path.name.startswith(".windows-x64-staging-"))
    backup_entries = sorted(
        path for path in dist_root.iterdir()
        if path.name.startswith(".windows-x64-backup-"))

    for path in staging_entries + backup_entries:
        if path.is_symlink():
            raise ResolverError(f"refusing symlink generated path: {path}")
    if len(staging_entries) > 1 or len(backup_entries) > 1:
        raise ResolverError(
            "ambiguous packaging recovery: multiple staging/backup directories")
    if published.is_symlink():
        raise ResolverError(f"refusing symlink package path: {published}")
    if published.exists() and not published.is_dir():
        raise ResolverError(f"published package is not a directory: {published}")

    staging = staging_entries[0] if staging_entries else None
    backup = backup_entries[0] if backup_entries else None
    if backup is not None and published.exists() and staging is not None:
        raise ResolverError(
            "ambiguous packaging recovery: published, backup and staging coexist")
    if backup is not None and published.exists():
        try:
            validate_package(published, root_name, system_dlls, objdump)
        except ResolverError as error:
            raise ResolverError(
                "cannot recover backup: published package is invalid; "
                "nothing was deleted") from error
        _remove_generated_dir(backup)
        return
    if backup is not None and not published.exists():
        backup.rename(published)
        if staging is not None:
            _remove_generated_dir(staging)
        return
    if staging is not None:
        _remove_generated_dir(staging)


def package(
    exe: Path,
    dist_root: Path,
    package_name: str,
    manifest_name: str,
    search_dirs: list[Path],
    system_dlls_path: Path,
    objdump: str,
    output_name: str | None = None,
) -> Path:
    if not package_name or "/" in package_name or "\\" in package_name:
        raise ResolverError(f"invalid package name: {package_name!r}")
    if not manifest_name or "/" in manifest_name or "\\" in manifest_name:
        raise ResolverError(f"invalid manifest name: {manifest_name!r}")
    root_name = output_name or exe.name
    if not _safe_dll_name(root_name):
        raise ResolverError(f"unsafe output executable name: {root_name!r}")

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

    lock_descriptor = _acquire_lock(dist_root)
    preserve_staging = False
    staging: Path | None = None
    try:
        _recover_published(dist_root, published, root_name, system_dlls, objdump)
        staging = Path(tempfile.mkdtemp(
            prefix=".windows-x64-staging-", dir=dist_root))
        backup: Path | None = None
        resolution = resolve_into_staging(
            exe=exe,
            staging=staging,
            search_dirs=canonical_dirs,
            system_dlls=system_dlls,
            objdump=objdump,
            output_name=root_name,
        )
        validate_package(staging, str(resolution["root"]), system_dlls, objdump)
        write_manifest(staging, manifest_name, resolution)

        if published.exists():
            backup = dist_root / f".windows-x64-backup-{os.getpid()}"
            if backup.exists():
                raise ResolverError(
                    f"backup path already exists: {backup}; refusing to overwrite")
            published.rename(backup)
        try:
            staging.rename(published)
            staging = None
        except Exception:
            if published.exists():
                _remove_generated_dir(published)
            if backup is not None and backup.exists():
                try:
                    backup.rename(published)
                except Exception:
                    preserve_staging = True
                    raise
            raise
        if backup is not None and backup.exists():
            _remove_generated_dir(backup)
        return published
    except Exception:
        if staging is not None and staging.exists() and not preserve_staging:
            _remove_generated_dir(staging)
        raise
    finally:
        _release_lock(lock_descriptor)


def audit(exe: Path, objdump: str) -> dict[str, object]:
    info = inspect_pe(exe, objdump)
    return {
        "path": str(info.path),
        "file_format": info.file_format,
        "machine": f"0x{info.machine:04x}",
        "magic": f"0x{info.magic:03x}",
        "pe32_plus_x86_64": info.is_x86_64,
        "imports": read_imports(info.path, objdump),
        "delay_imports": read_delay_imports(info.path),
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
    parser.add_argument("--output-name")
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
            output_name=args.output_name,
        )
        print(f"published: {published}")
        return 0
    except ResolverError as error:
        print(f"resolver error: {error}", file=sys.stderr)
        return 1


if __name__ == "__main__":
    raise SystemExit(main())
