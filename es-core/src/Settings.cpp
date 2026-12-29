// ========== Settings.cpp (COMPLETO, VERSION ES-X CORREGIDA) ==========

#include "Settings.h"

#include "utils/FileSystemUtil.h"
#include "Log.h"
#include "Scripting.h"
#include "platform.h"
#include <pugixml.hpp>
#include <algorithm>
#include <vector>
#include <fstream>
#include <string>

namespace
{
	int recommendedTextureCacheMB()
	{
#if defined(__linux__)
		// On SBCs (including Orange Pi) the old board-name macros often fall
		// through to 100 MB even when the device has several GiB of RAM.
		std::ifstream meminfo("/proc/meminfo");
		std::string key;
		unsigned long long totalKiB = 0;
		if (meminfo >> key >> totalKiB && key == "MemTotal:")
		{
			if (totalKiB < 768ULL * 1024ULL)
				return 80;   // 512 MiB class devices
			if (totalKiB < 1536ULL * 1024ULL)
				return 128;  // about 1 GiB
			if (totalKiB < 3072ULL * 1024ULL)
				return 256;  // about 2 GiB
			return 420;      // 4 GiB+; a cache ceiling, not preallocated VRAM
		}
#endif
#ifdef _RPI_
		return 128;
#else
		return 256;
#endif
	}
}

Settings* Settings::sInstance = NULL;

// Valores que NO se guardan en es_settings.cfg
std::vector<const char*> settings_dont_save {
	"Debug",
	// --draw-framerate is a temporary diagnostic flag, not a saved UI preference.
	"DrawFramerateCLI",
	"DebugGrid",
	"DebugText",
	"DebugImage",
	"ForceKid",
	"ForceKiosk",
	"IgnoreGamelist",
	"HideConsole",
	"ShowExit",
	"ConfirmQuit",
	"SplashScreen",
	"VSync",
	"FullscreenBorderless",
	"Windowed",
	"WindowWidth",
	"WindowHeight",
	"ScreenWidth",
	"ScreenHeight",
	"ScreenOffsetX",
	"ScreenOffsetY",
	"ScreenRotate",
	"MonitorID"
};

Settings::Settings()
{
	setDefaults();
	loadFile();
}

Settings* Settings::getInstance()
{
	if(sInstance == NULL)
		sInstance = new Settings();
	return sInstance;
}

void Settings::setDefaults()
{
	mBoolMap.clear();
	mIntMap.clear();
	mFloatMap.clear();
	mStringMap.clear();
	mMapIntMap.clear();

	mBoolMap["BackgroundJoystickInput"] = false;
	// Opt-in only: HIDAPI can change SDL's GUID and raw button/axis numbering.
	mBoolMap["EnableSDLHIDAPI"] = false;
	mBoolMap["ParseGamelistOnly"] = false;
	mBoolMap["ShowHiddenFiles"] = false;
	mBoolMap["DrawFramerate"] = false;
	// Separate one-run CLI diagnostics from the user's persistent menu choice.
	mBoolMap["DrawFramerateCLI"] = false;
	mBoolMap["ShowExit"] = true;
	mBoolMap["ConfirmQuit"] = true;
	mBoolMap["FullscreenBorderless"] = false;
	mBoolMap["Windowed"] = false;
	mBoolMap["SplashScreen"] = true;
	mStringMap["StartupSystem"] = "";
	mBoolMap["DisableKidStartMenu"] = true;

	mBoolMap["VSync"] = true;

	mBoolMap["EnableSounds"] = true;
	mBoolMap["ShowHelpPrompts"] = true;
	mBoolMap["DoublePressRemovesFromFavs"] = false;
	mBoolMap["ScrapeSaveInRomFolder"] = false;
	mBoolMap["ScrapeRatings"] = true;
	mBoolMap["ScrapeVideos"] = false;
	mBoolMap["ScrapeOverwriteNames"] = true;
	mBoolMap["ScrapeOverwriteDescriptions"] = true;
	mBoolMap["ScrapeOverwriteMedia"] = false;
	mStringMap["ScraperImageSource"] = "box-2D";
	mStringMap["ScraperBoxSource"] = "none";
	mStringMap["ScraperLogoSource"] = "none";
	mStringMap["ScraperRegion"] = "";
	mBoolMap["IgnoreGamelist"] = false;
	mBoolMap["HideConsole"] = true;
	mBoolMap["QuickSystemSelect"] = true;
	mBoolMap["MoveCarousel"] = true;

	// Modo oscuro ES-X
	mBoolMap["MenuDark"] = false;

	mBoolMap["ThreadedLoading"] = false;

	mBoolMap["Debug"] = false;
	mBoolMap["DebugGrid"] = false;
	mBoolMap["DebugText"] = false;
	mBoolMap["DebugImage"] = false;

	// HUD / overlays
	mBoolMap["ShowClock"] = true;
	mStringMap["ClockFormat"] = "24H";
	mBoolMap["ShowNetworkIcon"] = true;

	// Música de fondo ES-X
	mBoolMap["BackgroundMusic"] = true;
	mIntMap["BackgroundMusicVolume"] = 75;
	mStringMap["BackgroundMusicSource"] = "auto";

	// Fuentes de arte configurables ES-X
	mStringMap["GameImageSource"] = "auto";
	mStringMap["GameThumbnailSource"] = "auto";
	mStringMap["GameMarqueeSource"] = "auto";
	mStringMap["GridImageSource"] = "auto";
	mStringMap["VideoFallbackSource"] = "auto";

	mIntMap["ScreenSaverTime"] = 5 * Settings::ONE_MINUTE_IN_MS;
	mIntMap["SystemSleepTime"] = 0 * Settings::ONE_MINUTE_IN_MS;
	mBoolMap["SystemSleepTimeHintDisplayed"] = false;
	mIntMap["ScraperResizeWidth"] = 400;
	mIntMap["ScraperResizeHeight"] = 0;

	// New installations get a usable texture-cache ceiling for complex themes.
	// An explicit MaxVRAM in es_settings.cfg still overrides this default.
	mIntMap["MaxVRAM"] = recommendedTextureCacheMB();

	// ES-X: reduce imágenes grandes antes de subirlas a VRAM.
	// Recomendado ON para Orange Pi / SBCs.
	mBoolMap["OptimizeImageVRAM"] = true;

	// Compatibilidad antigua + nuevas transiciones separadas
	mStringMap["TransitionStyle"] = "fade";
	// Empty means use the legacy system-carousel transition until explicitly chosen.
	mStringMap["SystemTransitionStyle"] = "";
	mStringMap["ListTransitionStyle"] = "fade";
	mStringMap["LaunchTransitionStyle"] = "instant";

	mStringMap["ThemeSet"] = "";
	mStringMap["ScreenSaverBehavior"] = "dim";
	mStringMap["Scraper"] = "TheGamesDB";
	mStringMap["GamelistViewStyle"] = "automatic";
	mStringMap["SaveGamelistsMode"] = "on exit";

	mBoolMap["ScreenSaverControls"] = true;
	mStringMap["ScreenSaverGameInfo"] = "never";
	mBoolMap["StretchVideoOnScreenSaver"] = false;
	mStringMap["PowerSaverMode"] = "disabled";

	mIntMap["ScreenSaverSwapMediaTimeout"] = 10000;
	mBoolMap["SlideshowScreenSaverStretch"] = false;
	mStringMap["SlideshowScreenSaverBackgroundAudioFile"] = Utils::FileSystem::getHomePath() + "/.emulationstation/slideshow/audio/slideshow_bg.wav";
	mBoolMap["SlideshowScreenSaverCustomMediaSource"] = false;
	mStringMap["SlideshowScreenSaverMediaDir"] = Utils::FileSystem::getHomePath() + "/.emulationstation/slideshow/media";
	mStringMap["SlideshowScreenSaverImageFilter"] = ".png,.jpg";
	mStringMap["SlideshowScreenSaverVideoFilter"] = ".mp4,.avi";
	mBoolMap["SlideshowScreenSaverRecurse"] = false;

	mBoolMap["VideoOmxPlayer"] = false;
#ifdef _OMX_
	mBoolMap["ScreenSaverOmxPlayer"] = true;
	mStringMap["SubtitleFont"] = "/usr/share/fonts/truetype/freefont/FreeSans.ttf";
	mStringMap["SubtitleItalicFont"] = "/usr/share/fonts/truetype/freefont/FreeSansOblique.ttf";
	mIntMap["SubtitleSize"] = 55;
	mStringMap["SubtitleAlignment"] = "left";
#else
	mBoolMap["ScreenSaverOmxPlayer"] = false;
#endif

	mIntMap["ScreenSaverSwapVideoTimeout"] = 30000;

	mBoolMap["VideoAudio"] = true;
	mBoolMap["ScreenSaverVideoMute"] = false;
	mStringMap["VlcScreenSaverResolution"] = "original";
	mStringMap["OMXAudioDev"] = "both";

	mIntMap["RandomCollectionMaxGames"] = 0;
	std::map<std::string,int> empty;
	mMapIntMap["RandomCollectionSystemsAuto"] = empty;
	mMapIntMap["RandomCollectionSystemsCustom"] = empty;
	mMapIntMap["RandomCollectionSystems"] = empty;

	mStringMap["RandomCollectionExclusionCollection"] = "";
	mStringMap["CollectionSystemsAuto"] = "";
	mStringMap["CollectionSystemsCustom"] = "";
	mStringMap["DefaultScreenSaverCollection"] = "";
	mBoolMap["CollectionShowSystemInfo"] = true;
	mBoolMap["SortAllSystems"] = false;
	mBoolMap["UseCustomCollectionsSystem"] = true;
	mBoolMap["BackgroundIndexing"] = false;

	mBoolMap["LocalArt"] = false;

#ifdef _RPI_
	mStringMap["AudioDevice"] = "HDMI";
#else
	mStringMap["AudioDevice"] = "Master";
#endif

	mStringMap["AudioCard"] = "default";
	mStringMap["UIMode"] = "Full";
	mStringMap["UIMode_passkey"] = "uuddlrlrba";
	mBoolMap["ForceKiosk"] = false;
	mBoolMap["ForceKid"] = false;
	mBoolMap["ForceDisableFilters"] = false;

	mIntMap["WindowWidth"] = 0;
	mIntMap["WindowHeight"] = 0;
	mIntMap["ScreenWidth"] = 0;
	mIntMap["ScreenHeight"] = 0;
	mIntMap["ScreenOffsetX"] = 0;
	mIntMap["ScreenOffsetY"] = 0;
	mIntMap["ScreenRotate"] = 0;
	mIntMap["MonitorID"] = 0;

	mBoolMap["UseFullscreenPaging"] = false;
	mBoolMap["IgnoreLeadingArticles"] = false;

	mStringMap["LeadingArticles"] = "a,an,the";

	// idioma por defecto ES-X
	mStringMap["Language"] = "en";
}

template <typename K, typename V>
void saveMap(pugi::xml_document& doc, std::map<K, V>& map, const char* type)
{
	for(auto iter = map.cbegin(); iter != map.cend(); iter++)
	{
		if(std::find(settings_dont_save.cbegin(), settings_dont_save.cend(), iter->first) != settings_dont_save.cend())
			continue;

		pugi::xml_node node = doc.append_child(type);
		node.append_attribute("name").set_value(iter->first.c_str());
		node.append_attribute("value").set_value(iter->second);
	}
}

void Settings::saveFile()
{
	LOG(LogDebug) << "Settings::saveFile() : Saving Settings to file.";
	const std::string path = Utils::FileSystem::getHomePath() + "/.emulationstation/es_settings.cfg";

	pugi::xml_document doc;

	saveMap<std::string,bool>(doc, mBoolMap, "bool");
	saveMap<std::string,int>(doc, mIntMap, "int");
	saveMap<std::string,float>(doc, mFloatMap, "float");

	for(auto iter = mStringMap.cbegin(); iter != mStringMap.cend(); iter++)
	{
		pugi::xml_node node = doc.append_child("string");
		node.append_attribute("name").set_value(iter->first.c_str());
		node.append_attribute("value").set_value(iter->second.c_str());
	}

	for(auto& m : mMapIntMap)
	{
		pugi::xml_node node = doc.append_child("map");
		node.append_attribute("name").set_value(m.first.c_str());
		std::string datatype = "int";
		node.append_attribute("type").set_value(datatype.c_str());
		for(auto& intMap : m.second)
		{
			pugi::xml_node entry = node.append_child(datatype.c_str());
			entry.append_attribute("name").set_value(intMap.first.c_str());
			entry.append_attribute("value").set_value(intMap.second);
		}
	}

	doc.save_file(path.c_str());

	Scripting::fireEvent("config-changed");
	Scripting::fireEvent("settings-changed");
}

void Settings::loadFile()
{
	const std::string path = Utils::FileSystem::getHomePath() + "/.emulationstation/es_settings.cfg";

	if(!Utils::FileSystem::exists(path))
		return;

	pugi::xml_document doc;
	pugi::xml_parse_result result = doc.load_file(path.c_str());
	if(!result)
	{
		LOG(LogError) << "Could not parse Settings file!\n   " << result.description();
		return;
	}

	for(pugi::xml_node node = doc.child("bool"); node; node = node.next_sibling("bool"))
		setBool(node.attribute("name").as_string(), node.attribute("value").as_bool());
	for(pugi::xml_node node = doc.child("int"); node; node = node.next_sibling("int"))
		setInt(node.attribute("name").as_string(), node.attribute("value").as_int());
	for(pugi::xml_node node = doc.child("float"); node; node = node.next_sibling("float"))
		setFloat(node.attribute("name").as_string(), node.attribute("value").as_float());
	for(pugi::xml_node node = doc.child("string"); node; node = node.next_sibling("string"))
		setString(node.attribute("name").as_string(), node.attribute("value").as_string());

	for(pugi::xml_node node = doc.child("map"); node; node = node.next_sibling("map"))
	{
		std::string mapName = node.attribute("name").as_string();
		std::string mapType = node.attribute("type").as_string();
		if(mapType == "int")
		{
			std::map<std::string,int> _map;
			for(pugi::xml_node entry : node.children(mapType.c_str()))
				_map[entry.attribute("name").as_string()] = entry.attribute("value").as_int();
			setMap(mapName, _map);
		}
		else
		{
			LOG(LogWarning) << "Map '" << mapName << "' unsupported type '" << mapType << "'";
		}
	}

	processBackwardCompatibility();
}

void Settings::setMap(const std::string& key, const std::map<std::string,int>& map)
{
	mMapIntMap[key] = map;
}

const std::map<std::string,int> Settings::getMap(const std::string& key)
{
	if(mMapIntMap.find(key) == mMapIntMap.cend())
	{
		LOG(LogError) << "Tried to use undefined setting " << key << "!";
		std::map<std::string,int> empty;
		return empty;
	}
	return mMapIntMap[key];
}

template<typename Map>
void Settings::renameSetting(Map& map, std::string&& oldName, std::string&& newName)
{
	auto it = map.find(oldName);
	if(it != map.end())
	{
		map[newName] = it->second;
		map.erase(it);
	}
}

void Settings::processBackwardCompatibility()
{
	{
		auto it = mBoolMap.find("SaveGamelistsOnExit");
		if(it != mBoolMap.end())
		{
			mStringMap["SaveGamelistsMode"] = it->second ? "on exit" : "never";
			mBoolMap.erase(it);
		}
	}

	renameSetting<std::map<std::string,int>>(mIntMap,
		std::string("ScreenSaverSwapImageTimeout"),
		std::string("ScreenSaverSwapMediaTimeout"));

	renameSetting<std::map<std::string,bool>>(mBoolMap,
		std::string("SlideshowScreenSaverCustomImageSource"),
		std::string("SlideshowScreenSaverCustomMediaSource"));

	renameSetting<std::map<std::string,std::string>>(mStringMap,
		std::string("SlideshowScreenSaverImageDir"),
		std::string("SlideshowScreenSaverMediaDir"));

	// Compatibilidad: si existía el setting viejo, propagarlo a los nuevos
	auto itTransition = mStringMap.find("TransitionStyle");
	if (itTransition != mStringMap.end())
	{
		if (mStringMap.find("ListTransitionStyle") == mStringMap.end())
			mStringMap["ListTransitionStyle"] = itTransition->second;

		if (mStringMap.find("LaunchTransitionStyle") == mStringMap.end())
			mStringMap["LaunchTransitionStyle"] = itTransition->second;
	}

	// Compatibilidad música de fondo
	auto itOldBgm = mBoolMap.find("EnableBGM");
	if (itOldBgm != mBoolMap.end())
	{
		if (mBoolMap.find("BackgroundMusic") == mBoolMap.end())
			mBoolMap["BackgroundMusic"] = itOldBgm->second;
		mBoolMap.erase(itOldBgm);
	}

	// Seguridad extra por si faltan
	if (mStringMap["ListTransitionStyle"].empty())
		mStringMap["ListTransitionStyle"] = "fade";

	if (mStringMap["LaunchTransitionStyle"].empty())
		mStringMap["LaunchTransitionStyle"] = "instant";

	if (mStringMap["ClockFormat"].empty())
		mStringMap["ClockFormat"] = "24H";

	if (mStringMap["BackgroundMusicSource"].empty())
		mStringMap["BackgroundMusicSource"] = "auto";

	if (mStringMap["GameImageSource"].empty())
		mStringMap["GameImageSource"] = "auto";

	if (mStringMap["GameThumbnailSource"].empty())
		mStringMap["GameThumbnailSource"] = "auto";

	if (mStringMap["GameMarqueeSource"].empty())
		mStringMap["GameMarqueeSource"] = "auto";

	if (mStringMap["GridImageSource"].empty())
		mStringMap["GridImageSource"] = "auto";

	if (mStringMap["VideoFallbackSource"].empty())
		mStringMap["VideoFallbackSource"] = "auto";

	if (mIntMap.find("BackgroundMusicVolume") == mIntMap.end())
		mIntMap["BackgroundMusicVolume"] = 75;

	if (mBoolMap.find("ShowClock") == mBoolMap.end())
		mBoolMap["ShowClock"] = true;

	if (mBoolMap.find("ShowNetworkIcon") == mBoolMap.end())
		mBoolMap["ShowNetworkIcon"] = true;

	if (mBoolMap.find("ShowBluetoothIcon") == mBoolMap.end())
		mBoolMap["ShowBluetoothIcon"] = true;

	if (mBoolMap.find("BackgroundMusic") == mBoolMap.end())
		mBoolMap["BackgroundMusic"] = true;

	if (mBoolMap.find("OptimizeImageVRAM") == mBoolMap.end())
		mBoolMap["OptimizeImageVRAM"] = true;
}

#define SETTINGS_GETSET(type, mapName, getMethodName, setMethodName) \
type Settings::getMethodName(const std::string& name) \
{ \
	if(mapName.find(name) == mapName.cend()) \
	{ \
		LOG(LogError) << "Tried to use unset setting " << name << "!"; \
	} \
	return mapName[name]; \
} \
void Settings::setMethodName(const std::string& name, type value) \
{ \
	mapName[name] = value; \
}

SETTINGS_GETSET(bool, mBoolMap, getBool, setBool);
SETTINGS_GETSET(int, mIntMap, getInt, setInt);
SETTINGS_GETSET(float, mFloatMap, getFloat, setFloat);
SETTINGS_GETSET(const std::string&, mStringMap, getString, setString);
