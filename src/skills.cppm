// luban.agentsys.skills: a skill is a way of doing something, kept as a directory. `SKILL.md` says when and how, in the
// form agent programs read; `skill.toml` says what it is for; `run`, where there is one, does it; `check` proves it.
//
// A directory of skills is an index as xlings reads one: beside each skill there is a recipe, `pkgs/<letter>/<name>.lua`,
// which installs the skill's directory as `skill/` of a payload and makes `run` a program of the skill's name. There are
// two such directories, an agent's own (`agents/<name>/skills`) and the system's (`skills`); a public index is a
// project's, and is not written here.
//
// How a skill stands comes from what it has done, as the system saw it. That is written apart, in `skills.json`, where no
// agent writes, and it is about one content: a skill that was changed begins anew.
export module luban.agentsys.skills;

import std;
import openas;
export import luban.agentsys.base;
export import luban.agentsys.home;
export import luban.agentsys.memory;
export import luban.agentsys.system;

export namespace luban::agentsys {

struct Skill {
    std::string              name;           // its directory's, and the one `SKILL.md` says
    std::string              version;
    std::string              description;    // when to use it, as `SKILL.md` says
    std::vector<std::string> problems;       // what it is for: prints of problems,
    std::vector<std::string> verbs;          // verbs, which are words to this library,
    std::vector<std::string> places;         // and places
    openas::Effect           effect { openas::Effect::external };    // what running it may do to the world
    bool                     runs { false };      // it has `run`
    bool                     checks { false };    // it has `check`
};

// An agent's name that does not begin with `-`, and is not `pkgs`.
bool is_skills_name(std::string_view name);
// From the texts of `skill.toml` and `SKILL.md`; of the second only `name` and `description` of its head are read.
std::expected<Skill, Problems> read_skill(std::string_view name, std::string_view toml, std::string_view head);

// ── how it stands ────────────────────────────────────────────────────

enum class Standing : std::uint8_t {
    draft,      // nothing has proved it
    tried,      // its check passed
    trusted,    // and it solved what it was used for, often enough in a row
    reflex      // and it was let run by itself when its problem comes
};
std::string_view standing_name(Standing standing);

struct Track {
    std::string   content;    // of which content this is told (`content_of`)
    Standing      standing { Standing::draft };
    std::uint32_t passed { 0 }, failed { 0 };      // checks
    std::uint32_t solved { 0 }, unsolved { 0 };    // uses, by whether the problem stayed away
    std::uint32_t in_a_row { 0 };                  // uses that solved since it was last proved or last failed
    std::int64_t  used { 0 };
};

// The track of that content: what is told of another content is not told of this one.
Track of_content(Track track, std::string_view content);
// A check that passes makes a draft tried. Uses that solved, so many in a row, make a tried one trusted. A check or a
// use that fails takes one level: one that was a reflex is one again only by being let anew.
Track checked(Track track, bool passed);
Track used(Track track, bool solved, std::int64_t now);
// Letting it run by itself, and taking that back; whoever may says it, of a trusted skill that has a program and names a
// problem.
std::expected<Track, Problems> as_reflex(const Skill& skill, Track track);
Track                          no_reflex(Track track);
// What the system's copy of an agent's own skill begins with: what was let was the agent's, not everybody's.
Track handed_on(Track track);

// ── which fits ───────────────────────────────────────────────────────

struct Kept {
    Skill                 skill;
    std::string           agent;    // whose own it is; empty: the system's
    std::filesystem::path at;       // its directory
    Track                 track;
};

// Those that fit, the best first: how exactly (the problem, the place, the verb or kind of place, the words), then how
// it stands, then what it has done, then when it was last used. With nothing sought, all of them by the last three.
std::vector<Kept> fitting(std::span<const Kept> skills, const Sought& sought, std::size_t most);
// The one to run by itself when that problem comes: a reflex for exactly this print.
std::optional<Kept> reflex_for(std::span<const Kept> skills, std::string_view print);

Json to_json(const Track& track);
Json to_json(const Kept& kept);

// The tracks of all skills, by `<name>` for the system's and `<agent>/<name>` for an agent's own.
using Tracks = std::map<std::string, Track, std::less<>>;
std::string track_of(std::string_view agent, std::string_view name);
Tracks      read_tracks(std::string_view text);    // what does not read is left out
std::string written(const Tracks& tracks);

// ── where they are ───────────────────────────────────────────────────
// Nothing here follows a link: a directory of skills and all in a skill are directories and files, or they are refused.

std::string           index_of(std::string_view agent);    // the name xlings knows that directory by
std::filesystem::path recipe_in(const std::filesystem::path& index, std::string_view name);

// The files beneath a directory, by their names from it, and what is in them: a skill's, within its bounds.
using Files = std::map<std::string, std::string, std::less<>>;
std::expected<Files, Problems> files_of_skill(const std::filesystem::path& directory);
// The SHA-256 of the names and bytes of all files beneath a directory: of a skill, and of the `skill/` a payload has of it.
std::expected<std::string, Problems> content_of(const std::filesystem::path& directory);
// Where something in a skill looks like a secret to whoever hides them, as `<file>, line <n>`; nothing: it can be
// given. A skill is a program, which to take a secret out of would break: it is given as it is or not at all.
std::optional<std::string> secret_in(const Files& files, System& system);

std::vector<std::string> skills_in(const std::filesystem::path& index);
// A skill as it stands now, by the tracks given.
std::expected<Kept, Problems> kept_in(const Home& home, std::string_view agent, std::string_view name, const Tracks& tracks);
// What an agent sees: its own, and the system's whose name none of its own has. `unread` says which do not read.
std::vector<Kept> seen_by(const Home& home, std::string_view agent, const Tracks& tracks, Problems& unread);

// The text of the recipe of a skill that lies in `directory` and has that content.
std::string recipe_of(const Skill& skill, const std::filesystem::path& directory, std::string_view content);

// ── made, shared, removed ────────────────────────────────────────────
// Each puts a skill in place whole or not at all, with its recipe, and gives its content. One that is there is replaced
// only where that is said.

// A skill copied for another self, or for another place, is written file by file: `run` and `check` as programs.
std::expected<void, Problems> write_skill(const Files& files, const std::filesystem::path& directory);
// The recipe of a skill in `index`, for an index that is built beside its place and will lie at `lies`; none for a skill
// that does not read.
std::expected<void, Problems> write_recipe(const std::filesystem::path& index, std::string_view name, const std::filesystem::path& lies);

// The texts of a skill's files. `how` is what `SKILL.md` says after its head, or the whole file where it begins with
// one; `toml` empty is version 1 and nothing else.
struct Draft {
    std::string                name;
    std::string                description;
    std::string                how;
    std::string                toml;
    std::optional<std::string> run;
    std::optional<std::string> check;
};
std::expected<std::string, Problems> make_skill(const std::filesystem::path& index, const Draft& draft, bool replace = false);
std::expected<std::string, Problems> share_skill(const std::filesystem::path& from, std::string_view name, const std::filesystem::path& to, bool replace = false);
std::expected<void, Problems>        remove_skill(const std::filesystem::path& index, std::string_view name);

}  // namespace luban::agentsys

module :private;

import luban.agentsys.written;
import luban.sha.sha256;
import mcpplibs.os.fs;

namespace luban::agentsys {

namespace {

namespace files = std::filesystem;
namespace disk  = mcpplibs::os::fs;

// Where a volume does not say of a file whether it may be started (Windows), there is nothing to mark.
std::expected<void, std::string> to_be_started(const std::filesystem::path& program) {
    const auto set = disk::set_executable(program, true);
    if (!set && set.error().code != mcpplibs::os::errc::not_supported) return std::unexpected(set.error().message());
    return {};
}

constexpr std::string_view kStandings[] = {"draft", "tried", "trusted", "reflex"};

// A skill that has been tried is trusted once it has solved its problem so many times in a row.
constexpr std::uint32_t kSolvedToTrust = 3;
// A skill is read whole, by those who did not write it: this much at most.
constexpr std::size_t kSkillFiles = 256, kSkillBytes = 16 * 1024 * 1024;

bool is_version(std::string_view text) {
    return !text.empty() && text.size() <= 32 && text.front() >= '0' && text.front() <= '9' &&
           std::ranges::all_of(text, [](char c) { return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '.' || c == '-' || c == '+' || c == '_'; });
}

bool is_print(std::string_view text) {
    constexpr std::string_view kStarts = "problem-";
    return text.size() == kStarts.size() + 12 && text.starts_with(kStarts) && text.substr(kStarts.size()).find_first_not_of("0123456789abcdef") == text.npos;
}

std::string_view trimmed(std::string_view text) {
    const auto from = text.find_first_not_of(" \t\r");
    return from == text.npos ? std::string_view{} : text.substr(from, text.find_last_not_of(" \t\r") - from + 1);
}

// A line of text as YAML writes it: as it is, or between quotes.
std::string unquoted(std::string_view text) {
    if (text.size() < 2 || text.front() != text.back() || (text.front() != '"' && text.front() != '\'')) return std::string{text};
    const char  quote = text.front();
    std::string out;
    for (std::size_t i = 1; i + 1 < text.size(); ++i) {
        if (quote == '"' && text[i] == '\\' && i + 2 < text.size()) {
            ++i;
            out += text[i] == 'n' || text[i] == 't' ? ' ' : text[i];
            continue;
        }
        if (quote == '\'' && text[i] == '\'' && i + 2 < text.size() && text[i + 1] == '\'') ++i;
        out += text[i];
    }
    return out;
}

struct Head {
    std::string name, description;
};

// What stands between the lines `---` at the start of `SKILL.md`; nothing where there are none. A value goes on in the
// lines set in after it.
std::optional<Head> head_of(std::string_view text) {
    Head         out;
    std::string* into   = nullptr;
    bool         opened = false;
    for (const auto part : text | std::views::split('\n')) {
        std::string_view line {part};
        if (line.ends_with('\r')) line.remove_suffix(1);
        if (!opened) {
            if (line != "---") return std::nullopt;
            opened = true;
            continue;
        }
        if (line == "---") {
            out.name        = unquoted(out.name);
            out.description = unquoted(out.description);
            return out;
        }
        if (line.empty() || line.front() == ' ' || line.front() == '\t') {
            if (const auto more = trimmed(line); into && !more.empty()) *into += into->empty() ? std::string{more} : std::format(" {}", more);
            continue;
        }
        into                 = nullptr;
        const auto colon     = line.find(':');
        const auto said      = line.substr(0, colon);
        if (colon == line.npos || (said != "name" && said != "description")) continue;
        into            = said == "name" ? &out.name : &out.description;
        const auto rest = trimmed(line.substr(colon + 1));
        *into           = rest.starts_with('|') || rest.starts_with('>') ? std::string{} : std::string{rest};
    }
    return std::nullopt;
}

// One line between double quotes, as YAML and Lua both read it.
std::string in_quotes(std::string_view text) {
    std::string out {"\""};
    for (const char c : text) {
        if (c == '"' || c == '\\') out += '\\';
        out += static_cast<unsigned char>(c) < 0x20 || c == 0x7f ? ' ' : c;
    }
    return out + '"';
}

// The directory itself, not one a link leads to.
bool real_directory(const files::path& at) {
    std::error_code ignored;
    return files::symlink_status(at, ignored).type() == files::file_type::directory;
}

bool is_there(const files::path& at) {
    std::error_code ignored;
    const auto      type = files::symlink_status(at, ignored).type();
    return type != files::file_type::not_found && type != files::file_type::none;
}

// The files beneath a directory, by their names from it, in order.
std::expected<std::vector<std::string>, Problems> files_of(const files::path& directory) {
    if (!real_directory(directory)) return refused(directory.string(), "is no directory");
    std::vector<std::string> out;
    std::error_code          wrong;
    for (files::recursive_directory_iterator it {directory, wrong}, end; !wrong && it != end; it.increment(wrong)) {
        const auto status = it->symlink_status(wrong);
        if (wrong) break;
        if (status.type() == files::file_type::directory) continue;
        if (status.type() != files::file_type::regular) return refused(it->path().string(), "is a link, or no file: a skill has files and directories alone");
        if (out.size() == kSkillFiles) return refused(directory.string(), std::format("has more than {} files", kSkillFiles));
        out.push_back(it->path().lexically_relative(directory).generic_string());
    }
    if (wrong) return refused(directory.string(), std::format("cannot be read: {}", wrong.message()));
    std::ranges::sort(out);
    return out;
}

// The files beneath a directory and what is in them.
std::expected<Files, Problems> bytes_of(const files::path& directory) {
    const auto names = files_of(directory);
    if (!names) return std::unexpected(names.error());
    Files       out;
    std::size_t bytes = 0;
    for (const auto& name : *names) {
        auto one = disk::read(directory / name, kSkillBytes - bytes);
        if (!one) return refused((directory / name).string(), std::format("{} (a skill has at most {} bytes)", one.error().message(), kSkillBytes));
        bytes += one->size();
        out.emplace(name, std::move(*one));
    }
    return out;
}

std::string digest_of_files(const Files& all) {
    std::string one;
    for (const auto& [name, bytes] : all) {
        one += std::format("{}{}{}{}", name, '\0', bytes.size(), '\0');
        one += bytes;
    }
    return luban::sha256::hex(one);
}

struct Read {
    Skill       skill;
    std::string content;
};

// A skill in a directory, whatever that is called: what it says and its content are of one reading.
std::expected<Read, Problems> read_in(const files::path& directory, std::string_view name) {
    const auto all = bytes_of(directory);
    if (!all) return std::unexpected(all.error());
    const auto toml = all->find("skill.toml"), head = all->find("SKILL.md");
    if (toml == all->end()) return refused("skill.toml", "is not there");
    if (head == all->end()) return refused("SKILL.md", "is not there");
    auto skill = read_skill(name, toml->second, head->second);
    if (!skill) return std::unexpected(skill.error());
    skill->runs   = all->contains("run");
    skill->checks = all->contains("check");
    return Read{std::move(*skill), digest_of_files(*all)};
}

// A name beside the skills that is none of theirs, made a directory.
std::expected<files::path, Problems> aside(const files::path& index, std::string_view name) {
    for (int n = 0; n < 100; ++n) {
        const auto      at = index / std::format(".{}.{}.{}", name, now(), n);
        std::error_code wrong;
        if (files::create_directory(at, wrong)) return at;
        if (wrong) return refused(at.string(), wrong.message());
    }
    return refused(index.string(), "has no name free for a directory to work in");
}

// The directory of skills and the one of its recipes, made where they are not.
std::expected<void, Problems> made_index(const files::path& index, std::string_view name) {
    std::error_code wrong;
    files::create_directories(index.parent_path(), wrong);
    for (const auto& at : {index, index / "pkgs", recipe_in(index, name).parent_path()}) {
        files::create_directory(at, wrong);
        if (!real_directory(at)) return refused(at.string(), wrong ? wrong.message() : "is a link, or no directory");
    }
    return {};
}

// `fill` writes a skill's files into an empty directory; what it wrote is read, and then takes the name.
std::expected<std::string, Problems> put_in(const files::path& index, std::string_view name, bool replace,
                                            const std::function<std::expected<void, Problems>(const files::path&)>& fill) {
    if (!is_skills_name(name)) return refused(std::string{name}, "is no name of a skill", "small letters, digits, `-` and `_`");
    if (auto made = made_index(index, name); !made) return std::unexpected(made.error());
    const auto to    = index / name;
    const bool there = is_there(to);
    if (there && !replace) return refused(std::string{name}, "is there already");
    if (there && !real_directory(to)) return refused(to.string(), "is a link, or no directory");
    const auto work = aside(index, name);
    if (!work) return std::unexpected(work.error());
    const auto                           gone = [&] {
        std::error_code ignored;
        files::remove_all(*work, ignored);
    };
    const auto put = [&]() -> std::expected<std::string, Problems> {
        if (auto filled = fill(*work); !filled) return std::unexpected(filled.error());
        const auto read = read_in(*work, name);
        if (!read) return std::unexpected(read.error());
        for (const auto* program : {"run", "check"})
            if (is_there(*work / program))
                if (const auto set = to_be_started(*work / program); !set) return refused(program, set.error());
        // Where two names cannot be swapped in one step, the old one is moved aside first.
        files::path old;
        if (there) {
            if (disk::exchange(*work, to)) old = *work;
            else {
                const auto kept = aside(index, name);
                if (!kept) return std::unexpected(kept.error());
                old = *kept;
                if (const auto moved = disk::rename(to, old); !moved) return refused(to.string(), moved.error().message());
            }
        }
        const auto back = [&] {
            std::error_code ignored;
            if (old == *work) static_cast<void>(disk::exchange(*work, to));
            else {
                files::remove_all(to, ignored);
                if (there) static_cast<void>(disk::rename(old, to));
            }
        };
        if (old != *work)
            if (const auto moved = disk::rename(*work, to, false); !moved) {
                if (there) static_cast<void>(disk::rename(old, to));
                return refused(to.string(), moved.error().message());
            }
        if (const auto wrote = write_file(recipe_in(index, name), recipe_of(read->skill, files::absolute(to), read->content)); !wrote) {
            back();
            return refused(recipe_in(index, name).string(), wrote.error());
        }
        std::error_code ignored;
        if (there && old != *work) files::remove_all(old, ignored);
        return read->content;
    };
    auto out = put();
    gone();    // what is left there: the old one after a swap, or what was not put in place
    return out;
}

}  // namespace

// ── what it says ─────────────────────────────────────────────────────

bool is_skills_name(std::string_view name) { return is_agents_name(name) && name.front() != '-' && name != "pkgs"; }

std::expected<Skill, Problems> read_skill(std::string_view name, std::string_view toml, std::string_view head) {
    if (!is_skills_name(name)) return refused(std::string{name}, "is no name of a skill", "small letters, digits, `-` and `_`");
    Skill    out;
    Problems wrong;
    out.name = std::string{name};
    {
        Written file {toml};
        if (const auto version = file.word("version")) {
            if (is_version(*version)) out.version = *version;
            else file.say("version", std::format("is `{}`, which is no version", *version), "a digit first, as in 1 or 1.2.0");
        } else if (!file.has("version")) {
            file.say("version", "is not stated");
        }
        if (const auto effect = file.word("effect")) {
            if (const auto known = openas::parse_effect(*effect)) out.effect = *known;
            else file.say("effect", std::format("is `{}`, which is no effect", *effect), "read, reversible, irreversible, external");
        }
        {
            auto what    = file.table("for");
            out.problems = what.words_or_word("problems").value_or(std::vector<std::string>{});
            out.verbs    = what.words_or_word("verbs").value_or(std::vector<std::string>{});
            out.places   = what.words_or_word("places").value_or(std::vector<std::string>{});
            for (const auto& one : out.problems)
                if (!is_print(one)) what.say("problems", std::format("has `{}`, which is no print of a problem", one), "problem- and 12 hexadecimal digits");
            for (const auto& one : out.verbs)
                if (one.empty() || one.find_first_of(" \t\r\n") != one.npos) what.say("verbs", std::format("has `{}`, which is no word", one));
            for (const auto& one : out.places)
                if (one.empty() || one.starts_with('/') || one.ends_with('/')) what.say("places", std::format("has `{}`, which is no place", one));
        }
        // What a skill needs of an environment is in the system's words, and the system reads them.
        file.table("needs").leave_the_rest();
        wrong = file.problems();
    }
    for (auto& p : wrong) p.where = std::format("skill.toml: {}", p.where);
    if (const auto said = head_of(head)) {
        if (said->name != name) wrong.push_back({"SKILL.md: name", std::format("is `{}`, and the skill is `{}`", said->name, name), {}});
        if (said->description.empty()) wrong.push_back({"SKILL.md: description", "is not stated", "one line saying when to use it"});
        out.description = said->description;
    } else {
        wrong.push_back({"SKILL.md", "does not begin with its name and description", "lines `---`, `name:`, `description:`, `---`"});
    }
    if (!wrong.empty()) return std::unexpected(std::move(wrong));
    return out;
}

// ── how it stands ────────────────────────────────────────────────────

std::string_view standing_name(Standing standing) { return kStandings[static_cast<std::size_t>(standing)]; }

Track of_content(Track track, std::string_view content) {
    if (track.content == content) return track;
    Track anew;
    anew.content = std::string{content};
    return anew;
}

namespace {

Track down(Track track) {
    if (track.standing != Standing::draft) track.standing = static_cast<Standing>(std::to_underlying(track.standing) - 1);
    track.in_a_row = 0;
    return track;
}

}  // namespace

Track checked(Track track, bool passed) {
    if (!passed) {
        ++track.failed;
        return down(std::move(track));
    }
    ++track.passed;
    if (track.standing == Standing::draft) track.standing = Standing::tried, track.in_a_row = 0;
    return track;
}

Track used(Track track, bool solved, std::int64_t now) {
    track.used = now;
    if (!solved) {
        ++track.unsolved;
        return down(std::move(track));
    }
    ++track.solved;
    ++track.in_a_row;
    if (track.standing == Standing::tried && track.in_a_row >= kSolvedToTrust) track.standing = Standing::trusted;
    return track;
}

std::expected<Track, Problems> as_reflex(const Skill& skill, Track track) {
    if (!skill.runs) return refused(skill.name, "has no `run`: there is nothing to run by itself");
    if (skill.problems.empty()) return refused(skill.name, "names no problem it is for", "`problems` of `[for]` in skill.toml");
    if (track.standing < Standing::trusted)
        return refused(skill.name, std::format("is {}, and only a trusted skill runs by itself", standing_name(track.standing)),
                        std::format("its check passes, then it solves what it is used for {} times in a row", kSolvedToTrust));
    track.standing = Standing::reflex;
    return track;
}

Track no_reflex(Track track) {
    if (track.standing == Standing::reflex) track.standing = Standing::trusted;
    return track;
}

Track handed_on(Track track) { return no_reflex(std::move(track)); }

// ── which fits ───────────────────────────────────────────────────────

namespace {

int fits(const Skill& skill, const Sought& sought) {
    if (!sought.print.empty() && std::ranges::contains(skill.problems, sought.print)) return 4;
    const std::string_view place = sought.place;
    for (const auto& one : skill.places) {
        if (place.empty()) break;
        if (one == place || (one.contains('/') && place.starts_with(one) && place.substr(one.size()).starts_with('/'))) return 3;
    }
    if (!sought.verb.empty() && std::ranges::contains(skill.verbs, sought.verb)) return 2;
    if (!place.empty() && std::ranges::contains(skill.places, place.substr(0, place.find('/')))) return 2;
    if (sought.words.empty()) return 0;
    const auto small = [](std::string_view text) {
        std::string out {text};
        for (char& c : out)
            if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
        return out;
    };
    std::string all = small(skill.name) + " " + small(skill.description);
    for (const auto& one : skill.places) all += " " + small(one);
    for (const auto& one : skill.verbs) all += " " + small(one);
    return std::ranges::all_of(sought.words, [&](const std::string& word) { return all.contains(small(word)); }) ? 1 : 0;
}

// Whether the first stands and has done better than the second.
bool better(const Kept& a, const Kept& b) {
    const auto done = [](const Track& t) { return static_cast<std::int64_t>(t.solved) - static_cast<std::int64_t>(t.unsolved) - static_cast<std::int64_t>(t.failed); };
    const auto of_a = std::tuple{a.track.standing, done(a.track), a.track.used};
    const auto of_b = std::tuple{b.track.standing, done(b.track), b.track.used};
    return of_a != of_b ? of_a > of_b : a.skill.name < b.skill.name;
}

}  // namespace

std::vector<Kept> fitting(std::span<const Kept> skills, const Sought& sought, std::size_t most) {
    std::vector<std::pair<int, const Kept*>> placed;
    for (const auto& one : skills)
        if (const int fit = sought.any() ? fits(one.skill, sought) : 1; fit != 0) placed.emplace_back(fit, &one);
    std::ranges::sort(placed, [](const auto& a, const auto& b) { return a.first != b.first ? a.first > b.first : better(*a.second, *b.second); });
    std::vector<Kept> out;
    for (const auto& [_, one] : placed | std::views::take(most)) out.push_back(*one);
    return out;
}

std::optional<Kept> reflex_for(std::span<const Kept> skills, std::string_view print) {
    const Kept* found = nullptr;
    for (const auto& one : skills) {
        if (one.track.standing != Standing::reflex || !one.skill.runs || !std::ranges::contains(one.skill.problems, print)) continue;
        if (!found || better(one, *found)) found = &one;
    }
    return found ? std::optional{*found} : std::nullopt;
}

// ── written and read ─────────────────────────────────────────────────

Json to_json(const Track& t) {
    return Json{{"content", t.content}, {"standing", standing_name(t.standing)}, {"passed", t.passed},   {"failed", t.failed},
                {"solved", t.solved},   {"unsolved", t.unsolved},                {"in_a_row", t.in_a_row}, {"used", t.used}};
}

Json to_json(const Kept& kept) {
    const auto& s = kept.skill;
    Json out {{"name", s.name},
              {"version", s.version},
              {"of", kept.agent.empty() ? std::string{"system"} : std::format("agent/{}", kept.agent)},
              {"description", s.description},
              {"standing", standing_name(kept.track.standing)},
              {"effect", openas::name(s.effect)},
              {"runs", s.runs},
              {"checks", s.checks},
              {"at", kept.at.string()},
              {"record", {{"passed", kept.track.passed}, {"failed", kept.track.failed}, {"solved", kept.track.solved}, {"unsolved", kept.track.unsolved}}}};
    if (!s.problems.empty()) out["problems"] = s.problems;
    if (!s.verbs.empty()) out["verbs"] = s.verbs;
    if (!s.places.empty()) out["places"] = s.places;
    if (kept.track.used != 0) out["used"] = kept.track.used;
    return out;
}

std::string track_of(std::string_view agent, std::string_view name) {
    return agent.empty() ? std::string{name} : std::format("{}/{}", agent, name);
}

Tracks read_tracks(std::string_view text) {
    Tracks     out;
    const auto all = read_json(text);
    if (!all.is_object()) return out;
    for (auto it = all.begin(); it != all.end(); ++it) {
        const auto& one = it.value();
        try {
            const auto said = std::ranges::find(kStandings, one.at("standing").get<std::string>());
            if (said == std::end(kStandings)) continue;
            out[it.key()] = {.content  = one.value("content", std::string{}),
                        .standing = static_cast<Standing>(said - std::begin(kStandings)),
                        .passed   = one.value("passed", std::uint32_t{0}),
                        .failed   = one.value("failed", std::uint32_t{0}),
                        .solved   = one.value("solved", std::uint32_t{0}),
                        .unsolved = one.value("unsolved", std::uint32_t{0}),
                        .in_a_row = one.value("in_a_row", std::uint32_t{0}),
                        .used     = one.value("used", std::int64_t{0})};
        } catch (const Json::exception&) {
        }
    }
    return out;
}

std::string written(const Tracks& tracks) {
    Json out = Json::object();
    for (const auto& [key, track] : tracks) out[key] = to_json(track);
    return out.dump(2) + "\n";
}

// ── the content ──────────────────────────────────────────────────────

std::expected<Files, Problems> files_of_skill(const std::filesystem::path& directory) { return bytes_of(directory); }

std::expected<std::string, Problems> content_of(const std::filesystem::path& directory) {
    return bytes_of(directory).transform(digest_of_files);
}

std::optional<std::string> secret_in(const Files& files, System& system) {
    for (const auto& [file, text] : files) {
        const auto told = system.without_secrets(text);
        if (told == text) continue;
        const auto first = std::ranges::mismatch(text, told).in1;
        return std::format("{}, line {}", file, 1 + std::ranges::count(text.begin(), first, '\n'));
    }
    return std::nullopt;
}

// ── where they are ───────────────────────────────────────────────────

std::string index_of(std::string_view agent) { return agent.empty() ? std::string{"skills"} : std::format("skills-{}", agent); }

std::filesystem::path recipe_in(const std::filesystem::path& index, std::string_view name) {
    return index / "pkgs" / name.substr(0, 1) / std::format("{}.lua", name);
}

std::vector<std::string> skills_in(const std::filesystem::path& index) {
    std::vector<std::string> out;
    if (!real_directory(index)) return out;
    std::error_code none;
    for (const auto& one : std::filesystem::directory_iterator{index, none})
        if (auto name = one.path().filename().string(); is_skills_name(name) && real_directory(one.path())) out.push_back(std::move(name));
    std::ranges::sort(out);
    return out;
}

std::expected<Kept, Problems> kept_in(const Home& home, std::string_view agent, std::string_view name, const Tracks& tracks) {
    if (!is_skills_name(name) || (!agent.empty() && !is_agents_name(agent))) return refused(std::string{name}, "is no name of a skill");
    const auto index = home.skills(agent);
    if (!real_directory(index) || !is_there(index / name)) return refused(std::string{name}, "is no skill here");
    auto read = read_in(index / name, name);
    if (!read) {
        for (auto& p : read.error()) p.where = std::format("{}: {}", track_of(agent, name), p.where);
        return std::unexpected(std::move(read.error()));
    }
    const auto known = tracks.find(track_of(agent, name));
    return Kept{std::move(read->skill), std::string{agent}, index / name, of_content(known == tracks.end() ? Track{} : known->second, read->content)};
}

std::vector<Kept> seen_by(const Home& home, std::string_view agent, const Tracks& tracks, Problems& unread) {
    std::vector<Kept>     out;
    std::set<std::string> names;
    for (const auto whose : {agent, std::string_view{}}) {
        for (const auto& name : skills_in(home.skills(whose))) {
            if (!names.insert(name).second) continue;
            if (auto kept = kept_in(home, whose, name, tracks)) out.push_back(std::move(*kept));
            else unread.append_range(kept.error());
        }
        if (whose.empty()) break;
    }
    return out;
}

std::string recipe_of(const Skill& skill, const std::filesystem::path& directory, std::string_view content) {
    // xlings installs a version anew when its recipe's revision is another: the revision is told by the content.
    std::uint32_t revision = 0;
    std::from_chars(content.data(), content.data() + std::min<std::size_t>(content.size(), 8), revision, 16);
    revision &= 0x7fff'ffffu;
    const auto entry = std::format(R"lua({{ ["latest"] = {{ ref = {0} }}, [{0}] = {{ revision = {1} }} }})lua", in_quotes(skill.version), revision);
    std::string out = std::format("-- Written from the skill's directory, and anew when that is.\n"
                                  "package = {{\n"
                                  "    spec = \"3\",\n"
                                  "    name = {},\n"
                                  "    description = {},\n"
                                  "    type = \"script\",\n",
                                  in_quotes(skill.name), in_quotes(skill.description));
    if (skill.runs) out += std::format("    programs = {{ {} }},\n", in_quotes(skill.name));
    out += std::format("    xpm = {{\n        linux = {0},\n        macosx = {0},\n    }},\n}}\n\n", entry);
    out += "import(\"xim.libxpkg.fs\")\n"
           "import(\"xim.libxpkg.path\")\n"
           "import(\"xim.libxpkg.pkginfo\")\n";
    if (skill.runs) out += "import(\"xim.libxpkg.xvm\")\n";
    out += std::format("\nfunction install()\n"
                       "    local skill = path.join(pkginfo.install_dir(), \"skill\")\n"
                       "    fs.remove(skill)\n"
                       "    fs.mkdir(pkginfo.install_dir())\n"
                       "    fs.copy({}, skill, {{ replace = true }})\n",
                       in_quotes(directory.generic_string()));
    if (skill.runs) out += "    fs.chmod(path.join(skill, \"run\"), \"755\")\n";
    out += "    return true\nend\n";
    if (skill.runs)
        out += std::format("\nfunction config()\n    xvm.add({0}, {{ file = \"skill/run\" }})\n    return true\nend\n"
                           "\nfunction uninstall()\n    xvm.remove({0})\n    return true\nend\n",
                           in_quotes(skill.name));
    return out;
}

// ── made, shared, removed ────────────────────────────────────────────

std::expected<void, Problems> write_skill(const Files& all, const std::filesystem::path& directory) {
    std::error_code wrong;
    std::filesystem::create_directories(directory, wrong);
    if (wrong) return refused(directory.string(), wrong.message());
    for (const auto& [name, bytes] : all) {
        const auto at = directory / name;
        if (const auto wrote = write_file(at, bytes); !wrote) return refused(at.string(), wrote.error());
        if (name == "run" || name == "check")
            if (const auto set = to_be_started(at); !set) return refused(at.string(), set.error());
    }
    return {};
}

std::expected<void, Problems> write_recipe(const std::filesystem::path& index, std::string_view name, const std::filesystem::path& lies) {
    const auto read = read_in(index / name, name);
    if (!read) return {};
    if (auto made = made_index(index, name); !made) return made;
    const auto at = recipe_in(index, name);
    if (const auto wrote = write_file(at, recipe_of(read->skill, std::filesystem::absolute(lies / name), read->content)); !wrote) return refused(at.string(), wrote.error());
    return {};
}

std::expected<std::string, Problems> make_skill(const std::filesystem::path& index, const Draft& draft, bool replace) {
    const std::string head = draft.how.starts_with("---\n")
                                 ? draft.how
                                 : std::format("---\nname: {}\ndescription: {}\n---\n\n{}\n", draft.name, in_quotes(draft.description), draft.how);
    const std::string toml = draft.toml.empty() ? std::string{"version = \"1\"\n"} : draft.toml;
    return put_in(index, draft.name, replace, [&](const std::filesystem::path& into) -> std::expected<void, Problems> {
        const auto put = [&](const char* name, const std::string& text) -> std::expected<void, Problems> {
            if (const auto wrote = write_file(into / name, text); !wrote) return refused(name, wrote.error());
            return {};
        };
        std::expected<void, Problems> out = put("SKILL.md", head);
        if (out) out = put("skill.toml", toml);
        if (out && draft.run) out = put("run", *draft.run);
        if (out && draft.check) out = put("check", *draft.check);
        return out;
    });
}

std::expected<std::string, Problems> share_skill(const std::filesystem::path& from, std::string_view name, const std::filesystem::path& to, bool replace) {
    if (!is_skills_name(name) || !real_directory(from) || !is_there(from / name)) return refused(std::string{name}, "is no skill here");
    return put_in(to, name, replace, [&](const std::filesystem::path& into) -> std::expected<void, Problems> {
        const auto names = files_of(from / name);
        if (!names) return std::unexpected(names.error());
        std::size_t bytes = 0;
        for (const auto& file : *names) {
            std::error_code wrong;
            bytes += std::filesystem::file_size(from / name / file, wrong);
            if (wrong || bytes > kSkillBytes) return refused(file, wrong ? wrong.message() : std::format("a skill has at most {} bytes", kSkillBytes));
            std::filesystem::create_directories((into / file).parent_path(), wrong);
            if (const auto copied = disk::copy_file(from / name / file, into / file, false); !copied) return refused(file, copied.error().message());
        }
        return {};
    });
}

std::expected<void, Problems> remove_skill(const std::filesystem::path& index, std::string_view name) {
    if (!is_skills_name(name) || !real_directory(index) || !is_there(index / name)) return refused(std::string{name}, "is no skill here");
    std::error_code wrong;
    // The recipe first: none of it is installed once it is on its way out.
    if (real_directory(index / "pkgs") && real_directory(recipe_in(index, name).parent_path())) std::filesystem::remove(recipe_in(index, name), wrong);
    if (wrong) return refused(recipe_in(index, name).string(), wrong.message());
    const auto out = aside(index, name);
    if (!out) return std::unexpected(out.error());
    if (const auto moved = disk::rename(index / name, *out / "gone"); !moved) return refused((index / name).string(), moved.error().message());
    std::filesystem::remove_all(*out, wrong);
    if (wrong) return refused(out->string(), wrong.message());
    return {};
}

}  // namespace luban::agentsys
