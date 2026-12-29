"""Offline tests of the actual ES-X gather action and cache routing."""
import hashlib
import os
from pathlib import Path
import subprocess
import tempfile
import unittest
import xml.etree.ElementTree as ET

SCRIPT = Path(__file__).resolve().parents[1] / "resources/skyscraper-esx.sh"
LAUNCHER = "Mortal Kombat - Shaolin Monks.sh"
OTHER = "Unknown Game.sh"
PC_LAUNCHER = "Example PC Port.sh"

MOCK = r'''
#!/usr/bin/env python3
import hashlib
import os
from pathlib import Path
import sys
import xml.etree.ElementTree as ET

a = sys.argv[1:]
def arg(name):
    return a[a.index(name) + 1]

real_home = Path(os.environ["REAL_HOME"])
home = Path(os.environ["HOME"])
live_cache = real_home / "custom cache/ports"
trace = Path(os.environ["MOCK_TRACE"])
if "--cache" in a:
    assert arg("--cache") == "show"
    assert home == real_home
    print("Cache folder:     '\033[1;32m~/custom cache/ports\033[0m'")
    sys.exit(0)

if arg("-p") != "ports":
    assert home == real_home
    assert "--searchstem" not in a and "--includefrom" not in a
    assert arg("-s") == "screenscraper"
    with trace.open("a") as f:
        f.write("normal:" + arg("-p") + "\n")
    sys.exit(0)
assert arg("-p") == "ports"
assert arg("-s") == "screenscraper"
assert arg("-i") == str(real_home / "RetroPie/roms/ports")
assert "--searchstem" in a and arg("--searchstem") == "*.sh"
assert home != real_home
mapping = home / ".skyscraper/platforms_idmap_local.csv"
row = [line for line in mapping.read_text().splitlines() if line.startswith("ports,")]
assert len(row) == 1
system_id = row[0].split(",")[1]
paths = Path(arg("--includefrom")).read_text().splitlines()
assert all(Path(p).parent == real_home / "RetroPie/roms/ports" for p in paths)
target = Path(arg("-d"))
full = target == live_cache
with trace.open("a") as f:
    f.write(("full:" if full else "lookup:") + system_id + ":" + ",".join(Path(p).name for p in paths) + "\n")
config = Path(arg("-c")).read_text()
if full:
    assert Path(arg("-c")) == real_home / ".skyscraper/config.ini"
    assert 'artworkXml="artwork.xml"' in config
    # Simulate Skyscraper's resolution of artwork relative to the ini.
    assert (Path(arg("-c")).parent / "artwork.xml").is_file()
    assert "userCreds=\"example:fixture\"" in config
    assert arg("-g") == str(real_home / "RetroPie/roms/ports")
    assert arg("-o") == str(real_home / "RetroPie/roms/ports/media")
    assert system_id in ("135", "58")
else:
    assert "videos=\"false\"" in config

target.mkdir(parents=True, exist_ok=True)
db = target / "db.xml"
root = ET.parse(db).getroot() if db.is_file() else ET.Element("resources")
for p in paths:
    name = Path(p).name
    ident = hashlib.sha1(name.encode()).hexdigest()
    if system_id == "135":
        title = "Example PC Port" if name == "Example PC Port.sh" else "Mortal Kombat Deception"
        platform = "PC"
    elif system_id == "58" and name == "Mortal Kombat - Shaolin Monks.sh":
        title = "Mortal Kombat : Shaolin Monks"
        platform = "Playstation 2"
    else:
        continue
    if full:
        assert (system_id, name) in (("58", "Mortal Kombat - Shaolin Monks.sh"), ("135", "Example PC Port.sh"))
        ET.SubElement(root, "resource", id=ident, source="screenscraper", type="cover").text = "covers/screenscraper/" + ident
    ET.SubElement(root, "resource", id=ident, source="screenscraper", type="title").text = title
    ET.SubElement(root, "resource", id=ident, source="screenscraper", type="platform").text = platform
ET.ElementTree(root).write(db)
'''

class TestSmartGather(unittest.TestCase):
    def setUp(self):
        self.temp = tempfile.TemporaryDirectory()
        self.addCleanup(self.temp.cleanup)
        self.root = Path(self.temp.name)
        self.home = self.root / "home"
        self.cfg = self.home / ".skyscraper"
        self.ports = self.home / "RetroPie/roms/ports"
        self.live_cache = self.home / "custom cache/ports"
        self.bin = self.root / "bin"
        self.tmpdir = self.root / "tmp"
        self.trace = self.root / "trace"
        self.state = self.root / "state"
        for folder in (self.cfg, self.ports, self.live_cache, self.bin, self.tmpdir):
            folder.mkdir(parents=True)
        (self.ports / LAUNCHER).write_text("#!/bin/sh\n")
        (self.ports / OTHER).write_text("#!/bin/sh\n")
        (self.ports / "subfolder").mkdir()
        (self.ports / "subfolder/Helper.sh").write_text("#!/bin/sh\n")
        self.mapping = "folder,screenscraper_id,mobygames_id,tgdb_id\nports,135,3,1\n"
        (self.cfg / "platforms_idmap_local.csv").write_text(self.mapping)
        (self.cfg / "config.ini").write_text('[main]\ncacheFolder="~/custom cache"\nartworkXml="artwork.xml"\n[screenscraper]\nuserCreds="example:fixture"\n')
        (self.cfg / "artwork.xml").write_text("<artwork/>")
        binary = self.bin / "Skyscraper"
        binary.write_text(MOCK.lstrip())
        binary.chmod(0o755)

    def run_gather(self, only_missing="true", only_one=None, system="ports", expected_rc=0):
        env = {
            **os.environ,
            "HOME": str(self.home),
            "REAL_HOME": str(self.home),
            "TMPDIR": str(self.tmpdir),
            "PATH": str(self.bin) + ":" + os.environ["PATH"],
            "MOCK_TRACE": str(self.trace),
            "ESX_SKYSCRAPER_STATE_DIR": str(self.state),
            "ESX_PORTS_SYSTEM_IDS": "135 58",
        }
        if only_one:
            env["ESX_PORTS_TEST_LAUNCHER"] = only_one
        proc = subprocess.run(
            ["bash", str(SCRIPT), "gather", system, "es", "", "true", only_missing],
            env=env, capture_output=True, text=True,
        )
        self.assertEqual((self.cfg / "platforms_idmap_local.csv").read_text(), self.mapping)
        self.assertEqual(list(self.tmpdir.iterdir()), [])
        log = (self.state / "log").read_text()
        self.assertEqual(proc.returncode, expected_rc, log + proc.stderr)
        self.assertNotIn("example:fixture", log)
        self.assertEqual((self.state / "status").read_text().strip(),
                         ("done" if expected_rc == 0 else "error") + ":gather:" + system)
        return log

    def test_fallback_and_live_cache(self):
        log = self.run_gather()
        trace = self.trace.read_text()
        self.assertIn("lookup:135:", trace)
        self.assertIn("lookup:58:", trace)
        self.assertIn("full:58:" + LAUNCHER, trace)
        self.assertNotIn("full:135:", trace)
        self.assertNotIn("Helper.sh", trace)
        self.assertIn("PORTS_SMART_REJECT=" + LAUNCHER, log)
        self.assertIn("PORTS_SMART_UNRESOLVED=" + OTHER, log)
        root = ET.parse(self.live_cache / "db.xml").getroot()
        titles = [node.text for node in root.findall("resource") if node.get("type") == "title"]
        self.assertEqual(titles, ["Mortal Kombat : Shaolin Monks"])

    def test_mixed_platform_batch(self):
        (self.ports / PC_LAUNCHER).write_text("#!/bin/sh\n")
        self.run_gather()
        trace = self.trace.read_text().splitlines()
        self.assertIn("full:135:" + PC_LAUNCHER, trace)
        self.assertIn("full:58:" + LAUNCHER, trace)
        second_lookup = next(line for line in trace if line.startswith("lookup:58:"))
        self.assertNotIn(PC_LAUNCHER, second_lookup)
        self.assertNotIn(OTHER, "\n".join(line for line in trace if line.startswith("full:")))

    def test_corrupt_cache_does_not_report_success(self):
        (self.live_cache / "db.xml").write_text("<invalid")
        log = self.run_gather(expected_rc=1)
        self.assertIn("PORTS_SMART_ERROR=Unable to prepare launcher list", log)
        self.assertNotIn("PORTS_SMART_DONE=", log)
        self.assertFalse(self.trace.exists())

    def test_only_missing_does_not_query_cached_port(self):
        ident = hashlib.sha1(LAUNCHER.encode()).hexdigest()
        (self.live_cache / "db.xml").write_text(f'<resources><resource id="{ident}" source="screenscraper" type="title">Existing</resource></resources>')
        self.run_gather()
        trace = self.trace.read_text()
        self.assertNotIn(LAUNCHER, trace)
        self.assertNotIn("full:", trace)

    def test_other_system_uses_original_path(self):
        platform = self.home / "RetroPie/roms/n64"
        platform.mkdir()
        (platform / "fixture.z64").write_bytes(b"test")
        self.run_gather(only_missing="false", system="n64")
        self.assertEqual(self.trace.read_text(), "normal:n64\n")

    def test_single_launcher_test_mode(self):
        self.run_gather(only_missing="false", only_one=LAUNCHER)
        trace = self.trace.read_text()
        self.assertNotIn(OTHER, trace)
        self.assertIn("full:58:" + LAUNCHER, trace)


if __name__ == "__main__":
    unittest.main()
