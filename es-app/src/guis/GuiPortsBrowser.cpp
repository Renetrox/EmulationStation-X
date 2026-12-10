// es-app/src/guis/GuiPortsBrowser.cpp
#include "guis/GuiPortsBrowser.h"
#include "guis/CompactBrowserStyle.h"
#include "TaskGlyphs.h"
#include "ESXDecorationCatalog.h"
#include "components/ImageComponent.h"

#include "Log.h"
#include "Window.h"
#include "resources/Font.h"
#include "utils/FileSystemUtil.h"
#include "renderers/Renderer.h"
#include "components/BusyComponent.h"
#include "guis/GuiInfoPopup.h"
#include "guis/GuiMsgBox.h"
#include "LocaleES.h"
#include "Settings.h"

#include <algorithm>
#include <cstdlib>
#include <fstream>
#include <sstream>
#include <unistd.h>
#include <cctype>
#include <signal.h>
#include <fcntl.h>
#include <cstring>
#include <chrono>
#include <cstdio>
#include <cerrno>
#include <poll.h>
#include <sys/wait.h>

static inline std::string trPorts(const std::string& key)
{
    return LocaleES::getInstance().translate(key);
}

static inline std::string trimPorts(const std::string& s)
{
    size_t b = s.find_first_not_of(" \t\r\n");
    if (b == std::string::npos)
        return "";

    size_t e = s.find_last_not_of(" \t\r\n");
    return s.substr(b, (e - b) + 1);
}

static inline std::string ellipsizePorts(const std::string& s, size_t maxLen)
{
    if (s.size() <= maxLen)
        return s;

    if (maxLen <= 3)
        return s.substr(0, maxLen);

    return s.substr(0, maxLen - 3) + "...";
}

static inline std::string portNameForStatus(const std::string& id,
                                            const std::string& description)
{
    // Module descriptions originate in RetroPie-Setup and are not translated.
    // Preserve proper capitalization (e.g. GZDoom vs gzdoom) when the first
    // word of the description matches the canonical module ID.
    if (!id.empty() && description.size() >= id.size())
    {
        const bool matches = std::equal(id.begin(), id.end(),
            description.begin(), [](unsigned char lhs, unsigned char rhs)
            {
                return std::tolower(lhs) == std::tolower(rhs);
            });
        const bool boundary = description.size() == id.size() ||
            !std::isalnum(static_cast<unsigned char>(description[id.size()]));
        if (matches && boundary)
            return description.substr(0, id.size());
    }
    return id;
}

static inline std::string quotePorts(const std::string& s)
{
    std::string out = "'";
    for (char c : s)
    {
        if (c == '\'')
            out += "'\\''";
        else
            out += c;
    }
    out += "'";
    return out;
}

static bool parseShellAssignment(const std::string& rawLine,
                                 const std::string& key,
                                 std::string& value)
{
    std::string line = trimPorts(rawLine);
    const std::string prefix = key + "=";

    if (line.compare(0, prefix.size(), prefix) != 0)
        return false;

    value = trimPorts(line.substr(prefix.size()));

    if (value.size() >= 2)
    {
        const char first = value.front();
        const char last = value.back();

        if ((first == '"' && last == '"') ||
            (first == '\'' && last == '\''))
        {
            value = value.substr(1, value.size() - 2);
        }
    }

    return true;
}

GuiPortsBrowser::GuiPortsBrowser(Window* window)
    : GuiComponent(window)
    , mFrame(window)
    , mList(window)
    , mTabs(window, trPorts("FREE GAMES"), trPorts("PORTS"), trPorts("DECORATION SET"))
    , mHeader(window, trPorts("X-TRAS"), Font::get(FONT_SIZE_MEDIUM), 0xF3F3F3FF, ALIGN_CENTER)
    , mSubHeader(window, trPorts("PORTS, FREE GAMES AND DECORATIONS"),
                 CompactBrowserStyle::titleFont(), 0xAAB0B8FF, ALIGN_CENTER)
    , mFooter(window, "", CompactBrowserStyle::detailFont(), 0xB3B6BAFF, ALIGN_CENTER)
    , mLastSelectedIndex(0)
    , mActiveTab(0)
    , mHasGames(false)
    , mHasPorts(false)
    , mInnerX(0.0f)
    , mInnerY(0.0f)
    , mInnerW(0.0f)
    , mInnerH(0.0f)
    , mBusy(nullptr)
    , mBusyVisible(false)
    , mJobRunning(false)
    , mJobDone(false)
    , mJobOk(false)
    , mJobRefreshPorts(false)
    , mJobDoneMsg("")
{
    mProgressPollMs = 0;
    mJobLogStart = 0;
    mJobInitialLabel.clear();
    mJobStageLabel.clear();
    mJobPortId.clear();

    const std::string home = Utils::FileSystem::getHomePath();
    mLogPath = home + "/.emulationstation/esx/ports-browser.log";
    mLoadedLanguage = Settings::getInstance()->getString("Language");
    if (mLoadedLanguage.empty())
        mLoadedLanguage = "en";

    const float sw = (float)Renderer::getScreenWidth();
    const float sh = (float)Renderer::getScreenHeight();

    const float frameW = sw * 0.76f;
    const float frameH = sh * 0.82f;
    const float frameX = (sw - frameW) * 0.5f;
    const float frameY = (sh - frameH) * 0.5f;

    mFrame.setImagePath(":/frame_dark.png");
    mFrame.setPosition(Vector3f(frameX, frameY, 0.0f));
    mFrame.setSize(Vector2f(frameW, frameH));
    mFrame.setCornerSize(Vector2f(16.0f, 16.0f));
    mFrame.setOpacity(0.96f);

    const float padX = sw * 0.018f;
    const float padY = sh * 0.018f;

    mInnerX = frameX + padX;
    mInnerY = frameY + padY;
    mInnerW = frameW - (padX * 2.0f);
    mInnerH = frameH - (padY * 2.0f);

    // More separation between title/subtitle, closer to Batocera's dialog.
    mHeader.setPosition(mInnerX, mInnerY + 2.0f);
    mHeader.setSize(mInnerW, 38.0f);

    mSubHeader.setPosition(mInnerX, mInnerY + 40.0f);
    mSubHeader.setSize(mInnerW, 24.0f);

    // Give the list breathing room and keep the last row clear of the footer.
    // A compact horizontal category strip, like Tarave X-TRAS.
    mTabs.setPosition(mInnerX, mInnerY + 71.0f);
    mTabs.setSize(mInnerW, 34.0f);

    const float topPad = 113.0f;
    // X-TRAS actions are already shown by the shared Help bar.
    const float bottomPad = 26.0f;

    mList.setPosition(mInnerX, mInnerY + topPad);
    mList.setSize(mInnerW, mInnerH - topPad - bottomPad);

    mFooter.setPosition(mInnerX, mInnerY + mInnerH - 31.0f);
    mFooter.setSize(mInnerW, 24.0f);

    mBusy.reset(new BusyComponent(mWindow));
    mBusy->setPosition(Vector3f(0.0f, 0.0f, 0.0f));
    mBusy->setSize(Vector2f(sw, sh));
    addChild(mBusy.get());
    setBusyVisible(false);

    loadPorts();
    rebuildList();

    mList.onFocusGained();
    updateFooter();
    updateHelpPrompts();
}

GuiPortsBrowser::~GuiPortsBrowser()
{
    mCompatibilityCancel = true;
    if (mCompatibilityThread.joinable())
        mCompatibilityThread.join();
    if (mJobThread.joinable())
        mJobThread.join();
}

void GuiPortsBrowser::moveToBackground()
{
    if (mInBackground || !mJobRunning || !mJobCanBackground)
        return;
    if (!mWindow->parkPortsBrowserGui(this))
        return;

    mInBackground = true;
    setBusyVisible(false);
    publishBackgroundStatus();
}

void GuiPortsBrowser::resumeForeground()
{
    if (!mInBackground)
        return;
    mInBackground = false;
    mWindow->clearBackgroundTask("xtras-browser");
    setBusyVisible(mJobRunning);
    refreshLanguage();
    updateFooter();
    updateHelpPrompts();
}

void GuiPortsBrowser::publishBackgroundStatus()
{
    if (!mInBackground)
        return;

    Window::BackgroundTaskStatus task;
    task.title = mJobInitialLabel.empty() ? trPorts("X-TRAS") : mJobInitialLabel;
    task.detail = mJobTargetName;
    if (!mJobStageLabel.empty())
    {
        // Explicitly identify the scope: this bar represents the *current
        // RetroPie-Setup stage*, not the complete port installation.
        task.footer = trPorts("STAGE") + ": " + mJobStageLabel;
        if (mJobStagePercent >= 0)
        {
            task.current = mJobStagePercent;
            task.total = 100;
            task.showProgressInTitle = false; // No misleading "60/100 ports".
            task.footer += " · " + std::to_string(mJobStagePercent) + "%";
        }
        else if (!mJobPortId.empty())
            task.footer += " · " + ellipsizePorts(mJobPortId, 24);
    }
    else
        task.footer = trPorts("X-TRAS TASK CONTINUES IN BACKGROUND");

    task.iconGlyph = mJobGlyph.empty() ? TaskGlyphs::DOWNLOAD : mJobGlyph;
    // Unknown stage progress remains the existing animated activity bar.
    mWindow->setBackgroundTask("xtras-browser", task);
}

void GuiPortsBrowser::setBusyVisible(bool visible)
{
    mBusyVisible = visible;
    if (mBusy)
        mBusy->setVisible(visible);
}

void GuiPortsBrowser::showPopup(const std::string& msg, int durationMs)
{
    mWindow->setInfoPopup(new GuiInfoPopup(mWindow, msg, durationMs));
}

bool GuiPortsBrowser::findRetroPieSetup()
{
    const std::string home = Utils::FileSystem::getHomePath();

    std::vector<std::string> candidates;

    const char* env = std::getenv("RETROPIE_SETUP_DIR");
    if (env && *env)
        candidates.push_back(env);

    candidates.push_back(home + "/RetroPie-Setup");
    candidates.push_back(home + "/retropie-setup");
    candidates.push_back("/opt/retropie-setup");

    for (const std::string& dir : candidates)
    {
        const std::string packages = dir + "/retropie_packages.sh";
        const std::string ports = dir + "/scriptmodules/ports";

        if (Utils::FileSystem::isRegularFile(packages) &&
            Utils::FileSystem::isDirectory(ports))
        {
            mRetroPieSetupDir = dir;
            mPackagesScript = packages;
            mPortsModulesDir = ports;
            return true;
        }
    }

    return false;
}

bool GuiPortsBrowser::readModuleMetadata(const std::string& path,
                                         PortEntry& entry) const
{
    std::ifstream file(path);
    if (!file.is_open())
        return false;

    std::string line;

    while (std::getline(file, line))
    {
        std::string value;

        if (parseShellAssignment(line, "rp_module_id", value))
            entry.id = value;
        else if (parseShellAssignment(line, "rp_module_desc", value))
            entry.description = value;
        else if (parseShellAssignment(line, "rp_module_section", value))
            entry.section = value;
        else if (parseShellAssignment(line, "rp_module_flags", value))
            entry.flags = value;
    }

    return !entry.id.empty();
}

int GuiPortsBrowser::sectionRank(const std::string& section) const
{
    // X-TRAS: Free Games always come first.
    if (section == "games:nes")          return 0;
    if (section == "games:snes")         return 1;
    if (section == "games:gb")           return 2;
    if (section == "games:gbc")          return 3;
    if (section == "games:gba")          return 4;
    if (section == "games:mastersystem") return 5;
    if (section == "games:gamegear")     return 6;
    if (section == "games:megadrive")    return 7;
    if (section == "games:pcengine")     return 8;
    if (section == "games:dreamcast")    return 9;

    // Any future X-TRAS game system still stays above RetroPie ports.
    if (section.compare(0, 6, "games:") == 0)
        return 10;

    // RetroPie ports afterwards.
    if (section == "main") return 20;
    if (section == "opt")  return 21;
    if (section == "exp")  return 22;

    return 23;
}

std::string GuiPortsBrowser::sectionName(const std::string& section) const
{
    if (section == "main") return trPorts("MAIN");
    if (section == "opt") return trPorts("OPTIONAL");
    if (section == "exp") return trPorts("EXPERIMENTAL");

    if (section == "games:nes")       return trPorts("FREE GAMES") + " · NES";
    if (section == "games:snes")      return trPorts("FREE GAMES") + " · SNES";
    if (section == "games:gb")        return trPorts("FREE GAMES") + " · " + trPorts("GAME BOY");
    if (section == "games:gbc")       return trPorts("FREE GAMES") + " · " + trPorts("GAME BOY COLOR");
    if (section == "games:gba")          return trPorts("FREE GAMES") + " · " + trPorts("GAME BOY ADVANCE");
    if (section == "games:mastersystem") return trPorts("FREE GAMES") + " · " + trPorts("MASTER SYSTEM");
    if (section == "games:gamegear")     return trPorts("FREE GAMES") + " · " + trPorts("GAME GEAR");
    if (section == "games:megadrive")    return trPorts("FREE GAMES") + " · " + trPorts("MEGA DRIVE");
    if (section == "games:pcengine")     return trPorts("FREE GAMES") + " · " + trPorts("PC ENGINE");
    if (section == "games:dreamcast") return trPorts("FREE GAMES") + " · " + trPorts("DREAMCAST");

    if (section.empty()) return trPorts("OTHER");

    std::string name = section;
    std::transform(name.begin(), name.end(), name.begin(),
        [](unsigned char c) { return (char)std::toupper(c); });
    return name;
}

bool GuiPortsBrowser::loadPorts()
{
    mCompatibilityCancel = true;
    if (mCompatibilityThread.joinable())
        mCompatibilityThread.join();
    mCompatibilityDone = false;
    mCompatibilityCancel = false;
    mCompatibilityResults.clear();
    mPorts.clear();

    if (!findRetroPieSetup())
        return false;

    // RetroPie-Setup registra módulos tanto desde:
    //   scriptmodules/ports
    // como desde repositorios externos:
    //   ext/*/scriptmodules/ports
    //
    // De este modo también aparecen RetroPie-Extra y cualquier otro
    // repositorio compatible con el mecanismo ext/ de RetroPie-Setup.
    std::vector<std::string> portDirs;
    portDirs.push_back(mPortsModulesDir);

    const std::string extDir = mRetroPieSetupDir + "/ext";
    if (Utils::FileSystem::isDirectory(extDir))
    {
        Utils::FileSystem::stringList vendors =
            Utils::FileSystem::getDirContent(extDir);

        for (const std::string& vendorPath : vendors)
        {
            if (!Utils::FileSystem::isDirectory(vendorPath))
                continue;

            const std::string externalPorts =
                vendorPath + "/scriptmodules/ports";

            if (Utils::FileSystem::isDirectory(externalPorts))
                portDirs.push_back(externalPorts);
        }
    }

    // Match RetroPie-Setup: built-in modules win, then sorted vendors/files.
    std::sort(portDirs.begin() + 1, portDirs.end());
    for (const std::string& portDir : portDirs)
    {
        Utils::FileSystem::stringList files =
            Utils::FileSystem::getDirContent(portDir);

        files.sort();
        for (const std::string& path : files)
        {
            if (!Utils::FileSystem::isRegularFile(path))
                continue;

            if (Utils::FileSystem::getExtension(path) != ".sh")
                continue;

            PortEntry entry;
            if (!readModuleMetadata(path, entry))
                continue;

            entry.installed =
                Utils::FileSystem::isDirectory("/opt/retropie/ports/" + entry.id);

            auto existing = std::find_if(
                mPorts.begin(), mPorts.end(),
                [&entry](const PortEntry& p)
                {
                    return p.id == entry.id;
                });

            if (existing == mPorts.end())
                mPorts.push_back(entry);
        }
    }

    // X-TRAS: append the lightweight free-games catalog.
    loadFreeGames();
    for (const auto& item : ESXDecorationCatalog::catalog()) {
        PortEntry entry;
        entry.id = item.first;
        entry.description = item.first;
        std::replace(entry.description.begin(), entry.description.end(), '_', ' ');
        bool upper = true;
        for (char& c : entry.description) { if (upper) c=static_cast<char>(std::toupper(static_cast<unsigned char>(c))); upper=c==' '; }
        entry.isDecoration = true;
        entry.section = "decorations";
        entry.installed = RetroPieDecorations::compatible(entry.id, "");
        entry.available = 1;
        mPorts.push_back(entry);
    }

    std::sort(mPorts.begin(), mPorts.end(),
        [this](const PortEntry& a, const PortEntry& b)
        {
            const int sa = sectionRank(a.section);
            const int sb = sectionRank(b.section);

            if (sa != sb)
                return sa < sb;

            const std::string aa =
                a.description.empty() ? a.id : a.description;
            const std::string bb =
                b.description.empty() ? b.id : b.description;

            return aa < bb;
        });

    if (mPorts.empty())
        mLastSelectedIndex = 0;
    else if (mLastSelectedIndex >= (int)mPorts.size())
        mLastSelectedIndex = (int)mPorts.size() - 1;

    startCompatibilityCheck();
    return !mPorts.empty();
}

// Run only platform discovery and module registration, never setup_env (which
// installs dependencies and imports keys). Reuse the installed rules, including
// ordered flags and version comparisons. No sudo and no per-row subprocesses.
void GuiPortsBrowser::startCompatibilityCheck()
{
    const std::string setupDir = mRetroPieSetupDir;
    mCompatibilityThread = std::thread([this, setupDir]()
    {
        const std::string script = R"ESX(
scriptdir=$1
rootdir=/opt/retropie
__user=$(id -un)
__group=$(id -gn)
home=$HOME
configdir=$rootdir/configs
source "$scriptdir/scriptmodules/system.sh" || exit 1
source "$scriptdir/scriptmodules/helpers.sh" || exit 1
source "$scriptdir/scriptmodules/inifuncs.sh" || exit 1
source "$scriptdir/scriptmodules/packages.sh" || exit 1
# OS discovery asks for lsb-release. A query must never install it.
getDepends() { command -v lsb_release >/dev/null || exit 1; }
# Legacy Pi discovery removes obsolete pkgconfig files; suppress that cleanup.
rm() { return 0; }
test_chroot >/dev/null 2>&1
get_platform >/dev/null 2>&1
get_os_version >/dev/null 2>&1
conf_memory_vars
conf_build_vars >/dev/null 2>&1
rp_registerAllModules >/dev/null 2>&1
for id in "${__mod_id[@]}"; do
    [[ "${__mod_info[$id/type]}" == ports ]] || continue
    printf 'ESX_PORT\t%s\t%s\n' "$id" "${__mod_info[$id/enabled]}"
done
printf 'ESX_DONE\n'
)ESX";
        const std::string cmd = "timeout --kill-after=1s 20s bash -c " +
            quotePorts(script) + " esx " + quotePorts(setupDir) + " 2>/dev/null";
        std::vector<std::pair<std::string, int>> results;
        bool complete = false;
        int output[2];
        pid_t child = -1;
        std::string data;
        int status = -1;
        if (::pipe(output) == 0)
        {
            child = ::fork();
            if (child == 0)
            {
                ::setpgid(0, 0);
                ::close(output[0]);
                ::dup2(output[1], STDOUT_FILENO);
                ::close(output[1]);
                ::execl("/bin/sh", "sh", "-c", cmd.c_str(), (char*)nullptr);
                _exit(127);
            }
            ::close(output[1]);
            if (child > 0)
            {
                ::setpgid(child, child);
                pollfd fd = {output[0], POLLIN, 0};
                while (!mCompatibilityCancel)
                {
                    if (::poll(&fd, 1, 100) < 0) break;
                    if (fd.revents & (POLLIN | POLLHUP))
                    {
                        char buffer[4096];
                        const ssize_t count = ::read(output[0], buffer, sizeof(buffer));
                        if (count <= 0) break;
                        data.append(buffer, static_cast<size_t>(count));
                        if (data.size() > 1024 * 1024) break;
                    }
                }
                // Also reap the whole query group on close/refresh or malformed output.
                if (mCompatibilityCancel || data.size() > 1024 * 1024)
                    ::kill(-child, SIGKILL);
                while (::waitpid(child, &status, 0) < 0 && errno == EINTR) {}
            }
            ::close(output[0]);
        }
        std::istringstream lines(data);
        std::string line;
        while (std::getline(lines, line))
        {
            const std::string value = trimPorts(line);
            if (value == "ESX_DONE") complete = true;
            if (value.compare(0, 9, "ESX_PORT\t") != 0) continue;
            const size_t tab = value.find('\t', 9);
            if (tab == std::string::npos) continue;
            const std::string state = value.substr(tab + 1);
            if (state == "0" || state == "1")
                results.emplace_back(value.substr(9, tab - 9), state == "1" ? 1 : 0);
        }
        if (mCompatibilityCancel || status == -1 || !WIFEXITED(status) || WEXITSTATUS(status) != 0)
            complete = false;
        // Publish once; the main thread owns mPorts and every UI component.
        if (complete) mCompatibilityResults = std::move(results);
        mCompatibilityDone = true;
    });
}

void GuiPortsBrowser::finishCompatibilityCheck()
{
    if (!mCompatibilityDone) return;
    if (mCompatibilityThread.joinable()) mCompatibilityThread.join();
    mCompatibilityDone = false;
    for (auto& port : mPorts)
    {
        if (port.isGame || port.isDecoration) continue;
        for (const auto& result : mCompatibilityResults)
            if (port.id == result.first) { port.available = result.second; break; }
    }
    if (!mInBackground) rebuildList();
}

void GuiPortsBrowser::loadFreeGames()
{
    // X-TRAS catalog:
    // ~/.emulationstation/esx/xtras-free-games.ini
    //
    // Only entries with ready=yes and a non-empty direct download URL
    // are exposed to the user. This lets the catalog keep verified
    // redistribution candidates before a stable mirror is available.

    const std::string catalogPath =
        Utils::FileSystem::getHomePath() +
        "/.emulationstation/esx/xtras-free-games.ini";

    std::ifstream file(catalogPath);
    if (!file.is_open())
    {
        LOG(LogWarning) << "GuiPortsBrowser: X-TRAS catalog not found: "
                        << catalogPath;
        return;
    }

    PortEntry current;
    bool inSection = false;
    bool ready = false;

    auto flushGame = [&]()
    {
        if (!inSection)
            return;

        if (ready &&
            !current.id.empty() &&
            !current.system.empty() &&
            !current.filename.empty() &&
            !current.url.empty())
        {
            current.isGame = true;
            current.section = "games:" + current.system;
            current.installed =
                Utils::FileSystem::isRegularFile(gamePath(current));

            mPorts.push_back(current);
        }

        current = PortEntry{};
        inSection = false;
        ready = false;
    };

    std::string line;

    while (std::getline(file, line))
    {
        line = trimPorts(line);

        if (line.empty())
            continue;

        if (line[0] == ';' || line[0] == '#')
            continue;

        if (line.front() == '[' && line.back() == ']')
        {
            flushGame();

            current = PortEntry{};
            current.id = trimPorts(
                line.substr(1, line.size() - 2));

            inSection = true;
            ready = false;
            continue;
        }

        if (!inSection)
            continue;

        const size_t eq = line.find('=');
        if (eq == std::string::npos)
            continue;

        const std::string key =
            trimPorts(line.substr(0, eq));
        const std::string value =
            trimPorts(line.substr(eq + 1));

        if (key == "title")
            current.description = value;
        else if (key == "system")
            current.system = value;
        else if (key == "filename")
            current.filename = value;
        else if (key == "author")
            current.author = value;
        else if (key == "license")
            current.license = value;
        else if (key == "summary")
            current.summary = value;
        else if (key == "download")
            current.url = value;
        else if (key == "ready")
            ready = (value == "yes" ||
                     value == "true" ||
                     value == "1");
    }

    flushGame();
}

bool GuiPortsBrowser::hasCommand(const std::string& cmd) const
{
    if (cmd.empty())
        return false;

    const std::string test =
        "command -v " + cmd + " >/dev/null 2>&1";

    return std::system(test.c_str()) == 0;
}

std::string GuiPortsBrowser::gamePath(const PortEntry& game) const
{
    return Utils::FileSystem::getHomePath() +
        "/RetroPie/roms/" + game.system + "/" + game.filename;
}

bool GuiPortsBrowser::downloadGame(const PortEntry& game)
{
    if (!game.isGame || game.url.empty() ||
        game.system.empty() || game.filename.empty())
        return false;

    const std::string dst = gamePath(game);
    const std::string dstDir = Utils::FileSystem::getParent(dst);
    const std::string tmp = dst + ".part";

    Utils::FileSystem::createDirectory(dstDir);
    Utils::FileSystem::createDirectory(
        Utils::FileSystem::getParent(mLogPath));

    ::unlink(tmp.c_str());

    std::string cmd;

    if (hasCommand("curl"))
    {
        cmd = "curl -L --fail --silent --show-error -o " +
            quotePorts(tmp) + " " + quotePorts(game.url);
    }
    else if (hasCommand("wget"))
    {
        cmd = "wget -q -O " +
            quotePorts(tmp) + " " + quotePorts(game.url);
    }
    else
    {
        LOG(LogError) << "GuiPortsBrowser: curl/wget not found";
        return false;
    }

    cmd += " >> " + quotePorts(mLogPath) + " 2>&1";

    if (runCmd(cmd) != 0 ||
        !Utils::FileSystem::isRegularFile(tmp))
    {
        ::unlink(tmp.c_str());
        return false;
    }

    // Reject an empty response before replacing an existing ROM.
    std::ifstream check(tmp, std::ios::binary | std::ios::ate);
    if (!check.is_open() || check.tellg() <= 0)
    {
        check.close();
        ::unlink(tmp.c_str());
        return false;
    }
    check.close();

    // Atomic-enough final step for a local filesystem:
    // the old ROM is only replaced after a successful download.
    if (::rename(tmp.c_str(), dst.c_str()) != 0)
    {
        ::unlink(tmp.c_str());
        return false;
    }

    return true;
}

bool GuiPortsBrowser::removeGame(const PortEntry& game)
{
    if (!game.isGame)
        return false;

    const std::string dst = gamePath(game);

    if (!Utils::FileSystem::exists(dst))
        return true;

    return ::unlink(dst.c_str()) == 0;
}

void GuiPortsBrowser::selectTab(int tab)
{
    if (tab == mActiveTab || (tab == 0 && !mHasGames) ||
        (tab == 1 && !mHasPorts) || (tab == 2 && !mHasDecorations) || tab < 0 || tab > 2)
        return;

    mActiveTab = tab;
    // Choose the first visible item in the new tab, not an arbitrary
    // index from the complete source catalog.
    mLastSelectedIndex = -1;
    rebuildList();
}

static std::string decorationCache(const std::string& name)
{
    return Utils::FileSystem::getHomePath() + "/.emulationstation/esx/decoration-previews/c230214-" + name + ".png";
}

static std::string decorationPreview(const std::string& name)
{
    const auto folder = RetroPieDecorations::root() + "/" + name;
    for (const auto& stem : {folder + "/default", folder + "/systems/gba"})
        if (RetroPieDecorations::pair(stem)) return stem + ".png";
    const auto cache = decorationCache(name);
    return Utils::FileSystem::isRegularFile(cache) ? cache : "";
}

void GuiPortsBrowser::updateDecorationPreviews()
{
    if (mActiveTab != 2 || mInBackground || mJobRunning) {
        mDecorationPreviewRequest.reset();
        return;
    }
    if (mDecorationPreviewRequest) {
        const auto status = mDecorationPreviewRequest->status();
        if (status == HttpReq::REQ_IN_PROGRESS) return;
        bool ok = false;
        if (status == HttpReq::REQ_SUCCESS) {
            const auto data = mDecorationPreviewRequest->getContent();
            const auto path = decorationCache(mDecorationPreviewId);
            if (data.size() >= 8 && data.size() <= 16*1024*1024 &&
                data.compare(0,8,"\x89PNG\r\n\x1a\n",8) == 0) {
                Utils::FileSystem::createDirectory(Utils::FileSystem::getParent(path));
                std::ofstream out(path+".tmp",std::ios::binary|std::ios::trunc);
                out.write(data.data(),data.size());
                out.close();
                if (out) ok = std::rename((path+".tmp").c_str(),path.c_str()) == 0;
                if (!ok) std::remove((path+".tmp").c_str());
            }
        }
        if (!ok) mDecorationPreviewFailed.insert(mDecorationPreviewId);
        mDecorationPreviewRequest.reset();
        // The next update binds the cached image to its existing row.
    }
    auto selected = std::find(mVisiblePortIndices.begin(),mVisiblePortIndices.end(),mLastSelectedIndex);
    if (selected == mVisiblePortIndices.end()) return;
    const int center = std::distance(mVisiblePortIndices.begin(),selected);
    for (int offset=0;offset<=5;++offset) {
        for (int sign : {1,-1}) {
            const int i=center+sign*offset;
            if (i<0 || i>=static_cast<int>(mVisiblePortIndices.size())) continue;
            const auto& name=mPorts[mVisiblePortIndices[i]].id;
            const auto path = decorationPreview(name);
            if (!path.empty()) {
                auto image = mDecorationImages.find(name);
                if (image != mDecorationImages.end() && !mDecorationImagesLoaded.count(name)) {
                    image->second->setImage(path);
                    if (image->second->getParent()) image->second->getParent()->onSizeChanged();
                    mDecorationImagesLoaded.insert(name);
                    return; // at most one new texture per frame
                }
                continue;
            }
            if (mDecorationPreviewFailed.count(name)) continue;
            mDecorationPreviewId=name;
            const std::string file=(name=="default" || name=="default_glazed") ? "systems/gba.png" : "default.png";
            mDecorationPreviewRequest.reset(new HttpReq("https://raw.githubusercontent.com/kaylh/RetroArch-Bezels/c230214c8d93f2b907c8f2eb808e8cfe60f35df0/"+name+"/"+file));
            return;
        }
    }
}

void GuiPortsBrowser::rebuildList()
{
    mList.clear();
    mDecorationImages.clear();
    mDecorationImagesLoaded.clear();
    mCatalogRows.clear();
    mVisiblePortIndices.clear();

    mHasGames = false;
    mHasPorts = false;
    mHasDecorations = false;
    for (const auto& entry : mPorts)
    {
        if (entry.isDecoration) mHasDecorations = true;
        else if (entry.isGame) mHasGames = true;
        else mHasPorts = true;
    }

    // Do not display an empty tab when only one catalog is available.
    if ((mActiveTab == 0 && !mHasGames) || (mActiveTab == 1 && !mHasPorts) || (mActiveTab == 2 && !mHasDecorations))
        mActiveTab = mHasGames ? 0 : mHasPorts ? 1 : 2;
    mTabs.setAvailable(mHasGames, mHasPorts, mHasDecorations);
    mTabs.setActive(mActiveTab);

    for (int i = 0; i < (int)mPorts.size(); ++i)
    {
        if (mPorts[i].tab() == mActiveTab)
            mVisiblePortIndices.push_back(i);
    }

    if (!mVisiblePortIndices.empty() &&
        std::find(mVisiblePortIndices.begin(), mVisiblePortIndices.end(),
                  mLastSelectedIndex) == mVisiblePortIndices.end())
        mLastSelectedIndex = mVisiblePortIndices.front();

    if (mPorts.empty()) mLastSelectedIndex = 0;

    if (mPorts.empty())
    {
        ComponentListRow row;

        const std::string msg = mRetroPieSetupDir.empty()
            ? trPorts("RETROPIE-SETUP NOT FOUND.")
            : trPorts("NO RETROPIE PORT MODULES FOUND.");

        auto txt = std::make_shared<TextComponent>(
            mWindow, msg,
            CompactBrowserStyle::titleFont(),
            0xEDEDEFFF,
            ALIGN_LEFT);

        row.addElement(txt, false);
        mList.addRow(row, true);
        return;
    }

    std::string previousSection;

    for (int i = 0; i < (int)mPorts.size(); ++i)
    {
        const PortEntry& port = mPorts[i];
        if (port.tab() != mActiveTab)
            continue;
        const std::string section = port.isDecoration ? trPorts("DECORATION SET") : sectionName(port.section);

        if (section != previousSection)
        {
            ComponentListRow headerRow;

            auto header = std::make_shared<TextComponent>(
                mWindow,
                section,
                CompactBrowserStyle::detailFont(),
                0x9EA2A8FF,
                ALIGN_LEFT);

            headerRow.addElement(header, false);
            mList.addRow(headerRow, false);

            previousSection = section;
        }

        std::string title =
            port.description.empty() ? port.id : port.description;
        // Keep the existing name and catalog data, but lay it out like
        // Tarave's two-level native store instead of a large text block.
        title = ellipsizePorts(title, 78);

        std::string meta;
        if (port.isDecoration) meta = "kaylh / RetroArch-Bezels";
        else if (port.isGame)
        {
            if (!port.author.empty())
                meta = std::string(u8"\uf007  ") + port.author;
            if (!port.license.empty())
            {
                if (!meta.empty()) meta += "    ";
                meta += std::string(u8"\uf02e  ") + port.license;
            }
            if (meta.empty()) meta = trPorts("FREE GAME");
        }
        else
        {
            meta = std::string(u8"\uf085  ") + port.id;
            if (!port.section.empty())
                meta += std::string(u8"    \uf07b  ") + section;
        }

        if (!port.isGame && !port.isDecoration && port.available != 1)
            meta += " · " + trPorts(port.available == 0 ?
                "UNAVAILABLE FOR THIS SYSTEM" : "COMPATIBILITY UNVERIFIED");

        ComponentListRow row;
        auto item = CompactBrowserStyle::makeRow(
            mWindow, title, meta, port.installed, false, port.available == 0);
        if (port.isDecoration) {
            const float height = item->getSize().y();
            auto image = std::make_shared<ImageComponent>(mWindow);
            const float previewHeight = height - 8.0f;
            const float previewWidth = previewHeight * 1.78f;
            image->setResize(previewWidth,previewHeight);
            // Set a stable size before the texture exists, so ComponentGrid
            // centers the thumbnail using its final dimensions.
            image->setSize(previewWidth,previewHeight);
            auto slot = std::make_shared<ComponentGrid>(mWindow, Vector2i(1,1));
            slot->setSize(Vector2f(previewWidth+24.0f,height));
            slot->setEntry(image,Vector2i(0,0),false,false);
            mDecorationImages[port.id] = image;
            row.addElement(slot,false,false);
        }
        row.addElement(item, true);

        row.makeAcceptInputHandler([this, i]()
        {
            mLastSelectedIndex = i;
            updateFooter();
            updateHelpPrompts();
        });

        mCatalogRows[i] = mList.size();
        mList.addRow(row, (i == mLastSelectedIndex));
    }

    updateFooter();
    updateHelpPrompts();
}

void GuiPortsBrowser::refreshLanguage()
{
    std::string language = Settings::getInstance()->getString("Language");
    if (language.empty())
        language = "en";

    if (language == mLoadedLanguage)
        return;

    mLoadedLanguage = language;
    mTabs.setLabels(trPorts("FREE GAMES"), trPorts("PORTS"), trPorts("DECORATION SET"));
    mHeader.setText(trPorts("X-TRAS"));
    mSubHeader.setText(trPorts("PORTS AND FREE GAMES"));
    // Section headings, buttons and status strings also use the current
    // locale and must be rebuilt after restoring a background browser.
    rebuildList();
}

void GuiPortsBrowser::updateFooter()
{
    if (mPorts.empty())
    {
        mFooter.setText("B " + trPorts("BACK"));
        return;
    }

    const PortEntry& port = mPorts[mLastSelectedIndex];

    std::string footer = "A ";
    footer += (port.isDecoration && port.installed) ? trPorts("DETAILS") : port.available == 0 ? trPorts("DETAILS") :
        (port.installed ? trPorts("UPDATE") : trPorts("INSTALL"));

    if (port.installed && (!port.isDecoration || ESXDecorationCatalog::managed(port.id)))
        footer += "    X " + trPorts("REMOVE");

    if (!mJobRunning)
        footer += "    Y " + trPorts("REFRESH") + "    B " + trPorts("BACK");
    else if (mJobCanBackground)
        footer = "B " + trPorts("X-TRAS CONTINUE IN BACKGROUND");
    else
        footer = mJobInitialLabel;

    mFooter.setText(footer);
}

bool GuiPortsBrowser::canUseSudo() const
{
    if (geteuid() == 0)
        return true;

    return std::system("sudo -n true >/dev/null 2>&1") == 0;
}

int GuiPortsBrowser::runCmd(const std::string& cmd)
{
    LOG(LogInfo) << "GuiPortsBrowser detached cmd: " << cmd;

    const std::string statusPath = mLogPath + ".status";
    ::unlink(statusPath.c_str());

    const std::string qStatus = quotePorts(statusPath);

    const std::string worker =
        "printf 'RUNNING\\n' > " + qStatus + "; "
        "(" + cmd + "); "
        "rc=$?; "
        "if [ $rc -eq 0 ]; then "
        "  printf 'SUCCESS\\n' > " + qStatus + "; "
        "else "
        "  printf 'ERROR:%s\\n' $rc > " + qStatus + "; "
        "fi; "
        "exit $rc";

    pid_t first = ::fork();
    if (first < 0)
    {
        LOG(LogError) << "GuiPortsBrowser: first fork() failed";
        return 127;
    }

    if (first == 0)
    {
        pid_t second = ::fork();
        if (second < 0)
            _exit(127);

        if (second > 0)
            _exit(0);

        sigset_t emptyMask;
        sigemptyset(&emptyMask);
        sigprocmask(SIG_SETMASK, &emptyMask, nullptr);

        struct sigaction sa;
        memset(&sa, 0, sizeof(sa));
        sa.sa_handler = SIG_DFL;
        sigemptyset(&sa.sa_mask);
        sigaction(SIGCHLD, &sa, nullptr);

        int nullFd = ::open("/dev/null", O_RDWR);
        if (nullFd >= 0)
        {
            ::dup2(nullFd, STDIN_FILENO);
            ::dup2(nullFd, STDOUT_FILENO);
            ::dup2(nullFd, STDERR_FILENO);
            if (nullFd > STDERR_FILENO)
                ::close(nullFd);
        }

        ::execl("/bin/sh", "sh", "-c", worker.c_str(), (char*)nullptr);
        _exit(127);
    }

    std::string status;

    for (int i = 0; i < 50; ++i)
    {
        std::ifstream in(statusPath);
        if (in.is_open())
        {
            std::getline(in, status);
            status = trimPorts(status);
            if (!status.empty())
                break;
        }

        std::this_thread::sleep_for(std::chrono::milliseconds(100));
    }

    if (status.empty())
    {
        LOG(LogError) << "GuiPortsBrowser: detached worker did not start";
        return 127;
    }

    const int maxPolls = 12 * 60 * 60 * 4;

    for (int i = 0; i < maxPolls; ++i)
    {
        std::ifstream in(statusPath);
        if (in.is_open())
        {
            std::getline(in, status);
            status = trimPorts(status);

            if (status == "SUCCESS")
                return 0;

            if (status.compare(0, 6, "ERROR:") == 0)
            {
                const int rc = std::atoi(status.substr(6).c_str());
                return rc == 0 ? 1 : rc;
            }
        }

        std::this_thread::sleep_for(std::chrono::milliseconds(250));
    }

    LOG(LogError) << "GuiPortsBrowser: detached worker timed out";
    return 124;
}

bool GuiPortsBrowser::installOrUpdatePort(const PortEntry& port)
{
    if (mPackagesScript.empty())
        return false;

    Utils::FileSystem::createDirectory(
        Utils::FileSystem::getParent(mLogPath));

    const std::string cmd =
        "sudo -n " + quotePorts(mPackagesScript) + " " +
        quotePorts(port.id) + " _autoupdate_ >> " +
        quotePorts(mLogPath) + " 2>&1";

    return runCmd(cmd) == 0;
}

bool GuiPortsBrowser::removePort(const PortEntry& port)
{
    if (mPackagesScript.empty())
        return false;

    Utils::FileSystem::createDirectory(
        Utils::FileSystem::getParent(mLogPath));

    const std::string cmd =
        "sudo -n " + quotePorts(mPackagesScript) + " " +
        quotePorts(port.id) + " remove >> " +
        quotePorts(mLogPath) + " 2>&1";

    return runCmd(cmd) == 0;
}

void GuiPortsBrowser::startJob(const std::string& busyMsg,
                               std::function<bool()> fn,
                               const std::string& okMsg,
                               const std::string& failMsg,
                               bool refreshPorts,
                               bool allowBackground,
                               const std::string& targetName,
                               const std::string& iconGlyph)
{
    if (mJobRunning)
        return;

    mJobRunning = true;
    mJobDone = false;
    mJobOk = false;
    mJobRefreshPorts = refreshPorts;
    mJobCanBackground = allowBackground;
    mJobTargetName = targetName;
    mJobGlyph = iconGlyph;

    mProgressPollMs = 0;
    mJobInitialLabel = busyMsg;
    mJobStageLabel.clear();
    mJobStagePercent = -1;
    mJobPortId.clear();
    mJobLogStart = 0;

    {
        std::ifstream log(mLogPath, std::ios::binary | std::ios::ate);
        if (log.is_open())
        {
            const std::streamoff pos = static_cast<std::streamoff>(log.tellg());
            if (pos > 0)
                mJobLogStart = static_cast<long long>(pos);
        }
    }

    if (mBusy)
    {
        mBusy->setText(busyMsg);
        mBusy->reset();
    }

    setBusyVisible(true);
    updateFooter();
    updateHelpPrompts();
    showPopup(busyMsg, 1200);

    if (mJobThread.joinable())
        mJobThread.join();

    mJobThread = std::thread([this, fn, okMsg, failMsg]()
    {
        const bool ok = fn();

        {
            std::lock_guard<std::mutex> lock(mJobMutex);
            mJobOk = ok;
            mJobDoneMsg = ok ? okMsg : failMsg;
        }

        mJobDone = true;
        mJobRunning = false;
    });
}

void GuiPortsBrowser::updateJobProgress()
{
    if (!mJobRunning || !mBusy)
        return;

    std::ifstream log(mLogPath, std::ios::binary);
    if (!log.is_open())
        return;

    log.seekg(0, std::ios::end);
    const std::streamoff endPos = static_cast<std::streamoff>(log.tellg());
    if (endPos <= 0)
        return;

    long long end = static_cast<long long>(endPos);
    long long start = mJobLogStart;

    if (start < 0 || start > end)
        start = 0;

    // Only inspect the tail. Long compilations can produce megabytes of warnings.
    const long long maxTail = 128 * 1024;
    if ((end - start) > maxTail)
        start = end - maxTail;

    log.seekg(static_cast<std::streamoff>(start), std::ios::beg);

    std::ostringstream buffer;
    buffer << log.rdbuf();
    const std::string data = buffer.str();

    if (data.empty())
        return;

    size_t bestPos = std::string::npos;
    std::string stage;

    auto consider = [&](const std::string& marker, const std::string& label)
    {
        const size_t p = data.rfind(marker);
        if (p != std::string::npos &&
            (bestPos == std::string::npos || p > bestPos))
        {
            bestPos = p;
            stage = label;
        }
    };

    consider("Installing dependencies for '", trPorts("DEPENDENCIES"));
    consider("Getting sources for '",         trPorts("DOWNLOADING"));
    consider("Building '",                    trPorts("COMPILING"));
    consider("Installing '",                  trPorts("INSTALLING FILES"));
    consider("Install the project...",        trPorts("INSTALLING FILES"));
    consider("-- Installing:",                trPorts("INSTALLING FILES"));
    consider("Configuring '",                 trPorts("CONFIGURING"));
    consider("Removing '",                    trPorts("REMOVING"));

    if (!stage.empty())
        mJobStageLabel = stage;

    // Extract module id from RetroPie headings when available.
    if (bestPos != std::string::npos)
    {
        const size_t q1 = data.find('\'', bestPos);
        if (q1 != std::string::npos)
        {
            const size_t q2 = data.find('\'', q1 + 1);
            if (q2 != std::string::npos && q2 > q1 + 1)
                mJobPortId = data.substr(q1 + 1, q2 - q1 - 1);
        }
    }

    if (mJobStageLabel.empty())
    {
        mJobStagePercent = -1;
        if (!mJobInitialLabel.empty())
            mBusy->setText(mJobInitialLabel);
        return;
    }

    // Use the newest percentage emitted after the current stage marker.
    // This is the real percentage reported by make/apt/etc., not a fake
    // overall-install percentage.
    int percent = -1;
    const size_t percentStart =
        (bestPos == std::string::npos) ? 0 : bestPos;

    size_t p = percentStart;
    while ((p = data.find('%', p)) != std::string::npos)
    {
        size_t begin = p;
        while (begin > percentStart &&
               std::isdigit(static_cast<unsigned char>(data[begin - 1])))
        {
            --begin;
        }

        if (begin < p)
        {
            const int value = std::atoi(data.substr(begin, p - begin).c_str());
            if (value >= 0 && value <= 100)
                percent = value;
        }

        ++p;
    }

    std::string label = mJobStageLabel;

    if (!mJobPortId.empty())
        label += "  " + ellipsizePorts(mJobPortId, 24);

    if (percent >= 0)
        label += "  " + std::to_string(percent) + "%";

    // With no current stage marker in the bounded log tail, the percentage
    // could belong to a previous step. Never reuse it for the floating bar.
    mJobStagePercent = (bestPos == std::string::npos) ? -1 : percent;

    mBusy->setText(label);
    if (mInBackground)
        publishBackgroundStatus();
}

void GuiPortsBrowser::finishJobIfDone()
{
    if (!mJobDone)
        return;

    if (mJobThread.joinable())
        mJobThread.join();

    setBusyVisible(false);

    std::string msg;
    bool ok = false;
    bool refresh = false;

    {
        std::lock_guard<std::mutex> lock(mJobMutex);
        msg = mJobDoneMsg;
        ok = mJobOk;
        refresh = mJobRefreshPorts;
    }

    if (!ok)
        msg += "\n" + trPorts("SEE LOG") + ": " + mLogPath;

    if (mInBackground)
    {
        Window::BackgroundTaskStatus task;
        task.title = trPorts("X-TRAS");
        task.detail = mJobTargetName;
        task.footer = msg;
        task.iconGlyph = mJobGlyph.empty() ? TaskGlyphs::DOWNLOAD : mJobGlyph;
        task.state = ok ? Window::BackgroundTaskStatus::SUCCESS :
            Window::BackgroundTaskStatus::FAILED;
        task.dismissOnInput = true;
        mWindow->setBackgroundTask("xtras-browser", task);
        mJobDone = false;
        mWindow->releasePortsBrowserGuiAfterUpdate(this);
        return;
    }

    showPopup(msg, ok ? 2500 : 5000);

    if (refresh)
        loadPorts();

    rebuildList();
    mJobDone = false;
}

bool GuiPortsBrowser::input(InputConfig* config, Input input)
{
    if (input.value == 0)
        return GuiComponent::input(config, input);

    if (config->isMappedTo("b", input) ||
        config->isMappedTo("back", input))
    {
        if (mJobRunning)
        {
            if (mJobCanBackground)
                moveToBackground();
        }
        else
            delete this;
        return true;
    }

    // No concurrent or destructive operations while a worker is running.
    if (mJobRunning)
        return true;

    if (mPorts.empty())
    {
        if (config->isMappedTo("y", input))
        {
            loadPorts();
            rebuildList();
            return true;
        }

        return GuiComponent::input(config, input);
    }

    // Horizontal movement changes category; vertical movement stays inside
    // the visible category. The source mPorts indices remain unchanged for
    // install, update, delete, and asynchronous jobs.
    if (config->isMappedLike("left", input))
    {
        for (int i=1;i<=3;++i) { int tab=(mActiveTab+3-i)%3; if ((tab==0&&mHasGames)||(tab==1&&mHasPorts)||(tab==2&&mHasDecorations)) { selectTab(tab); break; } }
        return true;
    }
    if (config->isMappedLike("right", input))
    {
        for (int i=1;i<=3;++i) { int tab=(mActiveTab+i)%3; if ((tab==0&&mHasGames)||(tab==1&&mHasPorts)||(tab==2&&mHasDecorations)) { selectTab(tab); break; } }
        return true;
    }

    if (config->isMappedLike("up", input) ||
        config->isMappedLike("down", input))
    {
        if (mVisiblePortIndices.empty())
            return true;

        auto it = std::find(mVisiblePortIndices.begin(), mVisiblePortIndices.end(),
                            mLastSelectedIndex);
        const int count = (int)mVisiblePortIndices.size();
        int position = it == mVisiblePortIndices.end() ? 0 :
            (int)std::distance(mVisiblePortIndices.begin(), it);
        const int step = config->isMappedLike("up", input) ? -1 : 1;
        position = (position + step + count) % count;
        mLastSelectedIndex = mVisiblePortIndices[position];
        const auto row = mCatalogRows.find(mLastSelectedIndex);
        if (row != mCatalogRows.end()) mList.setCursorIndex(row->second);
        updateFooter();
        updateHelpPrompts();
        return true;
    }

    if (config->isMappedTo("y", input))
    {
        loadPorts();
        rebuildList();
        showPopup(trPorts("PORTS LIST REFRESHED."), 1800);
        return true;
    }

    if (config->isMappedTo("a", input) ||
        config->isMappedTo("start", input))
    {
        const PortEntry current = mPorts[mLastSelectedIndex];

        if (current.isDecoration) {
            if (current.installed) {
                showPopup(trPorts("DECORATION INSTALLED"),2200);
                return true;
            }
            mWindow->pushGui(new GuiMsgBox(mWindow,
                current.description + "\n\n" + trPorts("DECORATION INSTALL QUESTION") + "\n\n" +
                    trPorts("DECORATION SOURCE") + "\n" + trPorts("DECORATION LICENSE WARNING"),
                trPorts("INSTALL"), [this,current] {
                    startJob(trPorts("INSTALL")+" "+current.description,
                        [current]{return ESXDecorationCatalog::change(current.id,false);},
                        trPorts("DECORATION INSTALLED"),trPorts("DECORATION DOWNLOAD FAILED"),true,true,current.description,TaskGlyphs::DOWNLOAD);
                }, trPorts("CANCEL"), nullptr));
            return true;
        }
        if (current.isGame)
        {
            startJob(
                trPorts("DOWNLOADING GAME..."),
                [this, current]() { return downloadGame(current); },
                trPorts("GAME DOWNLOADED.") + "\n" +
                    trPorts("RESTART ES-X TO REFRESH THE GAME LIST."),
                trPorts("GAME DOWNLOAD FAILED."),
                true,
                true,
                current.description.empty() ? current.id : current.description,
                TaskGlyphs::DOWNLOAD);

            return true;
        }

        if (current.available == 0)
        {
            mWindow->pushGui(new GuiMsgBox(mWindow,
                trPorts("UNAVAILABLE FOR THIS SYSTEM") + "\n" + current.id +
                "\n" + trPorts("PACKAGE FLAGS") + ": " + current.flags,
                "OK", nullptr));
            return true;
        }

        if (!canUseSudo())
        {
            showPopup(
                trPorts("RETROPIE-SETUP NEEDS PASSWORDLESS SUDO FOR ES-X.") + "\n" +
                trPorts("TEST WITH") + ": sudo -n true",
                5000);
            return true;
        }

        startJob(
            current.installed ? trPorts("CHECKING/UPDATING PORT...") : trPorts("INSTALLING PORT..."),
            [this, current]() { return installOrUpdatePort(current); },
            current.installed ? trPorts("PORT IS UP TO DATE / UPDATED.") : trPorts("PORT INSTALLED."),
            trPorts("RETROPIE-SETUP ACTION FAILED."),
            true,
            true,
            // Module names remain legible even when descriptions are English.
            portNameForStatus(current.id, current.description),
            current.installed ? TaskGlyphs::UPDATE : TaskGlyphs::INSTALL);

        return true;
    }

    if (config->isMappedTo("x", input) ||
        config->isMappedTo("delete", input))
    {
        const PortEntry current = mPorts[mLastSelectedIndex];

        if (current.isDecoration) {
            if (!current.installed || !ESXDecorationCatalog::managed(current.id)) {
                showPopup(trPorts("DECORATION LOCAL PROTECTED"),3000);
                return true;
            }
            mWindow->pushGui(new GuiMsgBox(mWindow,trPorts("REMOVE")+" "+current.description+"?",
                "YES",[this,current] {
                    startJob(trPorts("REMOVE")+" "+current.description,
                        [current]{return ESXDecorationCatalog::change(current.id,true);},
                        trPorts("DECORATION REMOVED"),trPorts("REMOVE FAILED."),true);
                },"NO",nullptr));
            return true;
        }
        if (!current.installed)
        {
            showPopup(
                current.isGame ? trPorts("GAME IS NOT INSTALLED.")
                               : trPorts("PORT IS NOT INSTALLED."),
                2200);
            return true;
        }

        const std::string name =
            current.description.empty() ? current.id : current.description;

        if (current.isGame)
        {
            mWindow->pushGui(new GuiMsgBox(
                mWindow,
                trPorts("REMOVE") + " " + name + "?",
                "YES",
                [this, current]()
                {
                    startJob(
                        trPorts("REMOVING GAME..."),
                        [this, current]() { return removeGame(current); },
                        trPorts("GAME REMOVED.") + "\n" +
                            trPorts("RESTART ES-X TO REFRESH THE GAME LIST."),
                        trPorts("REMOVE FAILED."),
                        true);
                },
                "NO",
                nullptr));

            return true;
        }

        if (!canUseSudo())
        {
            showPopup(
                trPorts("RETROPIE-SETUP NEEDS PASSWORDLESS SUDO FOR ES-X.") + "\n" +
                trPorts("TEST WITH") + ": sudo -n true",
                5000);
            return true;
        }

        mWindow->pushGui(new GuiMsgBox(
            mWindow,
            trPorts("REMOVE") + " " + name + "?",
            "YES",
            [this, current]()
            {
                startJob(
                    trPorts("REMOVING PORT..."),
                    [this, current]() { return removePort(current); },
                    trPorts("PORT REMOVED."),
                    trPorts("REMOVE FAILED."),
                    true);
            },
            "NO",
            nullptr));

        return true;
    }

    return GuiComponent::input(config, input);
}

void GuiPortsBrowser::update(int deltaTime)
{
    finishCompatibilityCheck();
    updateDecorationPreviews();
    if (!mInBackground)
        refreshLanguage();

    if (mInBackground)
    {
        if (mJobRunning)
        {
            mProgressPollMs += deltaTime;
            if (mProgressPollMs >= 350)
            {
                mProgressPollMs = 0;
                updateJobProgress();
            }
        }
        finishJobIfDone();
        return;
    }

    GuiComponent::update(deltaTime);

    mFrame.update(deltaTime);
    mList.update(deltaTime);
    mTabs.update(deltaTime);
    mHeader.update(deltaTime);
    mSubHeader.update(deltaTime);
    mFooter.update(deltaTime);

    if (mJobRunning)
    {
        mProgressPollMs += deltaTime;
        if (mProgressPollMs >= 350)
        {
            mProgressPollMs = 0;
            updateJobProgress();
        }
    }

    finishJobIfDone();
}

void GuiPortsBrowser::render(const Transform4x4f& parentTrans)
{
    Transform4x4f trans = parentTrans * getTransform();
    Renderer::setMatrix(trans);

    mFrame.render(trans);
    mHeader.render(trans);
    mSubHeader.render(trans);
    mTabs.render(trans);
    mList.render(trans);

    renderChildren(trans);
}

std::vector<HelpPrompt> GuiPortsBrowser::getHelpPrompts()
{
    std::vector<HelpPrompt> prompts;

    if (!mJobRunning)
    {
        prompts.push_back(HelpPrompt("up/down", trPorts("MOVE")));
        if ((int)mHasGames + (int)mHasPorts + (int)mHasDecorations > 1)
            prompts.push_back(HelpPrompt("left/right", trPorts("CHANGE TAB")));

        if (!mPorts.empty())
        {
            const bool installed = mPorts[mLastSelectedIndex].installed;
            prompts.push_back(
                HelpPrompt("a", mPorts[mLastSelectedIndex].available == 0 ? trPorts("DETAILS") :
                    (installed ? trPorts("UPDATE") : trPorts("INSTALL"))));
            if (installed && (!mPorts[mLastSelectedIndex].isDecoration || ESXDecorationCatalog::managed(mPorts[mLastSelectedIndex].id)))
                prompts.push_back(HelpPrompt("x", trPorts("REMOVE")));
            prompts.push_back(HelpPrompt("y", trPorts("REFRESH")));
        }
        prompts.push_back(HelpPrompt("b", trPorts("BACK")));
    }
    else if (mJobCanBackground)
        prompts.push_back(HelpPrompt("b", trPorts("X-TRAS CONTINUE IN BACKGROUND")));

    return prompts;
}

void GuiPortsBrowser::updateHelpPrompts()
{
    HelpStyle style;
    mWindow->setHelpPrompts(getHelpPrompts(), style);
}
