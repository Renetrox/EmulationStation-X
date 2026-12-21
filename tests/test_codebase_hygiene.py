#!/usr/bin/env python3
"""Check the source manifests and literal built-in resource references."""
import collections
import pathlib
import re
import unittest

ROOT = pathlib.Path(__file__).resolve().parents[1]
SOURCE_EXTENSIONS = {".c", ".cpp", ".h", ".hpp", ".rc"}
CMAKE_ENTRY = re.compile(r"\$\{CMAKE_CURRENT_SOURCE_DIR\}/(src/[^\s)]+)")
RESOURCE_LITERAL = re.compile(r'"(:/[^"\n]+\.[a-zA-Z0-9]{2,5})"')


class CodebaseHygiene(unittest.TestCase):
    def test_source_manifests_match_tree(self):
        for component in ("es-app", "es-core"):
            with self.subTest(component=component):
                root = ROOT / component
                cmake = (root / "CMakeLists.txt").read_text(encoding="utf-8")
                entries = CMAKE_ENTRY.findall(cmake)
                for suffix, extensions in (("HEADERS", {".h", ".hpp"}), ("SOURCES", {".c", ".cpp"})):
                    group = re.search(r"set\(\w+_" + suffix + r"\s*([\s\S]*?)\n\)", cmake)
                    self.assertIsNotNone(group, "Missing " + suffix + " manifest")
                    misplaced = [
                        name for name in CMAKE_ENTRY.findall(group.group(1))
                        if pathlib.Path(name).suffix not in extensions
                    ]
                    self.assertEqual(misplaced, [], "Incorrect " + suffix + " manifest entries")
                files = {
                    path.relative_to(root).as_posix()
                    for path in (root / "src").rglob("*")
                    if path.is_file() and path.suffix in SOURCE_EXTENSIONS
                }
                duplicates = [name for name, count in collections.Counter(entries).items() if count > 1]
                self.assertEqual(duplicates, [], "Duplicate CMake source entries")
                self.assertEqual(set(entries) - files, set(), "Manifest references missing files")
                self.assertEqual(files - set(entries), set(), "Unlisted source/header files")

    def test_literal_builtin_resources_exist(self):
        missing = []
        for component in ("es-app", "es-core"):
            for source in sorted((ROOT / component / "src").rglob("*")):
                if not source.is_file() or source.suffix not in {".cpp", ".h", ".hpp"}:
                    continue
                for i, line in enumerate(source.read_text(encoding="utf-8", errors="replace").splitlines(), 1):
                    for ref in RESOURCE_LITERAL.findall(line):
                        if not (ROOT / "resources" / ref[2:]).is_file():
                            missing.append(f"{source.relative_to(ROOT)}:{i}: {ref}")
        self.assertEqual(missing, [], "Missing literal built-in resources")


if __name__ == "__main__":
    unittest.main()
