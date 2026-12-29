#include "guis/GuiMenu.h"
#include <map>
#include <string>
#include "components/OptionListComponent.h"
#include "components/SliderComponent.h"
#include "components/SwitchComponent.h"
#include "guis/GuiCollectionSystemsOptions.h"
#include "guis/GuiDetectDevice.h"
#include "guis/GuiGeneralScreensaverOptions.h"
#include "guis/GuiMsgBox.h"
#include "guis/GuiScraperStart.h"
#include "guis/GuiSkyscraperMenu.h"
#include "guis/GuiSettings.h"
#include "guis/GuiThemeOptions.h"
#include "guis/GuiThemeBrowser.h" // Theme Downloader (ES-X)
#include "guis/GuiPortsBrowser.h" // RetroPie Ports Browser (ES-X)
#include "views/UIModeController.h"
#include "views/ViewController.h"
#include "CollectionSystemManager.h"
#include "EmulationStation.h"
#include "Scripting.h"
#include "SystemData.h"
#include "RetroPieRuncommand.h"
#include "RetroPieDecorationSelector.h"
#include "VolumeControl.h"
#include <SDL_events.h>
#include <algorithm>
#include <cstdlib> // system()

#include "PowerSaver.h"
#include "platform.h"
#include "FileSorts.h"
#include "views/gamelist/IGameListView.h"
#include "guis/GuiInfoPopup.h"
#include "Settings.h"
#include "utils/FileSystemUtil.h"
#include "utils/StringUtil.h"
#include "resources/Font.h"
#include "ThemeData.h"
#include "LocaleES.h"
#include "renderers/Renderer.h"

// Navegación por sonido
#include "Sound.h"
#include "NavigationSounds.h"
#include <memory>

// Música de fondo ES-X (gestor central)
#include "audio/BackgroundMusicManager.h"

// Helper local para traducciones .ini y colores de menú
namespace
{
	inline std::string _(const std::string& key)
	{
		return LocaleES::getInstance().translate(key);
	}
inline std::string menuLabel(const std::string& icon, const std::string& key)
{
	return icon + "  " + _(key);
}
	inline unsigned int getMenuTextColor()
	{
		return Settings::getInstance()->getBool("MenuDark") ? 0xFFFFFFFF : 0x777777FF;
	}

	inline unsigned int getVersionTextColor()
	{
		return Settings::getInstance()->getBool("MenuDark") ? 0xB0B0B0FF : 0x5E5E5EFF;
	}

	inline std::shared_ptr<Sound> getNavSound(const std::string& logicalName)
	{
		auto vcState = ViewController::get()->getState();
		SystemData* sys = vcState.getSystem();

		if (!sys)
			return nullptr;

		const std::shared_ptr<ThemeData>& theme = sys->getTheme();

		if (!theme)
			return nullptr;

		return NavigationSounds::getFromTheme(theme, logicalName);
	}

	inline void playMenuBackSound()
	{
		auto snd = getNavSound("back");

		if (snd)
			snd->play();
	}

	// Only expose Runcommand settings for real RetroPie game launchers.
	// This prevents a false choice for ports and non-Runcommand systems.
	inline bool hasRuncommandEmulators(SystemData* system)
	{
		if (!system || system->isCollection() || !system->getSystemEnvData())
			return false;

		const std::string& launch = system->getSystemEnvData()->mLaunchCommand;
		return launch.find("runcommand.sh") != std::string::npos &&
			launch.find("_SYS_") != std::string::npos &&
			RetroPieRuncommand::handlesSystem(system->getName()) &&
			!RetroPieRuncommand::emulators(system->getName()).empty();
	}

	inline std::string getArtSourceOrDefault(const std::string& key)
	{
		std::string value = Settings::getInstance()->getString(key);

		if (value.empty())
			value = "auto";

		return Utils::String::toLower(value);
	}

	inline std::shared_ptr<OptionListComponent<std::string>> makeArtSourceOptionList(Window* window, const std::string& selected, bool allowNone = false)
	{
		auto list = std::make_shared<OptionListComponent<std::string>>(window, _("DISPLAY IMAGE TYPE").c_str(), false);

		list->add(_("AUTO"), "auto", selected == "auto");
		list->add(_("MAIN IMAGE"), "image", selected == "image");
		list->add(_("BOX ART"), "boxart", selected == "boxart");
		list->add(_("THUMBNAIL"), "thumbnail", selected == "thumbnail");
		list->add(_("LOGO / MARQUEE"), "marquee", selected == "marquee");
		list->add(_("FANART"), "fanart", selected == "fanart");
		list->add(_("SCREENSHOT"), "screenshot", selected == "screenshot");
		list->add(_("LOGO / WHEEL"), "wheel", selected == "wheel");
		list->add(_("TEXTURE"), "texture", selected == "texture");

		if (allowNone)
			list->add(_("NONE"), "none", selected == "none");

		return list;
	}
}

GuiMenu::GuiMenu(Window* window)
	: GuiComponent(window)
	, mMenu(window, "MAIN MENU")
	, mVersion(window)
{
	LocaleES::getInstance().loadFromSettings();

	mMenu.setTitle(_("MAIN MENU").c_str(), Font::get(FONT_SIZE_LARGE));

	bool isFullUI = UIModeController::getInstance()->isUIModeFull();
	unsigned int menuColor = getMenuTextColor();
	addEntry(menuLabel("🔍", "SEARCH GAMES"), menuColor, true, [] { ViewController::get()->showGlobalGameSearch(); });
if (isFullUI)
{
	// ES-X: interfaz y apariencia.
	addEntry(menuLabel("🎨", "UI SETTINGS"), menuColor, true, [this] { openUISettings(); });

	// Sonido.
	addEntry(menuLabel("🔊", "SOUND SETTINGS"), menuColor, true, [this] { openSoundSettings(); });

	// Scrapers.
	addEntry(menuLabel("🔍", "SCRAPER"), menuColor, true, [this] { openScraperSettings(); });
	addEntry(menuLabel("🌐", "SKYSCRAPER"), menuColor, true, [this] { openSkyscraperMenu(); });

	addEntry(menuLabel("📦", "X-TRAS"), menuColor, true, [this] {
		// Restore the running worker GUI rather than starting a second
		// RetroPie-Setup command with the same log/status files.
		if (mWindow->hasParkedPortsBrowser())
		{
			GuiComponent* gui = mWindow->restorePortsBrowserGui();
			if (gui)
				static_cast<GuiPortsBrowser*>(gui)->resumeForeground();
		}
		else
			mWindow->pushGui(new GuiPortsBrowser(mWindow));
	});

	// Organización y sistema.
	addEntry(menuLabel("⭐", "GAME COLLECTION SETTINGS"), menuColor, true, [this] { openCollectionSystemSettings(); });
	for (auto* system : SystemData::sSystemVector)
	{
		if (hasRuncommandEmulators(system))
		{
			addEntry(menuLabel("🕹", "EMULATOR SETTINGS"), menuColor, true,
				[this] { openEmulatorSettings(); });
			break;
		}
	}
	addEntry(menuLabel("⚙", "OTHER SETTINGS"), menuColor, true, [this] { openOtherSettings(); });
	addEntry(menuLabel("🎮", "CONFIGURE INPUT"), menuColor, true, [this] { openConfigInput(); });
}
else
{
	addEntry(menuLabel("🔊", "SOUND SETTINGS"), menuColor, true, [this] { openSoundSettings(); });
}

addEntry(menuLabel("🚪", "QUIT"), menuColor, true, [this] { openQuitMenu(); });

	addChild(&mMenu);

	// ES-X: versión oculta en el menú principal.
	addVersionInfo();

	setSize(mMenu.getSize());
	setPosition((Renderer::getScreenWidth() - mSize.x()) / 2, Renderer::getScreenHeight() * 0.15f);
}

void GuiMenu::openScraperSettings()
{
	auto s = new GuiSettings(mWindow, _("SCRAPER").c_str());

	auto scraper_list = std::make_shared<OptionListComponent<std::string>>(mWindow, _("SCRAPE FROM").c_str(), false);
	std::vector<std::string> scrapers = getScraperList();

	for (auto it = scrapers.cbegin(); it != scrapers.cend(); it++)
		scraper_list->add(*it, *it, *it == Settings::getInstance()->getString("Scraper"));

	s->addWithLabel(_("SCRAPE FROM").c_str(), scraper_list);
	s->addSaveFunc([scraper_list] {
		Settings::getInstance()->setString("Scraper", scraper_list->getSelected());
	});

	auto scrape_ratings = std::make_shared<SwitchComponent>(mWindow);
	scrape_ratings->setState(Settings::getInstance()->getBool("ScrapeRatings"));
	s->addWithLabel(_("SCRAPE RATINGS").c_str(), scrape_ratings);
	s->addSaveFunc([scrape_ratings] {
		Settings::getInstance()->setBool("ScrapeRatings", scrape_ratings->getState());
	});

	// These media and region choices apply to the native ScreenScraper provider.
	auto addChoice = [this, s](const std::string& label, const std::string& key,
		const std::vector<std::pair<std::string, std::string>>& choices)
	{
		auto list = std::make_shared<OptionListComponent<std::string>>(mWindow, label, false);
		const auto selected = Settings::getInstance()->getString(key);
		bool valid = false;
		for (const auto& choice : choices) if (choice.second == selected) valid = true;
		for (size_t i = 0; i < choices.size(); ++i)
			list->add(choices[i].first, choices[i].second, valid ? choices[i].second == selected : i == 0);
		s->addWithLabel(label.c_str(), list);
		s->addSaveFunc([list, key] { Settings::getInstance()->setString(key, list->getSelected()); });
	};
	addChoice(_("SCREENSCRAPER IMAGE"), "ScraperImageSource",
		{{_("2D BOX"), "box-2D"}, {_("3D BOX"), "box-3D"}, {_("SCREENSHOT"), "ss"}, {_("TITLE SCREEN"), "sstitle"}, {_("MIX V1"), "mixrbv1"}, {_("MIX V2"), "mixrbv2"}});
	addChoice(_("SCREENSCRAPER BOX ART"), "ScraperBoxSource",
		{{_("NONE"), "none"}, {_("2D BOX"), "box-2D"}, {_("3D BOX"), "box-3D"}});
	addChoice(_("SCREENSCRAPER LOGO"), "ScraperLogoSource",
		{{_("NONE"), "none"}, {_("WHEEL"), "wheel"}, {_("HD WHEEL"), "wheel-hd"}});
	addChoice(_("SCREENSCRAPER REGION"), "ScraperRegion",
		{{_("AUTOMATIC"), ""}, {_("WORLD"), "wor"}, {_("EUROPE"), "eu"}, {_("USA"), "us"}, {_("JAPAN"), "jp"}});
	auto addSwitch = [this, s](const std::string& label, const std::string& key)
	{
		auto option = std::make_shared<SwitchComponent>(mWindow);
		option->setState(Settings::getInstance()->getBool(key));
		s->addWithLabel(label.c_str(), option);
		s->addSaveFunc([option, key] { Settings::getInstance()->setBool(key, option->getState()); });
	};
	addSwitch(_("SAVE SCRAPER DATA IN ROM FOLDER"), "ScrapeSaveInRomFolder");
	addSwitch(_("SCREENSCRAPER VIDEOS"), "ScrapeVideos");
	addSwitch(_("OVERWRITE NAMES"), "ScrapeOverwriteNames");
	addSwitch(_("OVERWRITE DESCRIPTIONS"), "ScrapeOverwriteDescriptions");
	addSwitch(_("OVERWRITE MEDIA"), "ScrapeOverwriteMedia");

	ComponentListRow row;
	auto openScrapeNow = [this] { mWindow->pushGui(new GuiScraperStart(mWindow)); };
	std::function<void()> openAndSave = openScrapeNow;
	openAndSave = [s, openAndSave] {
		s->save();
		openAndSave();
	};
	row.makeAcceptInputHandler(openAndSave);

	auto scrape_now = std::make_shared<TextComponent>(mWindow, _("SCRAPE NOW"), Font::get(FONT_SIZE_MEDIUM), getMenuTextColor());
	auto bracket = makeArrow(mWindow);
	row.addElement(scrape_now, true);
	row.addElement(bracket, false);
	s->addRow(row);

	mWindow->pushGui(s);
}

void GuiMenu::openSkyscraperMenu()
{
	mWindow->pushGui(new GuiSkyscraperMenu(mWindow));
}

void GuiMenu::openGameImageSourceMenu()
{
	auto s = new GuiSettings(mWindow, _("GAME IMAGE SOURCE").c_str());

	const std::string currentImageSource         = getArtSourceOrDefault("GameImageSource");
	const std::string currentThumbnailSource     = getArtSourceOrDefault("GameThumbnailSource");
	const std::string currentMarqueeSource       = getArtSourceOrDefault("GameMarqueeSource");
	const std::string currentGridSource          = getArtSourceOrDefault("GridImageSource");
	const std::string currentVideoFallbackSource = getArtSourceOrDefault("VideoFallbackSource");

	auto image_source = makeArtSourceOptionList(mWindow, currentImageSource, false);
	s->addWithLabel(_("DISPLAY IMAGE TYPE").c_str(), image_source);

	auto thumbnail_source = makeArtSourceOptionList(mWindow, currentThumbnailSource, false);
	s->addWithLabel(_("THUMBNAIL IMAGE TYPE").c_str(), thumbnail_source);

	auto marquee_source = makeArtSourceOptionList(mWindow, currentMarqueeSource, false);
	s->addWithLabel(_("MARQUEE IMAGE TYPE").c_str(), marquee_source);

	auto grid_source = makeArtSourceOptionList(mWindow, currentGridSource, false);
	s->addWithLabel(_("GRID IMAGE TYPE").c_str(), grid_source);

	auto video_fallback_source = makeArtSourceOptionList(mWindow, currentVideoFallbackSource, true);
	s->addWithLabel(_("VIDEO FALLBACK TYPE").c_str(), video_fallback_source);

	s->addSaveFunc([image_source, thumbnail_source, marquee_source, grid_source, video_fallback_source] {
		bool needReload = false;

		const std::string oldImageSource         = getArtSourceOrDefault("GameImageSource");
		const std::string oldThumbnailSource     = getArtSourceOrDefault("GameThumbnailSource");
		const std::string oldMarqueeSource       = getArtSourceOrDefault("GameMarqueeSource");
		const std::string oldGridSource          = getArtSourceOrDefault("GridImageSource");
		const std::string oldVideoFallbackSource = getArtSourceOrDefault("VideoFallbackSource");

		const std::string newImageSource         = image_source->getSelected();
		const std::string newThumbnailSource     = thumbnail_source->getSelected();
		const std::string newMarqueeSource       = marquee_source->getSelected();
		const std::string newGridSource          = grid_source->getSelected();
		const std::string newVideoFallbackSource = video_fallback_source->getSelected();

		if (oldImageSource != newImageSource ||
			oldThumbnailSource != newThumbnailSource ||
			oldMarqueeSource != newMarqueeSource ||
			oldGridSource != newGridSource ||
			oldVideoFallbackSource != newVideoFallbackSource)
		{
			needReload = true;
		}

		Settings::getInstance()->setString("GameImageSource", newImageSource);
		Settings::getInstance()->setString("GameThumbnailSource", newThumbnailSource);
		Settings::getInstance()->setString("GameMarqueeSource", newMarqueeSource);
		Settings::getInstance()->setString("GridImageSource", newGridSource);
		Settings::getInstance()->setString("VideoFallbackSource", newVideoFallbackSource);

		if (needReload)
			ViewController::get()->reloadAll();
	});

	mWindow->pushGui(s);
}

void GuiMenu::openSoundSettings()
{
	auto s = new GuiSettings(mWindow, _("SOUND SETTINGS").c_str());

	auto volume = std::make_shared<SliderComponent>(mWindow, 0.f, 100.f, 1.f, "%");
	volume->setValue((float)VolumeControl::getInstance()->getVolume());
	s->addWithLabel(_("SYSTEM VOLUME").c_str(), volume);
	s->addSaveFunc([volume] {
		VolumeControl::getInstance()->setVolume((int)Math::round(volume->getValue()));
	});

	if (UIModeController::getInstance()->isUIModeFull())
	{
		{
			auto bgm_switch = std::make_shared<SwitchComponent>(mWindow);
			bgm_switch->setState(Settings::getInstance()->getBool("BackgroundMusic"));

			s->addWithLabel(_("BACKGROUND MUSIC").c_str(), bgm_switch);
			s->addSaveFunc([bgm_switch] {
				BackgroundMusicManager::getInstance().setEnabled(bgm_switch->getState());
			});
		}

		{
			int currentBgmVol = Settings::getInstance()->getInt("BackgroundMusicVolume");

if (currentBgmVol < 0)
	currentBgmVol = 75;

			auto bgm_volume = std::make_shared<SliderComponent>(mWindow, 0.f, 100.f, 1.f, "%");
			bgm_volume->setValue((float)currentBgmVol);
			s->addWithLabel(_("BACKGROUND MUSIC VOLUME").c_str(), bgm_volume);
			s->addSaveFunc([bgm_volume] {
				int newVol = (int)Math::round(bgm_volume->getValue());
				BackgroundMusicManager::getInstance().setVolume(newVol);
			});
		}

		{
			std::string currentSource = Settings::getInstance()->getString("BackgroundMusicSource");

			if (currentSource.empty())
				currentSource = "auto";

			auto bgm_source = std::make_shared<OptionListComponent<std::string>>(mWindow, _("BACKGROUND MUSIC SOURCE").c_str(), false);
			bgm_source->add(_("AUTO"), "auto", currentSource == "auto");
			bgm_source->add(_("GLOBAL"), "global", currentSource == "global");
			bgm_source->add(_("THEME"), "theme", currentSource == "theme");

			s->addWithLabel(_("BACKGROUND MUSIC SOURCE").c_str(), bgm_source);

			Window* window = mWindow;
			s->addSaveFunc([bgm_source, currentSource, window] {
				const std::string newSource = bgm_source->getSelected();
				const bool changed = (newSource != currentSource);

				Settings::getInstance()->setString("BackgroundMusicSource", newSource);

				if (changed)
				{
					window->pushGui(new GuiMsgBox(
						window,
						_("RESTART EMULATIONSTATION TO APPLY MUSIC SOURCE CHANGES?"),
						_("YES").c_str(),
						[] {
							Scripting::fireEvent("quit");
							if (quitES(QuitMode::RESTART))
								LOG(LogWarning) << "Restart terminated with non-zero result!";
						},
						_("NO").c_str(),
						nullptr
					));
				}
			});
		}

#if defined(__linux__)
		auto audio_card = std::make_shared<OptionListComponent<std::string>>(mWindow, _("AUDIO CARD").c_str(), false);
		std::vector<std::string> audio_cards;
		audio_cards.push_back("default");
		audio_cards.push_back("sysdefault");
		audio_cards.push_back("dmix");
		audio_cards.push_back("hw");
		audio_cards.push_back("plughw");
		audio_cards.push_back("null");

		if (Settings::getInstance()->getString("AudioCard") != "")
		{
			if (std::find(audio_cards.begin(), audio_cards.end(), Settings::getInstance()->getString("AudioCard")) == audio_cards.end())
				audio_cards.push_back(Settings::getInstance()->getString("AudioCard"));
		}

		for (auto ac = audio_cards.cbegin(); ac != audio_cards.cend(); ac++)
			audio_card->add(*ac, *ac, Settings::getInstance()->getString("AudioCard") == *ac);

		s->addWithLabel(_("AUDIO CARD").c_str(), audio_card);
		s->addSaveFunc([audio_card] {
			Settings::getInstance()->setString("AudioCard", audio_card->getSelected());
			VolumeControl::getInstance()->deinit();
			VolumeControl::getInstance()->init();
		});

		auto vol_dev = std::make_shared<OptionListComponent<std::string>>(mWindow, _("AUDIO DEVICE").c_str(), false);
		std::vector<std::string> transitions;
		transitions.push_back("PCM");
		transitions.push_back("HDMI");
		transitions.push_back("Headphone");
		transitions.push_back("Speaker");
		transitions.push_back("Master");
		transitions.push_back("Digital");
		transitions.push_back("Analogue");

		if (Settings::getInstance()->getString("AudioDevice") != "")
		{
			if (std::find(transitions.begin(), transitions.end(), Settings::getInstance()->getString("AudioDevice")) == transitions.end())
				transitions.push_back(Settings::getInstance()->getString("AudioDevice"));
		}

		for (auto it = transitions.cbegin(); it != transitions.cend(); it++)
			vol_dev->add(*it, *it, Settings::getInstance()->getString("AudioDevice") == *it);

		s->addWithLabel(_("AUDIO DEVICE").c_str(), vol_dev);
		s->addSaveFunc([vol_dev] {
			Settings::getInstance()->setString("AudioDevice", vol_dev->getSelected());
			VolumeControl::getInstance()->deinit();
			VolumeControl::getInstance()->init();
		});
#endif

		auto sounds_enabled = std::make_shared<SwitchComponent>(mWindow);
		sounds_enabled->setState(Settings::getInstance()->getBool("EnableSounds"));
		s->addWithLabel(_("ENABLE NAVIGATION SOUNDS").c_str(), sounds_enabled);
		s->addSaveFunc([sounds_enabled] {
			if (sounds_enabled->getState()
				&& !Settings::getInstance()->getBool("EnableSounds")
				&& PowerSaver::getMode() == PowerSaver::INSTANT)
			{
				Settings::getInstance()->setString("PowerSaverMode", "default");
				PowerSaver::init();
			}

			Settings::getInstance()->setBool("EnableSounds", sounds_enabled->getState());
		});

		auto video_audio = std::make_shared<SwitchComponent>(mWindow);
		video_audio->setState(Settings::getInstance()->getBool("VideoAudio"));
		s->addWithLabel(_("ENABLE VIDEO AUDIO").c_str(), video_audio);
		s->addSaveFunc([video_audio] {
			Settings::getInstance()->setBool("VideoAudio", video_audio->getState());
		});

#ifdef _OMX_
		auto omx_audio_dev = std::make_shared<OptionListComponent<std::string>>(mWindow, _("OMX PLAYER AUDIO DEVICE").c_str(), false);
		std::vector<std::string> omx_cards;
		omx_cards.push_back("local");
		omx_cards.push_back("hdmi");
		omx_cards.push_back("both");
		omx_cards.push_back("alsa");
		omx_cards.push_back("alsa:hw:0,0");
		omx_cards.push_back("alsa:hw:1,0");
		omx_cards.push_back("alsa:hw:1,0");

		if (Settings::getInstance()->getString("OMXAudioDev") != "")
		{
			if (std::find(omx_cards.begin(), omx_cards.end(), Settings::getInstance()->getString("OMXAudioDev")) == omx_cards.end())
				omx_cards.push_back(Settings::getInstance()->getString("OMXAudioDev"));
		}

		for (auto it = omx_cards.cbegin(); it != omx_cards.cend(); it++)
			omx_audio_dev->add(*it, *it, Settings::getInstance()->getString("OMXAudioDev") == *it);

		s->addWithLabel(_("OMX PLAYER AUDIO DEVICE").c_str(), omx_audio_dev);
		s->addSaveFunc([omx_audio_dev] {
			if (Settings::getInstance()->getString("OMXAudioDev") != omx_audio_dev->getSelected())
				Settings::getInstance()->setString("OMXAudioDev", omx_audio_dev->getSelected());
		});
#endif
	}

	mWindow->pushGui(s);
}

void GuiMenu::openUISettings()
{
	auto s = new GuiSettings(mWindow, _("UI SETTINGS").c_str());

	Window* window = mWindow;

	// =========================================================
	// ES-X: TEMA / APARIENCIA PRIMERO
	// =========================================================

	{
		ComponentListRow theme_dl_row;
		theme_dl_row.elements.clear();
		theme_dl_row.addElement(std::make_shared<TextComponent>(mWindow, _("THEME DOWNLOADER"), Font::get(FONT_SIZE_MEDIUM), getMenuTextColor()), true);
		theme_dl_row.addElement(makeArrow(mWindow), false);
		theme_dl_row.makeAcceptInputHandler([this] {
			// Resume the existing download UI instead of creating a second
			// instance and racing on the same theme directory.
			if (mWindow->hasParkedThemeBrowser())
			{
				GuiComponent* gui = mWindow->restoreThemeBrowserGui();
				if (gui)
					static_cast<GuiThemeBrowser*>(gui)->resumeForeground();
			}
			else
				mWindow->pushGui(new GuiThemeBrowser(mWindow));
		});
		s->addRow(theme_dl_row);
	}

	auto themeSets = ThemeData::getThemeSets();

	if (!themeSets.empty())
	{
		std::map<std::string, ThemeSet>::const_iterator selectedSet = themeSets.find(Settings::getInstance()->getString("ThemeSet"));

		if (selectedSet == themeSets.cend())
			selectedSet = themeSets.cbegin();

		auto theme_set = std::make_shared<OptionListComponent<std::string>>(mWindow, _("THEME SET").c_str(), false);

		for (auto it = themeSets.cbegin(); it != themeSets.cend(); it++)
			theme_set->add(it->first, it->first, it == selectedSet);

		s->addWithLabel(_("THEME SET").c_str(), theme_set);

		s->addSaveFunc([theme_set]
		{
			bool needReload = false;
			std::string oldTheme = Settings::getInstance()->getString("ThemeSet");

			if (oldTheme != theme_set->getSelected())
				needReload = true;

			Settings::getInstance()->setString("ThemeSet", theme_set->getSelected());

			if (needReload)
			{
				Scripting::fireEvent("theme-changed", theme_set->getSelected(), oldTheme);
				CollectionSystemManager::get()->updateSystemsList();
				ViewController::get()->reloadAll(true);
			}
		});
	}

	{
		ComponentListRow theme_row;
		theme_row.elements.clear();
		theme_row.addElement(std::make_shared<TextComponent>(mWindow, _("THEME OPTIONS"), Font::get(FONT_SIZE_MEDIUM), getMenuTextColor()), true);
		theme_row.addElement(makeArrow(mWindow), false);
		theme_row.makeAcceptInputHandler(std::bind(&GuiMenu::openThemeOptions, this));
		s->addRow(theme_row);
	}

	{
		ComponentListRow image_source_row;
		image_source_row.elements.clear();
		image_source_row.addElement(std::make_shared<TextComponent>(mWindow, _("GAME IMAGE SOURCE"), Font::get(FONT_SIZE_MEDIUM), getMenuTextColor()), true);
		image_source_row.addElement(makeArrow(mWindow), false);
		image_source_row.makeAcceptInputHandler(std::bind(&GuiMenu::openGameImageSourceMenu, this));
		s->addRow(image_source_row);
	}

	auto gamelist_style = std::make_shared<OptionListComponent<std::string>>(mWindow, _("GAMELIST VIEW STYLE").c_str(), false);
	std::vector<std::string> styles;
	styles.push_back("automatic");
	styles.push_back("basic");
	styles.push_back("detailed");
	styles.push_back("video");
	styles.push_back("grid");

	for (auto it = styles.cbegin(); it != styles.cend(); it++)
		gamelist_style->add(*it, *it, Settings::getInstance()->getString("GamelistViewStyle") == *it);

	s->addWithLabel(_("GAMELIST VIEW STYLE").c_str(), gamelist_style);
	s->addSaveFunc([gamelist_style] {
		bool needReload = false;

		if (Settings::getInstance()->getString("GamelistViewStyle") != gamelist_style->getSelected())
			needReload = true;

		Settings::getInstance()->setString("GamelistViewStyle", gamelist_style->getSelected());

		if (needReload)
			ViewController::get()->reloadAll();
	});

	{
		auto language_list = std::make_shared<OptionListComponent<std::string>>(mWindow, _("LANGUAGE").c_str(), false);

		std::string currentLang = Settings::getInstance()->getString("Language");

		if (currentLang.empty())
			currentLang = "en";

		std::vector<std::string> languages;
		languages.push_back("en");
		languages.push_back("es");

		std::string langDir = Utils::FileSystem::getHomePath() + "/.emulationstation/lang";

		if (Utils::FileSystem::isDirectory(langDir))
		{
			Utils::FileSystem::stringList files = Utils::FileSystem::getDirContent(langDir);

			for (auto it = files.cbegin(); it != files.cend(); ++it)
			{
				if (Utils::FileSystem::isRegularFile(*it) && Utils::FileSystem::getExtension(*it) == ".ini")
				{
					std::string code = Utils::FileSystem::getStem(*it);

					if (std::find(languages.begin(), languages.end(), code) == languages.end())
						languages.push_back(code);
				}
			}
		}

		for (auto& code : languages)
		{
			// ES-X: mostrar NAME= definido en [META] del archivo de idioma.
			// El valor interno sigue siendo el stem del archivo (ej. gn_PY),
			// para no romper la carga actual de locales.
			std::string label = LocaleES::getInstance().getLanguageName(code);

			// Compatibilidad con locales antiguos que no tengan NAME=.
			if (label.empty())
			{
				if (code == "en")
					label = "English";
				else if (code == "es")
					label = "Español";
				else
					label = Utils::String::toUpper(code);
			}

			language_list->add(label, code, (currentLang == code));
		}

		s->addWithLabel(_("LANGUAGE").c_str(), language_list);
		s->addSaveFunc([language_list] {
			Settings::getInstance()->setString("Language", language_list->getSelected());
			LocaleES::getInstance().loadFromSettings();
		});
	}

	// =========================================================
	// MODO DE INTERFAZ / COMPORTAMIENTO GENERAL
	// =========================================================

	auto UImodeSelection = std::make_shared<OptionListComponent<std::string>>(mWindow, _("UI MODE").c_str(), false);
	std::vector<std::string> UImodes = UIModeController::getInstance()->getUIModes();

	const std::string currentMode = Settings::getInstance()->getString("UIMode").empty()
		? "Full"
		: Settings::getInstance()->getString("UIMode");

	for (auto it = UImodes.cbegin(); it != UImodes.cend(); it++)
		UImodeSelection->add(*it, *it, (*it == currentMode));

	s->addWithLabel(_("UI MODE").c_str(), UImodeSelection);

	s->addSaveFunc([UImodeSelection, window, currentMode]
	{
		std::string selectedMode = UImodeSelection->getSelected();

		if (selectedMode == currentMode)
			return;

		if (selectedMode != "Full")
		{
			std::string msg = _("You are changing the UI to a restricted mode:") + "\n" + selectedMode + "\n";
			msg += _("This will hide most menu-options to prevent changes to the system.") + "\n";
			msg += _("To unlock and return to the full UI, enter this code:") + " \n";
			msg += "\"" + UIModeController::getInstance()->getFormattedPassKeyStr() + "\"\n\n";
			msg += _("Do you want to proceed?");

			window->pushGui(new GuiMsgBox(window, msg,
				_("YES").c_str(), [selectedMode] {
					LOG(LogDebug) << "Setting UI mode to " << selectedMode;
					Settings::getInstance()->setString("UIMode", selectedMode);
					Settings::getInstance()->saveFile();
				},
				_("NO").c_str(),
				nullptr));
		}
		else
		{
			LOG(LogDebug) << "Setting UI mode to Full";
			Settings::getInstance()->setString("UIMode", "Full");
			Settings::getInstance()->saveFile();
		}
	});

	ComponentListRow screensaver_row;
	screensaver_row.elements.clear();
	screensaver_row.addElement(std::make_shared<TextComponent>(mWindow, _("SCREENSAVER SETTINGS"), Font::get(FONT_SIZE_MEDIUM), getMenuTextColor()), true);
	screensaver_row.addElement(makeArrow(mWindow), false);
	screensaver_row.makeAcceptInputHandler(std::bind(&GuiMenu::openScreensaverOptions, this));
	s->addRow(screensaver_row);

	auto quick_sys_select = std::make_shared<SwitchComponent>(mWindow);
	quick_sys_select->setState(Settings::getInstance()->getBool("QuickSystemSelect"));
	s->addWithLabel(_("QUICK SYSTEM SELECT").c_str(), quick_sys_select);
	s->addSaveFunc([quick_sys_select] {
		Settings::getInstance()->setBool("QuickSystemSelect", quick_sys_select->getState());
	});

	// =========================================================
	// TRANSICIONES
	// =========================================================

	auto move_carousel = std::make_shared<SwitchComponent>(mWindow);
	move_carousel->setState(Settings::getInstance()->getBool("MoveCarousel"));
	s->addWithLabel(_("CAROUSEL TRANSITIONS").c_str(), move_carousel);
	s->addSaveFunc([move_carousel] {
		if (move_carousel->getState()
			&& !Settings::getInstance()->getBool("MoveCarousel")
			&& PowerSaver::getMode() == PowerSaver::INSTANT)
		{
			Settings::getInstance()->setString("PowerSaverMode", "default");
			PowerSaver::init();
		}

		Settings::getInstance()->setBool("MoveCarousel", move_carousel->getState());
	});

	std::vector<std::string> transitions;
	transitions.push_back("fade");
	transitions.push_back("slide");
	transitions.push_back("instant");

	{
		auto system_transition_style = std::make_shared<OptionListComponent<std::string>>(mWindow, _("SYSTEM CAROUSEL TRANSITION").c_str(), false);
		std::string currentSystemTransition = Settings::getInstance()->getString("SystemTransitionStyle");
		if (currentSystemTransition.empty())
			currentSystemTransition = Settings::getInstance()->getString("TransitionStyle");
		if (currentSystemTransition != "fade" && currentSystemTransition != "slide" && currentSystemTransition != "instant")
			currentSystemTransition = "fade";

		for (auto it = transitions.cbegin(); it != transitions.cend(); ++it)
			system_transition_style->add(_(*it), *it, currentSystemTransition == *it);

		s->addWithLabel(_("SYSTEM CAROUSEL TRANSITION").c_str(), system_transition_style);
		s->addSaveFunc([system_transition_style] {
			const std::string selected = system_transition_style->getSelected();
			const std::string previous = Settings::getInstance()->getString("SystemTransitionStyle");
			if (selected != "instant" && previous == "instant" && PowerSaver::getMode() == PowerSaver::INSTANT)
			{
				Settings::getInstance()->setString("PowerSaverMode", "default");
				PowerSaver::init();
			}
			Settings::getInstance()->setString("SystemTransitionStyle", selected);
		});
	}

	{
		auto list_transition_style = std::make_shared<OptionListComponent<std::string>>(mWindow, _("LIST TRANSITION STYLE").c_str(), false);

		std::string currentListTransition = Settings::getInstance()->getString("ListTransitionStyle");

		if (currentListTransition.empty())
			currentListTransition = Settings::getInstance()->getString("TransitionStyle");

		if (currentListTransition.empty())
			currentListTransition = "fade";

		for (auto it = transitions.cbegin(); it != transitions.cend(); it++)
			list_transition_style->add(_(*it), *it, currentListTransition == *it);

		s->addWithLabel(_("LIST TRANSITION STYLE").c_str(), list_transition_style);

		s->addSaveFunc([list_transition_style] {
			std::string oldValue = Settings::getInstance()->getString("ListTransitionStyle");

			if (oldValue.empty())
				oldValue = Settings::getInstance()->getString("TransitionStyle");

			if (oldValue.empty())
				oldValue = "fade";

			if (oldValue == "instant"
				&& list_transition_style->getSelected() != "instant"
				&& PowerSaver::getMode() == PowerSaver::INSTANT)
			{
				Settings::getInstance()->setString("PowerSaverMode", "default");
				PowerSaver::init();
			}

			Settings::getInstance()->setString("ListTransitionStyle", list_transition_style->getSelected());
		});
	}

	{
		auto launch_transition_style = std::make_shared<OptionListComponent<std::string>>(mWindow, _("GAME LAUNCH TRANSITION").c_str(), false);

		std::string currentLaunchTransition = Settings::getInstance()->getString("LaunchTransitionStyle");

		if (currentLaunchTransition.empty())
			currentLaunchTransition = Settings::getInstance()->getString("TransitionStyle");

		if (currentLaunchTransition.empty())
			currentLaunchTransition = "instant";

		for (auto it = transitions.cbegin(); it != transitions.cend(); it++)
			launch_transition_style->add(_(*it), *it, currentLaunchTransition == *it);

		s->addWithLabel(_("GAME LAUNCH TRANSITION").c_str(), launch_transition_style);

		s->addSaveFunc([launch_transition_style] {
			Settings::getInstance()->setString("LaunchTransitionStyle", launch_transition_style->getSelected());
		});
	}

	// =========================================================
	// OVERLAYS / INDICADORES / APARIENCIA DEL MENÚ
	// =========================================================

	{
		auto menu_dark = std::make_shared<SwitchComponent>(mWindow);
		menu_dark->setState(Settings::getInstance()->getBool("MenuDark"));
		s->addWithLabel(_("DARK MENU").c_str(), menu_dark);
		s->addSaveFunc([menu_dark] {
			Settings::getInstance()->setBool("MenuDark", menu_dark->getState());
		});
	}

	{
		auto show_clock = std::make_shared<SwitchComponent>(mWindow);
		show_clock->setState(Settings::getInstance()->getBool("ShowClock"));
		s->addWithLabel(_("CLOCK").c_str(), show_clock);
		s->addSaveFunc([show_clock] {
			Settings::getInstance()->setBool("ShowClock", show_clock->getState());
		});
	}

	{
		std::string currentClockFormat = Settings::getInstance()->getString("ClockFormat");

		if (currentClockFormat.empty())
			currentClockFormat = "24H";

		auto clock_format = std::make_shared<OptionListComponent<std::string>>(mWindow, _("CLOCK FORMAT").c_str(), false);
		clock_format->add("24H", "24H", currentClockFormat == "24H");
		clock_format->add("12H", "12H", currentClockFormat == "12H");

		s->addWithLabel(_("CLOCK FORMAT").c_str(), clock_format);
		s->addSaveFunc([clock_format] {
			Settings::getInstance()->setString("ClockFormat", clock_format->getSelected());
		});
	}

	{
		auto show_network = std::make_shared<SwitchComponent>(mWindow);
		show_network->setState(Settings::getInstance()->getBool("ShowNetworkIcon"));
		s->addWithLabel(_("NETWORK ICON").c_str(), show_network);
		s->addSaveFunc([show_network] {
			Settings::getInstance()->setBool("ShowNetworkIcon", show_network->getState());
		});
	}

	{
		auto show_bluetooth = std::make_shared<SwitchComponent>(mWindow);
		show_bluetooth->setState(Settings::getInstance()->getBool("ShowBluetoothIcon"));
		s->addWithLabel(_("BLUETOOTH ICON").c_str(), show_bluetooth);
		s->addSaveFunc([show_bluetooth] {
			Settings::getInstance()->setBool("ShowBluetoothIcon", show_bluetooth->getState());
		});
	}

	{
		auto controller_notifications = std::make_shared<SwitchComponent>(mWindow);
		controller_notifications->setState(Settings::getInstance()->getBool("ShowControllerNotifications"));
		s->addWithLabel(_("CONTROLLER NOTIFICATIONS").c_str(), controller_notifications);
		s->addSaveFunc([controller_notifications] {
			Settings::getInstance()->setBool("ShowControllerNotifications", controller_notifications->getState());
		});
	}

	// =========================================================
	// AYUDA / NAVEGACIÓN
	// =========================================================

	auto show_help = std::make_shared<SwitchComponent>(mWindow);
	show_help->setState(Settings::getInstance()->getBool("ShowHelpPrompts"));
	s->addWithLabel(_("ON-SCREEN HELP").c_str(), show_help);
	s->addSaveFunc([show_help] {
		Settings::getInstance()->setBool("ShowHelpPrompts", show_help->getState());
	});

	{
		auto iconset = std::make_shared<OptionListComponent<std::string>>(mWindow, _("HELP ICON SET").c_str(), false);

		const std::string current = Settings::getInstance()->getString("HelpIconSet").empty()
			? "default"
			: Settings::getInstance()->getString("HelpIconSet");

		iconset->add(_("DEFAULT"), "default", current == "default");
		iconset->add("psx", "psx", current == "psx");
		iconset->add("psx-light", "psx-light", current == "psx-light");
		iconset->add("psx-color", "psx-color", current == "psx-color");
		iconset->add("psx-color-2", "psx-color-2", current == "psx-color-2");
		iconset->add("snes", "snes", current == "snes");
		iconset->add("xbox", "xbox", current == "xbox");
		iconset->add("arcade", "arcade", current == "arcade");

		s->addWithLabel(_("HELP ICON SET").c_str(), iconset);

		s->addSaveFunc([iconset] {
			const std::string oldSet = Settings::getInstance()->getString("HelpIconSet");
			const std::string newSet = iconset->getSelected();

			Settings::getInstance()->setString("HelpIconSet", newSet);

			if (oldSet != newSet)
				ViewController::get()->reloadAll();
		});
	}

	// =========================================================
	// LISTAS / ORDEN / COMPORTAMIENTO DE JUEGOS
	// =========================================================

	auto ignore_articles = std::make_shared<SwitchComponent>(mWindow);
	ignore_articles->setState(Settings::getInstance()->getBool("IgnoreLeadingArticles"));
	s->addWithLabel(_("IGNORE ARTICLES (NAME SORT ONLY)").c_str(), ignore_articles);
	s->addSaveFunc([ignore_articles, window] {
		bool articles_are_ignored = Settings::getInstance()->getBool("IgnoreLeadingArticles");

		Settings::getInstance()->setBool("IgnoreLeadingArticles", ignore_articles->getState());

		if (ignore_articles->getState() != articles_are_ignored)
		{
			for (auto it = SystemData::sSystemVector.cbegin(); it != SystemData::sSystemVector.cend(); it++)
			{
				FileData* root = (*it)->getRootFolder();
				root->sort(getSortTypeFromString(root->getSortName()));
				ViewController::get()->getGameListView((*it))->onFileChanged(root, FILE_SORTED);
			}

			GuiInfoPopup* popup = new GuiInfoPopup(window, _("FILES SORTED"), 4000);
			window->setInfoPopup(popup);
		}
	});

	auto use_fullscreen_paging = std::make_shared<SwitchComponent>(mWindow);
	use_fullscreen_paging->setState(Settings::getInstance()->getBool("UseFullscreenPaging"));
	s->addWithLabel(_("USE FULL SCREEN PAGING FOR LB/RB").c_str(), use_fullscreen_paging);
	s->addSaveFunc([use_fullscreen_paging] {
		Settings::getInstance()->setBool("UseFullscreenPaging", use_fullscreen_paging->getState());
	});

	auto systemfocus_list = std::make_shared<OptionListComponent<std::string>>(mWindow, _("START ON SYSTEM").c_str(), false);
	systemfocus_list->add(_("NONE"), "", Settings::getInstance()->getString("StartupSystem") == "");

	for (auto it = SystemData::sSystemVector.cbegin(); it != SystemData::sSystemVector.cend(); it++)
	{
		if ("retropie" != (*it)->getName())
			systemfocus_list->add((*it)->getName(), (*it)->getName(), Settings::getInstance()->getString("StartupSystem") == (*it)->getName());
	}

	s->addWithLabel(_("START ON SYSTEM").c_str(), systemfocus_list);
	s->addSaveFunc([systemfocus_list] {
		Settings::getInstance()->setString("StartupSystem", systemfocus_list->getSelected());
	});

	auto enable_filter = std::make_shared<SwitchComponent>(mWindow);
	enable_filter->setState(!Settings::getInstance()->getBool("ForceDisableFilters"));
	s->addWithLabel(_("ENABLE FILTERS").c_str(), enable_filter);
	s->addSaveFunc([enable_filter] {
		bool filter_is_enabled = !Settings::getInstance()->getBool("ForceDisableFilters");

		Settings::getInstance()->setBool("ForceDisableFilters", !enable_filter->getState());

		if (enable_filter->getState() != filter_is_enabled)
			ViewController::get()->ReloadAndGoToStart();
	});

	auto disable_start = std::make_shared<SwitchComponent>(mWindow);
	disable_start->setState(Settings::getInstance()->getBool("DisableKidStartMenu"));
	s->addWithLabel(_("DISABLE START MENU IN KID MODE").c_str(), disable_start);
	s->addSaveFunc([disable_start] {
		Settings::getInstance()->setBool("DisableKidStartMenu", disable_start->getState());
	});

	mWindow->pushGui(s);
}

void GuiMenu::openOtherSettings()
{
	auto s = new GuiSettings(mWindow, _("OTHER SETTINGS").c_str());

	auto max_vram = std::make_shared<SliderComponent>(mWindow, 0.f, 1000.f, 10.f, "Mb");
	max_vram->setValue((float)(Settings::getInstance()->getInt("MaxVRAM")));
	s->addWithLabel(_("VRAM LIMIT").c_str(), max_vram);
	s->addSaveFunc([max_vram] {
		Settings::getInstance()->setInt("MaxVRAM", (int)Math::round(max_vram->getValue()));
	});

	{
		auto optimize_image_vram = std::make_shared<SwitchComponent>(mWindow);
		optimize_image_vram->setState(Settings::getInstance()->getBool("OptimizeImageVRAM"));
		s->addWithLabel(_("OPTIMIZE IMAGE VRAM").c_str(), optimize_image_vram);
		s->addSaveFunc([optimize_image_vram] {
			Settings::getInstance()->setBool("OptimizeImageVRAM", optimize_image_vram->getState());
		});
	}

#if !defined(_WIN32)
	// HIDAPI changes how SDL enumerates some USB/Bluetooth gamepads.
	// Keep the legacy input IDs unless the user opts in and restarts ES-X.
	auto sdl_hidapi = std::make_shared<SwitchComponent>(mWindow);
	sdl_hidapi->setState(Settings::getInstance()->getBool("EnableSDLHIDAPI"));
	s->addWithLabel(_("SDL HIDAPI CONTROLLERS (RESTART REQUIRED)").c_str(), sdl_hidapi);
	s->addSaveFunc([sdl_hidapi] {
		Settings::getInstance()->setBool("EnableSDLHIDAPI", sdl_hidapi->getState());
	});
#endif

	auto power_saver = std::make_shared<OptionListComponent<std::string>>(mWindow, _("POWER SAVER MODES").c_str(), false);
	std::vector<std::string> modes;
	modes.push_back("disabled");
	modes.push_back("default");
	modes.push_back("enhanced");
	modes.push_back("instant");

	for (auto it = modes.cbegin(); it != modes.cend(); it++)
		power_saver->add(*it, *it, Settings::getInstance()->getString("PowerSaverMode") == *it);

	s->addWithLabel(_("POWER SAVER MODES").c_str(), power_saver);
	s->addSaveFunc([this, power_saver] {
		if (Settings::getInstance()->getString("PowerSaverMode") != "instant" && power_saver->getSelected() == "instant")
		{
			Settings::getInstance()->setString("TransitionStyle", "instant");
			Settings::getInstance()->setString("ListTransitionStyle", "instant");
			Settings::getInstance()->setString("LaunchTransitionStyle", "instant");
			Settings::getInstance()->setBool("MoveCarousel", false);
			Settings::getInstance()->setBool("EnableSounds", false);
		}

		Settings::getInstance()->setString("PowerSaverMode", power_saver->getSelected());
		PowerSaver::init();
	});

	auto gamelistsSaveMode = std::make_shared<OptionListComponent<std::string>>(mWindow, _("SAVE METADATA").c_str(), false);
	std::vector<std::string> saveModes;
	saveModes.push_back("on exit");
	saveModes.push_back("always");
	saveModes.push_back("never");

	for (auto it = saveModes.cbegin(); it != saveModes.cend(); it++)
		gamelistsSaveMode->add(*it, *it, Settings::getInstance()->getString("SaveGamelistsMode") == *it);

	s->addWithLabel(_("SAVE METADATA").c_str(), gamelistsSaveMode);
	s->addSaveFunc([gamelistsSaveMode] {
		Settings::getInstance()->setString("SaveGamelistsMode", gamelistsSaveMode->getSelected());
	});

	auto parse_gamelists = std::make_shared<SwitchComponent>(mWindow);
	parse_gamelists->setState(Settings::getInstance()->getBool("ParseGamelistOnly"));
	s->addWithLabel(_("PARSE GAMESLISTS ONLY").c_str(), parse_gamelists);
	s->addSaveFunc([parse_gamelists] {
		Settings::getInstance()->setBool("ParseGamelistOnly", parse_gamelists->getState());
	});

	auto local_art = std::make_shared<SwitchComponent>(mWindow);
	local_art->setState(Settings::getInstance()->getBool("LocalArt"));
	s->addWithLabel(_("SEARCH FOR LOCAL ART").c_str(), local_art);
	s->addSaveFunc([local_art] {
		Settings::getInstance()->setBool("LocalArt", local_art->getState());
	});

	auto hidden_files = std::make_shared<SwitchComponent>(mWindow);
	hidden_files->setState(Settings::getInstance()->getBool("ShowHiddenFiles"));
	s->addWithLabel(_("SHOW HIDDEN FILES").c_str(), hidden_files);
	s->addSaveFunc([hidden_files] {
		Settings::getInstance()->setBool("ShowHiddenFiles", hidden_files->getState());
	});

#ifdef _OMX_
	auto omx_player = std::make_shared<SwitchComponent>(mWindow);
	omx_player->setState(Settings::getInstance()->getBool("VideoOmxPlayer"));
	s->addWithLabel(_("USE OMX PLAYER (HW ACCELERATED)").c_str(), omx_player);
	s->addSaveFunc([omx_player]
	{
		bool needReload = false;

		if (Settings::getInstance()->getBool("VideoOmxPlayer") != omx_player->getState())
			needReload = true;

		Settings::getInstance()->setBool("VideoOmxPlayer", omx_player->getState());

		if (needReload)
			ViewController::get()->reloadAll();
	});
#endif

	auto background_indexing = std::make_shared<SwitchComponent>(mWindow);
	background_indexing->setState(Settings::getInstance()->getBool("BackgroundIndexing"));
	s->addWithLabel(_("INDEX FILES DURING SCREENSAVER").c_str(), background_indexing);
	s->addSaveFunc([background_indexing] {
		Settings::getInstance()->setBool("BackgroundIndexing", background_indexing->getState());
	});

	auto framerate = std::make_shared<SwitchComponent>(mWindow);
	framerate->setState(Settings::getInstance()->getBool("DrawFramerate"));
	s->addWithLabel(_("SHOW FRAMERATE").c_str(), framerate);
	s->addSaveFunc([framerate] {
		Settings::getInstance()->setBool("DrawFramerate", framerate->getState());
	});

	mWindow->pushGui(s);
}

void GuiMenu::openConfigInput()
{
	Window* window = mWindow;

	window->pushGui(new GuiMsgBox(window, _("ARE YOU SURE YOU WANT TO CONFIGURE INPUT?"),
		_("YES").c_str(),
		[window] {
			window->pushGui(new GuiDetectDevice(window, false, nullptr));
		},
		_("NO").c_str(),
		nullptr)
	);
}

void GuiMenu::openQuitMenu()
{
	auto s = new GuiSettings(mWindow, _("QUIT").c_str());

	Window* window = mWindow;
	bool confirm_quit = Settings::getInstance()->getBool("ConfirmQuit");

	ComponentListRow row;

	if (UIModeController::getInstance()->isUIModeFull())
	{
		auto static restart_es_fx = []() {
			Scripting::fireEvent("quit");

			if (quitES(QuitMode::RESTART))
				LOG(LogWarning) << "Restart terminated with non-zero result!";
		};

		if (confirm_quit)
		{
			row.makeAcceptInputHandler([window] {
				window->pushGui(new GuiMsgBox(window, _("REALLY RESTART?"), _("YES").c_str(), restart_es_fx, _("NO").c_str(), nullptr));
			});
		}
		else
		{
			row.makeAcceptInputHandler(restart_es_fx);
		}

		row.addElement(std::make_shared<TextComponent>(window, _("RESTART EMULATIONSTATION"), Font::get(FONT_SIZE_MEDIUM), getMenuTextColor()), true);
		s->addRow(row);

		if (Settings::getInstance()->getBool("ShowExit"))
		{
			auto static quit_es_fx = [] {
				Scripting::fireEvent("quit");
				quitES();
			};

			row.elements.clear();

			if (confirm_quit)
			{
				row.makeAcceptInputHandler([window] {
					window->pushGui(new GuiMsgBox(window, _("REALLY QUIT?"), _("YES").c_str(), quit_es_fx, _("NO").c_str(), nullptr));
				});
			}
			else
			{
				row.makeAcceptInputHandler(quit_es_fx);
			}

			row.addElement(std::make_shared<TextComponent>(window, _("QUIT EMULATIONSTATION"), Font::get(FONT_SIZE_MEDIUM), getMenuTextColor()), true);
			s->addRow(row);
		}
	}

	auto static reboot_sys_fx = [] {
		Scripting::fireEvent("quit", "reboot");
		Scripting::fireEvent("reboot");

		if (quitES(QuitMode::REBOOT))
			LOG(LogWarning) << "Restart terminated with non-zero result!";
	};

	row.elements.clear();

	if (confirm_quit)
	{
		row.makeAcceptInputHandler([window] {
			window->pushGui(new GuiMsgBox(window, _("REALLY RESTART?"), _("YES").c_str(), reboot_sys_fx, _("NO").c_str(), nullptr));
		});
	}
	else
	{
		row.makeAcceptInputHandler(reboot_sys_fx);
	}

	row.addElement(std::make_shared<TextComponent>(window, _("RESTART SYSTEM"), Font::get(FONT_SIZE_MEDIUM), getMenuTextColor()), true);
	s->addRow(row);

	auto static shutdown_sys_fx = [] {
		Scripting::fireEvent("quit", "shutdown");
		Scripting::fireEvent("shutdown");

		if (quitES(QuitMode::SHUTDOWN))
			LOG(LogWarning) << "Shutdown terminated with non-zero result!";
	};

	row.elements.clear();

	if (confirm_quit)
	{
		row.makeAcceptInputHandler([window] {
			window->pushGui(new GuiMsgBox(window, _("REALLY SHUTDOWN?"), _("YES").c_str(), shutdown_sys_fx, _("NO").c_str(), nullptr));
		});
	}
	else
	{
		row.makeAcceptInputHandler(shutdown_sys_fx);
	}

	row.addElement(std::make_shared<TextComponent>(window, _("SHUTDOWN SYSTEM"), Font::get(FONT_SIZE_MEDIUM), getMenuTextColor()), true);
	s->addRow(row);

	mWindow->pushGui(s);
}

void GuiMenu::addVersionInfo()
{
	mVersion.setVisible(false);
}

void GuiMenu::openScreensaverOptions()
{
	mWindow->pushGui(new GuiGeneralScreensaverOptions(mWindow, _("SCREENSAVER SETTINGS").c_str()));
}

void GuiMenu::openEmulatorSettings()
{
	GuiSettings* systemsMenu = new GuiSettings(mWindow, _("EMULATOR SETTINGS").c_str());
	RetroPieDecorations::addSelector(mWindow, systemsMenu, "Decoration.Global");
	bool found = false;
	for (auto* system : SystemData::sSystemVector)
	{
		if (!hasRuncommandEmulators(system))
			continue;
		found = true;
		ComponentListRow row;
		row.addElement(std::make_shared<TextComponent>(
			mWindow, system->getFullName(), Font::get(FONT_SIZE_MEDIUM),
			getMenuTextColor()), true);
		row.addElement(makeArrow(mWindow), false);
		row.makeAcceptInputHandler([this, system] { openSystemEmulatorSettings(system); });
		systemsMenu->addRow(row);
	}
	if (!found)
	{
		delete systemsMenu;
		mWindow->pushGui(new GuiMsgBox(mWindow,
			_("NO RETROPIE EMULATORS FOUND"), _("OK")));
		return;
	}
	mWindow->pushGui(systemsMenu);
}

void GuiMenu::openSystemEmulatorSettings(SystemData* system)
{
	if (!hasRuncommandEmulators(system))
		return;

	const std::string systemName = system->getName();
	const std::vector<std::string> choices = RetroPieRuncommand::emulators(systemName);
	const std::string current = RetroPieRuncommand::getValue(
		RetroPieRuncommand::systemConfig(systemName), "default");

	auto emulator = std::make_shared<OptionListComponent<std::string>>(
		mWindow, _("DEFAULT EMULATOR"), false);

	// Runcommand can have no default value, or a now-unavailable default.
	// Keep the old state selected until the user chooses an installed emulator.
	if (current.empty())
		emulator->add(_("NOT SET (RUNCOMMAND)"), "", true);
	else if (!RetroPieRuncommand::validChoice(choices, current))
		emulator->add(_("UNAVAILABLE (CURRENT)") + ": " + current, current, true);

	for (const auto& entry : choices)
		emulator->add(entry, entry, entry == current);

	GuiSettings* settings = new GuiSettings(mWindow, system->getFullName().c_str());
	settings->addWithLabel(_("DEFAULT EMULATOR"), emulator);
	RetroPieDecorations::addSelector(mWindow, settings, RetroPieDecorations::systemKey(systemName), systemName);

	Window* window = mWindow;
	settings->addSaveFunc([window, systemName, current, emulator]
	{
		const std::string selected = emulator->getSelected();
		if (selected == current)
			return;
		if (!RetroPieRuncommand::setSystemDefault(systemName, selected))
			window->pushGui(new GuiMsgBox(window,
				_("COULD NOT SAVE RETROPIE EMULATOR SETTINGS"), _("OK")));
	});
	mWindow->pushGui(settings);
}

void GuiMenu::openCollectionSystemSettings()
{
	mWindow->pushGui(new GuiCollectionSystemsOptions(mWindow));
}

void GuiMenu::openThemeOptions()
{
	mWindow->pushGui(new GuiThemeOptions(mWindow));
}

void GuiMenu::onSizeChanged()
{
	mVersion.setSize(mSize.x(), 0);
	mVersion.setPosition(0, mSize.y() - mVersion.getSize().y());
	}

	void GuiMenu::addEntry(const std::string& name, unsigned int color, bool add_arrow, const std::function<void()>& func)
{
	std::shared_ptr<Font> font = Font::get(FONT_SIZE_MEDIUM);

	ComponentListRow row;
	row.addElement(std::make_shared<TextComponent>(mWindow, name, font, color), true);

	if (add_arrow)
	{
		std::shared_ptr<ImageComponent> bracket = makeArrow(mWindow);
		row.addElement(bracket, false);
	}

	row.makeAcceptInputHandler(func);
	mMenu.addRow(row);
}


bool GuiMenu::input(InputConfig* config, Input input)
{
	if (GuiComponent::input(config, input))
		return true;

	if ((config->isMappedTo("b", input) || config->isMappedTo("start", input)) && input.value != 0)
	{
		playMenuBackSound();
		delete this;
		return true;
	}

	return false;
}

HelpStyle GuiMenu::getHelpStyle()
{
	HelpStyle style = HelpStyle();
	style.applyTheme(ViewController::get()->getState().getSystem()->getTheme(), "system");
	return style;
}

std::vector<HelpPrompt> GuiMenu::getHelpPrompts()
{
	std::vector<HelpPrompt> prompts;
	prompts.push_back(HelpPrompt("up/down", _("CHOOSE")));
	prompts.push_back(HelpPrompt("a", _("SELECT")));
	prompts.push_back(HelpPrompt("start", _("CLOSE")));
	return prompts;
}

