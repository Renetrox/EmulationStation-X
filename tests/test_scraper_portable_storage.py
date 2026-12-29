"""Exercise the real C++ portable media and gamelist helpers without SDL."""
import pathlib
import subprocess
import tempfile
import unittest

ROOT = pathlib.Path(__file__).resolve().parents[1]
SOURCE = r'''
#include "scrapers/ScraperStorage.h"
#include "GamelistStorage.h"
#include <cassert>
#include <fstream>
#include <string>

int main(int argc, char** argv)
{
    assert(argc == 2);
    using namespace ScraperStorage;
    using namespace Utils::FileSystem;
    const std::string home = std::string(argv[1]) + "/home";
    const std::string roms = std::string(argv[1]) + "/USB RetroPie/roms/ports";
    const std::string game = roms + "/Mortal Kombat - Shaolin Monks.sh";
    const std::string stem = "Mortal Kombat - Shaolin Monks";
    setHomePath(home);

    // Default uses exactly the existing legacy name and location.
    assert(mediaPath(home, roms, "ports", game, "image", ".png", false) ==
        home + "/.emulationstation/downloaded_images/ports/" + stem + "-image.png");
    const std::string image = mediaPath(home, roms, "ports", game, "image", ".png", true);
    const std::string box = mediaPath(home, roms, "ports", game, "boxart", ".jpg", true);
    const std::string logo = mediaPath(home, roms, "ports", game, "marquee", ".png", true);
    const std::string video = mediaPath(home, roms, "ports", game, "video", ".mp4", true);
    assert(image == roms + "/media/screenshots/" + stem + ".png");
    assert(box == roms + "/media/covers/" + stem + ".jpg");
    assert(logo == roms + "/media/marquees/" + stem + ".png");
    assert(video == roms + "/media/videos/" + stem + ".mp4");
    assert(mediaFolder("wheel") == "wheels" && mediaFolder("fanart") == "fanart");
    assert(mediaFolder("thumbnail") == "covers");
    assert(mediaPath(home, roms, "ports", roms+"/Group A/Example.sh", "image", ".png", true) ==
        roms + "/media/screenshots/Group A/Example.png");
    assert(mediaPath(home, roms, "ports", roms+"/Group B/Example.sh", "image", ".png", true) ==
        roms + "/media/screenshots/Group B/Example.png");
    assert(mediaPath(home, roms, "ports", roms+"-other/Game.sh", "image", ".png", true).empty());
    assert(mediaPath(home, roms, "ports", roms+"/../Game.sh", "image", ".png", true).empty());
    assert(mediaPath(home, roms, "ports", game, "unknown", ".png", true).empty());

    // First portable save copies the current XML, preserving unrelated
    // entries including custom Skyscraper tags on an updated game.
    assert(createDirectory(roms));
    assert(createDirectory(home));
    assert(createDirectory(getParent(image)));
    std::ofstream(image) << "existing PNG fixture";
    const auto alternate = mediaPath(home, roms, "ports", game, "image", ".jpg", true);
    assert(existingMedia(alternate, "image") == image);
    assert(existingMedia(video, "video").empty());
    const std::string legacy = home + "/gamelist.xml";
    pugi::xml_document initial;
    assert(initial.load_string(
        "<gameList><game id='42'><path>./Mortal Kombat - Shaolin Monks.sh</path>"
        "<name>Old title</name><fanart>./media/fanart/MK.jpg</fanart>"
        "<manual>./media/manuals/MK.pdf</manual><favorite>true</favorite>"
        "<playcount>7</playcount></game><game><path>./Other.sh</path>"
        "<name>Other</name></game></gameList>"));
    assert(initial.save_file(legacy.c_str()));
    pugi::xml_document edited;
    assert(edited.load_file(legacy.c_str()));
    auto node = edited.child("gameList").child("game");
    auto metadata = MetaDataList::createFromXML(GAME_METADATA, node, roms);
    metadata.set("name", "New title");
    metadata.set("image", image);
    metadata.set("boxart", box);
    metadata.set("marquee", logo);
    metadata.set("video", video);
    GamelistStorage::updateEntry(node, metadata, game, roms);
    assert(std::string(node.child("image").text().get()) ==
        "./media/screenshots/" + stem + ".png");
    assert(std::string(node.child("boxart").text().get()) ==
        "./media/covers/" + stem + ".jpg");
    assert(std::string(node.child("marquee").text().get()) ==
        "./media/marquees/" + stem + ".png");
    assert(std::string(node.child("video").text().get()) ==
        "./media/videos/" + stem + ".mp4");
    assert(std::string(node.child("name").text().get()) == "New title");
    assert(std::string(node.child("fanart").text().get()) == "./media/fanart/MK.jpg");
    assert(std::string(node.child("manual").text().get()) == "./media/manuals/MK.pdf");
    assert(std::string(node.child("favorite").text().get()) == "true");
    assert(std::string(node.child("playcount").text().get()) == "7");
    assert(node.attribute("id").as_int() == 42);
    const std::string target = roms + "/gamelist.xml";
    assert(GamelistStorage::savePortable(edited, target));
    pugi::xml_document check;
    assert(check.load_file(target.c_str()));
    assert(std::string(check.child("gameList").child("game").next_sibling("game").child("name").text().get()) == "Other");
    assert(check.load_file(legacy.c_str()));
    assert(std::string(check.child("gameList").child("game").child("name").text().get()) == "Old title");

    // A second update replaces the portable document. A failed save must
    // leave the original untouched and must not leave stray temp files.
    node.child("name").text().set("Updated again");
    assert(GamelistStorage::savePortable(edited, target));
    assert(check.load_file(target.c_str()));
    assert(std::string(check.child("gameList").child("game").child("name").text().get()) == "Updated again");
    const std::string blocked = roms + "/blocked.xml";
    assert(createDirectory(blocked));
    assert(!GamelistStorage::savePortable(edited, blocked));
    assert(isDirectory(blocked));
    for (const auto& item : getDirContent(roms))
        assert(item.find(".esx-tmp-") == std::string::npos);

    // Moving the ROM library to another mounted disk resolves the same XML
    // using the new root, not the previous absolute path.
    const std::string newRoot = "/mnt/other disk/roms/ports";
    auto reloaded = MetaDataList::createFromXML(GAME_METADATA, node, newRoot);
    assert(reloaded.get("image") == newRoot + "/media/screenshots/" + stem + ".png");
    assert(reloaded.get("video") == newRoot + "/media/videos/" + stem + ".mp4");
}
'''


class PortableScraperStorageTest(unittest.TestCase):
    def test_native_storage_and_gamelist(self):
        pugi = ROOT / "external/pugixml/src"
        self.assertTrue((pugi / "pugixml.cpp").is_file(), "Initialize pugixml submodule")
        with tempfile.TemporaryDirectory() as tmp:
            temp = pathlib.Path(tmp)
            source = temp / "test.cpp"
            binary = temp / "test"
            source.write_text(SOURCE)
            subprocess.run(
                ["g++", "-std=c++11", "-Wall", "-Wextra", "-pthread",
                 "-I" + str(ROOT / "es-app/src"), "-I" + str(ROOT / "es-core/src"),
                 "-I" + str(pugi), str(source),
                 str(ROOT / "es-app/src/MetaData.cpp"),
                 str(ROOT / "es-core/src/utils/FileSystemUtil.cpp"),
                 str(ROOT / "es-core/src/utils/TimeUtil.cpp"),
                 str(ROOT / "es-core/src/Log.cpp"), str(pugi / "pugixml.cpp"),
                 "-o", str(binary)], check=True,
            )
            subprocess.run([str(binary), str(temp)], check=True)

    def test_menu_option_and_localizations(self):
        key = "SAVE SCRAPER DATA IN ROM FOLDER"
        for path in (ROOT / "lang").glob("*.ini"):
            with self.subTest(locale=path.name):
                content = path.read_text(encoding="utf-8")
                self.assertEqual(sum(line.startswith(key + "=") for line in content.splitlines()), 1)
                self.assertIn("COULD NOT SAVE ROM GAMELIST=", content)


if __name__ == "__main__":
    unittest.main()
