#!/usr/bin/env bash
set -euo pipefail

ACTION="${1:-}"
SYSTEM_NAME="${2:-}"
LANG_CODE="${3:-en}"
VIDEOS_ENABLED="${5:-true}"
ONLY_MISSING="${6:-true}"

HOME_DIR="${HOME}"
ROMDIR="${HOME_DIR}/RetroPie/roms"
SKY_BIN="$(command -v Skyscraper || true)"
SKY_CFG_DIR="${HOME_DIR}/.skyscraper"
SKY_CFG_FILE="${SKY_CFG_DIR}/config.ini"

STATE_DIR="${ESX_SKYSCRAPER_STATE_DIR:-/tmp/esx-skyscraper}"
PID_FILE="${STATE_DIR}/pid"
STATUS_FILE="${STATE_DIR}/status"
LOG_FILE="${STATE_DIR}/log"

RETROPIE_SKY_CFG_DIR="/opt/retropie/configs/all/skyscraper"

if [[ "${ACTION}" != "probe-ports" ]]; then
    mkdir -p "${STATE_DIR}"
fi

write_status() {
    printf '%s\n' "$1" > "${STATUS_FILE}"
}

fail() {
    write_status "error:$1"
    echo "ERROR: $1" >> "${LOG_FILE}"
    exit 1
}

normalize_lang() {
    local raw="${1:-en}"
    raw="${raw,,}"

    case "$raw" in
        es|es_*|es-*) echo "es" ;;
        en|en_*|en-*) echo "en" ;;
        fr|fr_*|fr-*) echo "fr" ;;
        de|de_*|de-*) echo "de" ;;
        pt|pt_*|pt-*) echo "pt" ;;
        it|it_*|it-*) echo "it" ;;
        nl|nl_*|nl-*) echo "nl" ;;
        ja|ja_*|ja-*) echo "ja" ;;
        ru|ru_*|ru-*) echo "ru" ;;
        *) echo "en" ;;
    esac
}

normalize_videos() {
    local raw="${1:-true}"
    raw="${raw,,}"

    case "$raw" in
        true|1|yes|on) echo "true" ;;
        false|0|no|off) echo "false" ;;
        *) echo "true" ;;
    esac
}

normalize_only_missing() {
    local raw="${1:-true}"
    raw="${raw,,}"

    case "$raw" in
        true|1|yes|on) echo "true" ;;
        false|0|no|off) echo "false" ;;
        *) echo "true" ;;
    esac
}

build_lang_prios() {
    local lang="$1"
    if [[ "$lang" == "en" ]]; then
        echo "en"
    else
        echo "${lang},en"
    fi
}

ensure_bin() {
    [[ -n "${SKY_BIN}" ]] || fail "Skyscraper not found in PATH"
}

ensure_config() {
    mkdir -p "${SKY_CFG_DIR}"
    touch "${SKY_CFG_FILE}"
}

ensure_system() {
    [[ -n "${SYSTEM_NAME}" ]] || fail "Missing system name"
    [[ -d "${ROMDIR}/${SYSTEM_NAME}" ]] || fail "System folder not found: ${ROMDIR}/${SYSTEM_NAME}"
}

is_running() {
    if [[ -f "${PID_FILE}" ]]; then
        local pid
        pid="$(cat "${PID_FILE}" 2>/dev/null || true)"
        if [[ -n "${pid}" ]] && kill -0 "${pid}" 2>/dev/null; then
            return 0
        fi
    fi

    return 1
}

ensure_not_running() {
    if is_running; then
        fail "Skyscraper is already running"
    fi

    rm -f "${PID_FILE}"
}

path_size() {
    local path="$1"

    if [[ ! -e "${path}" ]]; then
        echo "0"
        return
    fi

    local resolved="${path}"
    resolved="$(readlink -f "${path}" 2>/dev/null || printf '%s' "${path}")"

    du -sh "${resolved}" 2>/dev/null | awk '{print $1}' || echo "0"
}

file_lines() {
    local path="$1"

    if [[ ! -f "${path}" ]]; then
        echo "0"
        return
    fi

    wc -l < "${path}" 2>/dev/null | tr -d ' ' || echo "0"
}

replace_or_add_main_key() {
    local key="$1"
    local value="$2"

    python3 - "$SKY_CFG_FILE" "$key" "$value" <<'PY'
import sys
from pathlib import Path

cfg = Path(sys.argv[1])
key = sys.argv[2]
value = sys.argv[3]

text = cfg.read_text(encoding="utf-8", errors="ignore") if cfg.exists() else ""
if "[main]" not in text:
    text = "[main]\n" + text

lines = text.splitlines()
out = []
in_main = False
done = False

for line in lines:
    stripped = line.strip()

    if stripped.startswith("[") and stripped.endswith("]"):
        if in_main and not done:
            out.append(f'{key}="{value}"')
            done = True
        in_main = (stripped == "[main]")
        out.append(line)
        continue

    if in_main and (stripped.startswith(f"{key}=") or stripped.startswith(f";{key}=")):
        if not done:
            out.append(f'{key}="{value}"')
            done = True
        continue

    out.append(line)

if in_main and not done:
    out.append(f'{key}="{value}"')

cfg.write_text("\n".join(out) + "\n", encoding="utf-8")
PY
}

update_config_lang() {
    local lang="$1"
    local prios="$2"
    replace_or_add_main_key "lang" "${lang}"
    replace_or_add_main_key "langPrios" "${prios}"
}

update_config_videos() {
    local videos="$1"
    replace_or_add_main_key "videos" "${videos}"
}

build_gather_flags() {
    local flags="unattend,skipped"

    if [[ "${ONLY_MISSING}" == "true" ]]; then
        flags+=",onlymissing"
    fi

    echo "${flags}"
}

build_generate_flags() {
    local flags="unattend,skipped,relative"

    if [[ "${ONLY_MISSING}" == "true" ]]; then
        flags+=",onlymissing"
    fi

    echo "${flags}"
}


media_missing_count() {
    # Outputs: "<total_launchable_roms> <missing_media_count>"
    # This is an ES-X guard for ONLY_MISSING=true:
    # Skyscraper's own "onlymissing" works against its resource cache, while users
    # usually expect "only missing" to mean "do not go online again if final media
    # already exists". This function checks final generated media/gamelist first.
    python3 - "${SYSTEM_NAME}" "${ROMDIR}/${SYSTEM_NAME}" "${HOME_DIR}" <<'PY'
import os
import sys
import xml.etree.ElementTree as ET
from pathlib import Path

system = sys.argv[1]
rom_dir = Path(sys.argv[2]).expanduser()
home = Path(sys.argv[3]).expanduser()

# Common launchable extensions. PSX is special because .bin/.wav/.ape tracks
# should not be treated as independent games.
psx_exts = {
    ".cue", ".chd", ".pbp", ".m3u", ".iso", ".img", ".ccd", ".zip", ".7z"
}
skip_exts = {
    ".bin", ".wav", ".ape", ".flac", ".mp3", ".ogg", ".sub", ".toc",
    ".sbi", ".txt", ".nfo", ".xml", ".png", ".jpg", ".jpeg", ".webp"
}
generic_skip_dirs = {"media", "images", "downloaded_media", "manuals", "videos"}

def norm_name(value: str) -> str:
    return "".join(ch.lower() for ch in value if ch.isalnum())

def is_launchable(path: Path) -> bool:
    if not path.is_file():
        return False
    try:
        rel_parts = path.relative_to(rom_dir).parts
        if any(part in generic_skip_dirs for part in rel_parts[:-1]):
            return False
    except Exception:
        pass

    ext = path.suffix.lower()

    if system.lower() in {"psx", "ps1", "playstation"}:
        return ext in psx_exts

    if ext in skip_exts:
        return False

    # Conservative generic behavior: ignore obvious sidecar/media files, allow
    # normal ROM/archive files.
    return True

def path_variants(path: Path):
    variants = set()
    try:
        rel = path.relative_to(rom_dir)
        variants.add("./" + rel.as_posix())
        variants.add(rel.as_posix())
    except Exception:
        pass
    variants.add(str(path))
    variants.add(path.name)
    return variants

def existing_media_paths_from_gamelist():
    covered = set()
    gamelist_candidates = [
        rom_dir / "gamelist.xml",
        home / ".emulationstation" / "gamelists" / system / "gamelist.xml",
    ]

    for gamelist in gamelist_candidates:
        if not gamelist.is_file():
            continue

        try:
            root = ET.parse(gamelist).getroot()
        except Exception:
            continue

        for game in root.findall(".//game"):
            path_el = game.find("path")
            if path_el is None or not path_el.text:
                continue

            rom_ref = path_el.text.strip()
            media_found = False

            for tag in ("image", "thumbnail", "marquee", "video"):
                el = game.find(tag)
                if el is None or not el.text:
                    continue

                media_ref = el.text.strip()
                media_path = Path(media_ref)
                if not media_path.is_absolute():
                    media_path = rom_dir / media_ref

                if media_path.exists():
                    media_found = True
                    break

            if media_found:
                covered.add(rom_ref)
                covered.add(Path(rom_ref).name)

    return covered

def media_stem_index():
    media_dir = rom_dir / "media"
    stems = set()

    if not media_dir.is_dir():
        return stems

    media_exts = {".png", ".jpg", ".jpeg", ".webp", ".mp4", ".mkv", ".avi"}
    for item in media_dir.rglob("*"):
        if not item.is_file() or item.suffix.lower() not in media_exts:
            continue
        stems.add(norm_name(item.stem))

    return stems

if not rom_dir.is_dir():
    print("0 0")
    raise SystemExit(0)

roms = sorted([p for p in rom_dir.rglob("*") if is_launchable(p)])
covered_refs = existing_media_paths_from_gamelist()
media_stems = media_stem_index()

missing = 0

for rom in roms:
    variants = path_variants(rom)
    stem = norm_name(rom.stem)

    has_media = False

    if any(v in covered_refs for v in variants):
        has_media = True
    elif rom.name in covered_refs:
        has_media = True
    elif stem and stem in media_stems:
        has_media = True

    if not has_media:
        missing += 1

print(f"{len(roms)} {missing}")
PY
}

should_skip_gather_for_existing_media() {
    [[ "${ONLY_MISSING}" == "true" ]] || return 1

    local total="0"
    local missing="0"

    if read -r total missing < <(media_missing_count 2>> "${LOG_FILE}"); then
        {
            echo "MEDIA_AWARE_ONLY_MISSING=true"
            echo "LAUNCHABLE_ROMS=${total}"
            echo "MISSING_MEDIA=${missing}"
            echo "-----"
        } >> "${LOG_FILE}"

        if [[ "${total}" =~ ^[0-9]+$ && "${missing}" =~ ^[0-9]+$ ]]; then
            if (( total > 0 && missing == 0 )); then
                {
                    echo "No missing generated media detected."
                    echo "Skipping online resource gathering to avoid downloading again."
                    echo "Use 'Generate gamelist' to rebuild the gamelist from cache."
                    echo "-----"
                } >> "${LOG_FILE}"
                return 0
            fi
        fi
    else
        {
            echo "MEDIA_AWARE_ONLY_MISSING=failed"
            echo "Falling back to Skyscraper native onlymissing."
            echo "-----"
        } >> "${LOG_FILE}"
    fi

    return 1
}


# Isolate platform mapping and Scraper configuration from the user's HOME.
prepare_ports_workspace() {
    local workspace="$1" system_id="$2"
    mkdir -p "$workspace/home/.skyscraper" "$workspace/home/.config/skyscraper" || return 1
    # Only the installed scraper handles authentication. Preserve the user's
    # ScreenScraper credential setting in a private config, never in argv or
    # output. No other user settings (including paths, videos or commands)
    # are carried into this isolated metadata-only diagnostic.
    umask 077
    python3 - "$SKY_CFG_FILE" "$workspace/config.ini" "$SKY_CFG_DIR" "$workspace/home" "$system_id" <<'PYPORTS'
import re
import shutil
import sys
from pathlib import Path

original, dest, original_dir, home = map(Path, sys.argv[1:5])
system_id = sys.argv[5]
text = original.read_text(encoding="utf-8") if original.is_file() else ""
section = ""
credential_line = ""
for line in text.splitlines():
    match = re.match(r"^\s*\[([^]]+)\]\s*$", line)
    if match:
        section = match.group(1)
    elif section == "screenscraper" and re.match(r"^\s*userCreds\s*=", line):
        credential_line = line

out = ["[main]", 'videos="false"', 'manuals="false"',
       'fanarts="false"', 'backcovers="false"', 'cacheCovers="false"',
       'cacheScreenshots="false"', 'cacheWheels="false"',
       'cacheMarquees="false"', 'cacheTextures="false"',
       'interactive="false"', 'onlyMissing="false"', "[screenscraper]"]
if credential_line:
    out.append(credential_line)
dest.write_text("\n".join(out) + "\n", encoding="utf-8")

# RetroPie installs these files externally and skips automatic deployment
# when a different HOME is used. Copy the base assets as well as local
# overrides, never the resource database or cached game media.
import os
real_home = Path.home()
xdg_config = Path(os.environ.get("XDG_CONFIG_HOME", real_home / ".config"))
xdg_cache = Path(os.environ.get("XDG_CACHE_HOME", real_home / ".cache"))
xdg_data = Path(os.environ.get("XDG_DATA_HOME", real_home / ".local/share"))
source_dirs = (original_dir, Path("/opt/retropie/configs/all/skyscraper"),
               xdg_config / "skyscraper")

def first_copy(sources, target):
    for source in sources:
        if source.is_file():
            target.parent.mkdir(parents=True, exist_ok=True)
            shutil.copyfile(source, target)
            return True
    return False

for cfg, cache_dir, resource_dir in (
    (home / ".skyscraper", home / ".skyscraper/cache",
     home / ".skyscraper/resources"),
    (home / ".config/skyscraper", home / ".cache/skyscraper",
     home / ".local/share/skyscraper/resources"),
):
    for name in ("peas.json", "platforms_idmap.csv", "artwork.xml", "hints.xml",
                 "mameMap.csv", "screenscraper_platforms.json", "aliasMap.csv",
                 "peas_local.json", "platforms_idmap_local.csv"):
        first_copy((base / name for base in source_dirs), cfg / name)
    first_copy(
        [base / "cache/priorities.xml.example" for base in source_dirs]
        + [xdg_cache / "skyscraper/priorities.xml.example"],
        cache_dir / "priorities.xml.example",
    )
    for name in ("boxfront.png", "boxside.png", "scanlines1.png", "scanlines2.png",
                 "frameexample.png", "maskexample.png"):
        first_copy(
            [base / "resources" / name for base in source_dirs]
            + [xdg_data / "skyscraper/resources" / name],
            resource_dir / name,
        )
    mapping = cfg / "platforms_idmap_local.csv"
    lines = mapping.read_text(encoding="utf-8").splitlines() if mapping.exists() else []
    rows = [line for line in lines if line.partition(",")[0].strip() != "ports"]
    if not any(line.startswith("folder,") for line in rows):
        rows.insert(0, "folder,screenscraper_id,mobygames_id,tgdb_id")
    rows.append(f"ports,{system_id},3,1")
    mapping.write_text("\n".join(rows) + "\n", encoding="utf-8")
PYPORTS
}

# Remap only the two temporary configuration copies, never the real mapper.
set_ports_system_id() {
    local workspace="$1" system_id="$2"
    python3 - "$workspace/home" "$system_id" <<'PYPORTSMAP'
from pathlib import Path
import sys
home = Path(sys.argv[1])
system_id = sys.argv[2]
for config_dir in (home / ".skyscraper", home / ".config/skyscraper"):
    mapping = config_dir / "platforms_idmap_local.csv"
    rows = mapping.read_text(encoding="utf-8").splitlines()
    rows = [row for row in rows if row.partition(",")[0].strip() != "ports"]
    rows.append(f"ports,{system_id},3,1")
    mapping.write_text("\n".join(rows) + "\n", encoding="utf-8")
PYPORTSMAP
}

ports_run_isolated() {
    local home="$1"
    shift
    HOME="$home" \
        XDG_CONFIG_HOME="$home/.config" \
        XDG_CACHE_HOME="$home/.cache" \
        XDG_DATA_HOME="$home/.local/share" \
        XDG_STATE_HOME="$home/.local/state" \
        "${SKY_BIN}" "$@"
}

# Test the installed Skyscraper's cross-platform launcher lookup without
# changing the user's platform mappings, cache, gamelist or active job state.
# Usage: skyscraper-esx.sh probe-ports "Game.sh" es [global|systemid]
probe_ports() (
    local launcher="${2:-}"
    local lang
    local requested_id="${4:-global}"
    local system_id
    local probe_dir probe_home probe_cfg probe_cache rom_path
    local rc=0

    [[ -n "${SKY_BIN}" ]] || {
        echo "PROBE_ERROR=Skyscraper not found in PATH" >&2
        return 1
    }
    [[ -n "$launcher" && "$launcher" == *.sh && "$launcher" != */* ]] || {
        echo "Usage: $0 probe-ports 'Game.sh' es [global|systemid]" >&2
        return 1
    }
    rom_path="${ROMDIR}/ports/${launcher}"
    [[ -f "$rom_path" ]] || {
        echo "PROBE_ERROR=Launcher not found: $rom_path" >&2
        return 1
    }

    case "$requested_id" in
        global) system_id=-1 ;;
        *)
            [[ "$requested_id" =~ ^[1-9][0-9]*$ ]] || {
                echo "PROBE_ERROR=Expected global or a positive ScreenScraper system ID" >&2
                return 1
            }
            system_id="$requested_id"
            ;;
    esac

    lang="$(normalize_lang "${3:-es}")"
    probe_dir="$(mktemp -d "${TMPDIR:-/tmp}/esx-ports-probe.XXXXXXXX")"
    trap 'rm -rf -- "$probe_dir"' EXIT
    probe_home="$probe_dir/home"
    probe_cfg="$probe_dir/config.ini"
    probe_cache="$probe_dir/cache"
    mkdir -p "$probe_home/.skyscraper" "$probe_home/.config/skyscraper" \
        "$probe_cache" "$probe_dir/gamelist" "$probe_dir/media"

    prepare_ports_workspace "$probe_dir" "$system_id"

    printf 'PROBE_LAUNCHER=%s\nPROBE_SYSTEM_ID=%s\n' "$launcher" "$system_id"
    HOME="$probe_home" \
        XDG_CONFIG_HOME="$probe_home/.config" \
        XDG_CACHE_HOME="$probe_home/.cache" \
        XDG_DATA_HOME="$probe_home/.local/share" \
        XDG_STATE_HOME="$probe_home/.local/state" \
        "${SKY_BIN}" -c "$probe_cfg" -p ports -s screenscraper \
        -i "${ROMDIR}/ports" -d "$probe_cache" \
        -g "$probe_dir/gamelist" -o "$probe_dir/media" \
        -t 1 --lang "$lang" --searchstem '*.sh' --verbosity 3 \
        --flags unattend,noscreenshots,nocovers,nowheels,nomarquees \
        "$rom_path" || rc=$?
    printf 'PROBE_SCRAPER_EXIT=%s\n' "$rc"
    (( rc == 0 )) || return "$rc"

    # ScreenScraper's normal ROM endpoint returns one result and Skyscraper
    # assumes it matches. Inspect the isolated cache rather than accepting
    # a potentially unrelated title simply because the API returned a hit.
    python3 - "$probe_cache/db.xml" "$launcher" <<'PYPORTS'
import re
import sys
import unicodedata
import xml.etree.ElementTree as ET
from pathlib import Path

db, launcher = Path(sys.argv[1]), sys.argv[2]

def key(value):
    value = unicodedata.normalize("NFC", value).casefold()
    return "".join(ch for ch in value if ch.isalnum())

expected = re.sub(r"\s*(?:\([^()]*\)|\[[^\[\]]*\])\s*$",
                  "", Path(launcher).stem).strip()
print(f"PROBE_EXPECTED_TITLE={expected}")
if not db.is_file():
    print("PROBE_RESULT=NO_CACHE")
    sys.exit(2)
try:
    entries = ET.parse(db).getroot().findall("resource")
except (ET.ParseError, OSError):
    print("PROBE_RESULT=INVALID_CACHE")
    sys.exit(2)
games = {}
for entry in entries:
    if entry.get("source") == "screenscraper":
        ident = entry.get("id") or entry.get("sha1")
        if ident:
            games.setdefault(ident, {})[entry.get("type")] = entry.text or ""
titles = [g for g in games.values() if g.get("title")]
for game in titles:
    print(f"PROBE_FOUND_TITLE={game['title']}")
    print(f"PROBE_FOUND_PLATFORM={game.get('platform', '')}")
if len(titles) == 1 and key(expected) and key(titles[0]["title"]) == key(expected):
    print("PROBE_RESULT=EXACT_MATCH")
else:
    print("PROBE_RESULT=NO_EXACT_MATCH")
    sys.exit(2)
PYPORTS
)

# Resolve the actual cache from the installed Skyscraper CLI, including
# RetroPie symlinks and user-configured cacheFolder settings.
ports_cache_folder() {
    local report path
    if ! report="$("${SKY_BIN}" -p ports -s screenscraper \
        -i "${ROMDIR}/ports" -g "${ROMDIR}/ports" -o "${ROMDIR}/ports/media" \
        --flags unattend --cache show 2>&1)"; then
        printf '%s\n' "$report" >&2
        return 1
    fi
    path="$(printf '%s\n' "$report" | python3 -c '
import os, re, sys
for line in sys.stdin:
    line = re.sub(r"\x1b\[[0-9;]*m", "", line).strip()
    match = re.fullmatch(r"Cache folder:\s*\x27(.*)\x27", line)
    if match:
        result = os.path.expanduser(match.group(1))
        if os.path.isabs(result):
            print(result)
            sys.exit(0)
sys.exit(1)
')" || {
        echo "PORTS_SMART_ERROR=Unable to locate real cache folder" >&2
        return 1
    }
    printf '%s\n' "$path"
}

# Use the same filename SHA1 identity as Skyscraper for .sh launchers.
# Do not descend into port data folders containing internal helper scripts.
ports_pending_launchers() {
    local cache="$1" output="$2" chosen="$3"
    python3 - "${ROMDIR}/ports" "$cache" "$output" "${ONLY_MISSING}" "$chosen" <<'PYPORTSLIST'
import hashlib
import sys
import xml.etree.ElementTree as ET
from pathlib import Path

rom_dir, cache, out = map(Path, sys.argv[1:4])
only_missing, chosen = sys.argv[4:6]
existing = set()
db = cache / "db.xml"
if only_missing == "true" and db.is_file():
    existing = {r.get("id") or r.get("sha1")
                for r in ET.parse(db).getroot().findall("resource")}
if chosen:
    if Path(chosen).name != chosen or not chosen.endswith(".sh"):
        sys.exit("Invalid ESX_PORTS_TEST_LAUNCHER filename")
    files = [rom_dir / chosen]
    if not files[0].is_file():
        sys.exit("Requested launcher was not found")
else:
    files = sorted(p for p in rom_dir.glob("*.sh") if p.is_file())
pending = []
for p in files:
    if "\n" in str(p) or "\r" in str(p):
        continue
    cache_id = hashlib.sha1(p.name.encode("utf-8")).hexdigest()
    if cache_id not in existing:
        pending.append(str(p))
out.write_text("\n".join(pending) + ("\n" if pending else ""), encoding="utf-8")
print(f"PORTS_SMART_LAUNCHERS={len(files)}; PENDING={len(pending)}")
PYPORTSLIST
}

# Match staged results against the exact filename title. The isolated cache
# contains no previously scraped entries. Only confirmed titles may enter
# the real resource-gathering pass; unresolved files continue to the next ID.
ports_split_matches() {
    python3 - "$@" <<'PYPORTSMATCH'
import hashlib
import re
import sys
import unicodedata
import xml.etree.ElementTree as ET
from pathlib import Path

cache, pending, matched, remaining = map(Path, sys.argv[1:5])
def text_key(value):
    value = unicodedata.normalize("NFC", value).casefold()
    return "".join(c for c in value if c.isalnum())

db = cache / "db.xml"
titles = {}
if db.is_file():
    for node in ET.parse(db).getroot().findall("resource"):
        ident = node.get("id") or node.get("sha1")
        if ident and node.get("source") == "screenscraper":
            titles.setdefault(ident, {})[node.get("type")] = node.text or ""
good, bad = [], []
for filename in pending.read_text(encoding="utf-8").splitlines():
    file = Path(filename)
    ident = hashlib.sha1(file.name.encode("utf-8")).hexdigest()
    game = titles.get(ident, {})
    expected = file.stem
    year = re.search(r"\((\d{4})\)\s*$", expected)
    expected = re.sub(r"(?:\s*(?:\([^()]*\)|\[[^\[\]]*\]))+\s*$", "", expected)
    title = game.get("title", "")
    date = game.get("releasedate", "")
    valid = (bool(text_key(expected)) and text_key(expected) == text_key(title)
             and bool(game.get("platform"))
             and (not year or not date or date[:4] == year.group(1)))
    if valid:
        good.append(filename)
        print(f"PORTS_SMART_MATCH={file.name} | {game['platform']}")
    else:
        bad.append(filename)
        if title:
            print(f"PORTS_SMART_REJECT={file.name} | {title}")
for dest, values in ((matched, good), (remaining, bad)):
    dest.write_text("\n".join(values) + ("\n" if values else ""), encoding="utf-8")
PYPORTSMATCH
}

# Stage metadata lookups in a disposable cache. For each exact title,
# repeat the verified lookup with media enabled in its normal Ports cache.
# This preserves the same Skyscraper cache IDs, generation and artwork flow.
run_smart_ports_gather() (
    local flags="$1"
    local work live_cache home pending matched remaining lookup system_id
    local consecutive_invalid=0
    local ids_raw="${ESX_PORTS_SYSTEM_IDS:-135 58 13 32 57 61 23 16 75 3 4 1}"
    local -a ids
    read -r -a ids <<< "$ids_raw"
    (( ${#ids[@]} > 0 && ${#ids[@]} <= 16 )) || {
        echo "PORTS_SMART_ERROR=Invalid system ID list" >&2
        return 1
    }
    for system_id in "${ids[@]}"; do
        [[ "$system_id" =~ ^[1-9][0-9]*$ ]] || {
            echo "PORTS_SMART_ERROR=Invalid system ID: $system_id" >&2
            return 1
        }
    done

    live_cache="$(ports_cache_folder)" || return 1
    work="$(mktemp -d "${TMPDIR:-/tmp}/esx-ports-smart.XXXXXXXX")" || return 1
    trap 'rm -rf -- "$work"' EXIT
    home="$work/home"
    pending="$work/pending.txt"
    matched="$work/matched.txt"
    remaining="$work/remaining.txt"
    mkdir -p "$work/gamelist" "$work/media" || return 1
    ports_pending_launchers "$live_cache" "$pending" "${ESX_PORTS_TEST_LAUNCHER:-}" || {
        echo "PORTS_SMART_ERROR=Unable to prepare launcher list" >&2
        return 1
    }
    [[ -s "$pending" ]] || {
        echo "PORTS_SMART_DONE=No pending launchers"
        return 0
    }
    prepare_ports_workspace "$work" "${ids[0]}" || {
        echo "PORTS_SMART_ERROR=Unable to prepare isolated configuration" >&2
        return 1
    }
    # Read the original config in place for the full gather. Skyscraper
    # resolves relative artwork and other config paths against this file;
    # copying it to the temporary root would break those references.

    echo "PORTS_SMART_CACHE=$live_cache"
    for system_id in "${ids[@]}"; do
        [[ -s "$pending" ]] || break
        lookup="$work/lookup-$system_id"
        mkdir -p "$lookup" || return 1
        set_ports_system_id "$work" "$system_id" || return 1
        echo "PORTS_SMART_CHECK_SYSTEM=$system_id"
        if ! ports_run_isolated "$home" \
            -c "$work/config.ini" -p ports -s screenscraper \
            -i "${ROMDIR}/ports" -d "$lookup" -g "$work/gamelist" -o "$work/media" \
            -t 1 --lang "${LANG_CODE}" --searchstem '*.sh' \
            --flags unattend,nosubdirs,noscreenshots,nocovers,nowheels,nomarquees \
            --includefrom "$pending" 2>&1 | tee "$work/lookup.log"; then
            echo "PORTS_SMART_ERROR=Metadata lookup failed for system $system_id" >&2
            return 1
        fi
        if grep -Eqi "daily ScreenScraper request limit|blacklisted|API is currently closed" "$work/lookup.log"; then
            echo "PORTS_SMART_ERROR=ScreenScraper unavailable or quota exhausted" >&2
            return 1
        fi
        if grep -Fqi "APIv2 returned invalid / empty Json" "$work/lookup.log"; then
            consecutive_invalid=$((consecutive_invalid + 1))
            echo "PORTS_SMART_WARNING=Invalid response on system $system_id"
            if (( consecutive_invalid >= 2 )); then
                echo "PORTS_SMART_ERROR=Repeated invalid ScreenScraper responses" >&2
                return 1
            fi
        else
            consecutive_invalid=0
        fi
        ports_split_matches "$lookup" "$pending" "$matched" "$remaining" || {
            echo "PORTS_SMART_ERROR=Unable to read metadata results for system $system_id" >&2
            return 1
        }
        if [[ -s "$matched" ]]; then
            echo "PORTS_SMART_GATHER_SYSTEM=$system_id; COUNT=$(wc -l < "$matched")"
            ports_run_isolated "$home" \
                -c "${SKY_CFG_FILE}" -p ports -s screenscraper \
                -i "${ROMDIR}/ports" -d "$live_cache" \
                -g "${ROMDIR}/ports" -o "${ROMDIR}/ports/media" \
                --lang "${LANG_CODE}" --searchstem '*.sh' \
                --flags "${flags},nosubdirs" --includefrom "$matched" || return 1
        fi
        mv -- "$remaining" "$pending" || return 1
    done
    if [[ -s "$pending" ]]; then
        while IFS= read -r file; do
            echo "PORTS_SMART_UNRESOLVED=${file##*/}"
        done < "$pending"
    fi
    echo "PORTS_SMART_DONE=Unresolved $(wc -l < "$pending")"
)

run_gather() {
    local flags="$1"

    {
        echo "GATHER_FLAGS=${flags}"
        echo "ONLY_MISSING=${ONLY_MISSING}"
        echo "VIDEOS_ENABLED=${VIDEOS_ENABLED}"
        echo "COMMAND=${SKY_BIN} -p ${SYSTEM_NAME} -g ${ROMDIR}/${SYSTEM_NAME} -o ${ROMDIR}/${SYSTEM_NAME}/media -s screenscraper --lang ${LANG_CODE} --flags ${flags}"
        echo "-----"
    } >> "${LOG_FILE}"

    if should_skip_gather_for_existing_media; then
        return 0
    fi

    if [[ "${SYSTEM_NAME}" == "ports" ]]; then
        run_smart_ports_gather "$flags"
        return $?
    fi

    "${SKY_BIN}" \
        -p "${SYSTEM_NAME}" \
        -g "${ROMDIR}/${SYSTEM_NAME}" \
        -o "${ROMDIR}/${SYSTEM_NAME}/media" \
        -s screenscraper \
        --lang "${LANG_CODE}" \
        --flags "${flags}"
}

optimize_fanart() {
    local fanart_dir="${ROMDIR}/${SYSTEM_NAME}/media/fanart"
    local identify_bin=""
    local convert_bin=""
    local max_w=1280
    local max_h=720
    local jpg_quality=85
    local processed=0
    local skipped=0
    local failed=0

    [[ -d "${fanart_dir}" ]] || {
        echo "FANART_OPTIMIZE: no fanart directory: ${fanart_dir}"
        return 0
    }

    if command -v magick >/dev/null 2>&1; then
        identify_bin="magick identify"
        convert_bin="magick"
    elif command -v identify >/dev/null 2>&1 && command -v convert >/dev/null 2>&1; then
        identify_bin="identify"
        convert_bin="convert"
    else
        echo "FANART_OPTIMIZE: ImageMagick not found; skipping fanart optimization."
        return 0
    fi

    echo "FANART_OPTIMIZE: limiting fanart to ${max_w}x${max_h} (JPEG quality ${jpg_quality})."

    while IFS= read -r -d '' image; do
        local dims=""
        local width=""
        local height=""
        local tmp=""
        local ext=""

        if [[ "${identify_bin}" == "magick identify" ]]; then
            dims="$(magick identify -format '%w %h' "${image}" 2>/dev/null || true)"
        else
            dims="$(identify -format '%w %h' "${image}" 2>/dev/null || true)"
        fi

        read -r width height <<< "${dims}"

        if [[ ! "${width}" =~ ^[0-9]+$ || ! "${height}" =~ ^[0-9]+$ ]]; then
            echo "FANART_OPTIMIZE: could not read dimensions: ${image}"
            failed=$((failed + 1))
            continue
        fi

        # Avoid recompressing already-small fanart on every gamelist generation.
        if (( width <= max_w && height <= max_h )); then
            skipped=$((skipped + 1))
            continue
        fi

        ext="${image##*.}"
        ext="${ext,,}"
        tmp="${image}.esx-tmp.${ext}"

        rm -f "${tmp}"

        if [[ "${convert_bin}" == "magick" ]]; then
            if [[ "${ext}" == "jpg" || "${ext}" == "jpeg" ]]; then
                if magick "${image}" -auto-orient -resize "${max_w}x${max_h}>" -strip -quality "${jpg_quality}" "${tmp}" 2>/dev/null; then
                    mv -f "${tmp}" "${image}"
                    processed=$((processed + 1))
                else
                    rm -f "${tmp}"
                    echo "FANART_OPTIMIZE: failed: ${image}"
                    failed=$((failed + 1))
                fi
            else
                if magick "${image}" -auto-orient -resize "${max_w}x${max_h}>" -strip "${tmp}" 2>/dev/null; then
                    mv -f "${tmp}" "${image}"
                    processed=$((processed + 1))
                else
                    rm -f "${tmp}"
                    echo "FANART_OPTIMIZE: failed: ${image}"
                    failed=$((failed + 1))
                fi
            fi
        else
            if [[ "${ext}" == "jpg" || "${ext}" == "jpeg" ]]; then
                if convert "${image}" -auto-orient -resize "${max_w}x${max_h}>" -strip -quality "${jpg_quality}" "${tmp}" 2>/dev/null; then
                    mv -f "${tmp}" "${image}"
                    processed=$((processed + 1))
                else
                    rm -f "${tmp}"
                    echo "FANART_OPTIMIZE: failed: ${image}"
                    failed=$((failed + 1))
                fi
            else
                if convert "${image}" -auto-orient -resize "${max_w}x${max_h}>" -strip "${tmp}" 2>/dev/null; then
                    mv -f "${tmp}" "${image}"
                    processed=$((processed + 1))
                else
                    rm -f "${tmp}"
                    echo "FANART_OPTIMIZE: failed: ${image}"
                    failed=$((failed + 1))
                fi
            fi
        fi
    done < <(
        find "${fanart_dir}" -type f \
            \( -iname '*.jpg' -o -iname '*.jpeg' -o -iname '*.png' \) \
            -print0 2>/dev/null
    )

    echo "FANART_OPTIMIZE: resized=${processed} already_ok=${skipped} failed=${failed}"
    return 0
}

run_generate() {
    local flags="$1"

    "${SKY_BIN}" \
        -p "${SYSTEM_NAME}" \
        -g "${ROMDIR}/${SYSTEM_NAME}" \
        -o "${ROMDIR}/${SYSTEM_NAME}/media" \
        --lang "${LANG_CODE}" \
        --flags "${flags}"

    # ES-X uses media/fanart directly. Keep oversized backgrounds from causing
    # unnecessary GPU/memory pressure when browsing the game list.
    optimize_fanart
}

maintenance_size() {
    local sky_cache="${SKY_CFG_DIR}/cache"
    local sky_dbs="${SKY_CFG_DIR}/dbs"
    local sys_cache="${SKY_CFG_DIR}/cache/${SYSTEM_NAME}"
    local sys_dbs="${SKY_CFG_DIR}/dbs/${SYSTEM_NAME}"
    local rom_media="${ROMDIR}/${SYSTEM_NAME}/media"
    local rom_gamelist="${ROMDIR}/${SYSTEM_NAME}/gamelist.xml"
    local es_media="${HOME_DIR}/.emulationstation/downloaded_media/${SYSTEM_NAME}"
    local es_gamelist="${HOME_DIR}/.emulationstation/gamelists/${SYSTEM_NAME}/gamelist.xml"
    local skipped_home="${SKY_CFG_DIR}/skipped-${SYSTEM_NAME}-cache.txt"
    local skipped_retropie="${RETROPIE_SKY_CFG_DIR}/skipped-${SYSTEM_NAME}-cache.txt"

    : > "${LOG_FILE}"

    {
        echo "SKYSCRAPER MAINTENANCE"
        echo "System: ${SYSTEM_NAME}"
        echo "-----"
        echo ".skyscraper: $(path_size "${SKY_CFG_DIR}")"
        echo ".skyscraper/cache: $(path_size "${sky_cache}")"
        echo ".skyscraper/dbs: $(path_size "${sky_dbs}")"
        echo "Current system cache: $(path_size "${sys_cache}")"
        echo "Current system dbs: $(path_size "${sys_dbs}")"
        echo "ROM media: $(path_size "${rom_media}")"
        echo "ES media: $(path_size "${es_media}")"
        echo "ROM gamelist: $(path_size "${rom_gamelist}")"
        echo "ES gamelist: $(path_size "${es_gamelist}")"
        echo "Skipped file: $(path_size "${skipped_home}") / $(file_lines "${skipped_home}") lines"
        echo "Skipped file (RetroPie cfg): $(path_size "${skipped_retropie}") / $(file_lines "${skipped_retropie}") lines"
    } | tee -a "${LOG_FILE}"

    write_status "done:size:${SYSTEM_NAME}"
}

maintenance_clean_skipped() {
    local skipped_home="${SKY_CFG_DIR}/skipped-${SYSTEM_NAME}-cache.txt"
    local skipped_retropie="${RETROPIE_SKY_CFG_DIR}/skipped-${SYSTEM_NAME}-cache.txt"
    local removed=0

    : > "${LOG_FILE}"
    write_status "running:clean-skipped:${SYSTEM_NAME}"

    for f in "${skipped_home}" "${skipped_retropie}"; do
        if [[ -f "${f}" ]]; then
            rm -f "${f}"
            removed=$((removed + 1))
            echo "Removed: ${f}" >> "${LOG_FILE}"
        fi
    done

    echo "Skipped files removed: ${removed}" | tee -a "${LOG_FILE}"
    write_status "done:clean-skipped:${SYSTEM_NAME}"
}

maintenance_clean_temp() {
    write_status "running:clean-temp:${SYSTEM_NAME}"

    rm -f "${PID_FILE}"
    rm -f "${LOG_FILE}"

    write_status "done:clean-temp:${SYSTEM_NAME}"
    echo "Temporary files cleaned"
}

maintenance_vacuum() {
    trap cleanup EXIT INT TERM
    echo $$ > "${PID_FILE}"
    : > "${LOG_FILE}"
    write_status "running:vacuum:${SYSTEM_NAME}"

    {
        echo "Running Skyscraper cache vacuum for ${SYSTEM_NAME}"
        echo "-----"
    } >> "${LOG_FILE}"

    if "${SKY_BIN}" --flags unattend -p "${SYSTEM_NAME}" --cache vacuum >> "${LOG_FILE}" 2>&1; then
        write_status "done:vacuum:${SYSTEM_NAME}"
    else
        write_status "error:vacuum:${SYSTEM_NAME}"
        exit 1
    fi
}

maintenance_purge() {
    trap cleanup EXIT INT TERM
    echo $$ > "${PID_FILE}"
    : > "${LOG_FILE}"
    write_status "running:purge:${SYSTEM_NAME}"

    {
        echo "Running Skyscraper cache purge for ${SYSTEM_NAME}"
        echo "-----"
    } >> "${LOG_FILE}"

    if "${SKY_BIN}" --flags unattend -p "${SYSTEM_NAME}" --cache purge:all >> "${LOG_FILE}" 2>&1; then
        write_status "done:purge:${SYSTEM_NAME}"
    else
        write_status "error:purge:${SYSTEM_NAME}"
        exit 1
    fi
}

cleanup() {
    rm -f "${PID_FILE}"
}

run_foreground() {
    trap cleanup EXIT INT TERM

    : > "${LOG_FILE}"
    {
        echo "ACTION=${ACTION}"
        echo "SYSTEM_NAME=${SYSTEM_NAME}"
        echo "LANG_CODE=${LANG_CODE}"
        echo "VIDEOS_ENABLED=${VIDEOS_ENABLED}"
        echo "ONLY_MISSING=${ONLY_MISSING}"
        echo "SKY_BIN=${SKY_BIN}"
        echo "ROMDIR=${ROMDIR}/${SYSTEM_NAME}"
        echo "-----"
    } >> "${LOG_FILE}"

    echo $$ > "${PID_FILE}"

    case "${ACTION}" in
        gather)
            write_status "running:gather:${SYSTEM_NAME}"
            if run_gather "$(build_gather_flags)" >> "${LOG_FILE}" 2>&1; then
                write_status "done:gather:${SYSTEM_NAME}"
            else
                write_status "error:gather:${SYSTEM_NAME}"
                exit 1
            fi
            ;;
        generate)
            write_status "running:generate:${SYSTEM_NAME}"
            if run_generate "$(build_generate_flags)" >> "${LOG_FILE}" 2>&1; then
                write_status "done:generate:${SYSTEM_NAME}"
            else
                write_status "error:generate:${SYSTEM_NAME}"
                exit 1
            fi
            ;;
        *)
            fail "Unknown action: ${ACTION}"
            ;;
    esac
}

status_only() {
    if [[ -f "${STATUS_FILE}" ]]; then
        cat "${STATUS_FILE}"
    else
        echo "idle"
    fi
}

stop_job() {
    if [[ -f "${PID_FILE}" ]]; then
        local pid
        pid="$(cat "${PID_FILE}")"
        if kill -0 "${pid}" 2>/dev/null; then
            kill "${pid}" 2>/dev/null || true
            write_status "stopped"
        fi
        rm -f "${PID_FILE}"
    else
        write_status "idle"
    fi
}

start_background() {
    local real_action="$1"

    if [[ -f "${PID_FILE}" ]]; then
        local pid
        pid="$(cat "${PID_FILE}" 2>/dev/null || true)"
        if [[ -n "${pid}" ]] && kill -0 "${pid}" 2>/dev/null; then
            write_status "running:${real_action}:${SYSTEM_NAME}"
            exit 0
        else
            rm -f "${PID_FILE}"
        fi
    fi

    write_status "starting:${real_action}:${SYSTEM_NAME}"

    nohup "$0" "${real_action}" "${SYSTEM_NAME}" "${LANG_CODE}" "" "${VIDEOS_ENABLED}" "${ONLY_MISSING}" >> "${LOG_FILE}" 2>&1 &
    exit 0
}

main() {
    case "${ACTION}" in
        probe-ports)
            probe_ports "$@"
            exit $?
            ;;
        status)
            status_only
            exit 0
            ;;
        stop)
            stop_job
            exit 0
            ;;
        maintenance-size)
            ensure_system
            maintenance_size
            exit 0
            ;;
        maintenance-clean-skipped)
            ensure_system
            ensure_not_running
            maintenance_clean_skipped
            exit 0
            ;;
        maintenance-clean-temp)
            ensure_system
            ensure_not_running
            maintenance_clean_temp
            exit 0
            ;;
        maintenance-vacuum)
            ensure_bin
            ensure_config
            ensure_system
            ensure_not_running
            maintenance_vacuum
            exit 0
            ;;
        maintenance-purge)
            ensure_bin
            ensure_config
            ensure_system
            ensure_not_running
            maintenance_purge
            exit 0
            ;;
        start-gather)
            ensure_bin
            ensure_config
            ensure_system
            LANG_CODE="$(normalize_lang "${LANG_CODE}")"
            VIDEOS_ENABLED="$(normalize_videos "${VIDEOS_ENABLED}")"
            ONLY_MISSING="$(normalize_only_missing "${ONLY_MISSING}")"
            update_config_lang "${LANG_CODE}" "$(build_lang_prios "${LANG_CODE}")"
            update_config_videos "${VIDEOS_ENABLED}"
            start_background "gather"
            ;;
        start-generate)
            ensure_bin
            ensure_config
            ensure_system
            LANG_CODE="$(normalize_lang "${LANG_CODE}")"
            VIDEOS_ENABLED="$(normalize_videos "${VIDEOS_ENABLED}")"
            ONLY_MISSING="$(normalize_only_missing "${ONLY_MISSING}")"
            update_config_lang "${LANG_CODE}" "$(build_lang_prios "${LANG_CODE}")"
            update_config_videos "${VIDEOS_ENABLED}"
            start_background "generate"
            ;;
        gather|generate)
            ;;
        *)
            fail "Unknown action: ${ACTION}"
            ;;
    esac

    ensure_bin
    ensure_config
    ensure_system

    LANG_CODE="$(normalize_lang "${LANG_CODE}")"
    VIDEOS_ENABLED="$(normalize_videos "${VIDEOS_ENABLED}")"
    ONLY_MISSING="$(normalize_only_missing "${ONLY_MISSING}")"

    update_config_lang "${LANG_CODE}" "$(build_lang_prios "${LANG_CODE}")"
    update_config_videos "${VIDEOS_ENABLED}"

    run_foreground
}

main "$@"