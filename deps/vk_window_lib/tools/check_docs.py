#!/usr/bin/env python3
"""Check public API names and version numbers against the documentation."""

from __future__ import annotations

import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
API_DOC = ROOT / "docs" / "API.md"
CHANGELOG = ROOT / "CHANGELOG.md"
CMAKE_FILE = ROOT / "CMakeLists.txt"
VERSION_HEADER = ROOT / "include" / "vk_window_lib" / "version.hpp"
CHINESE_HEADING = "\n## 中文"


def Fail(message: str) -> None:
    print(f"error: {message}", file=sys.stderr)
    raise SystemExit(1)


def StripComments(text: str) -> str:
    text = re.sub(r"/\*.*?\*/", "", text, flags=re.DOTALL)
    return re.sub(r"//[^\n]*", "", text)


def FindTypeBodies(text: str) -> list[tuple[str, str]]:
    """Return the kind and body of each top-level class or struct."""
    bodies: list[tuple[str, str]] = []
    for match in re.finditer(r"\b(class|struct)\s+[A-Za-z_]\w*\b[^;{]*\{", text):
        start = match.end() - 1
        depth = 0
        for index in range(start, len(text)):
            if text[index] == "{":
                depth += 1
            elif text[index] == "}":
                depth -= 1
                if depth == 0:
                    bodies.append((match.group(1), text[start + 1 : index]))
                    break
    return bodies


def CollectPublicNames() -> set[str]:
    names: set[str] = set()
    for header in sorted((ROOT / "include" / "vk_window_lib").glob("*.hpp")):
        text = StripComments(header.read_text(encoding="utf-8"))
        bodies = FindTypeBodies(text)
        masked = text
        for _, body in bodies:
            masked = masked.replace(body, "", 1)

        public_sections: list[str] = []
        for kind, body in bodies:
            public = kind == "struct"
            lines: list[str] = []
            for line in body.splitlines():
                stripped = line.strip()
                if stripped.startswith("public:"):
                    public = True
                    continue
                if stripped.startswith(("private:", "protected:")):
                    public = False
                    continue
                if public:
                    lines.append(line)
            public_sections.append("\n".join(lines))

        for match in re.finditer(r"\b([A-Z][A-Za-z0-9_]*)\s*\(", "\n".join(public_sections) + "\n" + masked):
            name = match.group(1)
            if not name.isupper():
                names.add(name)
    return names


def SplitHalves(path: Path) -> tuple[str, str]:
    text = path.read_text(encoding="utf-8")
    if CHINESE_HEADING not in text:
        Fail(f"{path.relative_to(ROOT)} must contain an English half followed by '## 中文'")
    english, chinese = text.split(CHINESE_HEADING, 1)
    return english, chinese


def RequireVersion(text: str, pattern: str, path: Path, label: str, expected: str) -> None:
    match = re.search(pattern, text, re.MULTILINE)
    if match is None:
        Fail(f"cannot read {label} from {path.relative_to(ROOT)}")
    if match.group(1) != expected:
        Fail(f"{path.relative_to(ROOT)} has {label} {match.group(1)}, expected {expected}")


def ReadVersion() -> str:
    text = VERSION_HEADER.read_text(encoding="utf-8")
    parts: list[str] = []
    for name in ("MAJOR", "MINOR", "PATCH"):
        match = re.search(rf"^#define VK_WINDOW_LIB_VERSION_{name} ([0-9]+)$", text, re.MULTILINE)
        if match is None:
            Fail(f"cannot read VK_WINDOW_LIB_VERSION_{name} from {VERSION_HEADER.relative_to(ROOT)}")
        parts.append(match.group(1))
    if re.search(r'kVersionString\s*=\s*"', text):
        Fail("kVersionString must be derived from the version macros")
    return ".".join(parts)


def main() -> int:
    version = ReadVersion()

    RequireVersion(
        CMAKE_FILE.read_text(encoding="utf-8"),
        r"^project\(vk_window_lib VERSION ([0-9]+\.[0-9]+\.[0-9]+)",
        CMAKE_FILE,
        "CMake project version",
        version,
    )

    english_changelog, chinese_changelog = SplitHalves(CHANGELOG)
    RequireVersion(english_changelog, r"^## ([0-9]+\.[0-9]+\.[0-9]+)$", CHANGELOG, "English changelog version", version)
    RequireVersion(chinese_changelog, r"^### ([0-9]+\.[0-9]+\.[0-9]+)$", CHANGELOG, "Chinese changelog version", version)

    english_api, chinese_api = SplitHalves(API_DOC)
    public_names = sorted(CollectPublicNames())
    missing_english = [name for name in public_names if name not in english_api]
    missing_chinese = [name for name in public_names if name not in chinese_api]
    if missing_english:
        Fail("public API names missing from the English API documentation: " + ", ".join(missing_english))
    if missing_chinese:
        Fail("public API names missing from the Chinese API documentation: " + ", ".join(missing_chinese))

    print(f"Checked {len(public_names)} public API names and version {version}.")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
