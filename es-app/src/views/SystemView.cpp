#include "views/SystemView.h"

#include "animations/LambdaAnimation.h"
#include "guis/GuiMsgBox.h"
#include "guis/GuiInfoTextViewer.h"
#include "views/UIModeController.h"
#include "views/ViewController.h"
#include "Log.h"
#include "Scripting.h"
#include "Settings.h"
#include "SystemData.h"
#include "PlatformId.h"
#include "Window.h"
#include "LocaleES.h"
#include "Sound.h"
#include "NavigationSounds.h"

#include "components/ImageComponent.h"
#include "components/GridTileComponent.h"
#include "components/ScrollableContainer.h"
#include "components/TextComponent.h"
#ifdef _OMX_
#include "components/VideoPlayerComponent.h"
#endif
#include "components/VideoVlcComponent.h"
#include "renderers/Renderer.h"
#include "resources/ResourceManager.h"
#include "utils/StringUtil.h"
#include "math/Misc.h"

#include <algorithm>
#include <sstream>
#include <cmath>
#include <unordered_map>
#include <limits>
#include <memory>
#include <cctype>
#include <initializer_list>

// Opt-in label over a missing per-system logo's existing fallback image.
// Unlike itemTemplate, this derives from the normal ImageComponent and keeps
// the original per-system logo geometry, size, rotation and carousel behavior.
namespace
{
class SystemFallbackLogo : public ImageComponent
{
public:
    SystemFallbackLogo(Window* window,
                       const std::shared_ptr<ThemeData>& theme,
                       const std::string& systemName)
        : ImageComponent(window, false, false)
        , mCaption(window, systemName, Font::get(FONT_SIZE_MEDIUM),
                   0xFFFFFFFF, ALIGN_CENTER)
        , mPositionFraction(0.5f, 0.50f)
        , mSizeFraction(0.94f, 0.28f)
    {
        const ThemeData::ThemeElement* style =
            theme->getElement("system", "logoText", "text");
        if (style)
        {
            if (style->has("pos"))
                mPositionFraction = style->get<Vector2f>("pos");
            if (style->has("size"))
                mSizeFraction = style->get<Vector2f>("size");
        }

        mCaption.applyTheme(theme, "system", "logoText",
            ThemeFlags::FONT_PATH | ThemeFlags::FONT_SIZE |
            ThemeFlags::COLOR | ThemeFlags::FORCE_UPPERCASE |
            ThemeFlags::LINE_SPACING);
        mCaption.setText(systemName); // Never a static text string for all systems
        mCaption.setOrigin(0.5f, 0.5f);
        addChild(&mCaption);
        placeCaption();
    }

    void onSizeChanged() override
    {
        ImageComponent::onSizeChanged();
        placeCaption();
    }

    // ImageComponent::setOpacity does not propagate to children; synchronize
    // the caption with the regular carousel's per-logo fade.
    void setOpacity(unsigned char opacity) override
    {
        ImageComponent::setOpacity(opacity);
        mCaption.setOpacity(opacity);
    }

private:
    void placeCaption()
    {
        const Vector2f size = getSize();
        if (size.x() <= 0.0f || size.y() <= 0.0f)
            return;

        mCaption.setSize(size.x() * mSizeFraction.x(),
                         size.y() * mSizeFraction.y());
        mCaption.setPosition(size.x() * mPositionFraction.x(),
                             size.y() * mPositionFraction.y());
    }

    TextComponent mCaption;
    Vector2f mPositionFraction;
    Vector2f mSizeFraction;
};
}


namespace {
std::string hardwareKey(std::string value)
{
    value = Utils::String::trim(value);
    std::transform(value.begin(), value.end(), value.begin(),
        [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return value;
}
bool aliasIs(const std::string& value, std::initializer_list<const char*> aliases)
{
    for (const char* alias : aliases)
        if (value == alias) return true;
    return false;
}
// Category tabs are resolved once for each system; no XML expression engine.
std::string systemCategory(SystemData* system, const std::shared_ptr<ThemeData>& theme)
{
    if (!system) return "";
    const std::string name = hardwareKey(system->getName());
    if (aliasIs(name, {"ports","portmaster","openbor","solarus","cavestory"})) return "port";
    if (aliasIs(name, {"pinball","vpinball","fpinball","visualpinball"})) return "pinball";
    if (aliasIs(name, {"retropie","emulators","tools","apps","applications","desktop",
                        "kodi","settings","custom-collections"}) ||
        name.compare(0, 5, "auto-") == 0) return "extension";
    if (aliasIs(name, {"arcade","mame","mame-advmame","fba","fbneo","cps","cps1",
                        "cps2","cps3","naomi","naomi2","atomiswave","model2",
                        "model3","daphne"})) return "arcade";

    // PS5/Swatch-style per-system metadata is optional; Folder and Collection
    // are storage categories, so never treat those as hardware types.
    const std::string hardware = theme
        ? hardwareKey(theme->getVariable("systemHardwareType")) : "";
    if (hardware == "port" || hardware == "ports") return "port";
    // "Portable", "Portátil", "Portatile" etc. use a shared prefix.
    if (hardware.find("port") == 0 || hardware.find("handheld") == 0) return "portable";
    if (hardware.find("consol") == 0) return "console";
    if (hardware.find("comput") == 0 || hardware.find("ordenad") == 0) return "computer";
    if (hardware.find("arcad") == 0) return "arcade";
    if (hardware.find("pinball") == 0 || hardware.find("flipper") == 0) return "pinball";
    if (hardware.find("extens") == 0) return "extension";

    for (PlatformIds::PlatformId id : system->getPlatformIds())
    {
        switch (id)
        {
            case PlatformIds::ARCADE: case PlatformIds::DAPHNE:
                return "arcade";
            case PlatformIds::ATARI_LYNX: case PlatformIds::NEOGEO_POCKET:
            case PlatformIds::NEOGEO_POCKET_COLOR: case PlatformIds::NINTENDO_3DS:
            case PlatformIds::NINTENDO_DS: case PlatformIds::NINTENDO_POKEMON_MINI:
            case PlatformIds::GAME_BOY: case PlatformIds::GAME_BOY_ADVANCE:
            case PlatformIds::GAME_BOY_COLOR: case PlatformIds::NINTENDO_GAME_AND_WATCH:
            case PlatformIds::SEGA_GAME_GEAR: case PlatformIds::PLAYSTATION_VITA:
            case PlatformIds::PLAYSTATION_PORTABLE: case PlatformIds::WONDERSWAN:
            case PlatformIds::WONDERSWAN_COLOR:
                return "portable";
            case PlatformIds::AMIGA: case PlatformIds::AMSTRAD_CPC:
            case PlatformIds::APPLE_II: case PlatformIds::ATARI_800:
            case PlatformIds::ATARI_ST: case PlatformIds::ATARI_XE:
            case PlatformIds::BBC_MICRO: case PlatformIds::COMMODORE_64:
            case PlatformIds::J2ME: case PlatformIds::MAC_OS: case PlatformIds::MSX:
            case PlatformIds::PC: case PlatformIds::SAM_COUPE:
            case PlatformIds::SHARP_X1: case PlatformIds::SHARP_X6800:
            case PlatformIds::THOMSON_MOTO: case PlatformIds::NEC_PC_8801:
            case PlatformIds::NEC_PC_9801: case PlatformIds::ZX_SPECTRUM:
            case PlatformIds::ZX81_SINCLAR: case PlatformIds::TRS80_COLOR_COMPUTER:
            case PlatformIds::TANDY: case PlatformIds::TI_99:
            case PlatformIds::DRAGON32: case PlatformIds::FMTOWNS:
                return "computer";
            case PlatformIds::OPENBOR: case PlatformIds::SOLARUS:
                return "port";
            case PlatformIds::PLATFORM_UNKNOWN: case PlatformIds::PLATFORM_IGNORE:
                break;
            default:
                return "console";
        }
    }
    // Most common RetroPie system names when <platform> is absent.
    if (aliasIs(name, {"psp","psvita","gb","gbc","gba","gbh","gbch","gbah",
                        "nds","n3ds","gamegear","atarilynx","ngp","ngpc",
                        "wonderswan","wonderswancolor","wswan","wswanc",
                        "pokemini","gameandwatch"})) return "portable";
    if (aliasIs(name, {"pc","dos","windows","macintosh","amiga","amiga500",
                        "amiga1200","amstradcpc","c64","c128","vic20","msx",
                        "msx2","apple2","zxspectrum","pc88","pc98","x68000",
                        "fmtowns","atarist","atari800","bbcmicro","tic80",
                        "pico8","j2me"})) return "computer";
    if (aliasIs(name, {"nes","snes","n64","gc","wii","wiiu","switch",
                        "psx","ps1","ps2","ps3","ps4","xbox","xbox360",
                        "genesis","megadrive","mastersystem","saturn",
                        "dreamcast","segacd","sega32x","sg-1000",
                        "atari2600","atari5200","atari7800","colecovision",
                        "intellivision","3do","pcengine","pcenginecd","pcfx",
                        "neogeo","neogeocd"})) return "console";
    return ""; // Unknown -> retain original style, not a guessed category.
}
}

// buffer values for scrolling velocity (left, stopped, right)
const int logoBuffersLeft[]  = { -5, -2, -1 };
const int logoBuffersRight[] = {  1,  2,  5 };

// ─────────────────────────────────────────────
// Helpers: descripción resuelta desde ThemeData (system-description)
// ─────────────────────────────────────────────
static inline bool looksLikeUnresolvedPlaceholder(const std::string& s)
{
	return (s.find("${") != std::string::npos);
}

static inline std::string getResolvedThemeText(const std::shared_ptr<ThemeData>& theme,
                                               const std::string& view,
                                               const std::string& key)
{
	if (!theme) return "";

	const ThemeData::ThemeElement* elem = theme->getElement(view, key, "text");
	if (!elem) return "";

	if (!elem->has("text")) return "";

	std::string out = elem->get<std::string>("text");
	out = Utils::String::trim(out);

	if (out.empty()) return "";
	if (looksLikeUnresolvedPlaceholder(out)) return "";

	return out;
}

// Crea un componente desde el tema para un key (image/text).
static inline GuiComponent* makeThemedGuiComponent(Window* window,
                                                   const std::shared_ptr<ThemeData>& theme,
                                                   const std::string& view,
                                                   const std::string& key)
{
	if (!theme) return nullptr;

	const ThemeData::ThemeElement* elem = theme->getElement(view, key, "");
	if (!elem) return nullptr;

	GuiComponent* comp = nullptr;

	if (elem->type == "image")
		comp = new ImageComponent(window);
	else if (elem->type == "text")
		comp = new TextComponent(window);
	else
		return nullptr;

	comp->setDefaultZIndex(10);
	comp->applyTheme(theme, view, key, ThemeFlags::ALL);
	return comp;
}

// ─────────────────────────────────────────────
// Extras locales para el carrusel, sin tocar header
// ─────────────────────────────────────────────
namespace
{
	struct SystemCarouselExtras
	{
		bool logoPosSet = false;
		Vector2f logoPos = Vector2f::Zero();

		float logoOffsetX = 0.0f;
		float logoOffsetY = 0.0f;

		float selectedLogoOffsetX = 0.0f;
		float selectedLogoOffsetY = 0.0f;

		float logoSpacingX = std::numeric_limits<float>::quiet_NaN();
		float logoSpacingY = std::numeric_limits<float>::quiet_NaN();

		// Pulso suave del sistema central/seleccionado.
		// El tiempo queda local a SystemView y no requiere tocar el header.
		bool selectedLogoPulse = false;
		float selectedLogoPulseTime = 0.0f;

		// Pulso de opacidad del logo central, configurado en <carousel>.
		bool logoOpacityPulse = false;
		float logoOpacityPulseMin = 0.65f;
		float logoOpacityPulseMax = 1.0f;
		float logoOpacityPulseDuration = 1600.0f;
		float logoOpacityPulseTime = 0.0f;
	};

	static std::unordered_map<const SystemView*, SystemCarouselExtras> sCarouselExtras;

	static inline SystemCarouselExtras& getCarouselExtras(const SystemView* view)
	{
		return sCarouselExtras[view];
	}

	static inline bool validSpacing(float v)
	{
		return std::isfinite(v) && v > 0.0f;
	}

	// ─────────────────────────────────────────
	// Extras locales para info de sistema
	// ─────────────────────────────────────────
	struct SystemInfoExtras
	{
		std::unique_ptr<TextComponent> gamesLabel;
		std::unique_ptr<TextComponent> gameCount;

		bool gamesLabelEnabled = false;
		bool gameCountEnabled  = false;
		bool fragmentedEnabled = false;
	};

	// Visual temable de la descripción de cada sistema. Se mantiene fuera de
	// SystemViewData para no modificar el header ni la semántica de las entradas.
	struct SystemDescriptionVisual
	{
		// Declarar primero el texto hace que el contenedor se destruya antes
		// (orden inverso), mientras todavía existe su child no propietario.
		std::unique_ptr<TextComponent> text;
		std::unique_ptr<ScrollableContainer> container;
	};

	struct SystemDescriptionExtras
	{
		std::unordered_map<SystemData*, SystemDescriptionVisual> bySystem;
	};

	static std::unordered_map<const SystemView*, SystemInfoExtras> sInfoExtras;
	static std::unordered_map<const SystemView*, SystemDescriptionExtras> sDescriptionExtras;

	static inline SystemInfoExtras& getInfoExtras(const SystemView* view)
	{
		return sInfoExtras[view];
	}

	static inline SystemDescriptionExtras& getDescriptionExtras(const SystemView* view)
	{
		return sDescriptionExtras[view];
	}

	static inline SystemDescriptionVisual* getDescriptionVisual(
		const SystemView* view, SystemData* system)
	{
		if (!system)
			return nullptr;

		auto viewIt = sDescriptionExtras.find(view);
		if (viewIt == sDescriptionExtras.end())
			return nullptr;

		auto visualIt = viewIt->second.bySystem.find(system);
		if (visualIt == viewIt->second.bySystem.end())
			return nullptr;

		return &visualIt->second;
	}

	static inline void setComponentOpacity(TextComponent* comp, float value01)
	{
		if (!comp) return;
		const float clamped = std::max(0.0f, std::min(1.0f, value01));
		comp->setOpacity((unsigned char)(clamped * 255.0f));
	}

	static inline float getComponentOpacity01(TextComponent* comp)
	{
		if (!comp) return 0.0f;
		return comp->getOpacity() / 255.0f;
	}
}

	static inline void resetFrameAnimationsInExtras(const std::vector<GuiComponent*>& extras)
	{
		for (GuiComponent* extra : extras)
		{
			if (!extra)
				continue;

			ImageComponent* image =
				dynamic_cast<ImageComponent*>(extra);

			if (image)
				image->resetFrameAnimation();
		}
	}

void SystemView::refreshMostPlayedVideo()
{
	if (!mMostPlayedVideo)
		return;

	// Detener y limpiar siempre el sistema anterior antes de cargar el nuevo.
	mMostPlayedVideo->onHide();
	mMostPlayedVideo->topWindow(false);
	mMostPlayedVideo->setVideo("");
	mMostPlayedVideo->setImage("");
	mMostPlayedVideo->setVisible(false);

	if (!mShowing ||
	    mEntries.empty() ||
	    mCursor < 0 ||
	    mCursor >= static_cast<int>(mEntries.size()))
	{
		return;
	}

	SystemData* system = mEntries.at(mCursor).object;
	if (!system)
		return;

	const std::shared_ptr<ThemeData>& theme = system->getTheme();
	if (!theme)
		return;

	// Un único reproductor compartido: sin extras adicionales ni dos
	// videos simultáneos. El modo aleatorio es completamente opcional.
	const bool randomVideo =
		theme->getElement("system", "randomGameVideo", "video") != nullptr;
	const char* elementName = randomVideo ? "randomGameVideo" : "mostPlayedVideo";
	const ThemeData::ThemeElement* elem =
		theme->getElement("system", elementName, "video");

	if (!elem)
		return;

	using namespace ThemeFlags;
	mMostPlayedVideo->applyTheme(
		theme,
		"system",
		elementName,
		POSITION | SIZE | DELAY | Z_INDEX | ROTATION | VISIBLE);

	const bool themeVisible = mMostPlayedVideo->isVisible();
	const std::string imagePath = randomVideo ? "" : system->getMostPlayedImage();
	const std::string videoPath = randomVideo ?
		system->getRandomVideo() : system->getMostPlayedVideo();

	mMostPlayedVideo->setImage(imagePath);
	const bool hasVideo = mMostPlayedVideo->setVideo(videoPath);
	const bool hasImage = !imagePath.empty();

	mMostPlayedVideo->setVisible(themeVisible && (hasVideo || hasImage));

	if (mMostPlayedVideo->isVisible())
	{
		// El reproductor no es child de SystemView, por eso debemos
		// propagar manualmente el estado de ventana activa.
		mMostPlayedVideo->topWindow(true);
		mMostPlayedVideo->onShow();
	}
}

SystemView::SystemView(Window* window) :
	IList<SystemViewData, SystemData*>(window, LIST_SCROLL_STYLE_SLOW, LIST_ALWAYS_LOOP),
	mSystemInfo(window, "SYSTEM INFO", Font::get(FONT_SIZE_SMALL), 0x33333300, ALIGN_CENTER),

	// ES-X: selector de imagen y numeración para SystemView textlist.
	mTextListSelectorImage(window),

	mMostPlayedVideo(nullptr),
	mViewNeedsReload(true),
	mShowing(false),
	mInfoFocus(false)
{
	auto& loc = LocaleES::getInstance();
	loc.loadFromSettings();

	mSystemInfo.setText(loc.translate("SYSTEM INFO"));

	mCamOffset = 0;
	mExtrasCamOffset = 0;
	mExtrasFadeOpacity = 0.0f;
	mScrollSnd.reset();

	// asegurar entradas locales
	getCarouselExtras(this);
	getDescriptionExtras(this);
	SystemInfoExtras& infoExtras = getInfoExtras(this);
	infoExtras.gamesLabel.reset(new TextComponent(window, "", Font::get(FONT_SIZE_SMALL), 0xFFFFFFFF, ALIGN_LEFT));
	infoExtras.gameCount.reset(new TextComponent(window, "", Font::get(FONT_SIZE_SMALL), 0xFFFFFFFF, ALIGN_RIGHT));

#ifdef _OMX_
	if (Settings::getInstance()->getBool("VideoOmxPlayer"))
		mMostPlayedVideo.reset(new VideoPlayerComponent(window, ""));
	else
		mMostPlayedVideo.reset(new VideoVlcComponent(window, ""));
#else
	mMostPlayedVideo.reset(new VideoVlcComponent(window, ""));
#endif

	mMostPlayedVideo->setDefaultZIndex(10);
	mMostPlayedVideo->setVisible(false);

	setSize((float)Renderer::getScreenWidth(), (float)Renderer::getScreenHeight());
	populate();
}

SystemView::~SystemView()
{
	if (mMostPlayedVideo)
	{
		mMostPlayedVideo->onHide();
		mMostPlayedVideo.reset();
	}

	// Limpiar extras estáticos antes del teardown global de Window/GUI.
	auto itInfo = sInfoExtras.find(this);
	if (itInfo != sInfoExtras.end())
	{
		itInfo->second.gamesLabel.reset();
		itInfo->second.gameCount.reset();
		sInfoExtras.erase(itInfo);
	}

	auto itCarousel = sCarouselExtras.find(this);
	if (itCarousel != sCarouselExtras.end())
	{
		sCarouselExtras.erase(itCarousel);
	}

	auto itDescription = sDescriptionExtras.find(this);
	if (itDescription != sDescriptionExtras.end())
	{
		itDescription->second.bySystem.clear();
		sDescriptionExtras.erase(itDescription);
	}
}

void SystemView::populate()
{
	// Los contenedores no forman parte de backgroundExtras; liberar primero
	// las instancias visuales de la población anterior.
	getDescriptionExtras(this).bySystem.clear();
	mEntries.clear();

    // The old theme loader may apply different per-system layouts in turn.
    // Skip legacy logo allocation only when EVERY visible system uses grid.
    // Mixed theme collections must keep their legacy logos ready for fallback.
    const bool allSystemThemesGrid = std::all_of(
        SystemData::sSystemVector.cbegin(),
        SystemData::sSystemVector.cend(),
        [](SystemData* system)
        {
            if (!system->isVisible())
                return true;
            const auto& theme = system->getTheme();
            return theme && theme->getElement("system", "imagegrid", "imagegrid");
        });

	for(auto it = SystemData::sSystemVector.cbegin(); it != SystemData::sSystemVector.cend(); it++)
	{
		const std::shared_ptr<ThemeData>& theme = (*it)->getTheme();

		if(mViewNeedsReload)
			getViewElements(theme);

		if((*it)->isVisible())
		{
			Entry e;
			e.name   = (*it)->getName();
			e.object = *it;

			// init data
			e.data.infoButton = nullptr;
			e.data.infoButtonSelected = nullptr;
			e.data.hasDescription = false;
			e.data.descriptionText.clear();

			// Prefer the translated collection title in the existing logo
			// fallback. The stable genre-* IDs are settings keys, not UI text.
			const std::string fallbackName =
				(*it)->isCollection() && (*it)->getName().compare(0, 6, "genre-") == 0
				? (*it)->getFullName() : (*it)->getName();

			// The grid binds only visible tiles; avoid allocating unused legacy
			// logo components for every installed system (important on SBCs).
			if (mCarousel.displayMode != "grid" || !allSystemThemesGrid)
			{
			// make logo
			const ThemeData::ThemeElement* logoElem = theme->getElement("system", "logo", "image");
			if(logoElem)
			{
				const std::string path = logoElem->has("path") ?
					logoElem->get<std::string>("path") : "";
				const std::string defaultPath = logoElem->has("default") ?
					logoElem->get<std::string>("default") : "";

				const bool logoExists =
					!path.empty() && ResourceManager::getInstance()->fileExists(path);
				const bool defaultExists =
					!defaultPath.empty() && ResourceManager::getInstance()->fileExists(defaultPath);

				if(logoExists || defaultExists)
				{
					const ThemeData::ThemeElement* carouselElem =
						theme->getElement("system", "systemcarousel", "carousel");
					const bool labelMissingLogo =
						carouselElem && carouselElem->has("showFallbackName") &&
						carouselElem->get<bool>("showFallbackName") &&
						mCarousel.displayMode != "textlist" &&
						!logoExists && defaultExists;

					ImageComponent* logo = labelMissingLogo ?
						static_cast<ImageComponent*>(new SystemFallbackLogo(
							mWindow, theme, fallbackName)) :
						static_cast<ImageComponent*>(new ImageComponent(mWindow, false, false));

					// Preserve the same image loading and dimensions as ES-X main.
					logo->setMaxSize(mCarousel.logoSize * mCarousel.logoScale);
					logo->applyTheme(theme, "system", "logo", ThemeFlags::PATH | ThemeFlags::COLOR);
					logo->setRotateByTargetSize(true);
					e.data.logo = std::shared_ptr<GuiComponent>(logo);
				}
			}

			if(!e.data.logo)
			{
				// Sin logo gráfico: mostrar el nombre sobre una tarjeta oscura
				// legible tanto en temas claros como oscuros. Antes el texto
				// predeterminado era negro y desaparecía con fondos oscuros.
				// Si el tema define logoText, su color/fondo tienen prioridad.
				TextComponent* text = new TextComponent(
					mWindow,
					fallbackName,
					Font::get(FONT_SIZE_LARGE),
					0xF0F0F0FF,
					ALIGN_CENTER);

				const ThemeData::ThemeElement* logoTextElem =
					theme->getElement("system", "logoText", "text");
				if(!logoTextElem || !logoTextElem->has("color"))
					text->setBackgroundColor(0x191919CC);

				text->setSize(mCarousel.logoSize * mCarousel.logoScale);
				text->applyTheme(
					(*it)->getTheme(),
					"system",
					"logoText",
					ThemeFlags::FONT_PATH
						| ThemeFlags::FONT_SIZE
						| ThemeFlags::COLOR
						| ThemeFlags::FORCE_UPPERCASE
						| ThemeFlags::LINE_SPACING
						| ThemeFlags::TEXT);

				e.data.logo = std::shared_ptr<GuiComponent>(text);

				if(mCarousel.type == VERTICAL || mCarousel.type == VERTICAL_WHEEL)
				{
					text->setHorizontalAlignment(mCarousel.logoAlignment);
					text->setVerticalAlignment(ALIGN_CENTER);
				}
				else
				{
					text->setHorizontalAlignment(ALIGN_CENTER);
					text->setVerticalAlignment(mCarousel.logoAlignment);
				}
			}

			if(mCarousel.type == VERTICAL || mCarousel.type == VERTICAL_WHEEL)
			{
				if(mCarousel.logoAlignment == ALIGN_LEFT)
					e.data.logo->setOrigin(0, 0.5);
				else if(mCarousel.logoAlignment == ALIGN_RIGHT)
					e.data.logo->setOrigin(1.0, 0.5);
				else
					e.data.logo->setOrigin(0.5, 0.5);
			}
			else
			{
				if(mCarousel.logoAlignment == ALIGN_TOP)
					e.data.logo->setOrigin(0.5, 0);
				else if(mCarousel.logoAlignment == ALIGN_BOTTOM)
					e.data.logo->setOrigin(0.5, 1);
				else
					e.data.logo->setOrigin(0.5, 0.5);
			}

			Vector2f denormalized = mCarousel.logoSize * e.data.logo->getOrigin();
			e.data.logo->setPosition(denormalized.x(), denormalized.y(), 0.0);
			}

			// delete any existing extras
			for(auto extra : e.data.backgroundExtras)
				delete extra;
			e.data.backgroundExtras.clear();

			// make background extras

			const std::string category = systemCategory(*it, theme);
			for (const auto& extra : ThemeData::makeExtrasWithMetadata(theme, "system", mWindow))
			{
				const auto* elem = theme->getElement("system", extra.name, "text");
				if (elem && elem->has("activeFor") && !category.empty() &&
				    hardwareKey(elem->get<std::string>("activeFor")) == category)
				{
					if (TextComponent* tab = dynamic_cast<TextComponent*>(extra.component))
					{
						if (elem->has("activeColor"))
							tab->setColor(elem->get<unsigned int>("activeColor"));
						if (elem->has("activeFontPath") && tab->getFont())
							tab->setFont(Font::get(tab->getFont()->getSize(),
								elem->get<std::string>("activeFontPath")));
					}
				}
				e.data.backgroundExtras.push_back(extra.component);
			}

			// ─────────────────────────────────────────────
			// Descripción: dato completo + visual limitado/recortado.
			// El elemento XML NO debe usar extra="true", para evitar que
			// ThemeData::makeExtras() cree además un TextComponent libre.
			// ─────────────────────────────────────────────
			e.data.descriptionText = getResolvedThemeText(theme, "system", "system-description");
			e.data.hasDescription  = !e.data.descriptionText.empty();

			const ThemeData::ThemeElement* descriptionElem =
				theme->getElement("system", "system-description", "text");

			if (descriptionElem && e.data.hasDescription)
			{
				SystemDescriptionVisual visual;
				visual.text.reset(new TextComponent(
					mWindow,
					e.data.descriptionText,
					Font::get(FONT_SIZE_SMALL),
					0xFFFFFFFF,
					ALIGN_LEFT));
				visual.container.reset(new ScrollableContainer(mWindow, 4000));

				visual.container->setDefaultZIndex(40);
				visual.text->setDefaultZIndex(0);

				// El contenedor recibe posición, tamaño, origen, visibilidad y zIndex.
				// GuiComponent ignora las propiedades tipográficas que no le corresponden.
				visual.container->applyTheme(
					theme,
					"system",
					"system-description",
					ThemeFlags::ALL);

				// El texto recibe la tipografía y el estilo del mismo elemento,
				// pero queda anclado al origen local del contenedor.
				visual.text->applyTheme(
					theme,
					"system",
					"system-description",
					ThemeFlags::ALL);
				visual.text->setPosition(0.0f, 0.0f, 0.0f);
				visual.text->setOrigin(0.0f, 0.0f);
				visual.text->setZIndex(0);
				visual.text->setSize(visual.container->getSize().x(), 0.0f);
				visual.text->setText(e.data.descriptionText);

				visual.container->addChild(visual.text.get());
				visual.container->setAutoScroll(true, 4000);

				getDescriptionExtras(this).bySystem.emplace(*it, std::move(visual));
			}

			// ─────────────────────────────────────────────
			// infoButton (idle/focused) temable
			// ─────────────────────────────────────────────
			if (e.data.hasDescription)
			{
				GuiComponent* idle = makeThemedGuiComponent(mWindow, theme, "system", "infoButton");
				GuiComponent* sel  = makeThemedGuiComponent(mWindow, theme, "system", "infoButtonSelected");

				if (idle)
				{
					e.data.infoButton = idle;
					e.data.backgroundExtras.push_back(idle);
				}
				if (sel)
				{
					e.data.infoButtonSelected = sel;
					e.data.infoButtonSelected->setVisible(false);
					e.data.backgroundExtras.push_back(sel);
				}
			}

			// sort the extras by z-index
			std::stable_sort(
				e.data.backgroundExtras.begin(),
				e.data.backgroundExtras.end(),
				[](GuiComponent* a, GuiComponent* b)
				{
					return b->getZIndex() > a->getZIndex();
				});

			this->add(e);
		}
	}

	if(mEntries.size() == 0)
	{
		if(!UIModeController::getInstance()->isUIModeFull())
		{
			Settings::getInstance()->setString("UIMode", "Full");
			mWindow->pushGui(new GuiMsgBox(
				mWindow,
				"The selected UI mode has nothing to show,\n returning to UI mode: FULL",
				"OK",
				nullptr));
		}
	}

	// Reset foco al reconstruir
	mInfoFocus = false;

	// ─────────────────────────────────────────────
	// FIX (wheel stability): si repoblamos, dejar offsets/animaciones en estado estable
	// ─────────────────────────────────────────────
	cancelAnimation(0);
	cancelAnimation(1);
	cancelAnimation(2);

	mCamOffset = (float)mCursor;
	mExtrasCamOffset = (float)mCursor;
	mExtrasFadeOpacity = 0.0f;

	setInfoFocus(false);
	rebuildSystemGrid();
	refreshMostPlayedVideo();
}

void SystemView::onShow()
{
	mShowing = true;
	mSystemGridHeldX = mSystemGridHeldY = 0;
	mSystemGridRepeatElapsed = 0;

	// ES-X: al volver desde una gamelist o un juego, dejar la vista
	// de sistemas en un estado completamente estable.
	finishAnimation(0);
	cancelAnimation(1);
	cancelAnimation(2);

	mCamOffset = static_cast<float>(mCursor);
	mExtrasCamOffset = static_cast<float>(mCursor);
	mExtrasFadeOpacity = 0.0f;

	setInfoFocus(false);

	// Una salida durante el cambio de sistema puede dejar la información
	// con una opacidad intermedia. Restaurarla al reaparecer la vista.
	SystemInfoExtras& infoExtras = getInfoExtras(this);
	mSystemInfo.setOpacity(255);

	if (infoExtras.gamesLabelEnabled)
		setComponentOpacity(infoExtras.gamesLabel.get(), 1.0f);

	if (infoExtras.gameCountEnabled)
		setComponentOpacity(infoExtras.gameCount.get(), 1.0f);

	// Reiniciar únicamente la animación del sistema visible.
	if (!mEntries.empty() &&
	    mCursor >= 0 &&
	    mCursor < static_cast<int>(mEntries.size()))
	{
		resetFrameAnimationsInExtras(
			mEntries.at(mCursor).data.backgroundExtras);

		if (SystemDescriptionVisual* visual =
				getDescriptionVisual(this, mEntries.at(mCursor).object))
		{
			if (visual->container)
				visual->container->reset();
		}
	}

	refreshMostPlayedVideo();
}

void SystemView::onHide()
{
	mShowing = false;
	mSystemGridHeldX = mSystemGridHeldY = 0;

	if (mMostPlayedVideo)
	{
		mMostPlayedVideo->onHide();
		mMostPlayedVideo->topWindow(false);
	}
}

void SystemView::goToSystem(SystemData* system, bool animate)
{
	setCursor(system);

	if(!animate)
		finishAnimation(0);
}

// helper local para reproducir scroll de sistema
inline void playSystemScrollSound(SystemData* sys,
                                  const std::shared_ptr<Sound>& scrollFromCarousel)
{
	if (scrollFromCarousel)
	{
		scrollFromCarousel->play();
		return;
	}

	if (!sys)
		return;

	const std::shared_ptr<ThemeData>& theme = sys->getTheme();
	if (!theme)
		return;

	auto snd = NavigationSounds::getFromTheme(theme, "systembrowse");
	if (!snd)
		snd = NavigationSounds::getFromTheme(theme, "scroll");

	if (snd)
		snd->play();
}


bool SystemView::moveSystemGrid(int dx, int dy)
{
    if (mEntries.empty() || (dx == 0 && dy == 0))
        return false;

    const int columns = std::max(1, mSystemGridColumns);
    const int currentRow = mCursor / columns;
    const int currentColumn = mCursor % columns;
    const int targetColumn = currentColumn + dx;
    const int targetRow = currentRow + dy;
    if (targetColumn < 0 || targetColumn >= columns || targetRow < 0)
        return false;

    int next = targetRow * columns + targetColumn;
    if (next >= size()) {
        // In an incomplete final row, select the nearest existing column.
        if (dy > 0 && targetRow * columns < size())
            next = size() - 1;
        else
            return false;
    }
    if (next == mCursor)
        return false;

    mCursor = next;  // One cursor for the grid, extras, launch and collections.
    onCursorChanged(CURSOR_STOPPED);
    playSystemScrollSound(getSelected(), mScrollSnd);
    return true;
}

// ─────────────────────────────────────────────
// InfoButton focus helpers
// ─────────────────────────────────────────────
bool SystemView::selectedHasInfo() const
{
	if (mEntries.empty()) return false;
	const SystemViewData& d = mEntries.at(mCursor).data;

	if (!d.hasDescription) return false;
	return (d.infoButton != nullptr || d.infoButtonSelected != nullptr);
}

void SystemView::setInfoFocus(bool focus)
{
	mInfoFocus = focus;

	if (mEntries.empty()) return;
	SystemViewData& d = mEntries.at(mCursor).data;

	if (!d.infoButton && !d.infoButtonSelected)
		return;

	if (d.infoButton)
		d.infoButton->setVisible(!mInfoFocus);

	if (d.infoButtonSelected)
		d.infoButtonSelected->setVisible(mInfoFocus);
}

bool SystemView::input(InputConfig* config, Input input)
{
	if(input.value != 0)
	{
		if(config->getDeviceId() == DEVICE_KEYBOARD && input.value &&
		   input.id == SDLK_r && SDL_GetModState() & KMOD_LCTRL &&
		   Settings::getInstance()->getBool("Debug"))
		{
			LOG(LogInfo) << " Reloading all";
			ViewController::get()->reloadAll();
			return true;
		}

		const bool gridMode = mCarousel.displayMode == "grid";
		const bool carouselIsVertical = (mCarousel.type == VERTICAL || mCarousel.type == VERTICAL_WHEEL);

		if (!mInfoFocus)
		{
			if (selectedHasInfo() && !gridMode)
			{
				if (!carouselIsVertical && config->isMappedLike("down", input))
				{
					setInfoFocus(true);
					return true;
				}
				if (carouselIsVertical && config->isMappedLike("right", input))
				{
					setInfoFocus(true);
					return true;
				}
			}
		}
		else
		{
			if (config->isMappedTo("b", input) || config->isMappedTo("back", input))
			{
				setInfoFocus(false);
				return true;
			}

			if (!carouselIsVertical && config->isMappedLike("up", input))
			{
				setInfoFocus(false);
				return true;
			}
			if (carouselIsVertical && config->isMappedLike("left", input))
			{
				setInfoFocus(false);
				return true;
			}

			if (config->isMappedTo("a", input))
			{
				if (!mEntries.empty())
				{
					const SystemViewData& d = mEntries.at(mCursor).data;
					if (d.hasDescription && !d.descriptionText.empty())
					{
						std::string title = getSelected() ? getSelected()->getName() : "INFO";
						mWindow->pushGui(new GuiInfoTextViewer(mWindow, title, d.descriptionText));
					}
				}
				return true;
			}

			if (config->isMappedLike("left", input) ||
				config->isMappedLike("right", input) ||
				config->isMappedLike("up", input) ||
				config->isMappedLike("down", input))
			{
				return true;
			}

			if (config->isMappedTo("x", input))
				return true;

			return true;
		}

        if (gridMode)
        {
            if (selectedHasInfo() && config->isMappedTo("y", input))
            {
                mSystemGridHeldX = mSystemGridHeldY = 0;
                setInfoFocus(true);
                return true;
            }
            int dx = 0, dy = 0;
            if (config->isMappedLike("left", input)) dx = -1;
            else if (config->isMappedLike("right", input)) dx = 1;
            else if (config->isMappedLike("up", input)) dy = -1;
            else if (config->isMappedLike("down", input)) dy = 1;
            if (dx != 0 || dy != 0)
            {
                if (mSystemGridHeldX != dx || mSystemGridHeldY != dy)
                {
                    moveSystemGrid(dx, dy);
                    mSystemGridRepeatElapsed = 0;
                    mSystemGridFirstRepeat = true;
                }
                mSystemGridHeldX = dx;
                mSystemGridHeldY = dy;
                return true;
            }
        }

		bool moved = false;

		if (!gridMode) switch(mCarousel.type)
		{
		case VERTICAL:
		case VERTICAL_WHEEL:
			if(config->isMappedLike("up", input))
			{
				moved = listInput(-1);
				if (moved)
					playSystemScrollSound(getSelected(), mScrollSnd);
				return true;
			}
			if(config->isMappedLike("down", input))
			{
				moved = listInput(1);
				if (moved)
					playSystemScrollSound(getSelected(), mScrollSnd);
				return true;
			}
			break;

		case HORIZONTAL:
		case HORIZONTAL_WHEEL:
		default:
			if(config->isMappedLike("left", input))
			{
				moved = listInput(-1);
				if (moved)
					playSystemScrollSound(getSelected(), mScrollSnd);
				return true;
			}
			if(config->isMappedLike("right", input))
			{
				moved = listInput(1);
				if (moved)
					playSystemScrollSound(getSelected(), mScrollSnd);
				return true;
			}
			break;
		}

		if(config->isMappedTo("a", input))
		{
			if (mInfoFocus)
				return true;

			std::shared_ptr<Sound> selectSnd;

			SystemData* sys = getSelected();
			if(sys != nullptr)
			{
				const std::shared_ptr<ThemeData>& theme = sys->getTheme();
				if (theme)
				{
					selectSnd = NavigationSounds::getFromTheme(theme, "select");

					if (!selectSnd && theme->hasView("system"))
					{
						const ThemeData::ThemeElement* selectElem =
							theme->getElement("system", "selectSound", "sound");

						if(selectElem && selectElem->has("path"))
						{
							std::string path = selectElem->get<std::string>("path");
							if(!path.empty())
								selectSnd = Sound::get(path);
						}
					}
				}
			}

			if(selectSnd)
				selectSnd->play();

			stopScrolling();
			setInfoFocus(false);
			ViewController::get()->goToGameList(getSelected());
			return true;
		}

		if(config->isMappedTo("x", input))
		{
			setInfoFocus(false);
			setCursor(SystemData::getRandomSystem());
			return true;
		}
	}
	else
	{
        if (mCarousel.displayMode == "grid")
        {
            // Only the released direction cancels repeating: a different
            // button release must not interrupt a held D-pad direction.
            const bool releasedHeldDirection =
                (mSystemGridHeldX == -1 && config->isMappedLike("left", input)) ||
                (mSystemGridHeldX ==  1 && config->isMappedLike("right", input)) ||
                (mSystemGridHeldY == -1 && config->isMappedLike("up", input)) ||
                (mSystemGridHeldY ==  1 && config->isMappedLike("down", input));
            if (releasedHeldDirection)
            {
                mSystemGridHeldX = mSystemGridHeldY = 0;
                mSystemGridRepeatElapsed = 0;
            }
        }
		else if(config->isMappedLike("left", input) ||
		   config->isMappedLike("right", input) ||
		   config->isMappedLike("up", input) ||
		   config->isMappedLike("down", input))
			listInput(0);

		Scripting::fireEvent("system-select", this->IList::getSelected()->getName(), "input");

		if(!UIModeController::getInstance()->isUIModeKid() &&
		   config->isMappedTo("select", input) &&
		   Settings::getInstance()->getBool("ScreenSaverControls"))
		{
			mWindow->startScreenSaver();
			mWindow->renderScreenSaver();
			return true;
		}
	}

	return GuiComponent::input(config, input);
}

void SystemView::update(int deltaTime)
{
	listUpdate(deltaTime);
	GuiComponent::update(deltaTime);

    if (mShowing && mCarousel.displayMode == "grid")
    {
        for (auto& tile : mSystemGridTiles)
            tile->update(deltaTime);

        if (mSystemGridHeldX != 0 || mSystemGridHeldY != 0)
        {
            mSystemGridRepeatElapsed += deltaTime;
            const int threshold = mSystemGridFirstRepeat ? 350 : 145;
            if (mSystemGridRepeatElapsed >= threshold)
            {
                mSystemGridRepeatElapsed %= threshold;
                mSystemGridFirstRepeat = false;
                moveSystemGrid(mSystemGridHeldX, mSystemGridHeldY);
            }
        }
    }

	if (mMostPlayedVideo)
		mMostPlayedVideo->update(deltaTime);

	// Pulso del sistema central: avanza únicamente cuando el carrusel está
	// completamente detenido. Al desplazarse se reinicia para evitar saltos.
	SystemCarouselExtras& carouselExtras = getCarouselExtras(this);
	const bool carouselStable =
		(getScrollingVelocity() == 0) &&
		(std::fabs(mCamOffset - static_cast<float>(mCursor)) < 0.001f);

	if (mShowing && carouselExtras.selectedLogoPulse && carouselStable)
	{
		carouselExtras.selectedLogoPulseTime += static_cast<float>(deltaTime) / 1000.0f;

		// Mantener el valor pequeño para evitar pérdida de precisión tras muchas horas.
		if (carouselExtras.selectedLogoPulseTime >= 1.5f)
			carouselExtras.selectedLogoPulseTime =
				std::fmod(carouselExtras.selectedLogoPulseTime, 1.5f);
	}
	else
	{
		carouselExtras.selectedLogoPulseTime = 0.0f;
	}

	// ES-X: tiempo del pulso de opacidad del logo central.
	if (mShowing && carouselExtras.logoOpacityPulse && carouselStable)
	{
		carouselExtras.logoOpacityPulseTime += static_cast<float>(deltaTime);

		const float duration =
			std::max(100.0f, carouselExtras.logoOpacityPulseDuration);

		if (carouselExtras.logoOpacityPulseTime >= duration)
			carouselExtras.logoOpacityPulseTime =
				std::fmod(carouselExtras.logoOpacityPulseTime, duration);
	}
	else
	{
		carouselExtras.logoOpacityPulseTime = 0.0f;
	}

	// ES-X: actualizar los extras del sistema actualmente visible.
	// Esto permite que ImageComponent::update() ejecute animaciones
	// como pulseOpacity en imágenes extra="true".
	if (mShowing && !mEntries.empty())
	{
		const int index = mCursor;

		if (index >= 0 && index < static_cast<int>(mEntries.size()))
		{
			SystemViewData& data = mEntries.at(index).data;

			for (GuiComponent* extra : data.backgroundExtras)
			{
				if (extra)
					extra->update(deltaTime);
			}

			if (SystemDescriptionVisual* visual =
					getDescriptionVisual(this, mEntries.at(index).object))
			{
				if (visual->container)
					visual->container->update(deltaTime);
			}
		}
	}
}

void SystemView::onCursorChanged(const CursorState& /*state*/)
{
    if (mCarousel.displayMode == "grid" && !mEntries.empty())
    {
        const int row = mCursor / std::max(1, mSystemGridColumns);
        if (row < mSystemGridFirstRow)
            mSystemGridFirstRow = row;
        else if (row >= mSystemGridFirstRow + mSystemGridRows)
            mSystemGridFirstRow = row - mSystemGridRows + 1;
    }
	updateHelpPrompts();

	// El nuevo sistema seleccionado comienza el pulso desde reposo.
	getCarouselExtras(this).selectedLogoPulseTime = 0.0f;
	getCarouselExtras(this).logoOpacityPulseTime = 0.0f;

	// Al cambiar sistema, volver el foco al carrusel y refrescar visibilidad del botón
	setInfoFocus(false);

	// Actualizar la vista previa del sistema (más jugado o vídeo aleatorio).
	refreshMostPlayedVideo();

	// ES-X: al cambiar de sistema, reiniciar únicamente los fondos vivos
	// del sistema que acaba de quedar seleccionado.
	if (!mEntries.empty() &&
	    mCursor >= 0 &&
	    mCursor < static_cast<int>(mEntries.size()))
	{
		resetFrameAnimationsInExtras(
			mEntries.at(mCursor).data.backgroundExtras);

		if (SystemDescriptionVisual* visual =
				getDescriptionVisual(this, mEntries.at(mCursor).object))
		{
			if (visual->container)
				visual->container->reset();
		}
	}

	float startPos = mCamOffset;

	float posMax = (float)mEntries.size();
	float target = (float)mCursor;

	float endPos = target;
	float dist   = abs(endPos - startPos);

	if(abs(target + posMax - startPos) < dist)
		endPos = target + posMax;
	if(abs(target - posMax - startPos) < dist)
		endPos = target - posMax;

	cancelAnimation(1);
	cancelAnimation(2);

	std::string transition_style = Settings::getInstance()->getString("SystemTransitionStyle");
	if (transition_style.empty())
		transition_style = Settings::getInstance()->getString("TransitionStyle");
	if (transition_style != "fade" && transition_style != "slide" && transition_style != "instant")
		transition_style = "fade";
	bool goFast                  = transition_style == "instant";

	SystemInfoExtras& infoExtras = getInfoExtras(this);

	const bool fragmented = infoExtras.fragmentedEnabled;
	const float infoStartOpacity       = mSystemInfo.getOpacity() / 255.f;
	const float gamesLabelStartOpacity = getComponentOpacity01(infoExtras.gamesLabel.get());
	const float gameCountStartOpacity  = getComponentOpacity01(infoExtras.gameCount.get());

	Animation* infoFadeOut = new LambdaAnimation(
		[infoStartOpacity, gamesLabelStartOpacity, gameCountStartOpacity, fragmented, this](float t)
		{
			if (!fragmented)
			{
				const float alpha = Math::lerp(infoStartOpacity, 0.f, t);
				mSystemInfo.setOpacity((unsigned char)(alpha * 255));
			}

			SystemInfoExtras& extras = getInfoExtras(this);
			setComponentOpacity(extras.gamesLabel.get(), Math::lerp(gamesLabelStartOpacity, 0.f, t));
			setComponentOpacity(extras.gameCount.get(), Math::lerp(gameCountStartOpacity, 0.f, t));
		},
		(int)(std::max(infoStartOpacity, 0.01f) * (goFast ? 10 : 150)));

	unsigned int gameCount = getSelected()->getDisplayedGameCount();
	LocaleES& loc = LocaleES::getInstance();

	setAnimation(
		infoFadeOut,
		0,
		[this, gameCount, &loc]()
		{
			std::stringstream ss;
			SystemInfoExtras& extras = getInfoExtras(this);

			if(!getSelected()->isGameSystem())
			{
				ss << loc.translate("CONFIGURATION");

				if (extras.gamesLabel)
					extras.gamesLabel->setText(loc.translate("CONFIGURATION"));
				if (extras.gameCount)
					extras.gameCount->setText("");
			}
			else
			{
				ss << gameCount << " "
				   << loc.translate(gameCount == 1 ? "GAME" : "GAMES")
				   << " "
				   << loc.translate("AVAILABLE");

				if (extras.gamesLabel)
					extras.gamesLabel->setText(loc.translate(gameCount == 1 ? "GAME" : "GAMES"));

				if (extras.gameCount)
				{
					std::stringstream gc;
					gc << gameCount;
					extras.gameCount->setText(gc.str());
				}
			}

			mSystemInfo.setText(ss.str());
		},
		false,
		1);

	Animation* infoFadeIn = new LambdaAnimation(
		[fragmented, this](float t)
		{
			if (!fragmented)
				mSystemInfo.setOpacity((unsigned char)(Math::lerp(0.f, 1.f, t) * 255));

			SystemInfoExtras& extras = getInfoExtras(this);
			setComponentOpacity(extras.gamesLabel.get(), t);
			setComponentOpacity(extras.gameCount.get(), t);
		},
		goFast ? 10 : 300);

	setAnimation(infoFadeIn, goFast ? 0 : 2000, nullptr, false, 2);

	if(endPos == mCamOffset && endPos == mExtrasCamOffset)
	{
		// An interrupted fade must not leave a permanent dark overlay.
		cancelAnimation(0);
		mExtrasFadeOpacity = 0.0f;
		return;
	}

	Animation* anim;
	bool move_carousel = Settings::getInstance()->getBool("MoveCarousel");

	if(transition_style == "fade")
	{
		float startExtrasFade = mExtrasFadeOpacity;
		anim = new LambdaAnimation(
			[this, startExtrasFade, startPos, endPos, posMax, move_carousel](float t)
			{
				t -= 1;
				float f = Math::lerp(startPos, endPos, t * t * t + 1);
				if(f < 0)
					f += posMax;
				if(f >= posMax)
					f -= posMax;

				this->mCamOffset = move_carousel ? f : endPos;

				t += 1;
				if(t < 0.3f)
					this->mExtrasFadeOpacity = Math::lerp(startExtrasFade, 1.0f, t / 0.3f);
				else if(t < 0.7f)
					this->mExtrasFadeOpacity = 1.0f;
				else
					this->mExtrasFadeOpacity = Math::lerp(1.0f, 0.0f, (t - 0.7f) / 0.3f);

				if(t > 0.5f)
					this->mExtrasCamOffset = endPos;
			},
			500);
	}
	else if(transition_style == "slide")
	{
		anim = new LambdaAnimation(
			[this, startPos, endPos, posMax, move_carousel](float t)
			{
				t -= 1;
				float f = Math::lerp(startPos, endPos, t * t * t + 1);
				if(f < 0)
					f += posMax;
				if(f >= posMax)
					f -= posMax;

				this->mCamOffset       = move_carousel ? f : endPos;
				this->mExtrasCamOffset = f;
			},
			500);
	}
	else
	{
		anim = new LambdaAnimation(
			[this, startPos, endPos, posMax, move_carousel](float t)
			{
				t -= 1;
				float f = Math::lerp(startPos, endPos, t * t * t + 1);
				if(f < 0)
					f += posMax;
				if(f >= posMax)
					f -= posMax;

				this->mCamOffset       = move_carousel ? f : endPos;
				this->mExtrasCamOffset = endPos;
			},
			move_carousel ? 500 : 1);
	}

	// Keep this slot without a completion callback: replacing an animation
	// destroys its controller and runs that callback even when interrupted.
	setAnimation(anim, 0, nullptr, false, 0);
}

void SystemView::render(const Transform4x4f& parentTrans)
{
	if(size() == 0)
		return;

	Transform4x4f trans = getTransform() * parentTrans;

	SystemInfoExtras& infoExtras = getInfoExtras(this);

	float infoMinZ = mSystemInfo.getZIndex();
	float infoMaxZ = mSystemInfo.getZIndex();

	if (infoExtras.gamesLabelEnabled && infoExtras.gamesLabel)
	{
		infoMinZ = std::min(infoMinZ, infoExtras.gamesLabel->getZIndex());
		infoMaxZ = std::max(infoMaxZ, infoExtras.gamesLabel->getZIndex());
	}

	if (infoExtras.gameCountEnabled && infoExtras.gameCount)
	{
		infoMinZ = std::min(infoMinZ, infoExtras.gameCount->getZIndex());
		infoMaxZ = std::max(infoMaxZ, infoExtras.gameCount->getZIndex());
	}

	const float lowerZ = std::min(mCarousel.zIndex, infoMinZ);
	const float upperZ = std::max(mCarousel.zIndex, infoMaxZ);

	renderExtras(trans, INT16_MIN, lowerZ);
	renderFade(trans);

	if(mCarousel.zIndex > infoMinZ)
		renderInfoBar(trans);
	else
		renderCarousel(trans);

	renderExtras(trans, lowerZ, upperZ);

	if(mCarousel.zIndex > infoMinZ)
		renderCarousel(trans);
	else
		renderInfoBar(trans);

	renderExtras(trans, upperZ, INT16_MAX);
}

std::vector<HelpPrompt> SystemView::getHelpPrompts()
{
	LocaleES& loc = LocaleES::getInstance();

	std::vector<HelpPrompt> prompts;

	const bool gridMode = (mCarousel.displayMode == "grid");
	const bool carouselIsVertical = (mCarousel.type == VERTICAL || mCarousel.type == VERTICAL_WHEEL);

	if (!mInfoFocus)
	{
		if (gridMode)
			prompts.push_back(HelpPrompt("up/down/left/right", loc.translate("CHOOSE")));
		else if (carouselIsVertical)
			prompts.push_back(HelpPrompt("up/down", loc.translate("CHOOSE")));
		else
			prompts.push_back(HelpPrompt("left/right", loc.translate("CHOOSE")));

		prompts.push_back(HelpPrompt("a", loc.translate("SELECT")));
		prompts.push_back(HelpPrompt("x", loc.translate("RANDOM")));

		if (selectedHasInfo())
		{
			if (gridMode)
				prompts.push_back(HelpPrompt("y", "INFO"));
			else if (carouselIsVertical)
				prompts.push_back(HelpPrompt("right", "INFO"));
			else
				prompts.push_back(HelpPrompt("down", "INFO"));
		}
	}
	else
	{
		prompts.push_back(HelpPrompt("a", "INFO"));
		prompts.push_back(HelpPrompt("b", loc.translate("BACK")));

		if (carouselIsVertical)
			prompts.push_back(HelpPrompt("left", loc.translate("BACK")));
		else
			prompts.push_back(HelpPrompt("up", loc.translate("BACK")));
	}

	if(!UIModeController::getInstance()->isUIModeKid() &&
	   Settings::getInstance()->getBool("ScreenSaverControls"))
	{
		prompts.push_back(HelpPrompt("select", loc.translate("LAUNCH SCREENSAVER")));
	}

	return prompts;
}

HelpStyle SystemView::getHelpStyle()
{
	HelpStyle style;
	style.applyTheme(mEntries.at(mCursor).object->getTheme(), "system");
	return style;
}

void SystemView::onThemeChanged(const std::shared_ptr<ThemeData>& /*theme*/)
{
	LOG(LogDebug) << "SystemView::onThemeChanged()";
	mViewNeedsReload = true;
	populate();
}

void SystemView::getViewElements(const std::shared_ptr<ThemeData>& theme)
{
	LOG(LogDebug) << "SystemView::getViewElements()";

	getDefaultElements();

	SystemInfoExtras& infoExtras = getInfoExtras(this);
	infoExtras.gamesLabelEnabled = false;
	infoExtras.gameCountEnabled  = false;
	infoExtras.fragmentedEnabled = false;

	if(!theme->hasView("system"))
		return;

	const ThemeData::ThemeElement* carouselElem = theme->getElement("system", "systemcarousel", "carousel");
	if(carouselElem)
		getCarouselFromTheme(carouselElem);

    // A system imagegrid is opt-in. It takes precedence over the legacy
    // carousel only for themes that declare it in their system view.
    const ThemeData::ThemeElement* gridElem = theme->getElement("system", "imagegrid", "imagegrid");
    if (gridElem)
        readSystemGridTheme(gridElem);

	const ThemeData::ThemeElement* sysInfoElem = theme->getElement("system", "systemInfo", "text");
	if(sysInfoElem)
		mSystemInfo.applyTheme(theme, "system", "systemInfo", ThemeFlags::ALL);

	const ThemeData::ThemeElement* gamesLabelElem = theme->getElement("system", "systemGames", "text");
	if (gamesLabelElem && infoExtras.gamesLabel)
	{
		infoExtras.gamesLabel->applyTheme(theme, "system", "systemGames", ThemeFlags::ALL);
		infoExtras.gamesLabelEnabled = true;
	}

	const ThemeData::ThemeElement* gameCountElem = theme->getElement("system", "systemGameCount", "text");
	if (gameCountElem && infoExtras.gameCount)
	{
		infoExtras.gameCount->applyTheme(theme, "system", "systemGameCount", ThemeFlags::ALL);
		infoExtras.gameCountEnabled = true;
	}

	infoExtras.fragmentedEnabled = (infoExtras.gamesLabelEnabled || infoExtras.gameCountEnabled);

	mViewNeedsReload = false;
}



// System grid uses only the existing theme parser's <imagegrid> and <gridtile>.
// It deliberately does not instantiate ImageGridComponent<SystemData*>:
// that game's implementation calls FileData::getType() for fallback images.
void SystemView::readSystemGridTheme(const ThemeData::ThemeElement* elem)
{
    if (!elem)
        return;

    const Vector2f screen((float)Renderer::getScreenWidth(),
                          (float)Renderer::getScreenHeight());
    mCarousel.displayMode = "grid";
    mCarousel.color = mCarousel.colorEnd = 0xFFFFFF00;
    mCarousel.origin = Vector2f::Zero();
    mCarousel.pos = Vector2f(0.075f * screen.x(), 0.06f * screen.y());
    mCarousel.size = Vector2f(0.85f * screen.x(), 0.635f * screen.y());

    if (elem->has("pos"))
        mCarousel.pos = elem->get<Vector2f>("pos") * screen;
    if (elem->has("size"))
        mCarousel.size = elem->get<Vector2f>("size") * screen;
    if (elem->has("margin"))
        mSystemGridMargin = elem->get<Vector2f>("margin") * screen;
    if (elem->has("padding"))
        mSystemGridPadding = elem->get<Vector4f>("padding") *
            Vector4f(screen.x(), screen.y(), screen.x(), screen.y());
    if (elem->has("autoLayout"))
    {
        const Vector2f grid = elem->get<Vector2f>("autoLayout");
        mSystemGridColumns = std::max(1, std::min(8, (int)grid.x()));
        mSystemGridRows = std::max(1, std::min(6, (int)grid.y()));
    }
    if (elem->has("autoLayoutSelectedZoom"))
        mSystemGridSelectedZoom = std::max(1.0f, std::min(1.25f,
            elem->get<float>("autoLayoutSelectedZoom")));
    if (elem->has("zIndex"))
        mCarousel.zIndex = elem->get<float>("zIndex");
}

void SystemView::rebuildSystemGrid()
{
    mSystemGridTiles.clear();
    mSystemGridLabels.clear();
    mSystemGridBoundIndices.clear();
    mSystemGridHeldX = mSystemGridHeldY = 0;
    mSystemGridRepeatElapsed = 0;
    mSystemGridFirstRepeat = true;
    mSystemGridFirstRow = 0;

    if (mCarousel.displayMode != "grid" || mEntries.empty())
        return;

    const int cols = std::max(1, mSystemGridColumns);
    const int rows = std::max(1, mSystemGridRows);
    const float cellW = (mCarousel.size.x() - mSystemGridPadding.x() -
        mSystemGridPadding.z() - (cols - 1) * mSystemGridMargin.x()) / cols;
    const float cellH = (mCarousel.size.y() - mSystemGridPadding.y() -
        mSystemGridPadding.w() - (rows - 1) * mSystemGridMargin.y()) / rows;
    if (cellW <= 2.0f || cellH <= 2.0f)
        return;

    auto theme = mEntries.at(mCursor).object->getTheme();
    const int visible = cols * rows;
    mSystemGridTiles.reserve(visible);
    mSystemGridLabels.reserve(visible);
    mSystemGridBoundIndices.assign(visible, -1);

    for (int i = 0; i < visible; ++i)
    {
        auto tile = std::make_shared<GridTileComponent>(mWindow);
        tile->applyTheme(theme, "system", "gridtile", ThemeFlags::ALL);
        tile->setOrigin(0.5f, 0.5f);
        tile->forceSize(Vector2f(cellW, cellH), mSystemGridSelectedZoom);
        tile->setSelected(false, false, nullptr, true);
        mSystemGridTiles.push_back(tile);

        auto label = std::make_shared<TextComponent>(
            mWindow, "", Font::get(FONT_SIZE_SMALL), 0x333333FF, ALIGN_CENTER);
        label->applyTheme(theme, "system", "logoText",
            ThemeFlags::FONT_PATH | ThemeFlags::FONT_SIZE |
            ThemeFlags::COLOR | ThemeFlags::FORCE_UPPERCASE);
        label->setHorizontalAlignment(ALIGN_CENTER);
        label->setVerticalAlignment(ALIGN_CENTER);
        label->setOrigin(0.5f, 0.5f);
        label->setSize(cellW * 0.82f, cellH * 0.55f);
        mSystemGridLabels.push_back(label);
    }

    const int row = mCursor / cols;
    mSystemGridFirstRow = std::max(0, row - rows + 1);
}

// Select a localized system logo when the theme ships one, without requiring
// language-specific XML copies. Example: auto-favorites-es.svg takes
// precedence over auto-favorites.svg for Spanish UI. PNG is also supported.
// This affects only the opt-in system grid, not legacy carousels.
static std::string resolveSystemGridLogo(const std::string& primary,
                                         const std::string& fallback)
{
    auto exists = [](const std::string& candidate) -> bool
    {
        return !candidate.empty() &&
            ResourceManager::getInstance()->fileExists(candidate);
    };
    auto localized = [](const std::string& original,
                        const std::string& language) -> std::string
    {
        if (original.empty() || language.empty())
            return "";
        const size_t dot = original.find_last_of('.');
        const size_t slash = original.find_last_of("/\\");
        if (dot == std::string::npos ||
            (slash != std::string::npos && dot <= slash))
            return "";
        return original.substr(0, dot) + "-" + language + original.substr(dot);
    };

    std::string language = Settings::getInstance()->getString("Language");
    std::replace(language.begin(), language.end(), '-', '_');
    const size_t regionSeparator = language.find('_');
    const std::string baseLanguage = language.substr(0, regionSeparator);

    auto tryLanguage = [&](const std::string& code) -> std::string
    {
        if (code.empty())
            return "";
        const std::string primaryLocalized = localized(primary, code);
        if (exists(primaryLocalized))
            return primaryLocalized;
        const std::string fallbackLocalized = localized(fallback, code);
        if (exists(fallbackLocalized))
            return fallbackLocalized;
        return "";
    };

    std::string imagePath = tryLanguage(language);
    if (imagePath.empty() && baseLanguage != language)
        imagePath = tryLanguage(baseLanguage);
    if (imagePath.empty() && exists(primary))
        imagePath = primary;
    if (imagePath.empty() && exists(fallback))
        imagePath = fallback;
    return imagePath;
}

void SystemView::renderSystemGrid(const Transform4x4f& trans)
{
    if (mEntries.empty() || mSystemGridTiles.empty())
        return;

    const int cols = std::max(1, mSystemGridColumns);
    const int rows = std::max(1, mSystemGridRows);
    const float cellW = (mCarousel.size.x() - mSystemGridPadding.x() -
        mSystemGridPadding.z() - (cols - 1) * mSystemGridMargin.x()) / cols;
    const float cellH = (mCarousel.size.y() - mSystemGridPadding.y() -
        mSystemGridPadding.w() - (rows - 1) * mSystemGridMargin.y()) / rows;
    if (cellW <= 2.0f || cellH <= 2.0f)
        return;

    Transform4x4f gridTrans = trans;
    gridTrans.translate(Vector3f(mCarousel.pos.x(), mCarousel.pos.y(), 0.0f));
    Renderer::pushClipRect(
        Vector2i((int)gridTrans.translation().x(), (int)gridTrans.translation().y()),
        Vector2i((int)mCarousel.size.x(), (int)mCarousel.size.y()));

    int selectedSlot = -1;
    for (size_t slot = 0; slot < mSystemGridTiles.size(); ++slot)
    {
        const int localRow = (int)slot / cols;
        const int localColumn = (int)slot % cols;
        const int idx = (mSystemGridFirstRow + localRow) * cols + localColumn;
        auto& tile = mSystemGridTiles[slot];
        auto& label = mSystemGridLabels[slot];
        if (idx >= size())
        {
            tile->setVisible(false);
            label->setVisible(false);
            mSystemGridBoundIndices[slot] = -1;
            continue;
        }

        SystemData* system = mEntries.at(idx).object;
        if (mSystemGridBoundIndices[slot] != idx)
        {
            const auto& theme = system->getTheme();
            const auto* logo = theme->getElement("system", "logo", "image");
            std::string path, fallback;
            if (logo)
            {
                if (logo->has("path"))
                    path = logo->get<std::string>("path");
                if (logo->has("default"))
                    fallback = logo->get<std::string>("default");
            }

            const std::string resolvedLogo = resolveSystemGridLogo(path, fallback);
            tile->setImage(resolvedLogo);
            label->setText(system->getFullName());

            // Respect <text name="gridtile"><visible>false</visible></text>.
            // BatWiiCera asks for logo-only channel tiles, but the grid was
            // previously creating its own fallback label above their artwork.
            const auto* gridLabel = theme->getElement("system", "gridtile", "text");
            const bool themeAllowsFallbackText =
                !gridLabel || !gridLabel->has("visible") ||
                gridLabel->get<bool>("visible");
            label->setVisible(resolvedLogo.empty() && themeAllowsFallbackText);
            mSystemGridBoundIndices[slot] = idx;
        }

        const float x = mSystemGridPadding.x() + cellW * 0.5f +
            localColumn * (cellW + mSystemGridMargin.x());
        const float y = mSystemGridPadding.y() + cellH * 0.5f +
            localRow * (cellH + mSystemGridMargin.y());
        tile->setPosition(x, y);
        label->setPosition(x, y);
        tile->setVisible(true);
        const bool selected = (idx == mCursor);
        tile->setSelected(selected, true);
        if (selected)
            selectedSlot = (int)slot;
        else
        {
            tile->render(gridTrans);
            if (label->isVisible())
                label->render(gridTrans);
        }
    }

    // Selected tile last, so the slight zoom stays in front of its neighbours.
    if (selectedSlot >= 0)
    {
        mSystemGridTiles[selectedSlot]->render(gridTrans);
        if (mSystemGridLabels[selectedSlot]->isVisible())
            mSystemGridLabels[selectedSlot]->render(gridTrans);
    }
    Renderer::popClipRect();
}

// ES-X: modo textlist para SystemView.
// Reutiliza mEntries, mCursor, listInput(), sonidos, colecciones y transiciones
// de SystemView. Solo reemplaza el dibujo del carrusel por filas uniformes.
void SystemView::renderTextList(const Transform4x4f& trans)
{
	if(mEntries.empty())
		return;

	std::shared_ptr<Font> font = mCarousel.textFont;
	if(!font)
		font = Font::get(FONT_SIZE_MEDIUM);

	Transform4x4f listTrans = trans;
	listTrans.translate(Vector3f(mCarousel.pos.x(), mCarousel.pos.y(), 0.0f));
	listTrans.translate(Vector3f(
		mCarousel.origin.x() * mCarousel.size.x() * -1.0f,
		mCarousel.origin.y() * mCarousel.size.y() * -1.0f,
		0.0f));

	Vector2f clipPos(listTrans.translation().x(), listTrans.translation().y());
	Renderer::pushClipRect(
		Vector2i((int)clipPos.x(), (int)clipPos.y()),
		Vector2i((int)mCarousel.size.x(), (int)mCarousel.size.y()));

	Renderer::setMatrix(listTrans);
	Renderer::drawRect(
		0.0f,
		0.0f,
		mCarousel.size.x(),
		mCarousel.size.y(),
		mCarousel.color,
		mCarousel.colorEnd,
		mCarousel.colorGradientHorizontal);

	const float textHeight =
		Math::max(font->getHeight(1.0f), (float)font->getSize());

	float entrySize = textHeight * mCarousel.textLineSpacing;
	if(entrySize < 1.0f)
		entrySize = textHeight;

	if(entrySize < 1.0f)
		entrySize = 1.0f;

	int viewportHeight = (int)std::floor(mCarousel.size.y() / entrySize);
	if(viewportHeight < 1)
		viewportHeight = 1;
	if(viewportHeight > size())
		viewportHeight = size();

	if(mTextListCursorPrev != mCursor ||
	   mTextListViewportHeight != viewportHeight)
	{
		int viewportTopMax = size() - viewportHeight;
		if(viewportTopMax < 0)
			viewportTopMax = 0;

		int topNew = mCursor - viewportHeight / 2;

		if(mCursor <= viewportHeight / 2)
			topNew = 0;
		else if(mCursor >= viewportTopMax + viewportHeight / 2)
			topNew = viewportTopMax;

		if(topNew < 0)
			topNew = 0;
		if(topNew > viewportTopMax)
			topNew = viewportTopMax;

		mViewportTop = topNew;
		mTextListCursorPrev = mCursor;
		mTextListViewportHeight = viewportHeight;
	}

	const int listCutoff = std::min(size(), mViewportTop + viewportHeight);
	const float yStart =
		(mCarousel.size.y() - (viewportHeight * entrySize)) * 0.5f;

	const float selectorWidth =
		(mCarousel.textSelectorWidth > 0.0f)
			? mCarousel.textSelectorWidth
			: mCarousel.size.x();

	const float selectorHeight =
		(mCarousel.textSelectorHeight > 0.0f)
			? mCarousel.textSelectorHeight
			: entrySize;

	const float selectorY =
		yStart +
		(mCursor - mViewportTop) * entrySize +
		mCarousel.textSelectorOffsetY;

	// ES-X: selector de imagen y numeración para SystemView textlist.
	if(mTextListSelectorImage.hasImage())
	{
		mTextListSelectorImage.setSize(
			selectorWidth,
			selectorHeight);
		mTextListSelectorImage.setPosition(
			mCarousel.textSelectorHorizontalOffset,
			selectorY,
			0.0f);
		mTextListSelectorImage.setColorShift(
			mCarousel.textSelectorColor);
		mTextListSelectorImage.setColorShiftEnd(
			mCarousel.textSelectorColorEnd);
		mTextListSelectorImage.render(listTrans);
	}
	else
	{
		Renderer::setMatrix(listTrans);
		Renderer::drawRect(
			mCarousel.textSelectorHorizontalOffset,
			selectorY,
			selectorWidth,
			selectorHeight,
			mCarousel.textSelectorColor,
			mCarousel.textSelectorColorEnd,
			mCarousel.textSelectorGradientHorizontal);
	}

	const float margin =
		std::max(0.0f, mCarousel.textHorizontalMargin);

	for(int i = mViewportTop; i < listCutoff; i++)
	{
		IList<SystemViewData, SystemData*>::Entry& entry =
			mEntries.at((unsigned int)i);
		SystemData* system = entry.object;

		std::string displayName;
		if(system)
		{
			displayName =
				(mCarousel.textSource == "name")
					? system->getName()
					: system->getFullName();
		}
		else
		{
			displayName = entry.name;
		}

		if(mCarousel.textForceUppercase)
			displayName = Utils::String::toUpper(displayName);

		// ES-X: selector de imagen y numeración para SystemView textlist.
		if(mCarousel.textShowRowNumbers)
			displayName =
				std::to_string(i + 1) + ". " + displayName;

		if(!entry.data.textCache ||
		   entry.data.textCacheValue != displayName)
		{
			entry.data.textCache.reset(
				font->buildTextCache(displayName, 0, 0, 0x000000FF));
			entry.data.textCacheValue = displayName;
		}

		if(!entry.data.textCache)
			continue;

		unsigned int color;
		if(i == mCursor)
		{
			color = mCarousel.textSelectedColor;
		}
		else if(system && !system->isGameSystem())
		{
			color = mCarousel.textSecondaryColor;
		}
		else
		{
			color = mCarousel.textPrimaryColor;
		}

		entry.data.textCache->setColor(color);

		float x = margin;
		const float textWidth = entry.data.textCache->metrics.size.x();

		if(mCarousel.textAlignment == ALIGN_CENTER)
		{
			x = (mCarousel.size.x() - textWidth) * 0.5f;
			if(x < margin)
				x = margin;
		}
		else if(mCarousel.textAlignment == ALIGN_RIGHT)
		{
			x = mCarousel.size.x() - textWidth - margin;
			if(x < margin)
				x = margin;
		}

		const float y =
			yStart +
			(i - mViewportTop) * entrySize;

		Transform4x4f drawTrans = listTrans;
		drawTrans.translate(Vector3f(x, y, 0.0f));

		Renderer::setMatrix(drawTrans);
		font->renderTextCache(entry.data.textCache.get());
	}

	Renderer::popClipRect();
}

void SystemView::renderCarousel(const Transform4x4f& trans)
{
	if(mCarousel.displayMode == "grid")
	{
		renderSystemGrid(trans);
		return;
	}
	if(mCarousel.displayMode == "textlist")
	{
		renderTextList(trans);
		return;
	}

	if(mEntries.empty())
		return;

	const SystemCarouselExtras& extraCfg = getCarouselExtras(this);

	Transform4x4f carouselTrans = trans;
	carouselTrans.translate(Vector3f(mCarousel.pos.x(), mCarousel.pos.y(), 0.0f));
	carouselTrans.translate(Vector3f(
		mCarousel.origin.x() * mCarousel.size.x() * -1,
		mCarousel.origin.y() * mCarousel.size.y() * -1,
		0.0f));

	Vector2f clipPos(carouselTrans.translation().x(), carouselTrans.translation().y());
	Renderer::pushClipRect(
		Vector2i((int)clipPos.x(), (int)clipPos.y()),
		Vector2i((int)mCarousel.size.x(), (int)mCarousel.size.y()));

	Renderer::setMatrix(carouselTrans);

	Renderer::drawRect(
		0.0f,
		0.0f,
		mCarousel.size.x(),
		mCarousel.size.y(),
		mCarousel.color,
		mCarousel.colorEnd,
		mCarousel.colorGradientHorizontal);

	Vector2f logoSpacing(0.0f, 0.0f);
	float xOff = 0.0f;
	float yOff = 0.0f;

	switch(mCarousel.type)
	{
	case VERTICAL_WHEEL:
		if(validSpacing(extraCfg.logoSpacingY))
			logoSpacing[1] = extraCfg.logoSpacingY;

		yOff = (mCarousel.size.y() - mCarousel.logoSize.y()) / 2.f - (mCamOffset * logoSpacing[1]);

		if(mCarousel.logoAlignment == ALIGN_LEFT)
			xOff = mCarousel.logoSize.x() / 10.f;
		else if(mCarousel.logoAlignment == ALIGN_RIGHT)
			xOff = mCarousel.size.x() - (mCarousel.logoSize.x() * 1.1f);
		else
			xOff = (mCarousel.size.x() - mCarousel.logoSize.x()) / 2.f;
		break;

	case VERTICAL:
		logoSpacing[1] = ((mCarousel.size.y() -
		                   (mCarousel.logoSize.y() * mCarousel.maxLogoCount)) /
		                  (mCarousel.maxLogoCount))
		               + mCarousel.logoSize.y();

		if(validSpacing(extraCfg.logoSpacingY))
			logoSpacing[1] = extraCfg.logoSpacingY;

		yOff = (mCarousel.size.y() - mCarousel.logoSize.y()) / 2.f
		     - (mCamOffset * logoSpacing[1]);

		if(mCarousel.logoAlignment == ALIGN_LEFT)
			xOff = mCarousel.logoSize.x() / 10.f;
		else if(mCarousel.logoAlignment == ALIGN_RIGHT)
			xOff = mCarousel.size.x() - (mCarousel.logoSize.x() * 1.1f);
		else
			xOff = (mCarousel.size.x() - mCarousel.logoSize.x()) / 2.f;
		break;

	case HORIZONTAL_WHEEL:
		if(validSpacing(extraCfg.logoSpacingX))
			logoSpacing[0] = extraCfg.logoSpacingX;

		xOff = (mCarousel.size.x() - mCarousel.logoSize.x()) / 2.f - (mCamOffset * logoSpacing[0]);

		if(mCarousel.logoAlignment == ALIGN_TOP)
			yOff = mCarousel.logoSize.y() / 10.f;
		else if(mCarousel.logoAlignment == ALIGN_BOTTOM)
			yOff = mCarousel.size.y() - (mCarousel.logoSize.y() * 1.1f);
		else
			yOff = (mCarousel.size.y() - mCarousel.logoSize.y()) / 2.f;
		break;

	case HORIZONTAL:
	default:
		logoSpacing[0] = ((mCarousel.size.x() -
		                   (mCarousel.logoSize.x() * mCarousel.maxLogoCount)) /
		                  (mCarousel.maxLogoCount))
		               + mCarousel.logoSize.x();

		if(validSpacing(extraCfg.logoSpacingX))
			logoSpacing[0] = extraCfg.logoSpacingX;

		xOff = (mCarousel.size.x() - mCarousel.logoSize.x()) / 2.f
		     - (mCamOffset * logoSpacing[0]);

		if(mCarousel.logoAlignment == ALIGN_TOP)
			yOff = mCarousel.logoSize.y() / 10.f;
		else if(mCarousel.logoAlignment == ALIGN_BOTTOM)
			yOff = mCarousel.size.y() - (mCarousel.logoSize.y() * 1.1f);
		else
			yOff = (mCarousel.size.y() - mCarousel.logoSize.y()) / 2.f;
		break;
	}

	// ES-X: logoPos/carouselLogoPos fija el ancla del elemento seleccionado
	// dentro del espacio local del carrusel. No modifica pos/origin/size ni el clip.
	if(extraCfg.logoPosSet)
	{
		if(mCarousel.type == HORIZONTAL || mCarousel.type == HORIZONTAL_WHEEL)
		{
			xOff = extraCfg.logoPos.x() - (mCamOffset * logoSpacing[0]);
			yOff = extraCfg.logoPos.y();
		}
		else
		{
			xOff = extraCfg.logoPos.x();
			yOff = extraCfg.logoPos.y() - (mCamOffset * logoSpacing[1]);
		}
	}

	// offset fino del bloque completo
	xOff += extraCfg.logoOffsetX;
	yOff += extraCfg.logoOffsetY;

	// Respect maxLogoCount even when fixed logoSpacingX/Y leaves additional
	// space in the carousel viewport. Never render scroll-buffer logos here.
	// Follow the animated camera with a fixed-size rendering window.
	const int center = static_cast<int>(std::floor(mCamOffset + 0.5f));
	const int logoCount = std::max(1,
		std::min(mCarousel.maxLogoCount, static_cast<int>(mEntries.size())));
	const int firstLogo = center - (logoCount - 1) / 2;
	const int lastLogo = firstLogo + logoCount - 1;

	auto renderLogo = [this, &carouselTrans, &logoSpacing, xOff, yOff, &extraCfg](int i)
	{
		if(mEntries.empty())
			return;

		int index = i;
		while(index < 0)
			index += (int)mEntries.size();
		while(index >= (int)mEntries.size())
			index -= (int)mEntries.size();

		Transform4x4f logoTrans = carouselTrans;

		float baseX = i * logoSpacing[0] + xOff;
		float baseY = i * logoSpacing[1] + yOff;

		const bool selected = (index == mCursor);

		if((mCarousel.type == HORIZONTAL || mCarousel.type == VERTICAL) &&
		   mCarousel.logoScale != 1.0f &&
		   mCarousel.scaledLogoSpacing != 0.0f)
		{
			if(mCarousel.type == HORIZONTAL)
			{
				float logoDiffX = ((logoSpacing[0] * mCarousel.logoScale) - logoSpacing[0])
					/ 2.0f * mCarousel.scaledLogoSpacing;

				if(selected)
				{
					// sin ajuste lateral extra
				}
				else if(i < mCursor || (mCursor == 0 && index > mCarousel.maxLogoCount))
				{
					baseX -= logoDiffX;
				}
				else
				{
					baseX += logoDiffX;
				}
			}
			else // VERTICAL
			{
				float logoDiffY = ((logoSpacing[1] * mCarousel.logoScale) - logoSpacing[1])
					/ 2.0f * mCarousel.scaledLogoSpacing;

				if(selected)
				{
					// sin ajuste vertical extra
				}
				else if(i < mCursor || (mCursor == 0 && index > mCarousel.maxLogoCount))
				{
					baseY -= logoDiffY;
				}
				else
				{
					baseY += logoDiffY;
				}
			}
		}

		if(selected)
		{
			baseX += extraCfg.selectedLogoOffsetX;
			baseY += extraCfg.selectedLogoOffsetY;

			// Pulso tipo PS3: el elemento central sube suavemente y vuelve
			// a su posición. No se aplica durante el desplazamiento.
			const bool carouselStable =
				(getScrollingVelocity() == 0) &&
				(std::fabs(mCamOffset - static_cast<float>(mCursor)) < 0.001f);

			if(extraCfg.selectedLogoPulse && carouselStable)
			{
				constexpr float pulseDuration = 1.5f;
				constexpr float twoPi = 6.28318530718f;
				const float phase =
					(extraCfg.selectedLogoPulseTime / pulseDuration) * twoPi;

				// 0 -> 1 -> 0: movimiento elegante, sin bajar de la posición base.
				const float pulse = 0.5f - (0.5f * std::cos(phase));
				const float amplitude = 0.003f * mSize.y();
				baseY -= pulse * amplitude;
			}
		}

		logoTrans.translate(Vector3f(baseX, baseY, 0.0f));

		float distance = i - mCamOffset;

		float scale = 1.0f + ((mCarousel.logoScale - 1.0f) * (1.0f - fabs(distance)));
		scale       = Math::min(mCarousel.logoScale, Math::max(1.0f, scale));
		scale      /= mCarousel.logoScale;

		float minOpacity = mCarousel.minLogoOpacity;
		if(minOpacity < 0.0f) minOpacity = 0.0f;
		if(minOpacity > 1.0f) minOpacity = 1.0f;

		int opref   = (int)Math::round(minOpacity * 255.0f);
		int opacity = (int)Math::round(opref + ((0xFF - opref) * (1.0f - fabs(distance))));
		if(opacity < opref)
			opacity = opref;

		// ES-X: pulso de opacidad únicamente en el logo central.
		if(selected && extraCfg.logoOpacityPulse)
		{
			const bool carouselStable =
				(getScrollingVelocity() == 0) &&
				(std::fabs(mCamOffset - static_cast<float>(mCursor)) < 0.001f);

			if(carouselStable)
			{
				const float duration =
					std::max(100.0f, extraCfg.logoOpacityPulseDuration);
				const float phase =
					(extraCfg.logoOpacityPulseTime / duration) * 6.28318530718f;
				const float wave = 0.5f - (0.5f * std::cos(phase));
				const float factor =
					extraCfg.logoOpacityPulseMin +
					(extraCfg.logoOpacityPulseMax - extraCfg.logoOpacityPulseMin) * wave;

				opacity = (int)Math::round(static_cast<float>(opacity) * factor);
			}
		}

		const std::shared_ptr<GuiComponent>& comp = mEntries.at(index).data.logo;
		if(!comp)
			return;

		// One cached image per system: no new texture or render pass.
		// Text-only fallback components are intentionally untouched.
		if (ImageComponent* image = dynamic_cast<ImageComponent*>(comp.get()))
			image->setCornerRadius(mCarousel.imageCornerRadius);

		if(mCarousel.type == VERTICAL_WHEEL || mCarousel.type == HORIZONTAL_WHEEL)
		{
			comp->setRotationDegrees(mCarousel.logoRotation * distance);
			comp->setRotationOrigin(mCarousel.logoRotationOrigin);
		}

		comp->setScale(scale);
		comp->setOpacity((unsigned char)opacity);
		comp->render(logoTrans);
	};

	std::vector<int> activePositions;
	for(int i = firstLogo; i <= lastLogo; ++i)
	{
		int index = i;
		while(index < 0)
			index += (int)mEntries.size();
		while(index >= (int)mEntries.size())
			index -= (int)mEntries.size();

		if(index == mCursor)
			activePositions.push_back(i);
		else
			renderLogo(i);
	}

	for(auto activePos : activePositions)
		renderLogo(activePos);

	Renderer::popClipRect();
}

void SystemView::renderInfoBar(const Transform4x4f& trans)
{
	Renderer::setMatrix(trans);

	SystemInfoExtras& infoExtras = getInfoExtras(this);

	std::vector<TextComponent*> components;

	if (!infoExtras.fragmentedEnabled)
		components.push_back(&mSystemInfo);

	if (infoExtras.gamesLabelEnabled &&
	    infoExtras.gamesLabel &&
	    !infoExtras.gamesLabel->getValue().empty())
	{
		components.push_back(infoExtras.gamesLabel.get());
	}

	if (infoExtras.gameCountEnabled &&
	    infoExtras.gameCount &&
	    !infoExtras.gameCount->getValue().empty())
	{
		components.push_back(infoExtras.gameCount.get());
	}

	std::stable_sort(
		components.begin(),
		components.end(),
		[](TextComponent* a, TextComponent* b)
		{
			return a->getZIndex() < b->getZIndex();
		});

	for (TextComponent* component : components)
		component->render(trans);
}

void SystemView::renderExtras(const Transform4x4f& trans, float lower, float upper)
{
	int extrasCenter = (int)mExtrasCamOffset;

	int bufferIndex = getScrollingVelocity() + 1;
	if(bufferIndex < 0) bufferIndex = 0;
	if(bufferIndex > 2) bufferIndex = 2;

	const int firstPosition = extrasCenter + logoBuffersLeft[bufferIndex];
	const int lastPosition  = extrasCenter + logoBuffersRight[bufferIndex];

	// The circular carousel can contain several copies of the selected system.
	int selectedPosition = std::numeric_limits<int>::min();
	float bestDistance = std::numeric_limits<float>::max();
	const int entryCount = static_cast<int>(mEntries.size());
	if (entryCount == 0)
		return;

	for (int i = firstPosition; i <= lastPosition; ++i)
	{
		const int index = ((i % entryCount) + entryCount) % entryCount;
		if (index != mCursor)
			continue;

		const float distance = std::fabs(static_cast<float>(i) - mExtrasCamOffset);
		if (distance < bestDistance)
		{
			bestDistance = distance;
			selectedPosition = i;
		}
	}

	Renderer::pushClipRect(Vector2i::Zero(), Vector2i((int)mSize.x(), (int)mSize.y()));

	for(int i = firstPosition; i <= lastPosition; i++)
	{
		int index = i;
		while(index < 0)
			index += (int)mEntries.size();
		while(index >= (int)mEntries.size())
			index -= (int)mEntries.size();

		if(mShowing || index == mCursor)
		{
			Transform4x4f extrasTrans = trans;
			if(mCarousel.type == HORIZONTAL || mCarousel.type == HORIZONTAL_WHEEL)
				extrasTrans.translate(Vector3f((i - mExtrasCamOffset) * mSize.x(), 0, 0));
			else
				extrasTrans.translate(Vector3f(0, (i - mExtrasCamOffset) * mSize.y(), 0));

			Renderer::pushClipRect(
				Vector2i((int)extrasTrans.translation()[0], (int)extrasTrans.translation()[1]),
				Vector2i((int)mSize.x(), (int)mSize.y()));

			// ─────────────────────────────────────────────
			// FIX: NO copiar SystemViewData (evita estados raros con infoButton/wheel)
			// ─────────────────────────────────────────────
			const SystemViewData& data = mEntries.at(index).data;

			const bool renderVideoHere =
				(i == selectedPosition) &&
				mMostPlayedVideo &&
				mMostPlayedVideo->isVisible() &&
				mMostPlayedVideo->getZIndex() >= lower &&
				mMostPlayedVideo->getZIndex() < upper;

			bool videoRendered = false;

			// Integrar el contenedor de descripción en el mismo orden z que
			// los extras y el video, sin transferir su propiedad.
			std::vector<GuiComponent*> renderComponents = data.backgroundExtras;
			if (i == selectedPosition)
			{
				if (SystemDescriptionVisual* visual =
						getDescriptionVisual(this, mEntries.at(index).object))
				{
					if (visual->container)
						renderComponents.push_back(visual->container.get());
				}
			}

			std::stable_sort(
				renderComponents.begin(),
				renderComponents.end(),
				[](GuiComponent* a, GuiComponent* b)
				{
					return b->getZIndex() > a->getZIndex();
				});

			for (GuiComponent* extra : renderComponents)
			{
				if (!extra)
					continue;

				if (renderVideoHere &&
				    !videoRendered &&
				    mMostPlayedVideo->getZIndex() <= extra->getZIndex())
				{
					mMostPlayedVideo->render(extrasTrans);
					videoRendered = true;
				}

				if(extra->getZIndex() >= lower && extra->getZIndex() < upper)
					extra->render(extrasTrans);
			}

			if (renderVideoHere && !videoRendered)
				mMostPlayedVideo->render(extrasTrans);

			Renderer::popClipRect();
		}
	}

	Renderer::popClipRect();
}

void SystemView::renderFade(const Transform4x4f& trans)
{
	if(mExtrasFadeOpacity)
	{
		unsigned int fadeColor = 0x00000000 | (unsigned char)(mExtrasFadeOpacity * 255);
		Renderer::setMatrix(trans);
		Renderer::drawRect(0.0f, 0.0f, mSize.x(), mSize.y(), fadeColor, fadeColor);
	}
}

void SystemView::getDefaultElements(void)
{
	mCarousel.type          = HORIZONTAL;
	mCarousel.logoAlignment = ALIGN_CENTER;
	mCarousel.size.x()      = mSize.x();
	mCarousel.size.y()      = 0.2325f * mSize.y();
	mCarousel.pos.x()       = 0.0f;
	mCarousel.pos.y()       = 0.5f * (mSize.y() - mCarousel.size.y());
	mCarousel.origin.x()    = 0.0f;
	mCarousel.origin.y()    = 0.0f;
	mCarousel.color         = 0xFFFFFFD8;
	mCarousel.colorEnd      = 0xFFFFFFD8;
	mCarousel.colorGradientHorizontal = true;
	mCarousel.logoScale     = 1.2f;
	mCarousel.imageCornerRadius = 0.0f;
	mCarousel.logoRotation  = 7.5f;
	mCarousel.logoRotationOrigin.x() = -5.0f;
	mCarousel.logoRotationOrigin.y() = 0.5f;
	mCarousel.logoSize.x()  = 0.25f * mSize.x();
	mCarousel.logoSize.y()  = 0.155f * mSize.y();
	mCarousel.maxLogoCount  = 3;
	mCarousel.zIndex        = 40;

	mCarousel.minLogoOpacity    = 0.5f;
	mCarousel.scaledLogoSpacing = 0.0f;

	// ES-X: modo textlist para SystemView.
	mCarousel.displayMode = "image";

    mSystemGridColumns = 4;
    mSystemGridRows = 3;
    mSystemGridMargin = Vector2f::Zero();
    mSystemGridPadding = Vector4f::Zero();
    mSystemGridSelectedZoom = 1.05f;
	mCarousel.textFont = Font::get(FONT_SIZE_MEDIUM);
	mCarousel.textPrimaryColor = 0xFFFFFFFF;
	mCarousel.textSecondaryColor = 0xFFFFFFFF;
	mCarousel.textSelectedColor = 0x000000FF;
	mCarousel.textSelectorColor = 0xFFFFFFFF;
	mCarousel.textSelectorColorEnd = 0xFFFFFFFF;
	mCarousel.textSelectorGradientHorizontal = true;
	mCarousel.textSelectorHeight =
		Math::max(mCarousel.textFont->getHeight(1.0f),
		          (float)mCarousel.textFont->getSize()) * 1.1f;
	mCarousel.textSelectorOffsetY = 0.0f;
	mCarousel.textSelectorWidth = 0.0f;
	mCarousel.textSelectorHorizontalOffset = 0.0f;
	mCarousel.textHorizontalMargin = 0.0f;
	mCarousel.textLineSpacing = 1.1f;
	mCarousel.textAlignment = ALIGN_CENTER;
	mCarousel.textForceUppercase = false;
	mCarousel.textSource = "fullName";

	// ES-X: selector de imagen y numeración para SystemView textlist.
	mCarousel.textShowRowNumbers = false;
	mTextListSelectorImage.setImage("");

	mTextListCursorPrev = -1;
	mTextListViewportHeight = 0;
	mViewportTop = 0;

	mScrollSnd.reset();

	// extras locales
	SystemCarouselExtras& extraCfg = getCarouselExtras(this);
	extraCfg.logoPosSet = false;
	extraCfg.logoPos = Vector2f::Zero();
	extraCfg.logoOffsetX = 0.0f;
	extraCfg.logoOffsetY = 0.0f;
	extraCfg.selectedLogoOffsetX = 0.0f;
	extraCfg.selectedLogoOffsetY = 0.0f;
	extraCfg.logoSpacingX = std::numeric_limits<float>::quiet_NaN();
	extraCfg.logoSpacingY = std::numeric_limits<float>::quiet_NaN();
	extraCfg.selectedLogoPulse = false;
	extraCfg.selectedLogoPulseTime = 0.0f;
	extraCfg.logoOpacityPulse = false;
	extraCfg.logoOpacityPulseMin = 0.65f;
	extraCfg.logoOpacityPulseMax = 1.0f;
	extraCfg.logoOpacityPulseDuration = 1600.0f;
	extraCfg.logoOpacityPulseTime = 0.0f;

	mSystemInfo.setSize(mSize.x(), mSystemInfo.getFont()->getLetterHeight() * 2.2f);
	mSystemInfo.setPosition(0, (mCarousel.pos.y() + mCarousel.size.y() - 0.2f));
	mSystemInfo.setBackgroundColor(0xDDDDDDD8);
	mSystemInfo.setRenderBackground(true);
	mSystemInfo.setFont(Font::get((int)(0.035f * mSize.y()), Font::getDefaultPath()));
	mSystemInfo.setColor(0x000000FF);
	mSystemInfo.setZIndex(50);
	mSystemInfo.setDefaultZIndex(50);

	SystemInfoExtras& infoExtras = getInfoExtras(this);

	if (infoExtras.gamesLabel)
	{
		infoExtras.gamesLabel->setSize(0.18f * mSize.x(), Font::get((int)(0.025f * mSize.y()), Font::getDefaultPath())->getLetterHeight() * 1.4f);
		infoExtras.gamesLabel->setPosition(0.74f * mSize.x(), 0.74f * mSize.y());
		infoExtras.gamesLabel->setFont(Font::get((int)(0.025f * mSize.y()), Font::getDefaultPath()));
		infoExtras.gamesLabel->setColor(0xFFFFFFFF);
		infoExtras.gamesLabel->setHorizontalAlignment(ALIGN_LEFT);
		infoExtras.gamesLabel->setZIndex(55);
		infoExtras.gamesLabel->setDefaultZIndex(55);
		infoExtras.gamesLabel->setOpacity(0);
	}

	if (infoExtras.gameCount)
	{
		infoExtras.gameCount->setSize(0.08f * mSize.x(), Font::get((int)(0.04f * mSize.y()), Font::getDefaultPath())->getLetterHeight() * 1.4f);
		infoExtras.gameCount->setPosition(0.90f * mSize.x(), 0.735f * mSize.y());
		infoExtras.gameCount->setFont(Font::get((int)(0.04f * mSize.y()), Font::getDefaultPath()));
		infoExtras.gameCount->setColor(0xFFFFFFFF);
		infoExtras.gameCount->setHorizontalAlignment(ALIGN_RIGHT);
		infoExtras.gameCount->setZIndex(56);
		infoExtras.gameCount->setDefaultZIndex(56);
		infoExtras.gameCount->setOpacity(0);
	}
}

void SystemView::getCarouselFromTheme(const ThemeData::ThemeElement* elem)
{
	SystemCarouselExtras& extraCfg = getCarouselExtras(this);

	// ES-X: modo textlist para SystemView.
	if(elem->has("displayMode"))
	{
		std::string mode = Utils::String::toLower(elem->get<std::string>("displayMode"));
		mCarousel.displayMode = (mode == "textlist" || mode == "text") ? "textlist" : "image";
	}

	mCarousel.textFont = Font::getFromTheme(elem, ThemeFlags::ALL, mCarousel.textFont);

	if(elem->has("primaryColor"))
		mCarousel.textPrimaryColor = elem->get<unsigned int>("primaryColor");

	if(elem->has("secondaryColor"))
		mCarousel.textSecondaryColor = elem->get<unsigned int>("secondaryColor");

	if(elem->has("selectedColor"))
		mCarousel.textSelectedColor = elem->get<unsigned int>("selectedColor");

	if(elem->has("selectorColor"))
	{
		mCarousel.textSelectorColor = elem->get<unsigned int>("selectorColor");
		mCarousel.textSelectorColorEnd = mCarousel.textSelectorColor;
	}

	if(elem->has("selectorColorEnd"))
		mCarousel.textSelectorColorEnd = elem->get<unsigned int>("selectorColorEnd");

	if(elem->has("selectorGradientType"))
		mCarousel.textSelectorGradientHorizontal =
			!(elem->get<std::string>("selectorGradientType").compare("horizontal"));

	if(elem->has("selectorOffsetY"))
		mCarousel.textSelectorOffsetY =
			elem->get<float>("selectorOffsetY") * mSize.y();

	if(elem->has("selectorWidth"))
		mCarousel.textSelectorWidth =
			elem->get<float>("selectorWidth") * mSize.x();

	if(elem->has("selectorHorizontalOffset"))
		mCarousel.textSelectorHorizontalOffset =
			elem->get<float>("selectorHorizontalOffset") * mSize.x();

	if(elem->has("horizontalMargin"))
		mCarousel.textHorizontalMargin =
			elem->get<float>("horizontalMargin") * mSize.x();

	if(elem->has("lineSpacing"))
		mCarousel.textLineSpacing =
			std::max(0.1f, elem->get<float>("lineSpacing"));

	if(elem->has("selectorHeight"))
	{
		mCarousel.textSelectorHeight =
			elem->get<float>("selectorHeight") * mSize.y();
	}
	else
	{
		mCarousel.textSelectorHeight =
			Math::max(mCarousel.textFont->getHeight(1.0f),
			          (float)mCarousel.textFont->getSize()) *
			mCarousel.textLineSpacing;
	}

	if(elem->has("alignment"))
	{
		const std::string alignment =
			Utils::String::toLower(elem->get<std::string>("alignment"));

		if(alignment == "left")
			mCarousel.textAlignment = ALIGN_LEFT;
		else if(alignment == "right")
			mCarousel.textAlignment = ALIGN_RIGHT;
		else
			mCarousel.textAlignment = ALIGN_CENTER;
	}

	if(elem->has("forceUppercase"))
		mCarousel.textForceUppercase = elem->get<bool>("forceUppercase");

	if(elem->has("textSource"))
	{
		const std::string source =
			Utils::String::toLower(elem->get<std::string>("textSource"));
		mCarousel.textSource = (source == "name") ? "name" : "fullName";
	}

	// ES-X: selector de imagen y numeración para SystemView textlist.
	if(elem->has("showRowNumbers"))
		mCarousel.textShowRowNumbers = elem->get<bool>("showRowNumbers");

	if(elem->has("selectorImagePath"))
	{
		const std::string path =
			elem->get<std::string>("selectorImagePath");
		const bool tile =
			elem->has("selectorImageTile") &&
			elem->get<bool>("selectorImageTile");

		mTextListSelectorImage.setImage(path, tile);
		mTextListSelectorImage.setColorShift(
			mCarousel.textSelectorColor);
		mTextListSelectorImage.setColorShiftEnd(
			mCarousel.textSelectorColorEnd);
	}
	else
	{
		mTextListSelectorImage.setImage("");
	}

	if(elem->has("type"))
	{
		if(!(elem->get<std::string>("type").compare("vertical")))
			mCarousel.type = VERTICAL;
		else if(!(elem->get<std::string>("type").compare("vertical_wheel")))
			mCarousel.type = VERTICAL_WHEEL;
		else if(!(elem->get<std::string>("type").compare("horizontal_wheel")))
			mCarousel.type = HORIZONTAL_WHEEL;
		else
			mCarousel.type = HORIZONTAL;
	}

	if(elem->has("size"))
		mCarousel.size = elem->get<Vector2f>("size") * mSize;

	if(elem->has("pos"))
		mCarousel.pos = elem->get<Vector2f>("pos") * mSize;

	if(elem->has("origin"))
		mCarousel.origin = elem->get<Vector2f>("origin");

	if(elem->has("color"))
	{
		mCarousel.color    = elem->get<unsigned int>("color");
		mCarousel.colorEnd = mCarousel.color;
	}

	if(elem->has("colorEnd"))
		mCarousel.colorEnd = elem->get<unsigned int>("colorEnd");

	if(elem->has("gradientType"))
		mCarousel.colorGradientHorizontal = !(elem->get<std::string>("gradientType").compare("horizontal"));

	if(elem->has("logoScale"))
		mCarousel.logoScale = elem->get<float>("logoScale");

	if (elem->has("imageCornerRadius") || elem->has("carouselImageCornerRadius"))
	{
		const float fraction = elem->has("carouselImageCornerRadius") ?
			elem->get<float>("carouselImageCornerRadius") :
			elem->get<float>("imageCornerRadius");
		mCarousel.imageCornerRadius = Math::max(0.0f, fraction) *
			float(Renderer::getScreenWidth());
	}

	if(elem->has("logoSize"))
		mCarousel.logoSize = elem->get<Vector2f>("logoSize") * mSize;

	if(elem->has("maxLogoCount"))
		mCarousel.maxLogoCount = (int)Math::round(elem->get<float>("maxLogoCount"));

	if(elem->has("zIndex"))
		mCarousel.zIndex = elem->get<float>("zIndex");

	if(elem->has("logoRotation"))
		mCarousel.logoRotation = elem->get<float>("logoRotation");

	if(elem->has("logoRotationOrigin"))
		mCarousel.logoRotationOrigin = elem->get<Vector2f>("logoRotationOrigin");

	if(elem->has("logoAlignment"))
	{
		if(!(elem->get<std::string>("logoAlignment").compare("left")))
			mCarousel.logoAlignment = ALIGN_LEFT;
		else if(!(elem->get<std::string>("logoAlignment").compare("right")))
			mCarousel.logoAlignment = ALIGN_RIGHT;
		else if(!(elem->get<std::string>("logoAlignment").compare("top")))
			mCarousel.logoAlignment = ALIGN_TOP;
		else if(!(elem->get<std::string>("logoAlignment").compare("bottom")))
			mCarousel.logoAlignment = ALIGN_BOTTOM;
		else
			mCarousel.logoAlignment = ALIGN_CENTER;
	}

	if(elem->has("minLogoOpacity"))
		mCarousel.minLogoOpacity = elem->get<float>("minLogoOpacity");

	if(elem->has("scaledLogoSpacing"))
		mCarousel.scaledLogoSpacing = elem->get<float>("scaledLogoSpacing");

	if(elem->has("scrollSound"))
	{
		std::string path = elem->get<std::string>("scrollSound");
		if(!path.empty())
			mScrollSnd = Sound::get(path);
	}

	// ─────────────────────────────────────────────
	// Nuevas propiedades opcionales
	// ─────────────────────────────────────────────

	if(elem->has("logoPos") || elem->has("carouselLogoPos"))
	{
		Vector2f v = elem->has("logoPos") ?
			elem->get<Vector2f>("logoPos") :
			elem->get<Vector2f>("carouselLogoPos");

		// Igual que el resto de coordenadas del tema: valores normalizados
		// respecto al viewport, pero aplicados dentro del espacio local del carrusel.
		extraCfg.logoPos = v * mSize;
		extraCfg.logoPosSet = true;
	}

	if(elem->has("logoOffset"))
	{
		Vector2f v = elem->get<Vector2f>("logoOffset") * mSize;
		extraCfg.logoOffsetX = v.x();
		extraCfg.logoOffsetY = v.y();
	}

	if(elem->has("logoOffsetX"))
		extraCfg.logoOffsetX = elem->get<float>("logoOffsetX") * mSize.x();

	if(elem->has("logoOffsetY"))
		extraCfg.logoOffsetY = elem->get<float>("logoOffsetY") * mSize.y();

	if(elem->has("selectedLogoOffsetX"))
		extraCfg.selectedLogoOffsetX = elem->get<float>("selectedLogoOffsetX") * mSize.x();

	if(elem->has("selectedLogoOffsetY"))
		extraCfg.selectedLogoOffsetY = elem->get<float>("selectedLogoOffsetY") * mSize.y();

	if(elem->has("selectedLogoPulse"))
		extraCfg.selectedLogoPulse = elem->get<bool>("selectedLogoPulse");

	// Pulso de opacidad del logo central (propiedades del carousel).
	if(elem->has("pulse"))
		extraCfg.logoOpacityPulse = elem->get<bool>("pulse");

	if(elem->has("pulseOpacityMin"))
		extraCfg.logoOpacityPulseMin =
			std::max(0.0f, std::min(1.0f, elem->get<float>("pulseOpacityMin")));

	if(elem->has("pulseOpacityMax"))
		extraCfg.logoOpacityPulseMax =
			std::max(0.0f, std::min(1.0f, elem->get<float>("pulseOpacityMax")));

	if(extraCfg.logoOpacityPulseMin > extraCfg.logoOpacityPulseMax)
		std::swap(extraCfg.logoOpacityPulseMin, extraCfg.logoOpacityPulseMax);

	if(elem->has("pulseDuration"))
		extraCfg.logoOpacityPulseDuration =
			std::max(100.0f, elem->get<float>("pulseDuration"));

	if(elem->has("logoSpacing"))
	{
		Vector2f v = elem->get<Vector2f>("logoSpacing") * mSize;
		extraCfg.logoSpacingX = v.x();
		extraCfg.logoSpacingY = v.y();
	}

	if(elem->has("logoSpacingX"))
		extraCfg.logoSpacingX = elem->get<float>("logoSpacingX") * mSize.x();

	if(elem->has("logoSpacingY"))
		extraCfg.logoSpacingY = elem->get<float>("logoSpacingY") * mSize.y();

	if(mCarousel.displayMode == "textlist" &&
	   mCarousel.type != VERTICAL &&
	   mCarousel.type != VERTICAL_WHEEL)
	{
		LOG(LogWarning) << "SystemView textlist mode requires a vertical carousel; using vertical.";
		mCarousel.type = VERTICAL;
	}
}
