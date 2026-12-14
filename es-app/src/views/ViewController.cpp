#include "views/ViewController.h"
#include "LocaleES.h"
#include "animations/Animation.h"
#include "animations/LambdaAnimation.h"
#include "animations/LaunchAnimation.h"
#include "animations/MoveCameraAnimation.h"
#include "guis/GuiMenu.h"
#include "guis/GuiTextEditKeyboardPopup.h"
#include "guis/GuiMsgBox.h"
#include "components/MenuComponent.h"
#include "GlobalGameSearch.h"
#include <algorithm>
#include <memory>
#include <vector>
#include <map>
#include "NavigationSounds.h"
#include "views/gamelist/DetailedGameListView.h"
#include "views/gamelist/IGameListView.h"
#include "views/gamelist/GridGameListView.h"
#include "views/gamelist/VideoGameListView.h"
#include "views/SystemView.h"
#include "views/UIModeController.h"
#include "FileFilterIndex.h"
#include "Log.h"
#include "Scripting.h"
#include "Settings.h"
#include "SystemData.h"
#include "Window.h"
#include "Sound.h"

// ✅ Popup concreto (implementa Window::InfoPopup)
#include "guis/GuiInfoPopup.h"

// 🔊 NUEVO: música de fondo ES-X
#include "audio/BackgroundMusicManager.h"

ViewController* ViewController::sInstance = NULL;

ViewController* ViewController::get()
{
	assert(sInstance);
	return sInstance;
}

void ViewController::init(Window* window)
{
	assert(!sInstance);
	sInstance = new ViewController(window);
}

ViewController::ViewController(Window* window)
	: GuiComponent(window), mCurrentView(nullptr), mCamera(Transform4x4f::Identity()), mFadeOpacity(0), mLockInput(false)
{
	mState.viewing = NOTHING;
}

ViewController::~ViewController()
{
	assert(sInstance == this);
	sInstance = NULL;
}

void ViewController::goToStart()
{
	// If specific system is requested, go directly to the game list
	auto requestedSystem = Settings::getInstance()->getString("StartupSystem");
	if("" != requestedSystem && "retropie" != requestedSystem)
	{
		for(auto it = SystemData::sSystemVector.cbegin(); it != SystemData::sSystemVector.cend(); it++){
			if ((*it)->getName() == requestedSystem)
			{
				goToGameList(*it);
				Scripting::fireEvent("system-select", requestedSystem, "requestedsystem");
				FileData* cursor = getGameListView(*it)->getCursor();
				if (cursor != NULL)
				{
					Scripting::fireEvent("game-select", requestedSystem, cursor->getPath(), cursor->getName(), "requestedgame");
				}
				else
				{
					Scripting::fireEvent("game-select", "NULL", "NULL", "NULL", "requestedgame");
				}
				return;
			}
		}

		// Requested system doesn't exist
		Settings::getInstance()->setString("StartupSystem", "");
	}
	goToSystemView(SystemData::sSystemVector.at(0));
	Scripting::fireEvent("system-select", SystemData::sSystemVector.at(0)->getName(), "gotostart");
}

void ViewController::ReloadAndGoToStart()
{
	mWindow->renderLoadingScreen(es_translate("Loading..."));
	ViewController::get()->reloadAll();
	ViewController::get()->goToStart();
}

int ViewController::getSystemId(SystemData* system)
{
	std::vector<SystemData*>& sysVec = SystemData::sSystemVector;
	return (int)(std::find(sysVec.cbegin(), sysVec.cend(), system) - sysVec.cbegin());
}

void ViewController::goToSystemView(SystemData* system)
{
	// Tell any current view it's about to be hidden
	if (mCurrentView)
	{
		mCurrentView->onHide();
	}

	// 🔊 SONIDO DE BACK:
	// Solo reproducir si venimos de una gamelist (volver al carrusel)
	if (mState.viewing == GAME_LIST)
	{
		auto backSound = Sound::getFromTheme(system->getTheme(), "system", "backSound");
		if (backSound)
			backSound->play();
	}

	mState.viewing = SYSTEM_SELECT;
	mState.system = system;

	auto systemList = getSystemListView();
	systemList->setPosition(getSystemId(system) * (float)Renderer::getScreenWidth(), systemList->getPosition().y());

	systemList->goToSystem(system, false);

	// goToSystem() agenda la actualización de systemInfo en el slot 1.
	// Completarla antes de onShow() evita que éste la cancele y deje
	// visible el texto provisional "SYSTEM INFO" al iniciar ES-X.
	systemList->finishAnimation(1);

	mCurrentView = systemList;
	mCurrentView->onShow();
	PowerSaver::setState(true);

	playViewTransition();
}

void ViewController::goToNextGameList()
{
	assert(mState.viewing == GAME_LIST);
	SystemData* system = getState().getSystem();
	assert(system);
	goToGameList(system->getNext());
}

void ViewController::goToPrevGameList()
{
	assert(mState.viewing == GAME_LIST);
	SystemData* system = getState().getSystem();
	assert(system);
	goToGameList(system->getPrev());
}

void ViewController::goToGameList(SystemData* system)
{
	if(mState.viewing == SYSTEM_SELECT)
	{
		// move system list
		auto sysList = getSystemListView();
		float offX = sysList->getPosition().x();
		int sysId = getSystemId(system);
		sysList->setPosition(sysId * (float)Renderer::getScreenWidth(), sysList->getPosition().y());
		offX = sysList->getPosition().x() - offX;
		mCamera.translation().x() -= offX;
	}

	mState.viewing = GAME_LIST;
	mState.system = system;

	if (mCurrentView)
	{
		mCurrentView->onHide();
	}
	mCurrentView = getGameListView(system);
	if (mCurrentView)
	{
		mCurrentView->onShow();
	}
	playViewTransition();
}

void ViewController::playViewTransition()
{
	Vector3f target(Vector3f::Zero());
	if(mCurrentView)
		target = mCurrentView->getPosition();

	// no need to animate, we're not going anywhere (probably goToNextGamelist() or goToPrevGamelist() when there's only 1 system)
	if(target == -mCamera.translation() && !isAnimationPlaying(0))
		return;

	std::string transition_style = Settings::getInstance()->getString("ListTransitionStyle");
	if (transition_style.empty())
		transition_style = Settings::getInstance()->getString("TransitionStyle");
	if (transition_style.empty())
		transition_style = "fade";

	if(transition_style == "fade")
	{
		// fade
		// stop whatever's currently playing, leaving mFadeOpacity wherever it is
		cancelAnimation(0);

		auto fadeFunc = [this](float t) {
			mFadeOpacity = Math::lerp(0, 1, t);
		};

		const static int FADE_DURATION = 240; // fade in/out time
		const static int FADE_WAIT = 320; // time to wait between in/out
		setAnimation(new LambdaAnimation(fadeFunc, FADE_DURATION), 0, [this, fadeFunc, target] {
			this->mCamera.translation() = -target;
			updateHelpPrompts();
			setAnimation(new LambdaAnimation(fadeFunc, FADE_DURATION), FADE_WAIT, nullptr, true);
		});

		// fast-forward animation if we're partway faded
		if(target == -mCamera.translation())
		{
			// not changing screens, so cancel the first half entirely
			advanceAnimation(0, FADE_DURATION);
			advanceAnimation(0, FADE_WAIT);
			advanceAnimation(0, FADE_DURATION - (int)(mFadeOpacity * FADE_DURATION));
		}else{
			advanceAnimation(0, (int)(mFadeOpacity * FADE_DURATION));
		}
	}
	else if (transition_style == "slide")
	{
		// slide or simple slide
		bool inGamelistNav = -mCamera.translation().y() == target.y() // not in/out gamelist nav
			&& -mCamera.translation().x() - target.x(); // left/right movement
		cancelAnimation(0);
		Vector3f tgt = Vector3f(target);
		Vector3f positionOrig;
		if (inGamelistNav) {
			const float screenWidth = (float)Renderer::getScreenWidth();
			if (-mCamera.translation().x() - tgt.x() >= 2 * screenWidth)
			{
				// right rollover
				mLockInput = true;
				tgt.x() = screenWidth * mGameListViews.size();
			}
			else if (-mCamera.translation().x() - tgt.x() <= 2 * -screenWidth)
			{
				// left rollover
				mLockInput = true;
				tgt.x() = -screenWidth;
			}
			// deny any further input on rollover as mCurrentView would be
			// different on subsequent animations, resulting in restoring
			// a unrelated mCurrentView/mCamera with the original position
			if (mLockInput)
			{
				positionOrig = Vector3f(mCurrentView->getPosition());
				mCurrentView->setPosition(tgt.x(), tgt.y());
			}
		}

		setAnimation(new MoveCameraAnimation(mCamera, tgt), 0, [this, positionOrig] {
			if (mLockInput) {
				mCurrentView->setPosition(positionOrig);
				mCamera.translation() = -positionOrig;
			}
			mLockInput = false;
		});
		updateHelpPrompts(); // update help prompts immediately
	}
	else
	{
		// instant
		setAnimation(new LambdaAnimation(
			[this, target](float /*t*/)
		{
			this->mCamera.translation() = -target;
		}, 1));
		updateHelpPrompts();
	}
}

void ViewController::onFileChanged(FileData* file, FileChangeType change)
{
	auto it = mGameListViews.find(file->getSystem());
	if(it != mGameListViews.cend())
		it->second->onFileChanged(file, change);
}

void ViewController::launch(FileData* game, Vector3f center, const std::function<void()>& onReturn)
{
	if(game->getType() != GAME)
	{
		LOG(LogError) << "tried to launch something that isn't a game";
		return;
	}

	// Hide the current view
	if (mCurrentView)
		mCurrentView->onHide();

	Transform4x4f origCamera = mCamera;
	origCamera.translation() = -mCurrentView->getPosition();

	center += mCurrentView->getPosition();
	stopAnimation(1); // make sure the fade in isn't still playing
	mWindow->stopInfoPopup(); // make sure we disable any existing info popup
	mLockInput = true;

	// 🔊 NUEVO: avisar que se lanza un juego (detener música de fondo)
	BackgroundMusicManager::getInstance().onGameLaunched();

	std::string transition_style = Settings::getInstance()->getString("LaunchTransitionStyle");
	if (transition_style.empty())
		transition_style = Settings::getInstance()->getString("TransitionStyle");
	if (transition_style.empty())
		transition_style = "instant";

	if(transition_style == "fade")
	{
		// fade out, launch game, fade back in
		auto fadeFunc = [this](float t) {
			mFadeOpacity = Math::lerp(0.0f, 1.0f, t);
		};
		setAnimation(new LambdaAnimation(fadeFunc, 800), 0, [this, game, fadeFunc, onReturn]
		{
			game->launchGame(mWindow);

			// 🔊 NUEVO: al volver del juego → reanudar música si corresponde
			BackgroundMusicManager::getInstance().onGameEnded();

			setAnimation(new LambdaAnimation(fadeFunc, 800), 0, [this, onReturn] { mLockInput = false; if (onReturn) onReturn(); }, true);
			this->onFileChanged(game, FILE_METADATA_CHANGED);
			if (mCurrentView) {
				if (!onReturn)
					this->getGameListView(game->getSystem())->setCursor(game, true);
				mCurrentView->onShow();
			}
		});
	}
	else if (transition_style == "slide")
	{
		// move camera to zoom in on center + fade out, launch game, come back in
		setAnimation(new LaunchAnimation(mCamera, mFadeOpacity, center, 1500), 0, [this, origCamera, center, game, onReturn]
		{
			game->launchGame(mWindow);

			// 🔊 NUEVO: al volver del juego
			BackgroundMusicManager::getInstance().onGameEnded();

			mCamera = origCamera;
			setAnimation(new LaunchAnimation(mCamera, mFadeOpacity, center, 600), 0, [this, onReturn] { mLockInput = false; if (onReturn) onReturn(); }, true);
			this->onFileChanged(game, FILE_METADATA_CHANGED);
			if (mCurrentView) {
				if (!onReturn)
					this->getGameListView(game->getSystem())->setCursor(game, true);
				mCurrentView->onShow();
			}
		});
	}
	else
	{ // instant
		setAnimation(new LaunchAnimation(mCamera, mFadeOpacity, center, 10), 0, [this, origCamera, center, game, onReturn]
		{
			game->launchGame(mWindow);

			// 🔊 NUEVO: al volver del juego
			BackgroundMusicManager::getInstance().onGameEnded();

			mCamera = origCamera;
			setAnimation(new LaunchAnimation(mCamera, mFadeOpacity, center, 10), 0, [this, onReturn] { mLockInput = false; if (onReturn) onReturn(); }, true);
			this->onFileChanged(game, FILE_METADATA_CHANGED);
			if (mCurrentView) {
				if (!onReturn)
					this->getGameListView(game->getSystem())->setCursor(game, true);
				mCurrentView->onShow();
			}
		});
	}
}

void ViewController::removeGameListView(SystemData* system)
{
	//if we already made one, return that one
	auto exists = mGameListViews.find(system);
	if(exists != mGameListViews.cend())
	{
		exists->second.reset();
		mGameListViews.erase(system);
	}
}

ViewController::GameListViewType ViewController::getGameListViewType()
{
	//decide type
	GameListViewType selectedViewType = AUTOMATIC;

	std::string viewPreference = Settings::getInstance()->getString("GamelistViewStyle");
	if (viewPreference.compare("basic") == 0)
		selectedViewType = BASIC;
	if (viewPreference.compare("detailed") == 0)
		selectedViewType = DETAILED;
	if (viewPreference.compare("grid") == 0)
		selectedViewType = GRID;
	if (viewPreference.compare("video") == 0)
		selectedViewType = VIDEO;

	return selectedViewType;
}

std::shared_ptr<IGameListView> ViewController::getGameListView(SystemData* system)
{
	//if we already made one, return that one
	auto exists = mGameListViews.find(system);
	if(exists != mGameListViews.cend())
		return exists->second;

	system->getIndex()->setUIModeFilters();
	//if we didn't, make it, remember it, and return it
	std::shared_ptr<IGameListView> view;

	bool themeHasVideoView = system->getTheme()->hasView("video");

	//decide type
	GameListViewType selectedViewType = getGameListViewType();

	const auto& theme = system->getTheme();

	const auto supportsView = [&](GameListViewType type)
	{
		switch (type)
		{
			case BASIC: return theme->hasView("basic");
			case DETAILED: return theme->hasView("detailed");
			case GRID: return theme->getElement("grid", "gamegrid", "imagegrid") != nullptr;
			case VIDEO: return themeHasVideoView;
			default: return false;
		}
	};

	const auto& preferred = theme->getDefaultGamelistView();
	GameListViewType themeDefault = AUTOMATIC;
	if (preferred == "basic")
		themeDefault = BASIC;
	else if (preferred == "detailed")
		themeDefault = DETAILED;
	else if (preferred == "grid")
		themeDefault = GRID;
	else if (preferred == "video")
		themeDefault = VIDEO;

	GameListViewType soleView = AUTOMATIC;
	for (const auto type : { BASIC, DETAILED, GRID, VIDEO })
	{
		if (!supportsView(type))
			continue;

		if (soleView != AUTOMATIC)
		{
			soleView = AUTOMATIC;
			break;
		}
		soleView = type;
	}

	if (soleView != AUTOMATIC)
		selectedViewType = soleView;
	else if (supportsView(themeDefault) && !supportsView(selectedViewType))
		selectedViewType = themeDefault;

	if (selectedViewType == AUTOMATIC)
	{
		std::vector<FileData*> files = system->getRootFolder()->getFilesRecursive(GAME | FOLDER);
		for (auto it = files.cbegin(); it != files.cend(); it++)
		{
			if (themeHasVideoView && !(*it)->getVideoPath().empty())
			{
				selectedViewType = VIDEO;
				break;
			}
			else if (!(*it)->getThumbnailPath().empty())
			{
				selectedViewType = DETAILED;
				// Don't break out in case any subsequent files have video
			}
		}
	}

	// Create the view
	switch (selectedViewType)
	{
		case VIDEO:
			view = std::shared_ptr<IGameListView>(new VideoGameListView(mWindow, system->getRootFolder()));
			break;
		case DETAILED:
			view = std::shared_ptr<IGameListView>(new DetailedGameListView(mWindow, system->getRootFolder()));
			break;
		case GRID:
			view = std::shared_ptr<IGameListView>(new GridGameListView(mWindow, system->getRootFolder()));
			break;
		case BASIC:
		default:
			view = std::shared_ptr<IGameListView>(new BasicGameListView(mWindow, system->getRootFolder()));
			break;
	}

	view->setTheme(system->getTheme());

	std::vector<SystemData*>& sysVec = SystemData::sSystemVector;
	int id = (int)(std::find(sysVec.cbegin(), sysVec.cend(), system) - sysVec.cbegin());
	view->setPosition(id * (float)Renderer::getScreenWidth(), (float)Renderer::getScreenHeight() * 2);

	addChild(view.get());

	mGameListViews[system] = view;
	return view;
}

std::shared_ptr<SystemView> ViewController::getSystemListView()
{
	//if we already made one, return that one
	if(mSystemListView)
		return mSystemListView;

	mSystemListView = std::shared_ptr<SystemView>(new SystemView(mWindow));
	addChild(mSystemListView.get());
	mSystemListView->setPosition(0, (float)Renderer::getScreenHeight());

	// Aplicar theme del reloj usando el primer sistema disponible como referencia
	if (!SystemData::sSystemVector.empty() && SystemData::sSystemVector.front() != nullptr)
		mWindow->applyClockTheme(SystemData::sSystemVector.front()->getTheme());

	return mSystemListView;
}


namespace
{
struct GlobalSearchHit
{
    std::string system;
    std::string systemLabel;
    std::string path;
    std::string title;
    std::string sortTitle;
    int score;
    std::string filename;
    bool ambiguous;
};
using GlobalSearchHits = std::vector<GlobalSearchHit>;

bool searchableGame(FileData* game)
{
    if (!game || game->getType() != GAME ||
        game->metadata.get("hidden") == "true")
        return false;
    if (UIModeController::getInstance()->isUIModeKid() &&
        game->metadata.get("kidgame") != "true")
        return false;
    return true;
}

GlobalSearchHits collectGlobalSearch(const std::string& query)
{
    GlobalSearchHits hits;
    for (auto* system : SystemData::sSystemVector)
    {
        if (!system || !system->isGameSystem() || system->isCollection())
            continue;
        // Respect existing filters as well as the explicit hidden/kid guard.
        for (auto* game : system->getRootFolder()->getFilesRecursive(GAME, true))
        {
            if (!searchableGame(game))
                continue;
            const auto title = game->getName();
            const int score = GlobalGameSearch::score(title, game->getFileName(), query);
            if (score >= 0)
                hits.push_back({system->getName(), system->getFullName(),
                    game->getPath(), title, GlobalGameSearch::fold(title), score,
                    game->getFileName(), false});
        }
    }
    std::sort(hits.begin(), hits.end(), [](const GlobalSearchHit& a, const GlobalSearchHit& b) {
        if (a.score != b.score) return a.score < b.score;
        if (a.sortTitle != b.sortTitle) return a.sortTitle < b.sortTitle;
        if (a.system != b.system) return a.system < b.system;
        return a.path < b.path;
    });
    std::map<std::pair<std::string, std::string>, size_t> counts;
    for (const auto& hit : hits)
        ++counts[{hit.system, hit.sortTitle}];
    for (auto& hit : hits)
        hit.ambiguous = counts[{hit.system, hit.sortTitle}] > 1;
    return hits;
}

// Store stable system/path identifiers, not FileData pointers across popup lifetime.
FileData* resolveGlobalSearchHit(const GlobalSearchHit& hit)
{
    for (auto* system : SystemData::sSystemVector)
    {
        if (!system || system->getName() != hit.system ||
            !system->isGameSystem() || system->isCollection())
            continue;
        for (auto* game : system->getRootFolder()->getFilesRecursive(GAME, true))
            if (game->getPath() == hit.path && searchableGame(game))
                return game;
    }
    return nullptr;
}

void openGlobalSearch(Window* window, const std::string& initial, GuiComponent* previous = nullptr);

class GuiGlobalSearchResults : public GuiComponent
{
public:
    GuiGlobalSearchResults(Window* window, std::shared_ptr<const GlobalSearchHits> hits,
                           const std::string& query, size_t page = 0,
                           size_t selected = static_cast<size_t>(-1))
        : GuiComponent(window), mHits(std::move(hits)), mQuery(query), mPage(page),
          mMenu(window, es_translate("SEARCH RESULTS").c_str())
    {
        const auto start = mPage * pageSize();
        const auto end = std::min(start + pageSize(), mHits->size());
        const std::string title = es_translate("SEARCH RESULTS") + " (" +
            std::to_string(mHits->size()) + ") " + std::to_string(mPage + 1) +
            "/" + std::to_string((mHits->size() + pageSize() - 1) / pageSize());
        mMenu.setTitle(title.c_str(), Font::get(FONT_SIZE_MEDIUM));
        if (mPage > 0)
            addPageRow(es_translate("PREVIOUS PAGE"), -1);
        for (size_t i = start; i < end; ++i)
        {
            const auto& hit = (*mHits)[i];
            std::string label = hit.title + " [" + hit.systemLabel + "]";
            if (hit.ambiguous && hit.filename != hit.title)
                label += " - " + hit.filename;
            ComponentListRow row = makeRow(label);
            row.input_handler = [this, i](InputConfig* config, Input input) {
                if (input.value && (config->isMappedTo("a", input) ||
                                    config->isMappedTo("x", input)))
                {
                    mSelected = i;
                    mGoToSystem = config->isMappedTo("x", input);
                    return true;
                }
                return false;
            };
            mMenu.addRow(row, i == selected || (selected == static_cast<size_t>(-1) && i == start));
        }
        if (end < mHits->size())
            addPageRow(es_translate("NEXT PAGE"), 1);
        addChild(&mMenu);
        setSize(mMenu.getSize());
        setPosition((Renderer::getScreenWidth() - mSize.x()) / 2,
                    (Renderer::getScreenHeight() - mSize.y()) / 2);
    }

    bool input(InputConfig* config, Input input) override
    {
        if (input.value && config->isMappedTo("b", input))
        {
            delete this;
            return true;
        }
        if (input.value && config->isMappedTo("y", input))
        {
            openGlobalSearch(mWindow, mQuery, this);
            return true;
        }

        bool handled = false;
        if (config->isMappedLike("leftshoulder", input) ||
            config->isMappedLike("rightshoulder", input))
        {
            if (input.value)
            {
                if (config->isMappedLike("leftshoulder", input) && mPage > 0)
                    mPageDelta = -1;
                else if (config->isMappedLike("rightshoulder", input) &&
                         (mPage + 1) * pageSize() < mHits->size())
                    mPageDelta = 1;
            }
            handled = true;
        }
        else
            handled = GuiComponent::input(config, input);

        // Destroy only after the row handler has returned.
        if (mPageDelta)
        {
            auto hits = mHits;
            auto query = mQuery;
            const size_t page = mPageDelta < 0 ? mPage - 1 : mPage + 1;
            Window* window = mWindow;
            delete this;
            window->pushGui(new GuiGlobalSearchResults(window, hits, query, page));
            return true;
        }
        if (mSelected < mHits->size())
        {
            const size_t selected = mSelected;
            mSelected = static_cast<size_t>(-1);
            const auto hit = (*mHits)[selected];
            Window* window = mWindow;
            auto* game = resolveGlobalSearchHit(hit);
            if (!game)
            {
                window->pushGui(new GuiMsgBox(window, es_translate("NO GAMES FIT THAT CRITERIA.")));
                return true;
            }
            auto hits = mHits;
            auto query = mQuery;
            const auto page = mPage;
            const bool goToSystem = mGoToSystem;
            delete this;
            // ViewController animations only advance when it is the top GUI.
            // Close the main menu too, but restore it after direct launch.
            auto* menu = dynamic_cast<GuiMenu*>(window->peekGui());
            const bool restoreMenu = menu != nullptr;
            if (menu)
                delete menu;
            auto* vc = ViewController::get();
            if (goToSystem)
            {
                vc->goToGameList(game->getSystem());
                vc->getGameListView(game->getSystem())->setCursor(game);
            }
            else
            {
                const auto theme = game->getSystem()->getTheme();
                if (theme)
                {
                    auto sound = NavigationSounds::getFromTheme(theme, "launch");
                    if (sound) sound->play();
                }
                // Use the normal launch path, including Runcommand, hooks,
                // sound and metadata. Restore the popup only after fade-in.
                vc->launch(game, Vector3f(Renderer::getScreenWidth() / 2.0f,
                    Renderer::getScreenHeight() / 2.0f, 0),
                    [window, hits, query, page, selected, restoreMenu] {
                        if (restoreMenu)
                            window->pushGui(new GuiMenu(window));
                        window->pushGui(new GuiGlobalSearchResults(window, hits, query, page, selected));
                    });
            }
            return true;
        }
        return handled;
    }

    std::vector<HelpPrompt> getHelpPrompts() override
    {
        return {
            HelpPrompt("up/down", es_translate("CHOOSE")),
            HelpPrompt("a", es_translate("START")),
            HelpPrompt("x", es_translate("GO TO SYSTEM")),
            HelpPrompt("y", es_translate("SEARCH")),
            HelpPrompt("lr", es_translate("PAGE")),
            HelpPrompt("b", es_translate("BACK"))
        };
    }

private:
    static size_t pageSize() { return 40; }

    ComponentListRow makeRow(const std::string& label)
    {
        ComponentListRow row;
        const unsigned int color = Settings::getInstance()->getBool("MenuDark")
            ? 0xFFFFFFFF : 0x777777FF;
        row.addElement(std::make_shared<TextComponent>(mWindow, label,
            Font::get(FONT_SIZE_MEDIUM), color), true);
        return row;
    }

    void addPageRow(const std::string& label, int delta)
    {
        auto row = makeRow(label);
        row.makeAcceptInputHandler([this, delta] { mPageDelta = delta; });
        mMenu.addRow(row);
    }

    std::shared_ptr<const GlobalSearchHits> mHits;
    std::string mQuery;
    size_t mPage;
    MenuComponent mMenu;
    size_t mSelected = static_cast<size_t>(-1);
    int mPageDelta = 0;
    bool mGoToSystem = false;
};

void openGlobalSearch(Window* window, const std::string& initial, GuiComponent* previous)
{
    window->pushGui(new GuiTextEditKeyboardPopup(window, es_translate("SEARCH GAMES"), initial,
        [window, previous](const std::string& value) {
            const auto query = GlobalGameSearch::fold(value);
            if (query.empty())
                return;
            auto hits = std::make_shared<const GlobalSearchHits>(collectGlobalSearch(query));
            if (hits->empty())
                window->pushGui(new GuiMsgBox(window, es_translate("NO GAMES FIT THAT CRITERIA.")));
            else
            {
                if (previous)
                    delete previous;
                window->pushGui(new GuiGlobalSearchResults(window, hits, query));
            }
        }, false));
}
}

void ViewController::showGlobalGameSearch()
{
    openGlobalSearch(mWindow, "");
}

bool ViewController::input(InputConfig* config, Input input)
{
	if(mLockInput)
		return true;

	// open menu
	if(!(UIModeController::getInstance()->isUIModeKid() && Settings::getInstance()->getBool("DisableKidStartMenu")) && config->isMappedTo("start", input) && input.value != 0)
	{
		// open menu
		mWindow->pushGui(new GuiMenu(mWindow));
		return true;
	}

	if(UIModeController::getInstance()->listen(config, input))  // check if UI mode has changed due to passphrase completion
	{
		return true;
	}

	if(mCurrentView)
		return mCurrentView->input(config, input);

	return false;
}

void ViewController::update(int deltaTime)
{
	if(mCurrentView)
	{
		mCurrentView->update(deltaTime);
	}

	// ==========================
	// 🎵 Popup “Now playing”
	// ==========================
	auto& bgm = BackgroundMusicManager::getInstance();
	if (bgm.songNameChanged())
	{
		mWindow->stopInfoPopup();

		// ✅ GuiInfoPopup implementa Window::InfoPopup en tu fork
		mWindow->setInfoPopup(new GuiInfoPopup(mWindow, "♪♪" + bgm.getCurrentSongDisplayName(), 4000));

		bgm.resetSongNameChangedFlag();
	}

	updateSelf(deltaTime);
}

void ViewController::render(const Transform4x4f& parentTrans)
{
	Transform4x4f trans = mCamera * parentTrans;
	Transform4x4f transInverse;
	transInverse.invert(trans);

	// camera position, position + size
	Vector3f viewStart = transInverse.translation();
	Vector3f viewEnd = transInverse * Vector3f((float)Renderer::getScreenWidth(), (float)Renderer::getScreenHeight(), 0);

	// Keep track of UI mode changes.
	UIModeController::getInstance()->monitorUIMode();

	// draw systemview
	getSystemListView()->render(trans);

	// draw gamelists
	for(auto it = mGameListViews.cbegin(); it != mGameListViews.cend(); it++)
	{
		// clipping
		Vector3f guiStart = it->second->getPosition();
		Vector3f guiEnd = it->second->getPosition() + Vector3f(it->second->getSize().x(), it->second->getSize().y(), 0);

		if(guiEnd.x() >= viewStart.x() && guiEnd.y() >= viewStart.y() &&
			guiStart.x() <= viewEnd.x() && guiStart.y() <= viewEnd.y())
			it->second->render(trans);
	}

	if(mWindow->peekGui() == this)
		mWindow->renderHelpPromptsEarly();

	// fade out
	if(mFadeOpacity)
	{
		unsigned int fadeColor = 0x00000000 | (unsigned char)(mFadeOpacity * 255);
		Renderer::setMatrix(parentTrans);
		Renderer::drawRect(0.0f, 0.0f, Renderer::getScreenWidth(), Renderer::getScreenHeight(), fadeColor, fadeColor);
	}
}

void ViewController::preload()
{
	int i = 1;
	int max = SystemData::sSystemVector.size() + 1;

	bool splash = Settings::getInstance()->getBool("SplashScreen");
	if (splash)
		mWindow->renderLoadingScreen("Preloading UI", (float)i / (float)max);

	for(auto it = SystemData::sSystemVector.cbegin(); it != SystemData::sSystemVector.cend(); it++)
	{
		if (splash)
		{
			i++;
			mWindow->renderLoadingScreen("Preloading UI", (float)i / (float)max);
		}

		(*it)->getIndex()->resetFilters();
		getGameListView(*it);
	}
}

void ViewController::reloadGameListView(IGameListView* view, bool reloadTheme)
{
	for(auto it = mGameListViews.cbegin(); it != mGameListViews.cend(); it++)
	{
		if(it->second.get() == view)
		{
			bool isCurrent = (mCurrentView == it->second);
			SystemData* system = it->first;
			FileData* cursor = view->getCursor();
			int viewportTop = view->getViewportTop();
			mGameListViews.erase(it);

			if(reloadTheme)
				system->loadTheme();
			system->getIndex()->setUIModeFilters();
			std::shared_ptr<IGameListView> newView = getGameListView(system);

			// to counter having come from a placeholder
			if (!cursor->isPlaceHolder()) {
				newView->setCursor(cursor);
				newView->setViewportTop(viewportTop);
			}
			if(isCurrent)
				mCurrentView = newView;

			break;
		}
	}
	// Redisplay the current view
	if (mCurrentView)
		mCurrentView->onShow();
}

void ViewController::reloadAll(bool themeChanged)
{
	// clear all gamelistviews
	std::map<SystemData*, FileData*> cursorMap;
	std::map<SystemData*, int> viewportTopMap;
	for(auto it = mGameListViews.cbegin(); it != mGameListViews.cend(); it++)
	{
		cursorMap[it->first] = it->second->getCursor();
		viewportTopMap[it->first] = it->second->getViewportTop();
	}
	mGameListViews.clear();

	// load themes, create gamelistviews and reset filters
	for(auto it = cursorMap.cbegin(); it != cursorMap.cend(); it++)
	{
		it->first->loadTheme();
		it->first->getIndex()->resetFilters();
		getGameListView(it->first)->setCursor(it->second);
	}

	if(!themeChanged || !Settings::getInstance()->getBool("UseFullscreenPaging"))
	{
		// restore index of first list item on display
		for(auto it = viewportTopMap.cbegin(); it != viewportTopMap.cend(); it++)
		{
			getGameListView(it->first)->setViewportTop(it->second);
		}
	}

	// Rebuild SystemListView
	mSystemListView.reset();
	getSystemListView();

	// update mCurrentView since the pointers changed
	if(mState.viewing == GAME_LIST)
	{
		mCurrentView = getGameListView(mState.getSystem());
	}else if(mState.viewing == SYSTEM_SELECT)
	{
		SystemData* system = mState.getSystem();
		goToSystemView(SystemData::sSystemVector.front());
		mSystemListView->goToSystem(system, false);
		mCurrentView = mSystemListView;
	}else{
		goToSystemView(SystemData::sSystemVector.front());
	}

	// Aplicar theme del reloj según sistema actual
	if (mState.getSystem() != nullptr)
		mWindow->applyClockTheme(mState.getSystem()->getTheme());
	else if (!SystemData::sSystemVector.empty() && SystemData::sSystemVector.front() != nullptr)
		mWindow->applyClockTheme(SystemData::sSystemVector.front()->getTheme());

	updateHelpPrompts();
}

std::vector<HelpPrompt> ViewController::getHelpPrompts()
{
	std::vector<HelpPrompt> prompts;
	if(!mCurrentView)
		return prompts;

	prompts = mCurrentView->getHelpPrompts();
	if(!(UIModeController::getInstance()->isUIModeKid() && Settings::getInstance()->getBool("DisableKidStartMenu")))
		prompts.push_back(HelpPrompt("start", "menu"));

	return prompts;
}

HelpStyle ViewController::getHelpStyle()
{
	if(!mCurrentView)
		return GuiComponent::getHelpStyle();

	return mCurrentView->getHelpStyle();
}
