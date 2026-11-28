#include "scrapers/ScreenScraper.h"

#include "utils/TimeUtil.h"
#include "utils/StringUtil.h"
#include "FileData.h"
#include "Log.h"
#include "PlatformId.h"
#include "Settings.h"
#include "SystemData.h"
#include "LocaleESHook.h"   // Puedes dejarlo aunque aquí ya no lo usamos directamente
#include <pugixml.hpp>
#include <cstring>
#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <regex>

using namespace PlatformIds;

/**
	List of systems and their IDs from
	https://www.screenscraper.fr/api2/systemesListe.php?devid=xxx&devpassword=yyy&softname=zzz&output=XML
**/
const std::map<PlatformId, unsigned short> screenscraper_platformid_map{
	{ THREEDO, 29 },
	{ AMIGA, 64 },
	{ AMSTRAD_CPC, 65 },
	{ APPLE_II, 86 },
	{ ARCADE, 75 },
	{ ATARI_800, 43 },
	{ ATARI_2600, 26 },
	{ ATARI_5200, 40 },
	{ ATARI_7800, 41 },
	{ ATARI_JAGUAR, 27 },
	{ ATARI_JAGUAR_CD, 171 },
	{ ATARI_LYNX, 28 },
	{ ATARI_ST, 42 },
	{ ATARI_XE, 43 },
	{ BBC_MICRO, 37 },
	{ COLECOVISION, 48 },
	{ COMMODORE_64, 66 },
	{ INTELLIVISION, 115 },
	{ J2ME, 302 },
	{ MAC_OS, 146 },
	{ XBOX, 32 },
	{ XBOX_360, 33 },
	{ MSX, 113 },
	{ NEOGEO, 142 },
	{ NEOGEO_CD, 70 },
	{ NEOGEO_POCKET, 25},
	{ NEOGEO_POCKET_COLOR, 82 },
	{ NINTENDO_3DS, 17 },
	{ NINTENDO_64, 14 },
	{ NINTENDO_DS, 15 },
	{ FAMICOM_DISK_SYSTEM, 106 },
	{ NINTENDO_ENTERTAINMENT_SYSTEM, 3 },
	{ NINTENDO_POKEMON_MINI, 211 },
	{ FAIRCHILD_CHANNELF, 80 },
	{ GAME_BOY, 9 },
	{ GAME_BOY_ADVANCE, 12 },
	{ GAME_BOY_COLOR, 10 },
	{ NINTENDO_GAMECUBE, 13 },
	{ NINTENDO_WII, 16 },
	{ NINTENDO_WII_U, 18 },
	{ NINTENDO_VIRTUAL_BOY, 11 },
	{ NINTENDO_GAME_AND_WATCH, 52 },
	{ NINTENDO_SWITCH, 225 },
	{ PC, 135 },
	{ OPENBOR, 214 },
	{ SCUMMVM, 123},
	{ SEGA_32X, 19 },
	{ SEGA_CD, 20 },
	{ SEGA_DREAMCAST, 23 },
	{ SEGA_GAME_GEAR, 21 },
	{ SEGA_GENESIS, 1 },
	{ SEGA_MASTER_SYSTEM, 2 },
	{ SEGA_MEGA_DRIVE, 1 },
	{ SEGA_SATURN, 22 },
	{ SEGA_SG1000, 109 },
	{ SAM_COUPE, 213 },
	{ SHARP_X1, 220},
	{ SHARP_X6800, 79},
	{ SOLARUS, 223 },
	{ PICO_8, 234 },
	{ TIC_80, 222 },
	{ THOMSON_MOTO, 141},
	{ NEC_PC_8801, 221},
	{ NEC_PC_9801, 208},
	{ PLAYSTATION, 57 },
	{ PLAYSTATION_2, 58 },
	{ PLAYSTATION_3, 59 },
	// missing Sony Playstation 4 ?
	{ PLAYSTATION_VITA, 62 },
	{ PLAYSTATION_PORTABLE, 61 },
	{ SUPER_NINTENDO, 4 },
	{ TURBOGRAFX_16, 31 },
	{ TURBOGRAFX_CD, 114 },
	{ NEC_PCFX, 72 },
	{ WONDERSWAN, 45 },
	{ WONDERSWAN_COLOR, 46 },
	{ ZX_SPECTRUM, 76 },
	{ ZX81_SINCLAR, 77 },
	{ VIDEOPAC_ODYSSEY2, 104 },
	{ VECTREX, 102 },
	{ TRS80_COLOR_COMPUTER, 144 },
	{ TANDY, 144 },
	{ TI_99, 205 },
	{ DRAGON32, 91 },
	{ ZMACHINE, 21 },
	{ FMTOWNS, 253 }
};


// Helper XML parsing method, finding a node-by-name recursively.
pugi::xml_node find_node_by_name_re(const pugi::xml_node& node, const std::vector<std::string> node_names) {

	for (const std::string& _val : node_names)
	{
		pugi::xpath_query query_node_name((static_cast<std::string>("//") + _val).c_str());
		pugi::xpath_node_set results = node.select_nodes(query_node_name);

		if (results.size() > 0)
			return results.first().node();
	}

	return pugi::xml_node();
}

// Help XML parsing method, finding an direct child XML node starting from the parent and filtering by an attribute value list.
pugi::xml_node find_child_by_attribute_list(const pugi::xml_node& node_parent, const std::string& node_name, const std::string& attribute_name, const std::vector<std::string> attribute_values)
{
	for (auto _val : attribute_values)
	{
		for (pugi::xml_node node : node_parent.children(node_name.c_str()))
		{

			if (strcmp(node.attribute(attribute_name.c_str()).value(), _val.c_str()) == 0)
				return node;
		}
	}

	return pugi::xml_node(NULL);

}


// ES-X J2ME smart scraper helpers
namespace
{
	std::string trimJ2ME(const std::string& value)
	{
		size_t first = 0;
		while (first < value.size() &&
			   std::isspace(static_cast<unsigned char>(value[first])))
			++first;

		size_t last = value.size();
		while (last > first &&
			   std::isspace(static_cast<unsigned char>(value[last - 1])))
			--last;

		return value.substr(first, last - first);
	}

	std::string shellQuoteJ2ME(const std::string& value)
	{
		std::string out = "'";
		for (char c : value)
		{
			if (c == '\'')
				out += "'\\''";
			else
				out += c;
		}
		out += "'";
		return out;
	}

	std::string readJ2MEMidletName(const std::string& jarPath)
	{
		const std::string command =
			"unzip -p " + shellQuoteJ2ME(jarPath) +
			" META-INF/MANIFEST.MF 2>/dev/null";

		FILE* pipe = popen(command.c_str(), "r");
		if (!pipe)
			return "";

		std::string result;
		char buffer[1024];

		while (fgets(buffer, sizeof(buffer), pipe))
		{
			std::string line(buffer);

			while (!line.empty() &&
				   (line.back() == '\n' || line.back() == '\r'))
				line.pop_back();

			std::string lower = line;
			std::transform(lower.begin(), lower.end(), lower.begin(),
				[](unsigned char c) { return static_cast<char>(std::tolower(c)); });

			const std::string key = "midlet-name:";
			if (lower.compare(0, key.size(), key) == 0)
			{
				result = trimJ2ME(line.substr(key.size()));
				break;
			}
		}

		pclose(pipe);
		return result;
	}

	std::string cleanJ2MEMidletName(std::string name)
	{
		name = trimJ2ME(name);

		std::replace(name.begin(), name.end(), '_', ' ');

		for (;;)
		{
			const std::string cleaned = std::regex_replace(
				name,
				std::regex("\\s*\\[[^\\]]+\\]\\s*$"),
				"");

			if (cleaned == name)
				break;

			name = trimJ2ME(cleaned);
		}

		name = std::regex_replace(
			name,
			std::regex("\\s+[Bb][Yy]\\s+.+$"),
			"");

		name = std::regex_replace(
			name,
			std::regex("\\s+-[^\\s-]+-\\s*$"),
			"");

		name = std::regex_replace(
			name,
			std::regex("\\s+[A-Za-z0-9_-]+\\.(mobi|com|net|org|ir)\\s*$",
					   std::regex_constants::icase),
			"");

		name = std::regex_replace(name, std::regex("\\s+"), " ");
		return trimJ2ME(name);
	}

	std::string cleanJ2MEFileName(const std::string& fileName)
	{
		std::string name = fileName;

		name = std::regex_replace(
			name,
			std::regex("\\.[Jj][Aa][Rr]$"),
			"");

		name = std::regex_replace(
			name,
			std::regex("^\\d{7,}[-_ ]+"),
			"");

		name = std::regex_replace(
			name,
			std::regex("\\s*\\(\\d+\\)\\s*$"),
			"");

		name = std::regex_replace(
			name,
			std::regex("\\d{2,4}x\\d{2,4}",
					   std::regex_constants::icase),
			" ");

		std::replace(name.begin(), name.end(), '_', ' ');
		std::replace(name.begin(), name.end(), '-', ' ');

		name = std::regex_replace(
			name,
			std::regex("\\s+\\d{5,}(\\s+\\d{3,4})*\\s*$"),
			"");

		name = std::regex_replace(
			name,
			std::regex("\\s+(multilenguaje|multilanguage|mobile)\\s*$",
					   std::regex_constants::icase),
			"");

		name = std::regex_replace(name, std::regex("\\s+"), " ");
		return trimJ2ME(name);
	}

	void addUniqueJ2MEName(std::vector<std::string>& names, const std::string& value)
	{
		if (value.empty())
			return;

		std::string lower = value;
		std::transform(lower.begin(), lower.end(), lower.begin(),
			[](unsigned char c) { return static_cast<char>(std::tolower(c)); });

		for (const auto& existing : names)
		{
			std::string existingLower = existing;
			std::transform(existingLower.begin(), existingLower.end(), existingLower.begin(),
				[](unsigned char c) { return static_cast<char>(std::tolower(c)); });

			if (existingLower == lower)
				return;
		}

		names.push_back(value);
	}
}

void screenscraper_generate_scraper_requests(const ScraperSearchParams& params,
	std::queue< std::unique_ptr<ScraperRequest> >& requests,
	std::vector<ScraperSearchResult>& results)
{
	ScreenScraperRequest::ScreenScraperConfig ssConfig;

	if (isPortsScrape(params))
	{
		const std::string title = getPortsScrapeTitle(params);
		if (!title.empty())
			requests.push(std::unique_ptr<ScraperRequest>(
				new ScreenScraperRequest(results, ssConfig.getTitleSearchUrl(title), true)));
		return;
	}

	auto& platforms = params.system->getPlatformIds();
	const bool isJ2ME =
		std::find(platforms.cbegin(), platforms.cend(), J2ME) != platforms.cend();

	std::vector<std::string> searchNames;

	if (!params.nameOverride.empty())
	{
		addUniqueJ2MEName(searchNames, params.nameOverride);
	}
	else if (isJ2ME)
	{
		const std::string fileName = params.game->getFileName();
		const std::string midletName =
			cleanJ2MEMidletName(readJ2MEMidletName(params.game->getPath()));
		const std::string cleanFileName =
			cleanJ2MEFileName(fileName);

		addUniqueJ2MEName(searchNames, midletName);
		addUniqueJ2MEName(searchNames, cleanFileName);

		if (searchNames.empty())
			addUniqueJ2MEName(searchNames, fileName);

		LOG(LogInfo) << "ScreenScraper J2ME: file=\"" << fileName
					 << "\" MIDlet-Name=\"" << midletName
					 << "\" clean=\"" << cleanFileName << "\"";
	}
	else
	{
		addUniqueJ2MEName(searchNames, params.game->getFileName());
	}

	std::vector<unsigned short> p_ids;

	for (auto platformIt = platforms.cbegin(); platformIt != platforms.cend(); platformIt++)
	{
		auto mapIt = screenscraper_platformid_map.find(*platformIt);

		if (mapIt != screenscraper_platformid_map.cend())
		{
			p_ids.push_back(mapIt->second);
		}
		else
		{
			LOG(LogWarning) << "ScreenScraper: no support for platform "
							<< getPlatformName(*platformIt);

			for (const auto& searchName : searchNames)
			{
				const std::string path = ssConfig.getGameSearchUrl(searchName);
				requests.push(std::unique_ptr<ScraperRequest>(
					new ScreenScraperRequest(requests, results, path)));
			}
		}
	}

	std::sort(p_ids.begin(), p_ids.end());
	auto last = std::unique(p_ids.begin(), p_ids.end());
	p_ids.erase(last, p_ids.end());

	for (auto platform = p_ids.cbegin(); platform != p_ids.cend(); platform++)
	{
		for (const auto& searchName : searchNames)
		{
			std::string path = ssConfig.getGameSearchUrl(searchName);
			path += "&systemeid=";
			path += HttpReq::urlEncode(std::to_string(*platform));

			requests.push(std::unique_ptr<ScraperRequest>(
				new ScreenScraperRequest(requests, results, path)));
		}
	}
}

void ScreenScraperRequest::process(const std::unique_ptr<HttpReq>& req, std::vector<ScraperSearchResult>& results)
{
	assert(req->status() == HttpReq::REQ_SUCCESS);

	pugi::xml_document doc;
	pugi::xml_parse_result parseResult = doc.load_string(req->getContent().c_str());

	if (!parseResult)
	{
		std::stringstream ss;
		ss << "ScreenScraperRequest - Error parsing XML." << std::endl << parseResult.description() << "";

		std::string err = ss.str();
		setError(err);
		LOG(LogError) << err;

		return;
	}

	const pugi::xml_node data = doc.child("Data");
	// jeuRecherche returns Data/jeux/jeu, with the same metadata as jeuInfos.
	const pugi::xml_node games = data.child("jeux");
	if (games)
	{
		for (pugi::xml_node game = games.child("jeu"); game; game = game.next_sibling("jeu"))
			processGame(game, results);
	}
	else
		processGame(data.child("jeu"), results);

}


void ScreenScraperRequest::processGame(const pugi::xml_node& game, std::vector<ScraperSearchResult>& out_results)
{

	if (game)
	{
		ScraperSearchResult result;
		result.sourcePlatform = game.child("systeme").child("nom").text().get();
		if (result.sourcePlatform.empty())
			result.sourcePlatform = game.child("systeme").text().get();
		// 🔹 Idioma dinámico según el ajuste "Language" (que ya viene del .ini)
		std::string language = Settings::getInstance()->getString("Language");
		if (language.empty())
			language = "en";
		language = Utils::String::toLower(language);

		// usamos el idioma como región base; ScreenScraper también usa "wor", "us", etc.
		std::string region = Settings::getInstance()->getString("ScraperRegion");
		if (region.empty()) region = language;

		// Name fallback: región, luego WOR(LD), US, EU, JP, SS.
		result.setMetadata("name", find_child_by_attribute_list(
			game.child("noms"),
			"nom",
			"region",
			{ region, "wor", "us" , "eu", "jp", "ss" }
		).text().get());

		// Description fallback language: idioma actual, EN, WOR(LD)
		std::string description = find_child_by_attribute_list(
			game.child("synopsis"),
			"synopsis",
			"langue",
			{ language, "en", "wor" }
		).text().get();

		if (!description.empty()) {
			result.setMetadata("desc", Utils::String::replace(description, "&nbsp;", " "));
		}

		// Genre fallback language: idioma actual, luego EN.
		result.setMetadata("genre", find_child_by_attribute_list(
			game.child("genres"),
			"genre",
			"langue",
			{ language, "en" }
		).text().get());
		LOG(LogDebug) << "Genre: " << result.mdl.get("genre");

		// Date fallback: región, WOR(LD), US, SS, JP, EU
		std::string _date = find_child_by_attribute_list(
			game.child("dates"),
			"date",
			"region",
			{ region, "wor", "us", "ss", "jp", "eu" }
		).text().get();
		LOG(LogDebug) << "Release Date (unparsed): " << _date;

		// Date can be YYYY-MM-DD or just YYYY.
		// Do not feed malformed ScreenScraper values to the permissive
		// ES date parser, otherwise they can become absurd years.
		bool validDate = false;

		if (std::regex_match(_date, std::regex("^[0-9]{4}-[0-9]{2}-[0-9]{2}$")))
		{
			const int year  = std::atoi(_date.substr(0, 4).c_str());
			const int month = std::atoi(_date.substr(5, 2).c_str());
			const int day   = std::atoi(_date.substr(8, 2).c_str());

			if (year >= 1900 && year <= 2099 &&
				month >= 1 && month <= 12 &&
				day >= 1 && day <= 31)
			{
				result.setMetadata("releasedate",
					Utils::Time::DateTime(Utils::Time::stringToTime(_date, "%Y-%m-%d")));
				validDate = true;
			}
		}
		else if (std::regex_match(_date, std::regex("^[0-9]{4}$")))
		{
			const int year = std::atoi(_date.c_str());

			if (year >= 1900 && year <= 2099)
			{
				result.setMetadata("releasedate",
					Utils::Time::DateTime(Utils::Time::stringToTime(_date, "%Y")));
				validDate = true;
			}
		}

		if (!validDate && !_date.empty())
			LOG(LogWarning) << "ScreenScraper: ignoring malformed release date: " << _date;

		LOG(LogDebug) << "Release Date (parsed): " << result.mdl.get("releasedate");

		/// Developer for the game( Xpath: Data/jeu[0]/developpeur )
		std::string developer = game.child("developpeur").text().get();
		if (!developer.empty())
			result.setMetadata("developer", Utils::String::replace(developer, "&nbsp;", " "));

		// Publisher for the game ( Xpath: Data/jeu[0]/editeur )
		std::string publisher = game.child("editeur").text().get();
		if (!publisher.empty())
			result.setMetadata("publisher", Utils::String::replace(publisher, "&nbsp;", " "));

		// Players
		result.setMetadata("players", game.child("joueurs").text().get());

		// TODO: Validate rating
		if (Settings::getInstance()->getBool("ScrapeRatings") && game.child("note"))
		{
			float ratingVal = (game.child("note").text().as_int() / 20.0f);
			std::stringstream ss;
			ss << ratingVal;
			result.setMetadata("rating", ss.str());
		}

		// Media super-node
		pugi::xml_node media_list = game.child("medias");

		if (media_list)
		{
			pugi::xml_node art = pugi::xml_node(NULL);

			auto findMedia = [&](const std::string& type) -> pugi::xml_node
			{
				pugi::xpath_node_set mediaResults = media_list.select_nodes(
					(static_cast<std::string>("media[@type='") + type + "']").c_str()
				);

				if (!mediaResults.size())
					return pugi::xml_node(NULL);

				// First try the preferred regions.
				for (const auto& wantedRegion :
					 std::vector<std::string>{ region, "wor", "us", "cus", "jp", "eu" })
				{
					for (auto node : mediaResults)
					{
						if (node.node().attribute("region").value() == wantedRegion)
							return node.node();
					}
				}

				// If media exists in another region, use it rather than
				// leaving the result without artwork.
				return mediaResults.first().node();
			};

			// Keep the configured artwork as first choice.
			const std::string imageSource = Settings::getInstance()->getString("ScraperImageSource");
			art = findMedia(imageSource);

			// J2ME and some less complete systems often have screenshots
			// but no box-2D artwork.
			if (!art && imageSource != "ss")
				art = findMedia("ss");

			if (!art && imageSource != "sstitle")
				art = findMedia("sstitle");

			if (art)
			{
				result.imageUrl = Utils::String::replace(art.text().get(), " ", "%20");

				std::string media_type = art.attribute("format").value();
				if (!media_type.empty())
					result.imageType = "." + media_type;

				result.thumbnailUrl = result.imageUrl + "&maxheight=250";
			}
			else
			{
				LOG(LogDebug) << "ScreenScraper: no usable image media found";
			}
			auto addMedia = [&](const std::string& field, const std::string& type)
			{
				if (type.empty() || type == "none") return;
				auto node = findMedia(type);
				if (!node || std::string(node.text().get()).empty()) return;
				std::string format = node.attribute("format").value();
				result.mediaUrls[field] = {Utils::String::replace(node.text().get(), " ", "%20"),
					format.empty() ? (field == "video" ? ".mp4" : ".png") : "." + format};
			};
			addMedia("boxart", Settings::getInstance()->getString("ScraperBoxSource"));
			addMedia("marquee", Settings::getInstance()->getString("ScraperLogoSource"));
			if (Settings::getInstance()->getBool("ScrapeVideos")) addMedia("video", "video");
		}

		out_results.push_back(result);
	} // game
}

// Currently not used in this module
void ScreenScraperRequest::processList(const pugi::xml_document& xmldoc, std::vector<ScraperSearchResult>& results)
{
	assert(mRequestQueue != nullptr);

	LOG(LogDebug) << "Processing a list of results";

	pugi::xml_node data = xmldoc.child("Data");
	pugi::xml_node game = data.child("jeu");

	if (!game)
		LOG(LogDebug) << "Found nothing";

	ScreenScraperRequest::ScreenScraperConfig ssConfig;

	// limit the number of results per platform, not in total.
	for (int i = 0; game && i < MAX_SCRAPER_RESULTS; i++)
	{
		std::string id = game.child("id").text().get();
		std::string name = game.child("nom").text().get();
		std::string platformId = game.child("systemeid").text().get();
		std::string path = ssConfig.getGameSearchUrl(name) + "&systemeid=" + platformId + "&gameid=" + id;

		mRequestQueue->push(std::unique_ptr<ScraperRequest>(new ScreenScraperRequest(results, path)));

		game = game.next_sibling("jeu");
	}


}

std::string ScreenScraperRequest::ScreenScraperConfig::getGameSearchUrl(const std::string gameName) const
{
	return API_URL_BASE
		+ "/jeuInfos.php?devid=" + Utils::String::scramble(API_DEV_U, API_DEV_KEY)
		+ "&devpassword=" + Utils::String::scramble(API_DEV_P, API_DEV_KEY)
		+ "&softname=" + HttpReq::urlEncode(API_SOFT_NAME)
		+ "&output=xml"
		+ "&romnom=" + HttpReq::urlEncode(gameName);

}


std::string ScreenScraperRequest::ScreenScraperConfig::getTitleSearchUrl(const std::string& title) const
{
	return API_URL_BASE
		+ "/jeuRecherche.php?devid=" + Utils::String::scramble(API_DEV_U, API_DEV_KEY)
		+ "&devpassword=" + Utils::String::scramble(API_DEV_P, API_DEV_KEY)
		+ "&softname=" + HttpReq::urlEncode(API_SOFT_NAME)
		+ "&output=xml"
		+ "&recherche=" + HttpReq::urlEncode(title);

}
