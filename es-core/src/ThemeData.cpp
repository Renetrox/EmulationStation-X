#include "ThemeData.h"

#include "components/ImageComponent.h"
#include "components/TextComponent.h"
#include "resources/ResourceManager.h"
#include "utils/FileSystemUtil.h"
#include "utils/StringUtil.h"
#include "Log.h"
#include "platform.h"
#include "Settings.h"

#include <pugixml.hpp>
#include <algorithm>
#include <fstream>
#include <cstring>
#include <sstream>
#include <cctype>

// Vistas soportadas
std::vector<std::string> ThemeData::sSupportedViews { { "system" }, { "basic" }, { "detailed" }, { "grid" }, { "video" }, { "screen" }, { "splash" }, { "all" } };

// Features soportados
std::vector<std::string> ThemeData::sSupportedFeatures { { "video" }, { "carousel" }, { "z-index" }, { "visible" }, { "navigationsounds" } };

// Mapa de elementos y propiedades
std::map<std::string, std::map<std::string, ThemeData::ElementPropertyType>> ThemeData::sElementMap {
	{ "splash", {
		{ "pos", RESOLUTION_PAIR },
		{ "size", RESOLUTION_PAIR },
		{ "minSize", RESOLUTION_PAIR },
		{ "origin", NORMALIZED_PAIR },
		{ "backgroundColor", COLOR } } },

	{ "image", {
		{ "pos", RESOLUTION_PAIR },
		{ "size", RESOLUTION_PAIR },
		{ "maxSize", RESOLUTION_PAIR },
		{ "minSize", RESOLUTION_PAIR },
		{ "origin", NORMALIZED_PAIR },
		{ "rotation", FLOAT },
		{ "rotationOrigin", NORMALIZED_PAIR },
		{ "path", PATH },
		{ "gameOverlayMatch", BOOLEAN },
		{ "cornerRadius", FLOAT }, // rounded ImageComponent, ES-DE units
		{ "default", PATH },
		{ "tile", BOOLEAN },
		{ "color", COLOR },
		{ "colorEnd", COLOR },
		{ "gradientType", STRING },
		{ "visible", BOOLEAN },
		{ "hideWhenSingleGame", BOOLEAN },
		{ "scrollFadeIn", BOOLEAN },

		// ES-X: pulso suave de opacidad para imágenes.
{ "pulse", BOOLEAN },
{ "pulseOpacityMin", FLOAT },
{ "pulseOpacityMax", FLOAT },
{ "pulseDuration", FLOAT },

// ES-X: animación simple por cuadros para imágenes.
// No es GIF ni video: cambia entre frame1-frame6.
{ "frameAnimation", BOOLEAN },
{ "frame1", PATH },
{ "frame2", PATH },
{ "frame3", PATH },
{ "frame4", PATH },
{ "frame5", PATH },
{ "frame6", PATH },
{ "frame7", PATH },
{ "frame8", PATH },
{ "frame9", PATH },
{ "frame10", PATH },
{ "frameDuration", FLOAT },
{ "frameLoop", BOOLEAN },
{ "frameActiveTime", FLOAT },

{ "zIndex", FLOAT } } },

	{ "imagegrid", {
		{ "pos", RESOLUTION_PAIR },
		{ "size", RESOLUTION_PAIR },
		{ "margin", RESOLUTION_PAIR },
		{ "padding", RESOLUTION_RECT },
		{ "autoLayout", NORMALIZED_PAIR },
		{ "autoLayoutSelectedZoom", FLOAT },
		{ "gameImage", PATH },
		{ "showTitleWhenMissingArt", BOOLEAN },
		{ "scrollbarColor", COLOR },
		{ "folderImage", PATH },
		{ "imageSource", STRING },
		{ "scrollDirection", STRING },
		{ "centerSelection", BOOLEAN },
		{ "scrollLoop", BOOLEAN },
		{ "animate", BOOLEAN },
		{ "zIndex", FLOAT } } },

	{ "gridtile", {
		{ "size", RESOLUTION_PAIR },
		{ "padding", RESOLUTION_PAIR },
		{ "imageColor", COLOR },
		{ "backgroundImage", PATH },
		{ "backgroundCornerSize", RESOLUTION_PAIR },
		{ "backgroundColor", COLOR },
		{ "backgroundCenterColor", COLOR },
		{ "backgroundEdgeColor", COLOR } } },

	{ "text", {
		{ "pos", RESOLUTION_PAIR },
		{ "size", RESOLUTION_PAIR },
		{ "origin", NORMALIZED_PAIR },
		{ "rotation", FLOAT },
		{ "rotationOrigin", NORMALIZED_PAIR },
		{ "text", STRING },
		{ "backgroundColor", COLOR },
		{ "fontPath", PATH },
		{ "fontSize", RESOLUTION_FLOAT },
		{ "color", COLOR },
		{ "activeFor", STRING },     // opt-in system category (no 'if' parser)
		{ "activeColor", COLOR },    // selected system's tab color
		{ "activeFontPath", PATH },  // selected system's tab font
		{ "alignment", STRING },
		{ "verticalAlignment", STRING },
		{ "glowColor", COLOR },
		{ "glowSize", FLOAT },
		{ "glowOffset", FLOAT },
		{ "forceUppercase", BOOLEAN },
		{ "lineSpacing", FLOAT },
		{ "value", STRING },
		{ "visible", BOOLEAN },
		{ "zIndex", FLOAT },

		// borde de texto
		{ "textStrokeColor", COLOR },
		{ "textStrokeSize", FLOAT },

		// Legacy: se mantienen para compatibilidad, pero se ignoran (ScrollableTextComponent deshabilitado)
		{ "autoScroll", BOOLEAN },
		{ "autoScrollDelay", FLOAT }
	} },

{ "textlist", {
	{ "pos", RESOLUTION_PAIR },
	{ "size", RESOLUTION_PAIR },
	{ "origin", NORMALIZED_PAIR },

	// ES-X: alias visual estilo carousel.
	// En modo carrusel textual, <color> funciona como color base de tarjeta.
	{ "color", COLOR },

	{ "selectorHeight", RESOLUTION_FLOAT },
	{ "selectorOffsetY", RESOLUTION_FLOAT },
	{ "selectorColor", COLOR },
	{ "selectorColorEnd", COLOR },
	{ "selectorGradientType", STRING },
	{ "selectorImagePath", PATH },
	{ "selectorImageTile", BOOLEAN },
	{ "selectedColor", COLOR },
	{ "selectorWidth", RESOLUTION_FLOAT },
	{ "selectorHorizontalOffset", RESOLUTION_FLOAT },
	{ "primaryColor", COLOR },
	{ "secondaryColor", COLOR },
	{ "fontPath", PATH },
	{ "fontSize", RESOLUTION_FLOAT },
	{ "scrollSound", PATH },
	{ "carouselFallbackImage", PATH },
	{ "alignment", STRING },
	

	// IMPORTANTE:
	// orientation queda como control real del textlist.
	// horizontal = izquierda/derecha mueve juegos.
	// vertical = arriba/abajo mueve juegos.
	{ "orientation", STRING },

		// ES-X: modo carrusel opcional para gamelist/textlist
	{ "carouselMode", BOOLEAN },
	{ "carouselLoop", BOOLEAN },
	{ "maxLogoCount", FLOAT },
	{ "logoScale", FLOAT },
	{ "minLogoOpacity", FLOAT },
	{ "scaledLogoSpacing", FLOAT },
	

	// ES-X: imagen interna de tarjeta en modo carrusel
	{ "carouselImage", BOOLEAN },
	{ "carouselImageType", STRING },
	{ "carouselImageFit", STRING },
	{ "carouselImageCornerRadius", FLOAT }, // explicit ES-X tag, 0 = legacy
	{ "imageCornerRadius", FLOAT },         // ES-DE-compatible carousel alias
	{ "carouselImagePadding", NORMALIZED_PAIR },
	{ "carouselImageZIndex", FLOAT },
	
	// ES-X: borde/overlay opcional para imagen de tarjeta en modo carrusel
{ "carouselImageBorder", PATH },
{ "carouselImageBorderSelected", PATH },
{ "carouselImageBorderScale", FLOAT },
{ "carouselImageBorderColor", COLOR },
{ "carouselImageBorderFit", STRING },
{ "carouselImageBorderZIndex", FLOAT },
	
	// ES-X: caja fija opcional para blindar artes raros del scraper
	{ "carouselImageLockSize", BOOLEAN },
	{ "carouselImageBoxSize", NORMALIZED_PAIR },
	
	{ "carouselShowText", BOOLEAN },
	// Optional game-title overlay over the generic PNG when game art is absent.
	{ "carouselShowFallbackName", BOOLEAN },

	// ES-X: tamaño/alineación estilo systemcarousel
	{ "logoSize", NORMALIZED_PAIR },
	{ "logoAlignment", STRING },

	// ES-X: espaciado, ancla y offsets
	{ "logoSpacing", RESOLUTION_PAIR },
	{ "logoSpacingX", RESOLUTION_FLOAT },
	{ "logoSpacingY", RESOLUTION_FLOAT },
	{ "logoPos", RESOLUTION_PAIR },
	{ "carouselLogoPos", RESOLUTION_PAIR },
	{ "logoOffset", RESOLUTION_PAIR },
	{ "logoOffsetX", RESOLUTION_FLOAT },
	{ "logoOffsetY", RESOLUTION_FLOAT },
	{ "selectedLogoOffsetX", RESOLUTION_FLOAT },
	{ "selectedLogoOffsetY", RESOLUTION_FLOAT },

	// ES-X: apariencia de tarjetas
	{ "carouselItemColor", COLOR },
	{ "carouselSelectedItemColor", COLOR },
	{ "carouselTextMaxLines", FLOAT },
	// ES-X: transformación opcional de rueda para cada ítem del gamelist.
	// La orientación existente decide si la rueda es vertical u horizontal.
	{ "carouselItemRotation", FLOAT },
	{ "carouselItemRotationOrigin", NORMALIZED_PAIR },

	{ "horizontalMargin", RESOLUTION_FLOAT },
	{ "forceUppercase", BOOLEAN },
	{ "lineSpacing", FLOAT },
	{ "showRowNumbers", BOOLEAN },
	
	// ES-X: fila fantasma visual tipo XMB
{ "virtualGap", BOOLEAN },
{ "virtualGapHeight", RESOLUTION_FLOAT },
{ "virtualGapOffset", FLOAT },

	{ "zIndex", FLOAT } } },
	
	


	{ "container", {
		{ "pos", RESOLUTION_PAIR },
		{ "size", RESOLUTION_PAIR },
		{ "origin", NORMALIZED_PAIR },
		{ "visible", BOOLEAN },
		{ "zIndex", FLOAT } } },

	{ "ninepatch", {
		{ "pos", RESOLUTION_PAIR },
		{ "size", RESOLUTION_PAIR },
		{ "path", PATH },
		{ "visible", BOOLEAN },
		{ "zIndex", FLOAT } } },

	{ "datetime", {
		{ "pos", RESOLUTION_PAIR },
		{ "size", RESOLUTION_PAIR },
		{ "origin", NORMALIZED_PAIR },
		{ "rotation", FLOAT },
		{ "rotationOrigin", NORMALIZED_PAIR },
		{ "backgroundColor", COLOR },
		{ "fontPath", PATH },
		{ "fontSize", RESOLUTION_FLOAT },
		{ "color", COLOR },
		{ "alignment", STRING },
		{ "forceUppercase", BOOLEAN },
		{ "lineSpacing", FLOAT },
		{ "value", STRING },
		{ "format", STRING },
		{ "displayRelative", BOOLEAN },
		{ "visible", BOOLEAN },
		{ "zIndex", FLOAT } } },

	{ "rating", {
		{ "pos", RESOLUTION_PAIR },
		{ "size", RESOLUTION_PAIR },
		{ "origin", NORMALIZED_PAIR },
		{ "rotation", FLOAT },
		{ "rotationOrigin", NORMALIZED_PAIR },
		{ "color", COLOR },
		{ "filledPath", PATH },
		{ "unfilledPath", PATH },
		{ "visible", BOOLEAN },
		{ "zIndex", FLOAT } } },

	{ "sound", {
		{ "path", PATH } } },

	{ "helpsystem", {
		{ "pos", RESOLUTION_PAIR },
		{ "origin", NORMALIZED_PAIR },
		{ "textColor", COLOR },
		{ "iconColor", COLOR },
		{ "fontPath", PATH },
		{ "fontSize", RESOLUTION_FLOAT } } },

	{ "video", {
		{ "pos", RESOLUTION_PAIR },
		{ "size", RESOLUTION_PAIR },
		{ "maxSize", RESOLUTION_PAIR },
		{ "origin", NORMALIZED_PAIR },
		{ "rotation", FLOAT },
		{ "rotationOrigin", NORMALIZED_PAIR },
		{ "default", PATH },
		{ "defaultSnapshot", PATH }, // fallback image for video thumbnail (opt-in)
		{ "delay", FLOAT },
		{ "visible", BOOLEAN },
		{ "zIndex", FLOAT },
		{ "showSnapshotNoVideo", BOOLEAN },
		{ "showSnapshotDelay", BOOLEAN },
		{ "iterationCount", FLOAT },
		{ "onIterationsDone", STRING },
		{ "videoCornerRadius", FLOAT }, // TEST: rounded VLC video frames
		{ "imageCornerRadius", FLOAT }  // TEST: rounded snapshot and fallback
	} },

{ "carousel", {
	{ "type", STRING },

	// ES-X: modo textlist para SystemView.
	// Mantiene la navegación real de SystemView, pero dibuja filas y selector
	// con una apariencia equivalente a TextListComponent.
	{ "displayMode", STRING },
	{ "fontPath", PATH },
	{ "fontSize", RESOLUTION_FLOAT },
	{ "primaryColor", COLOR },
	{ "secondaryColor", COLOR },
	{ "selectedColor", COLOR },
	{ "selectorColor", COLOR },
	{ "selectorColorEnd", COLOR },
	{ "selectorGradientType", STRING },
	{ "selectorHeight", RESOLUTION_FLOAT },
	{ "selectorOffsetY", RESOLUTION_FLOAT },
	{ "selectorWidth", RESOLUTION_FLOAT },
	{ "selectorHorizontalOffset", RESOLUTION_FLOAT },

	// ES-X: selector de imagen y numeración para SystemView textlist.
	{ "selectorImagePath", PATH },
	{ "selectorImageTile", BOOLEAN },
	{ "showRowNumbers", BOOLEAN },

	{ "horizontalMargin", RESOLUTION_FLOAT },
	{ "alignment", STRING },
	{ "forceUppercase", BOOLEAN },
	{ "lineSpacing", FLOAT },
	{ "textSource", STRING },
	{ "size", RESOLUTION_PAIR },
	{ "pos", RESOLUTION_PAIR },
	{ "origin", NORMALIZED_PAIR },
	{ "color", COLOR },
	{ "colorEnd", COLOR },
	{ "gradientType", STRING },
	{ "showFallbackName", BOOLEAN },
	{ "imageCornerRadius", FLOAT },          // ES-DE-compatible system carousel
	{ "carouselImageCornerRadius", FLOAT },  // explicit ES-X alias
	{ "logoScale", FLOAT },
	{ "logoRotation", FLOAT },
	{ "logoRotationOrigin", NORMALIZED_PAIR },
	{ "logoSize", NORMALIZED_PAIR },
	{ "logoAlignment", STRING },
	{ "maxLogoCount", FLOAT },
	{ "zIndex", FLOAT },

	// extras ya existentes
	{ "minLogoOpacity", FLOAT },
	{ "scaledLogoSpacing", FLOAT },
	{ "scrollSound", PATH },

	// posición absoluta del ancla del logo seleccionado dentro del carrusel
	{ "logoPos", RESOLUTION_PAIR },
	{ "carouselLogoPos", RESOLUTION_PAIR },

	// nuevos offsets / spacing
	{ "logoOffset", RESOLUTION_PAIR },
	{ "logoOffsetX", RESOLUTION_FLOAT },
	{ "logoOffsetY", RESOLUTION_FLOAT },

	{ "selectedLogoOffsetX", RESOLUTION_FLOAT },
	{ "selectedLogoOffsetY", RESOLUTION_FLOAT },

	// ES-X: pulso de movimiento del sistema central seleccionado.
	{ "selectedLogoPulse", BOOLEAN },

	// ES-X: pulso de opacidad del logo central del carrusel
	{ "pulse", BOOLEAN },
	{ "pulseOpacityMin", FLOAT },
	{ "pulseOpacityMax", FLOAT },
	{ "pulseDuration", FLOAT },

	{ "logoSpacing", RESOLUTION_PAIR },
	{ "logoSpacingX", RESOLUTION_FLOAT },
	{ "logoSpacingY", RESOLUTION_FLOAT }
} }
};

#define MINIMUM_THEME_FORMAT_VERSION 3
#define CURRENT_THEME_FORMAT_VERSION 6

static unsigned int getHexColor(const char* str)
{
	ThemeException error;
	if (!str)
		throw error << "Empty color";

	size_t len = strlen(str);
	if (len != 6 && len != 8)
		throw error << "Invalid color (bad length, \"" << str << "\" - must be 6 or 8)";

	unsigned int val;
	std::stringstream ss;
	ss << str;
	ss >> std::hex >> val;

	if (len == 6)
		val = (val << 8) | 0xFF;

	return val;
}

// ─────────────────────────────────────────────
// carga de variables externas desde theme.ini (global + layout)
// ─────────────────────────────────────────────
namespace
{
	static std::string trimLocal(const std::string& s)
	{
		size_t start = s.find_first_not_of(" \t\r\n");
		if (start == std::string::npos) return "";
		size_t end = s.find_last_not_of(" \t\r\n");
		return s.substr(start, end - start + 1);
	}

	// Lee un top-level key=val (antes del primer [section])
	static std::string readTopIniValueLocal(const std::string& iniPath, const std::string& key)
	{
		std::ifstream in(iniPath.c_str());
		if (!in) return "";

		std::string line;
		while (std::getline(in, line))
		{
			std::string t = trimLocal(line);
			if (!t.empty() && t.front() == '[')
				break;

			if (t.empty() || t[0] == ';' || t[0] == '#')
				continue;

			auto posEq = t.find('=');
			if (posEq == std::string::npos)
				continue;

			std::string k = trimLocal(t.substr(0, posEq));
			if (k == key)
				return trimLocal(t.substr(posEq + 1));
		}
		return "";
	}

	// Copia segura: si el ini trae KEY en mayúsculas, espejo a camelCase
	static void mirrorCommonKeysCaseInsensitive(std::map<std::string, std::string>& outVars,
	                                           const std::string& key,
	                                           const std::string& value)
	{
		std::string lower = Utils::String::toLower(key);

		// Art Book Next / themes con includes por variables
		if (lower == "colorscheme")   outVars["colorScheme"]   = value;
		if (lower == "soundset")      outVars["soundSet"]      = value;
		if (lower == "aspectratio")   outVars["aspectRatio"]   = value;
		if (lower == "gameliststyle") outVars["gameListStyle"] = value;
	}

	static void loadExternalThemeVariables(const std::string& themeXmlPath,
	                                      std::map<std::string, std::string>& outVars)
	{
		std::string activeLayoutSetting = Settings::getInstance()->getString("ThemeLayout");
		bool hasActiveLayout = !activeLayoutSetting.empty();
		std::string activeLower = Utils::String::toLower(activeLayoutSetting);

		const std::string xmlDir   = Utils::FileSystem::getParent(themeXmlPath);
		const std::string parent1  = Utils::FileSystem::getParent(xmlDir);
		const std::string parent2  = Utils::FileSystem::getParent(parent1);

		std::vector<std::string> candidates;
		candidates.push_back(xmlDir  + "/theme.ini");
		candidates.push_back(parent1 + "/theme.ini");
		candidates.push_back(parent2 + "/theme.ini");

		for (const auto& cfgPath : candidates)
		{
			if (!Utils::FileSystem::exists(cfgPath))
				continue;

			// Si ThemeLayout está vacío, inferir desde LAYOUT= (top-level)
			if (!hasActiveLayout)
			{
				std::string inferred = readTopIniValueLocal(cfgPath, "LAYOUT");
				if (!inferred.empty())
				{
					activeLayoutSetting = inferred;
					hasActiveLayout = true;
					activeLower = Utils::String::toLower(activeLayoutSetting);
				}
			}

			std::ifstream file(cfgPath.c_str());
			if (!file.good())
			{
				LOG(LogWarning) << "ThemeData: could not open theme.ini at " << cfgPath;
				continue;
			}

			LOG(LogInfo) << "ThemeData: loading variables from " << cfgPath;

			std::string line;
			std::string currentSection;
			bool layoutAlreadyChosen = false;

			while (std::getline(file, line))
			{
				line = Utils::String::trim(line);

				if (line.empty() || line[0] == '#' || line[0] == ';')
					continue;

				if (line.front() == '[' && line.back() == ']' && line.size() >= 2)
				{
					currentSection = Utils::String::trim(line.substr(1, line.size() - 2));
					continue;
				}

				auto eqPos = line.find('=');
				if (eqPos == std::string::npos)
					continue;

				std::string key   = Utils::String::trim(line.substr(0, eqPos));
				std::string value = Utils::String::trim(line.substr(eqPos + 1));

				if (key.empty())
					continue;

				// Evitar contaminar variables con el selector de layout
				if (Utils::String::toLower(key) == "layout")
					continue;

				bool isGlobalSection =
					currentSection.empty()
					|| Utils::String::toLower(currentSection) == "global"
					|| Utils::String::toLower(currentSection) == "default";

				bool matchesLayout = false;

				if (!currentSection.empty())
				{
					std::string sectionLower = Utils::String::toLower(currentSection);

					bool isLayoutSection =
						sectionLower.size() >= 7 &&
						sectionLower.substr(0, 7) == "layout_";

					if (hasActiveLayout)
					{
						if (sectionLower == activeLower)
						{
							matchesLayout = true;
						}
						else if (isLayoutSection)
						{
							std::string withoutPrefix = sectionLower.substr(7);
							if (activeLower == withoutPrefix)
								matchesLayout = true;

							if (!matchesLayout && activeLower.size() > 7 &&
							    activeLower.substr(0, 7) == "layout_" &&
							    sectionLower == activeLower.substr(7))
							{
								matchesLayout = true;
							}
						}
					}
					else
					{
						bool isLayoutSectionNoSetting =
							sectionLower.size() >= 7 &&
							sectionLower.substr(0, 7) == "layout_";

						if (isLayoutSectionNoSetting && !layoutAlreadyChosen)
						{
							matchesLayout = true;
							layoutAlreadyChosen = true;
						}
					}
				}

				if (isGlobalSection || matchesLayout)
				{
					outVars[key] = value;
					mirrorCommonKeysCaseInsensitive(outVars, key, value);
				}
			}

			break; // usa el primer theme.ini encontrado
		}
	}
}

// ─────────────────────────────────────────────
// soporte de <language name="..."><variables>..</variables></language>
// ─────────────────────────────────────────────
std::string ThemeData::normalizeLanguage(const std::string& lang) const
{
	std::string out = lang;
	std::transform(out.begin(), out.end(), out.begin(),
	               [](unsigned char c) { return (char)std::tolower(c); });
	std::replace(out.begin(), out.end(), '-', '_');
	return out;
}

bool ThemeData::languageMatches(const std::string& nodeLang, const std::string& activeLang) const
{
	const std::string node = normalizeLanguage(nodeLang);
	const std::string active = normalizeLanguage(activeLang);

	if (node.empty() || active.empty())
		return false;

	if (node == active)
		return true;

	const auto nodeUnder = node.find('_');
	const auto activeUnder = active.find('_');

	const std::string nodeBase = (nodeUnder == std::string::npos) ? node : node.substr(0, nodeUnder);
	const std::string activeBase = (activeUnder == std::string::npos) ? active : active.substr(0, activeUnder);

	return (!nodeBase.empty() && nodeBase == activeBase);
}

void ThemeData::parseLanguageVariables(const pugi::xml_node& root)
{
	ThemeException error;
	error.setFiles(mPaths);

	std::string active = Settings::getInstance()->getString("Language");
	if (active.empty())
		active = "en";

	for (pugi::xml_node langNode = root.child("language"); langNode; langNode = langNode.next_sibling("language"))
	{
		if (!langNode.attribute("name"))
			throw error << ": <language> tag missing \"name\" attribute";

		const std::string langName = langNode.attribute("name").as_string();

		if (!languageMatches(langName, active))
			continue;

		pugi::xml_node variables = langNode.child("variables");
		if (!variables)
			continue;

		for (pugi::xml_node_iterator it = variables.begin(); it != variables.end(); ++it)
		{
			std::string key = it->name();
			std::string val = resolvePlaceholders(it->text().as_string());

			if (key.empty() || val.empty())
				continue;

			mVariables[key] = val;
		}

		break;
	}
}

std::string ThemeData::resolvePlaceholders(const char* in)
{
	std::string inStr(in ? in : "");
	if (inStr.empty())
		return inStr;

	const size_t variableBegin = inStr.find("${");
	const size_t variableEnd   = inStr.find("}", variableBegin);

	if ((variableBegin == std::string::npos) || (variableEnd == std::string::npos))
		return inStr;

	std::string prefix  = inStr.substr(0, variableBegin);
	std::string replace = inStr.substr(variableBegin + 2, variableEnd - (variableBegin + 2));
	std::string suffix  = resolvePlaceholders(inStr.substr(variableEnd + 1).c_str());

	auto varIt = mVariables.find(replace);

	// Si falta, dejamos placeholder (para que el error sea evidente)
	if (varIt == mVariables.end())
		return prefix + "${" + replace + "}" + suffix;

	return prefix + varIt->second + suffix;
}

ThemeData::ThemeData()
{
	mVersion = 0;
	mResolution = { 1, 1 };
}

// ─────────────────────────────────────────────
// PASADA 1: parsea SOLO variables/language de includes (sin views)
// ─────────────────────────────────────────────
void ThemeData::parseIncludesVariables(const pugi::xml_node& root)
{
	ThemeException error;
	error.setFiles(mPaths);

	for (pugi::xml_node node = root.child("include"); node; node = node.next_sibling("include"))
	{
		std::string relPath = resolvePlaceholders(node.text().as_string());
		std::string path = Utils::FileSystem::resolveRelativePath(relPath, mPaths.back(), true, false);

		if (!ResourceManager::getInstance()->fileExists(path))
		{
			// Some themes keep optional per-system metadata files. An
			// unrecognized collection must not discard the whole theme.
			// Strict include behavior is unchanged unless explicitly opted in.
			if (node.attribute("optional").as_bool(false))
				continue;
			throw error << "Included file \"" << relPath << "\" not found! (resolved to \"" << path << "\")";
		}

		error << "    from included file \"" << relPath << "\":\n    ";

		mPaths.push_back(path);

		pugi::xml_document includeDoc;
		pugi::xml_parse_result result = includeDoc.load_file(path.c_str());
		if (!result)
			throw error << "Error parsing file: \n    " << result.description();

		pugi::xml_node theme = includeDoc.child("theme");
		if (!theme)
			throw error << "Missing <theme> tag!";

		parseVariables(theme);
		parseLanguageVariables(theme);

		parseIncludesVariables(theme);

		mPaths.pop_back();
	}
}

// ─────────────────────────────────────────────
// PASADA 2: parsea SOLO views/features de includes (sin variables)
// ─────────────────────────────────────────────
void ThemeData::parseIncludesViewsAndFeatures(const pugi::xml_node& root)
{
	ThemeException error;
	error.setFiles(mPaths);

	for (pugi::xml_node node = root.child("include"); node; node = node.next_sibling("include"))
	{
		std::string relPath = resolvePlaceholders(node.text().as_string());
		std::string path = Utils::FileSystem::resolveRelativePath(relPath, mPaths.back(), true, false);

		if (!ResourceManager::getInstance()->fileExists(path))
		{
			// Some themes keep optional per-system metadata files. An
			// unrecognized collection must not discard the whole theme.
			// Strict include behavior is unchanged unless explicitly opted in.
			if (node.attribute("optional").as_bool(false))
				continue;
			throw error << "Included file \"" << relPath << "\" not found! (resolved to \"" << path << "\")";
		}

		error << "    from included file \"" << relPath << "\":\n    ";

		mPaths.push_back(path);

		pugi::xml_document includeDoc;
		pugi::xml_parse_result result = includeDoc.load_file(path.c_str());
		if (!result)
			throw error << "Error parsing file: \n    " << result.description();

		pugi::xml_node theme = includeDoc.child("theme");
		if (!theme)
			throw error << "Missing <theme> tag!";

		parseIncludesViewsAndFeatures(theme);

		parseViews(theme);
		parseFeatures(theme);

		mPaths.pop_back();
	}
}

void ThemeData::loadFile(std::map<std::string, std::string> sysDataMap, const std::string& path)
{
	mPaths.push_back(path);

	ThemeException error;
	error.setFiles(mPaths);

	if (!Utils::FileSystem::exists(path))
		throw error << "File does not exist!";

	mVersion = 0;
	mResolution = { 1, 1 };
	mViews.clear();
	mVariables.clear();
	mIniOverrides.clear();

	// 1) variables del sistema (sysDataMap)
	mVariables.insert(sysDataMap.cbegin(), sysDataMap.cend());

	pugi::xml_document doc;
	pugi::xml_parse_result res = doc.load_file(path.c_str());
	if (!res)
		throw error << "XML parsing error: \n    " << res.description();

	pugi::xml_node root = doc.child("theme");
	if (!root)
		throw error << "Missing <theme> tag!";

	mDefaultGamelistView = root.attribute("defaultGamelistView").as_string();
	mVersion = root.child("formatVersion").text().as_float(-404);
	if (mVersion == -404)
		throw error << "<formatVersion> tag missing!\n   It's either out of date or you need to add <formatVersion>"
		            << CURRENT_THEME_FORMAT_VERSION
		            << "</formatVersion> inside your <theme> tag.";

	if (mVersion < MINIMUM_THEME_FORMAT_VERSION)
		throw error << "Theme uses format version " << mVersion
		            << ". Minimum supported version is " << MINIMUM_THEME_FORMAT_VERSION << ".";

	std::string resolution = root.child("resolution").text().as_string("");
	if (resolution.size())
	{
		size_t divider = resolution.find(' ');
		if (divider != std::string::npos)
		{
			std::string w = resolution.substr(0, divider);
			std::string h = resolution.substr(divider, std::string::npos);

			mResolution.x() = (float)atof(w.c_str());
			mResolution.y() = (float)atof(h.c_str());
		}
	}

	// 2) defaults del XML principal
	parseVariables(root);

	// 3) theme.ini antes de includes (clave para Ruckage/ArtBook)
	loadExternalThemeVariables(path, mIniOverrides);
	for (const auto& overrideEntry : mIniOverrides)
		mVariables[overrideEntry.first] = overrideEntry.second;

	// 4) language vars del XML principal
	parseLanguageVariables(root);

	// 5) includes (variables/language)
	parseIncludesVariables(root);

	// ES-X: formatted metadata line for themes with optional per-system
	// includes. Compute after defaults and translations have been loaded.
	// Missing fields must not create dangling separators or placeholders.
	std::string systemMetaLine;
	for (const char* key : {"systemHardwareType", "systemReleaseYear", "systemManufacturer"})
	{
		auto field = mVariables.find(key);
		if (field == mVariables.end())
			continue;
		const std::string value = Utils::String::trim(field->second);
		if (value.empty() || value.find("${") != std::string::npos)
			continue;
		if (!systemMetaLine.empty())
			systemMetaLine += " • ";
		systemMetaLine += value;
	}
	mVariables["systemMetaLine"] = systemMetaLine;

	// 6) includes (views/features) + root views/features
	parseIncludesViewsAndFeatures(root);
	parseViews(root);
	parseFeatures(root);
}

void ThemeData::parseFeatures(const pugi::xml_node& root)
{
	ThemeException error;
	error.setFiles(mPaths);

	for (pugi::xml_node node = root.child("feature"); node; node = node.next_sibling("feature"))
	{
		if (!node.attribute("supported"))
			throw error << "Feature missing \"supported\" attribute!";

		const std::string supportedAttr = node.attribute("supported").as_string();

		if (std::find(sSupportedFeatures.cbegin(), sSupportedFeatures.cend(), supportedAttr) != sSupportedFeatures.cend())
		{
			parseViews(node);
		}
	}
}

void ThemeData::parseVariables(const pugi::xml_node& root)
{
	ThemeException error;
	error.setFiles(mPaths);

	pugi::xml_node variables = root.child("variables");
	if (!variables)
		return;

	for (pugi::xml_node_iterator it = variables.begin(); it != variables.end(); ++it)
	{
		std::string key = it->name();
		std::string val = resolvePlaceholders(it->text().as_string());

		if (!key.empty() && !val.empty())
		{
			// Keep theme.ini selections when a per-system theme includes the
			// root theme.xml, which otherwise restores the root defaults.
			if (mPaths.size() > 1 && mIniOverrides.find(key) != mIniOverrides.end())
				continue;
			mVariables[key] = val;
		}
	}
}

void ThemeData::parseViews(const pugi::xml_node& root)
{
	ThemeException error;
	error.setFiles(mPaths);

	for (pugi::xml_node node = root.child("view"); node; node = node.next_sibling("view"))
	{
		if (!node.attribute("name"))
			throw error << "View missing \"name\" attribute!";

		const char* delim = " \t\r\n,";
		const std::string nameAttr = node.attribute("name").as_string();
		size_t prevOff = nameAttr.find_first_not_of(delim, 0);
		size_t off = nameAttr.find_first_of(delim, prevOff);
		std::string viewKey;

		while (off != std::string::npos || prevOff != std::string::npos)
		{
			viewKey = nameAttr.substr(prevOff, off - prevOff);
			prevOff = nameAttr.find_first_not_of(delim, off);
			off = nameAttr.find_first_of(delim, prevOff);

			if (std::find(sSupportedViews.cbegin(), sSupportedViews.cend(), viewKey) != sSupportedViews.cend())
			{
				ThemeView& view = mViews.insert(std::pair<std::string, ThemeView>(viewKey, ThemeView())).first->second;
				parseView(node, view);
			}
		}
	}
}

void ThemeData::parseView(const pugi::xml_node& root, ThemeView& view)
{
	ThemeException error;
	error.setFiles(mPaths);

	for (pugi::xml_node node = root.first_child(); node; node = node.next_sibling())
	{
		if (!node.attribute("name"))
			throw error << "Element of type \"" << node.name() << "\" missing \"name\" attribute!";

		auto elemTypeIt = sElementMap.find(node.name());
		if (elemTypeIt == sElementMap.cend())
			throw error << "Unknown element of type \"" << node.name() << "\"!";

		const char* delim = " \t\r\n,";
		const std::string nameAttr = node.attribute("name").as_string();
		size_t prevOff = nameAttr.find_first_not_of(delim, 0);
		size_t off = nameAttr.find_first_of(delim, prevOff);

		while (off != std::string::npos || prevOff != std::string::npos)
		{
			std::string elemKey = nameAttr.substr(prevOff, off - prevOff);
			prevOff = nameAttr.find_first_not_of(delim, off);
			off = nameAttr.find_first_of(delim, prevOff);

			parseElement(node, elemTypeIt->second,
			             view.elements.insert(std::pair<std::string, ThemeElement>(elemKey, ThemeElement())).first->second);

			if (std::find(view.orderedKeys.cbegin(), view.orderedKeys.cend(), elemKey) == view.orderedKeys.cend())
				view.orderedKeys.push_back(elemKey);
		}
	}
}

void ThemeData::parseElement(const pugi::xml_node& root, const std::map<std::string, ElementPropertyType>& typeMap, ThemeElement& element)
{
	ThemeException error;
	error.setFiles(mPaths);

	element.type = root.name();
	element.extra = root.attribute("extra").as_bool(false);

	for (pugi::xml_node node = root.first_child(); node; node = node.next_sibling())
	{
		auto typeIt = typeMap.find(node.name());
		if (typeIt == typeMap.cend())
			throw error << "Unknown property type \"" << node.name() << "\" (for element of type " << root.name() << ").";

		std::string str = resolvePlaceholders(node.text().as_string());

		switch (typeIt->second)
		{
		case RESOLUTION_RECT:
		{
			Vector4f val;

			auto splits = Utils::String::delimitedStringToVector(str, " ");
			if (splits.size() == 2)
			{
				val = Vector4f((float)atof(splits.at(0).c_str()), (float)atof(splits.at(1).c_str()),
				               (float)atof(splits.at(0).c_str()), (float)atof(splits.at(1).c_str()));
			}
			else if (splits.size() == 4)
			{
				val = Vector4f((float)atof(splits.at(0).c_str()), (float)atof(splits.at(1).c_str()),
				               (float)atof(splits.at(2).c_str()), (float)atof(splits.at(3).c_str()));
			}

			element.properties[node.name()] = val / Vector4f(mResolution.x(), mResolution.y(), mResolution.x(), mResolution.y());
			break;
		}
		case RESOLUTION_PAIR:
		{
			size_t divider = str.find(' ');
			if (divider == std::string::npos)
				throw error << "invalid normalized pair (property \"" << node.name() << "\", value \"" << str.c_str() << "\")";

			std::string first = str.substr(0, divider);
			std::string second = str.substr(divider, std::string::npos);

			Vector2f val((float)atof(first.c_str()), (float)atof(second.c_str()));
			element.properties[node.name()] = val / mResolution;
			break;
		}
		case RESOLUTION_FLOAT:
		{
			float val = static_cast<float>(strtod(str.c_str(), 0));
			element.properties[node.name()] = val / mResolution.y();
			break;
		}
		case NORMALIZED_RECT:
		{
			Vector4f val;

			auto splits = Utils::String::delimitedStringToVector(str, " ");
			if (splits.size() == 2)
			{
				val = Vector4f((float)atof(splits.at(0).c_str()), (float)atof(splits.at(1).c_str()),
				               (float)atof(splits.at(0).c_str()), (float)atof(splits.at(1).c_str()));
			}
			else if (splits.size() == 4)
			{
				val = Vector4f((float)atof(splits.at(0).c_str()), (float)atof(splits.at(1).c_str()),
				               (float)atof(splits.at(2).c_str()), (float)atof(splits.at(3).c_str()));
			}

			element.properties[node.name()] = val;
			break;
		}
		case NORMALIZED_PAIR:
		{
			size_t divider = str.find(' ');
			if (divider == std::string::npos)
				throw error << "invalid normalized pair (property \"" << node.name() << "\", value \"" << str.c_str() << "\")";

			std::string first = str.substr(0, divider);
			std::string second = str.substr(divider, std::string::npos);

			Vector2f val((float)atof(first.c_str()), (float)atof(second.c_str()));
			element.properties[node.name()] = val;
			break;
		}
		case STRING:
			element.properties[node.name()] = str;
			break;

		case PATH:
		{
			std::string path = Utils::FileSystem::resolveRelativePath(str, mPaths.back(), true, false);
			// Player-count image templates resolve at game selection time.
			const bool isPlayersTemplate =
				std::string(root.attribute("name").as_string()) == "md_players_icon" &&
				str.find("{game:players}") != std::string::npos;
			if (!isPlayersTemplate && !ResourceManager::getInstance()->fileExists(path))
			{
				std::stringstream ss;
				ss << "ThemeData: could not find file \"" << node.text().get() << "\" ";
				if (node.text().get() != path)
					ss << "(resolved to \"" << path << "\") ";
				LOG(LogWarning) << ss.str();
			}
			element.properties[node.name()] = path;
			break;
		}

		case COLOR:
			element.properties[node.name()] = getHexColor(str.c_str());
			break;

		case FLOAT:
		{
			float floatVal = static_cast<float>(strtod(str.c_str(), 0));
			element.properties[node.name()] = floatVal;
			break;
		}

		case BOOLEAN:
		{
			char first = str.empty() ? '0' : str[0];
			bool boolVal = (first == '1' || first == 't' || first == 'T' || first == 'y' || first == 'Y');
			element.properties[node.name()] = boolVal;
			break;
		}

		default:
			throw error << "Unknown ElementPropertyType for \"" << root.attribute("name").as_string()
			            << "\", property " << node.name();
		}
	}
}

bool ThemeData::hasView(const std::string& view)
{
	auto viewIt = mViews.find(view);
	return (viewIt != mViews.cend());
}

const ThemeData::ThemeElement* ThemeData::getElement(const std::string& view, const std::string& element, const std::string& expectedType) const
{
	auto viewIt = mViews.find(view);
	if (viewIt == mViews.cend())
		return NULL;

	auto elemIt = viewIt->second.elements.find(element);
	if (elemIt == viewIt->second.elements.cend())
		return NULL;

	if (elemIt->second.type != expectedType && !expectedType.empty())
	{
		LOG(LogWarning) << " requested mismatched theme type for [" << view << "." << element << "] - expected \""
		                << expectedType << "\", got \"" << elemIt->second.type << "\"";
		return NULL;
	}

	return &elemIt->second;
}

const std::shared_ptr<ThemeData>& ThemeData::getDefault()
{
	static std::shared_ptr<ThemeData> theme = nullptr;
	if (theme == nullptr)
	{
		theme = std::shared_ptr<ThemeData>(new ThemeData());

		const std::string path = Utils::FileSystem::getHomePath() + "/.emulationstation/es_theme_default.xml";
		if (Utils::FileSystem::exists(path))
		{
			try
			{
				std::map<std::string, std::string> emptyMap;
				theme->loadFile(emptyMap, path);
			}
			catch (ThemeException& e)
			{
				LOG(LogError) << e.what();
				theme = std::shared_ptr<ThemeData>(new ThemeData());
			}
		}
	}

	return theme;
}

std::vector<ThemeData::ThemeExtra> ThemeData::makeExtrasWithMetadata(const std::shared_ptr<ThemeData>& theme, const std::string& view, Window* window, bool forceLoad)
{
	std::vector<ThemeExtra> comps;

	if (!theme)
		return comps;

	auto viewIt = theme->mViews.find(view);
	if (viewIt == theme->mViews.cend())
		return comps;

	for (auto it = viewIt->second.orderedKeys.cbegin(); it != viewIt->second.orderedKeys.cend(); ++it)
	{
		ThemeElement& elem = viewIt->second.elements.at(*it);
		if (!elem.extra)
			continue;

		GuiComponent* comp = nullptr;
		const std::string& t = elem.type;

		if (t == "image")
			comp = new ImageComponent(window, forceLoad);
		else if (t == "text")
			comp = new TextComponent(window); // ScrollableTextComponent deshabilitado

		if (!comp)
			continue;

		comp->setDefaultZIndex(10);
		comp->applyTheme(theme, view, *it, ThemeFlags::ALL);

		const bool hideWhenSingle =
			elem.has("hideWhenSingleGame") && elem.get<bool>("hideWhenSingleGame");

		comps.push_back(ThemeExtra(comp, hideWhenSingle, *it));
	}

	return comps;
}

std::vector<GuiComponent*> ThemeData::makeExtras(const std::shared_ptr<ThemeData>& theme, const std::string& view, Window* window, bool forceLoad)
{
	std::vector<GuiComponent*> comps;

	std::vector<ThemeExtra> extras = makeExtrasWithMetadata(theme, view, window, forceLoad);
	for (auto& extra : extras)
	{
		if (extra.component)
			comps.push_back(extra.component);
	}

	return comps;
}

std::map<std::string, ThemeSet> ThemeData::getThemeSets()
{
	std::map<std::string, ThemeSet> sets;

	static const size_t pathCount = 2;
	std::string paths[pathCount] =
	{
		"/etc/emulationstation/themes",
		Utils::FileSystem::getHomePath() + "/.emulationstation/themes"
	};

	for (size_t i = 0; i < pathCount; i++)
	{
		if (!Utils::FileSystem::isDirectory(paths[i]))
			continue;

		Utils::FileSystem::stringList dirContent = Utils::FileSystem::getDirContent(paths[i]);

		for (Utils::FileSystem::stringList::const_iterator it = dirContent.cbegin(); it != dirContent.cend(); ++it)
		{
			if (Utils::FileSystem::isDirectory(*it))
			{
				ThemeSet set = { *it };
				sets[set.getName()] = set;
			}
		}
	}

	return sets;
}

std::string ThemeData::getThemeFromCurrentSet(const std::string& system)
{
	std::map<std::string, ThemeSet> themeSets = ThemeData::getThemeSets();
	if (themeSets.empty())
		return "";

	std::map<std::string, ThemeSet>::const_iterator set =
		themeSets.find(Settings::getInstance()->getString("ThemeSet"));

	if (set == themeSets.cend())
	{
		set = themeSets.cbegin();
		Settings::getInstance()->setString("ThemeSet", set->first);
	}

	return set->second.getThemePath(system);
}
