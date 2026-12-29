"""Offline tests for the ES-X wrapper's isolated Ports diagnostic."""
from pathlib import Path
import os
import subprocess
import tempfile
import unittest


SCRIPT = Path(__file__).resolve().parents[1] / "resources/skyscraper-esx.sh"
LAUNCHER = "Mortal Kombat - Shaolin Monks.sh"

MOCK = r'''
#!/usr/bin/env python3
import os
import sys
from pathlib import Path
import xml.etree.ElementTree as ET

a = sys.argv[1:]
def arg(name):
    return a[a.index(name) + 1]

home = Path(os.environ["HOME"])
real_home = Path(os.environ["REAL_HOME"])
assert home != real_home
assert arg("-p") == "ports"
assert arg("-s") == "screenscraper"
assert arg("--searchstem") == "*.sh"
assert arg("-t") == "1"
assert arg("-i") == str(real_home / "RetroPie/roms/ports")
assert a[-1] == str(real_home / "RetroPie/roms/ports" / os.environ["PROBE_LAUNCHER"])
row = "ports," + os.environ["PROBE_ID"] + ",3,1"
for config_dir in (home / ".skyscraper", Path(os.environ["XDG_CONFIG_HOME"]) / "skyscraper"):
    mapping = (config_dir / "platforms_idmap_local.csv").read_text()
    assert mapping.count("ports,") == 1
    assert row in mapping
    assert "snes,4,15,6" in mapping
    assert (config_dir / "peas.json").read_text() == '{"ports":{"formats":["*.sh"]}}'
    assert (config_dir / "platforms_idmap.csv").read_text() == "folder,screenscraper_id,mobygames_id,tgdb_id\nports,135,3,1\n"
    assert (config_dir / "artwork.xml").is_file()
assert (home / ".skyscraper/cache/priorities.xml.example").read_text() == "<priorities/>"
assert (Path(os.environ["XDG_CACHE_HOME"]) / "skyscraper/priorities.xml.example").is_file()
assert (home / ".skyscraper/resources/boxfront.png").is_file()
assert (Path(os.environ["XDG_DATA_HOME"]) / "skyscraper/resources/boxfront.png").is_file()
cfg = Path(arg("-c")).read_text()
assert 'userCreds="example:fixture"' in cfg
assert 'videos="false"' in cfg
assert 'videoConvertCommand=' not in cfg
assert "example:fixture" not in " ".join(a)

cache = Path(arg("-d"))
root = ET.Element("resources")
if os.environ["MODE"] != "missing":
    title = "Mortal Kombat: Shaolin Monks" if os.environ["MODE"] == "match" else "Mortal Kombat: Deception"
    ET.SubElement(root, "resource", id="fixture", source="screenscraper", type="title").text = title
    ET.SubElement(root, "resource", id="fixture", source="screenscraper", type="platform").text = "PlayStation 2"
ET.ElementTree(root).write(cache / "db.xml")
'''


class TestPortsProbe(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.addCleanup(self.tmp.cleanup)
        self.root = Path(self.tmp.name)
        self.home = self.root / "real-home"
        self.bin = self.root / "bin"
        self.tmpdir = self.root / "tmp"
        self.cfg = self.home / ".skyscraper"
        self.ports = self.home / "RetroPie/roms/ports"
        for folder in (self.bin, self.tmpdir, self.cfg, self.ports):
            folder.mkdir(parents=True)
        (self.ports / LAUNCHER).write_text("#!/bin/sh\nexit 0\n")
        self.original_config = (
            '[main]\nvideos="true"\nvideoConvertCommand="do-not-run"\n'
            '[screenscraper]\nuserCreds="example:fixture"\n'
        )
        self.original_map = "folder,screenscraper_id,mobygames_id,tgdb_id\nports,135,3,1\nsnes,4,15,6\n"
        (self.cfg / "config.ini").write_text(self.original_config)
        (self.cfg / "platforms_idmap_local.csv").write_text(self.original_map)
        (self.cfg / "cache").mkdir()
        (self.cfg / "cache/sentinel").write_text("keep")
        (self.cfg / "peas.json").write_text('{"ports":{"formats":["*.sh"]}}')
        (self.cfg / "platforms_idmap.csv").write_text("folder,screenscraper_id,mobygames_id,tgdb_id\nports,135,3,1\n")
        (self.cfg / "artwork.xml").write_text("<artwork/>")
        (self.cfg / "cache/priorities.xml.example").write_text("<priorities/>")
        (self.cfg / "resources").mkdir()
        (self.cfg / "resources/boxfront.png").write_bytes(b"test")
        binary = self.bin / "Skyscraper"
        binary.write_text(MOCK.lstrip())
        binary.chmod(0o755)

    def probe(self, mode, source="global", name=LAUNCHER):
        env = {
            **os.environ,
            "HOME": str(self.home),
            "REAL_HOME": str(self.home),
            "TMPDIR": str(self.tmpdir),
            "PATH": str(self.bin) + ":" + os.environ["PATH"],
            "PROBE_ID": "-1" if source == "global" else source,
            "MODE": mode,
            "PROBE_LAUNCHER": name,
        }
        result = subprocess.run(
            ["bash", str(SCRIPT), "probe-ports", name, "es", source],
            env=env, capture_output=True, text=True
        )
        self.assertEqual((self.cfg / "config.ini").read_text(), self.original_config)
        self.assertEqual((self.cfg / "platforms_idmap_local.csv").read_text(), self.original_map)
        self.assertEqual((self.cfg / "cache/sentinel").read_text(), "keep")
        self.assertFalse(list(self.tmpdir.iterdir()), "temporary HOME must be removed")
        self.assertNotIn("example:fixture", result.stdout + result.stderr)
        return result

    def test_global_exact_match(self):
        result = self.probe("match")
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertIn("PROBE_RESULT=EXACT_MATCH", result.stdout)
        self.assertIn("PROBE_FOUND_PLATFORM=PlayStation 2", result.stdout)

    def test_specific_system_exact_match(self):
        result = self.probe("match", "58")
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertIn("PROBE_SYSTEM_ID=58", result.stdout)
        self.assertIn("PROBE_RESULT=EXACT_MATCH", result.stdout)

    def test_rejects_wrong_title(self):
        result = self.probe("wrong")
        self.assertEqual(result.returncode, 2, result.stderr)
        self.assertIn("PROBE_RESULT=NO_EXACT_MATCH", result.stdout)

    def test_no_hit(self):
        result = self.probe("missing")
        self.assertEqual(result.returncode, 2, result.stderr)
        self.assertIn("PROBE_RESULT=NO_EXACT_MATCH", result.stdout)

    def test_rejects_outside_launcher(self):
        result = self.probe("match", name="../outside.sh")
        self.assertEqual(result.returncode, 1)
        self.assertNotIn("PROBE_SCRAPER_EXIT=", result.stdout)


if __name__ == "__main__":
    unittest.main()
