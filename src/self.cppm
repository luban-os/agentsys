// luban.agentsys.self: the self of an agent (docs/self.md, openself 0.1): a number that is its own for good, where it
// comes from, and a history that is only ever added to, each line saying which one it follows. Its memory and its skills
// go with it. Its name may change and its body be another; what does not go on from its last line is not it.
export module luban.agentsys.self;

import std;
export import luban.agentsys.home;
export import luban.agentsys.system;

export namespace luban::agentsys {

inline constexpr std::string_view kOpenself = "0.1";

// A line of a history. It says what changed, by number and name; what was said or done is kept elsewhere.
struct Entry {
    enum class Kind : std::uint8_t {
        fact,       // the system saw it
        meaning     // the agent made it so
    };
    std::uint64_t n { 0 };
    std::string   before;    // the SHA-256 of the line before; of the first one, of `self.json`
    std::int64_t  when { 0 };
    Kind          kind { Kind::fact };
    std::string   what;      // a word: `made`, `learnt`, `forgot`, `skill`, `forked`, `renamed`
    Json          with;      // an object
};

struct Self {
    std::string        number;                // 32 hexadecimal digits
    std::string        origin;                // `made`, `forked`, `brought`
    std::string        parent, parent_tip;    // of one that was forked: whose number, and how far that had come
    std::string        by;
    std::int64_t       when { 0 };
    std::vector<Entry> history;
    std::string        tip;                   // the SHA-256 of the last line

    std::string name() const;    // as the history says it was called last
};

// A self from the text of its `self.json` and of its history: every line follows the one before, or it is said which does
// not. A last line without its end was never written, and is left out.
Result<Self> read_self(std::string_view head, std::string_view history);

// What a fork takes along of what its parent learnt and can do: nothing, unless said.
struct Passing {
    bool                     all { false };
    std::vector<std::string> words;    // what is about these
};

// A self that was given, read whole: what is asked about it, and what is put here after that, is this.
struct Given {
    std::string                from;                   // the directory
    Self                       self;
    std::string                head, history;
    std::optional<std::string> memory, definition;
    std::vector<std::string>   program;                // the one its definition names
    std::map<std::string, std::map<std::string, std::string, std::less<>>> skills;    // their files, by the skills' names
    std::vector<std::string>   left_out;               // the skills it had besides, which could not be given

    std::string digest() const;    // the SHA-256 of all of it
};
// The whole of its history follows line by line, and all of it reads, or it is said what does not. Nothing is followed
// through a link: what is brought is what lies there.
Result<Given> read_given(const std::filesystem::path& directory);

// The name an agent that was brought is under, and whether anything came: what is here already is not brought again.
struct Brought {
    std::string name;
    bool        anew { false };
    bool        further { false };    // what is here went on from where what was brought ends
    Problems    left_out {};          // of each skill that could not be given, what that means here
};

// How what is brought takes the place of what is here: name by name, one step after another. A case takes the exchange
// away, and ends the process after any step.
struct Steps {
    bool                  exchanges { true };    // two names change places in one step where the system can
    std::function<void()> taken {};              // after each step
};

// The selves of a system's agents. A program has one: what a self is made of is changed through it, or while it is held.
class Selves {
public:
    // A replacement that another was ended in is finished before anything else is asked of it.
    Selves(Home home, System& system, Steps steps = {});

    const Home& home() const { return home_; }
    System&     system() const { return system_; }
    // Held while something of a self is read to be written again.
    std::unique_lock<std::recursive_mutex> hold() const { return std::unique_lock{lock_}; }

    // The self of an agent; one that has none yet gets one, made `by`.
    Result<Self> of(std::string_view name, std::string_view by = "system");
    // Refuses where the history of an agent cannot be added to, before a change is made that it would have to say.
    Result<void> ready(std::string_view name);
    // One line more. Whatever it says goes through `System::without_secrets` first: a history is never changed after.
    Result<void> add(std::string_view name, Entry::Kind kind, std::string_view what, Json with);
    // Another self, forked from where the parent's is now. Private lessons never go. What the new one is for, and what it
    // may do, is not said here.
    Result<Self> fork(std::string_view parent, std::string_view name, const Passing& passing, std::string_view by);
    // The whole self, into an empty or missing directory; and of each skill that is left out of it, why. The directory
    // says which those are.
    Result<Problems> give(std::string_view name, const std::filesystem::path& directory);
    // A self that was given. One that is not here is put under its name, or `name`, which has to be said for the one that
    // looks after the system; one that is here is replaced only by what goes on from here. Nothing of it acts by itself:
    // where its program runs, and that it is always there, is not brought.
    Result<Brought> bring(const Given& given, std::string_view by, std::string_view name = {});
    // An agent was removed: what is left beside it of a replacement goes too, and none of it comes back to another of
    // that name.
    void removed(std::string_view name);

private:
    Home                         home_;
    System&                      system_;
    Steps                        steps_;
    mutable std::recursive_mutex lock_;
};

}  // namespace luban::agentsys

module :private;

import nlohmann.json;
import luban.agentsys.identity;
import luban.agentsys.memory;
import luban.agentsys.skills;
import luban.agentsys.written;
import luban.sha.sha256;
import mcpplibs.os.fs;
import mcpplibs.os.random;

namespace luban::agentsys {

namespace {

namespace fs   = std::filesystem;
namespace disk = mcpplibs::os::fs;

constexpr std::string_view kHead = "self.json", kHistory = "history";
constexpr std::string_view kLeftOut = "left-out.json";    // the skills a self has and that are not with it: `{"skills": [<name>…]}`
constexpr std::string_view kKinds[]   = {"fact", "meaning"};
constexpr std::string_view kOrigins[] = {"made", "forked", "brought"};
// What in an agent's directory is its self. All else there is its definition, or its body's, and stays where it is.
constexpr std::string_view kOfASelf[] = {"self", "memory.json", "skills"};
// The order in which what was built takes its place: all that goes with the self before the self.
constexpr std::string_view kInOrder[] = {"skills", "memory.json", "agent.toml", "self"};

bool is_hex(std::string_view text, std::size_t size) { return text.size() == size && text.find_first_not_of("0123456789abcdef") == text.npos; }

std::string written_entry(const Entry& e) {
    const Json line {{"n", e.n}, {"before", e.before}, {"when", e.when}, {"kind", kKinds[std::to_underlying(e.kind)]}, {"what", e.what}, {"with", e.with}};
    return line.dump(-1, ' ', false, Json::error_handler_t::replace);
}

std::optional<Entry> read_entry(std::string_view line) {
    const auto json = read_json(line);
    if (!json.is_object()) return std::nullopt;
    try {
        const auto kind = std::ranges::find(kKinds, json.at("kind").get<std::string>());
        Entry out {.n = json.at("n").get<std::uint64_t>(), .before = json.at("before").get<std::string>(), .when = json.at("when").get<std::int64_t>(),
                   .kind = Entry::Kind::fact, .what = json.at("what").get<std::string>(), .with = json.at("with")};
        if (kind == std::end(kKinds) || out.what.empty() || !out.with.is_object()) return std::nullopt;
        out.kind = static_cast<Entry::Kind>(kind - std::begin(kKinds));
        return out;
    } catch (const Json::exception&) {
        return std::nullopt;
    }
}

// The history as far as its lines have ended.
std::string_view whole_lines(std::string_view history) { return history.substr(0, history.rfind('\n') + 1); }

// The text of `self.json` as its digest is taken: the names in order and nothing between.
std::string canonical(std::string_view head) { return nlohmann::json::parse(head).dump(); }

// The two files of a self, and what they say.
struct Stored {
    std::string head, history;
    Self        self;
};

Result<std::string> text_of_file(const fs::path& file) {
    auto text = read_file(file);
    if (!text) return refused(file.string(), text.error());
    if (!*text) return refused(file.string(), "is not there");
    return std::move(**text);
}

Result<Stored> stored_in(const fs::path& directory) {
    auto head = text_of_file(directory / kHead);
    if (!head) return std::unexpected(head.error());
    auto history = text_of_file(directory / kHistory);
    if (!history) return std::unexpected(history.error());
    auto self = read_self(*head, *history);
    if (!self) {
        for (auto& p : self.error()) p.where = std::format("{}: {}", directory.string(), p.where);
        return std::unexpected(std::move(self.error()));
    }
    return Stored{std::move(*head), std::move(*history), std::move(*self)};
}

Result<void> put(const fs::path& file, std::string_view text) {
    if (const auto wrote = write_file(file, text); !wrote) return refused(file.string(), std::format("cannot be written: {}", wrote.error()));
    return {};
}

Result<std::string> new_number() {
    auto number = mcpplibs::os::random::hex(16);
    if (!number) return refused("a number for a self", number.error().message());
    return std::move(*number);
}

Json new_head(std::string_view number, std::string_view origin, std::string_view by) {
    return Json{{"openself", kOpenself}, {"number", number}, {"origin", origin}, {"by", by}, {"when", now()}};
}

// A new self: its head, and the line that says it was made, and what it was called.
Result<void> write_new_self(const fs::path& directory, const Json& head, Json with) {
    const auto text = head.dump(2, ' ', false, Json::error_handler_t::replace) + "\n";
    const Entry first {.n = 1, .before = luban::sha256::hex(canonical(text)), .when = head.at("when").get<std::int64_t>(), .kind = Entry::Kind::fact, .what = "made", .with = std::move(with)};
    if (auto done = put(directory / kHead, text); !done) return done;
    return put(directory / kHistory, written_entry(first) + "\n");
}

bool there(const fs::path& at) {
    std::error_code none;
    return fs::exists(fs::symlink_status(at, none));
}

// The directories that are beside the agents of what was being built for one, or replaced.
std::vector<fs::path> left_beside(const Home& home, std::string_view name) {
    const auto            begins = std::format(".{}.", name);
    std::vector<fs::path> out;
    std::error_code       none;
    for (const auto& one : fs::directory_iterator{home.agents(), none})
        if (one.path().filename().string().starts_with(begins)) out.push_back(one.path());
    return out;
}

// Where a part was moved aside for the new one, and the process ended before that was there, the new one takes the
// place where it stands whole, and else the old one comes back. This is done before anything else is made of the agent:
// one of the two is always found. Under the lock.
Result<void> finish_replacing(const Home& home, std::string_view name) {
    std::error_code none;
    if (!fs::is_directory(home.agent(name), none)) return {};
    for (const auto& left : left_beside(home, name)) {
        bool begun = false;
        for (const auto part : kOfASelf) {
            const auto at = home.agent(name) / part, old = left / std::format("{}.was", part), anew = left / part;
            if (!there(old)) continue;
            begun = true;
            if (there(at)) continue;
            const bool whole = there(anew) && (part != "self" || stored_in(anew));
            if (const auto moved = disk::rename(whole ? anew : old, at, false); !moved) return refused(at.string(), moved.error().message());
        }
        if (begun) fs::remove_all(left, none);    // each part is in its place
    }
    return {};
}

// The self of an agent as it is on the disk; one is made where there is none. Under the lock.
Result<Stored> stored_of(const Home& home, System& system, std::string_view name, std::string_view by) {
    if (!is_agents_name(name)) return refused(std::format("agent {}", name), "is no name of an agent");
    if (const auto done = finish_replacing(home, name); !done) return std::unexpected(done.error());
    const auto      at = home.self(name);
    std::error_code wrong;
    const auto      type = fs::symlink_status(at, wrong).type();
    if (type == fs::file_type::none) return refused(at.string(), wrong.message());
    if (type != fs::file_type::not_found) return stored_in(at);
    if (!is_agent(home, name)) return refused(std::format("agent {}", name), std::string{kNotThere});
    const auto number = new_number();
    if (!number) return std::unexpected(number.error());
    // Whole or not at all.
    const auto built = home.agent(name) / ".self.new";
    fs::remove_all(built, wrong);
    if (auto done = write_new_self(built, new_head(*number, "made", system.without_secrets(by)), Json{{"name", name}}); !done) return std::unexpected(done.error());
    if (const auto moved = disk::rename(built, at); !moved) return refused(at.string(), moved.error().message());
    if (const auto synced = disk::sync(home.agent(name)); !synced) return refused(at.string(), synced.error().message());
    return stored_in(at);
}

// Every text in it as it may be told.
Json cleaned(System& system, Json json) {
    if (json.is_string()) return system.without_secrets(json.get_ref<const std::string&>());
    if (json.is_structured())
        for (auto& one : json) one = cleaned(system, std::move(one));
    return json;
}

// A directory beside the agents to build in; its name begins with a dot, so that it is none of them.
Result<fs::path> aside(const Home& home, std::string_view name) {
    std::error_code wrong;
    fs::create_directories(home.agents(), wrong);
    // What one that was ended left there is a copy, or was replaced, once nothing of the agent is only there.
    if (const auto done = finish_replacing(home, name); !done) return std::unexpected(done.error());
    for (const auto& one : left_beside(home, name)) fs::remove_all(one, wrong);
    wrong.clear();
    for (int n = 0; n < 100 && !wrong; ++n)
        if (auto at = home.agents() / std::format(".{}.{}.{}", name, now(), n); fs::create_directory(at, wrong)) return at;
    return refused(home.agents().string(), wrong ? wrong.message() : "has no name free for a directory to work in");
}

bool has_of_a_self(const Home& home, std::string_view name) {
    return std::ranges::any_of(kOfASelf, [&](std::string_view part) { return there(home.agent(name) / part); });
}

// What was built takes the place of the agent's directory in one step where there is none. Where there is one, only what is
// of the self is replaced, part by part, and the self itself last: ended between two, the agent is who it was, with all
// that is its body's, and bringing the same again does the rest.
Result<void> put_in_place(const Home& home, std::string_view name, const fs::path& built, const Steps& steps) {
    const auto      to = home.agent(name);
    std::error_code wrong;
    const auto      type = fs::symlink_status(to, wrong).type();
    const auto      drop = [&](std::string why) {
        // What is not back in its place is all there is of it, and stays until it is.
        if (finish_replacing(home, name)) fs::remove_all(built, wrong);
        return refused(to.string(), std::move(why));
    };
    const auto step = [&](auto moved) {
        if (moved && steps.taken) steps.taken();
        return moved;
    };
    if (type == fs::file_type::not_found) {
        if (const auto moved = step(disk::rename(built, to, false)); !moved) return drop(moved.error().message());
        return {};
    }
    if (type != fs::file_type::directory) return drop("is a link, or no directory");
    for (const auto part : kInOrder) {
        const auto anew = built / part, old = to / part;
        if (!there(anew) || (part == "agent.toml" && there(old))) continue;    // a definition that is here stays
        const auto kept = built / std::format("{}.was", part);
        if (there(old)) {
            // Where two names cannot be swapped in one step, the old one is moved aside first.
            if (steps.exchanges && step(disk::exchange(anew, old))) continue;
            if (const auto moved = step(disk::rename(old, kept, false)); !moved) return drop(moved.error().message());
        }
        if (const auto moved = step(disk::rename(anew, old, false)); !moved) return static_cast<void>(disk::rename(kept, old, false)), drop(moved.error().message());
    }
    fs::remove_all(built, wrong);
    return {};
}

// ── what goes with a fork, and with what is brought ──────────────────

// A skill of one directory of skills, into another that is built beside where it will lie.
Result<void> copy_skill(const fs::path& from, const fs::path& into, std::string_view name, const fs::path& lies) {
    const auto files = files_of_skill(from / name);
    if (!files) return std::unexpected(files.error());
    if (auto done = write_skill(*files, into / name); !done) return done;
    return write_recipe(into, name, lies);
}

// Never a private lesson. For words, those that fit as `recall` would find them; with all, also the cases that are over,
// as what was lived through and is judged no more.
Result<void> pass_memory(const Home& home, std::string_view parent, const Passing& passing, const fs::path& built) {
    const auto file = home.memory(parent);
    const auto text = read_file(file);
    if (!text) return refused(file.string(), text.error());
    if (!*text) return {};
    auto book = parse_book(**text);
    if (!book) return refused(file.string(), "does not read", "put it right, or move it away");
    auto& lessons = book->lessons;
    std::erase_if(lessons, [](const Lesson& l) { return l.is_private; });
    if (passing.all) {
        std::erase_if(book->cases, [](const Case& c) { return c.done == 0; });
        for (auto& c : book->cases) c.judged = true;
    } else {
        lessons = best(lessons, {.words = passing.words, .verb = {}, .place = {}, .print = {}}, now(), lessons.size());
        std::ranges::sort(lessons, {}, &Lesson::id);
        book->cases.clear();
    }
    return put(built / "memory.json", written(*book));
}

Result<void> pass_skills(const Home& home, std::string_view parent, std::string_view name, const Passing& passing, const fs::path& built) {
    const auto from  = home.skills(parent);
    auto       names = skills_in(from);
    if (!passing.all) {
        std::vector<Kept> kept;
        for (const auto& one : names)
            if (auto skill = kept_in(home, parent, one, {})) kept.push_back(std::move(*skill));
        names = fitting(kept, {.words = passing.words, .verb = {}, .place = {}, .print = {}}, kept.size())
                | std::views::transform([](const Kept& k) { return k.skill.name; }) | std::ranges::to<std::vector>();
    }
    for (const auto& one : names)
        if (auto done = copy_skill(from, built / "skills", one, home.skills(name)); !done) return done;
    return {};
}

// One that is here and was left out of what was given stays: that it did not come says nothing of it. Any other that is
// here and did not come was removed there, and is here no more.
Result<void> bring_skills(const Given& given, const fs::path& into, const fs::path& lies) {
    for (const auto& [name, files] : given.skills) {
        if (auto done = write_skill(files, into / name); !done) return done;
        if (auto done = write_recipe(into, name, lies); !done) return done;
    }
    for (const auto& name : skills_in(lies))
        if (!given.skills.contains(name) && std::ranges::contains(given.left_out, name))
            if (auto done = copy_skill(lies, into, name, lies); !done) return done;
    return {};
}

// The names of the skills that a self has and that are not with it; none where nothing says so.
Result<std::vector<std::string>> read_left_out(const fs::path& directory) {
    const auto file = directory / kLeftOut;
    const auto text = read_file(file);
    if (!text) return refused(file.string(), text.error());
    std::vector<std::string> out;
    if (!*text) return out;
    const auto json   = read_json(**text);
    const auto skills = json.is_object() ? json.find("skills") : json.end();
    if (!json.is_object() || skills == json.end() || !skills->is_array()) return refused(file.string(), "does not read");
    for (const auto& one : *skills) {
        if (!one.is_string() || !is_skills_name(one.get<std::string>())) return refused(file.string(), std::format("names what is no skill: {}", one.dump()));
        out.push_back(one.get<std::string>());
    }
    return out;
}

Result<void> put_left_out(const fs::path& directory, const std::vector<std::string>& names) {
    if (names.empty()) return {};
    return put(directory / kLeftOut, Json{{"skills", names}}.dump() + "\n");
}

// Of a definition that was written elsewhere: what the agent is for, its program, and how often it looks around. Where
// it runs, what it is given there, and that it is always there, is said on the system it comes to; of the one that looks
// after this system, its program as well.
Result<std::string> definition_brought(std::string_view name, const Given& given) {
    Written said {*given.definition};
    Said    kept {.purpose = said.word("purpose"), .in = {}, .when = {}, .tick = said.word("tick"), .program = {}};
    said.leave_the_rest();
    if (name != kAdmin && !given.program.empty()) kept.program = given.program;
    return with_said({}, kept);
}

// The name under which a number is here; nothing where it is not. A head that cannot be read may be that number's.
Result<std::optional<std::string>> name_here(const Home& home, std::string_view number) {
    for (const auto& name : agents_of(home)) {
        if (const auto done = finish_replacing(home, name); !done) return std::unexpected(done.error());
        const auto file = home.self(name) / kHead;
        const auto text = read_file(file);
        if (!text) return refused(file.string(), text.error());
        if (!*text) continue;
        const auto head  = read_json(**text);
        const bool reads = head.is_object() && head.contains("number") && head["number"].is_string();
        if (!reads) return refused(file.string(), "does not read", "put it right, or move it away");
        if (head["number"].get<std::string>() == number) return std::optional{name};
    }
    return std::optional<std::string>{};
}

// ── given ────────────────────────────────────────────────────────────

// Texts without secrets, and skills as they are or not at all; the head and the history as they are, for the chain
// rests on their bytes. The head comes last, so that what was not given whole is no self.
Result<Problems> write_given(const Home& home, System& system, std::string_view name, const Stored& stored, const fs::path& to) {
    Problems left;
    const auto memory = read_file(home.memory(name));
    if (!memory) return refused(home.memory(name).string(), memory.error());
    if (*memory) {
        const auto book = read_json(**memory);
        if (!book.is_object()) return refused(home.memory(name).string(), "does not read", "put it right, or move it away");
        if (auto done = put(to / "memory.json", cleaned(system, book).dump(-1, ' ', false, Json::error_handler_t::replace)); !done) return std::unexpected(done.error());
    }
    const auto here     = skills_in(home.skills(name));
    auto       left_out = read_left_out(home.self(name));
    if (!left_out) return std::unexpected(left_out.error());
    std::erase_if(*left_out, [&](const std::string& one) { return std::ranges::contains(here, one); });
    for (const auto& one : *left_out) left.push_back({std::format("skill {}", one), "is not in it: this self was brought here without it", {}});
    for (const auto& one : here) {
        auto files = files_of_skill(home.skills(name) / one);
        if (!files) return std::unexpected(files.error());
        if (const auto where = secret_in(*files, system)) {
            left.push_back({std::format("skill {}", one), std::format("is left out: what looks like a secret is in its {}", *where), "let it read the secret where it is kept"});
            left_out->push_back(one);
        } else if (auto done = write_skill(*files, to / "skills" / one); !done)
            return std::unexpected(done.error());
    }
    if (auto done = put_left_out(to, *left_out); !done) return std::unexpected(done.error());
    const auto definition = read_file(home.definition(name));
    if (!definition) return refused(home.definition(name).string(), definition.error());
    if (*definition)
        if (auto done = put(to / "agent.toml", system.without_secrets(**definition)); !done) return std::unexpected(done.error());
    if (auto done = put(to / kHistory, whole_lines(stored.history)); !done) return std::unexpected(done.error());
    return put(to / kHead, stored.head).transform([&] { return std::move(left); });
}

// What was given, as the directory of an agent is, to lie at `name`'s.
Result<void> write_brought(const Home& home, const Given& given, std::string_view history, std::string_view name, const fs::path& built) {
    if (auto done = put(built / "self" / kHead, given.head); !done) return done;
    if (auto done = put(built / "self" / kHistory, history); !done) return done;
    // What is here gets something that takes its place, if an empty one: nothing is moved away that has nothing to
    // follow it, so that a replacement that was ended can always be finished.
    std::error_code none;
    if (given.memory || there(home.memory(name)))
        if (auto done = put(built / "memory.json", given.memory ? *given.memory : written(Book{})); !done) return done;
    if (there(home.skills(name))) fs::create_directories(built / "skills", none);
    if (auto done = bring_skills(given, built / "skills", home.skills(name)); !done) return done;
    const auto have = skills_in(built / "skills");
    if (auto done = put_left_out(built / "self", given.left_out | std::views::filter([&](const auto& one) { return !std::ranges::contains(have, one); }) | std::ranges::to<std::vector>()); !done) return done;
    // A definition that is here was written here, and stays.
    if (!given.definition || fs::exists(home.definition(name), none)) return {};
    return definition_brought(name, given).and_then([&](const std::string& toml) { return put(built / "agent.toml", toml); });
}

}  // namespace

std::string Self::name() const {
    for (const auto& e : history | std::views::reverse) {
        if (e.what != "made" && e.what != "renamed") continue;
        if (const auto it = e.with.find("name"); it != e.with.end() && it->is_string()) return it->get<std::string>();
    }
    return {};
}

Result<Self> read_self(std::string_view head, std::string_view history) {
    if (!read_json(head).is_object()) return refused("self.json", "does not read");
    const auto json = nlohmann::json::parse(head, nullptr, false);
    Self out;
    try {
        if (const auto version = json.at("openself").get<std::string>(); version != kOpenself)
            return refused("self.json", std::format("is openself {}, and {} is what is read here", version, kOpenself));
        out.number = json.at("number").get<std::string>();
        out.origin = json.at("origin").get<std::string>();
        out.by     = json.at("by").get<std::string>();
        out.when   = json.at("when").get<std::int64_t>();
        if (out.origin == "forked") {
            out.parent     = json.at("parent").at("number").get<std::string>();
            out.parent_tip = json.at("parent").at("tip").get<std::string>();
        }
    } catch (const nlohmann::json::exception&) {
        return refused("self.json", "does not say all of openself, number, origin, by and when (and of a fork its parent)");
    }
    if (!is_hex(out.number, 32)) return refused("self.json", "has a number that is not 32 hexadecimal digits");
    if (!std::ranges::contains(kOrigins, out.origin)) return refused("self.json", std::format("has the origin `{}`", out.origin), "made, forked, brought");
    out.tip = luban::sha256::hex(json.dump());
    for (std::size_t from = 0, end = 0; (end = history.find('\n', from)) != history.npos; from = end + 1) {
        const auto line  = history.substr(from, end - from);
        const auto n     = out.history.size() + 1;
        auto       entry = read_entry(line);
        if (!entry) return refused(std::format("history line {}", n), "does not read");
        if (entry->n != n || entry->before != out.tip)
            return refused(std::format("history line {}", n), std::format("does not follow from {}", n == 1 ? std::string{"self.json"} : std::format("line {}", n - 1)),
                           "a history is only ever added to: something in it was changed, removed or put in");
        out.tip = luban::sha256::hex(line);
        out.history.push_back(std::move(*entry));
    }
    if (out.history.empty()) return refused("history", "has no line, and a self has the one that says it was made");
    return out;
}

std::string Given::digest() const {
    // Each part with its length, so that no two of them read as others.
    std::string all;
    const auto  add = [&](std::string_view part) { all += std::format("{}:{}\n", part.size(), part); };
    add(head), add(history), add(memory.value_or("")), add(definition.value_or(""));
    for (const auto& [name, files] : skills) {
        add(name);
        for (const auto& [file, text] : files) add(file), add(text);
        add({});
    }
    for (const auto& name : left_out) add(name);
    return luban::sha256::hex(all);
}

Result<Given> read_given(const std::filesystem::path& directory) {
    std::error_code wrong;
    for (const std::string_view name : {kHead, kHistory, kLeftOut, std::string_view{"memory.json"}, std::string_view{"skills"}, std::string_view{"agent.toml"}})
        if (fs::is_symlink(directory / name, wrong)) return refused((directory / name).string(), "is a link, and what is brought is brought as it lies there");
    auto stored = stored_in(directory);
    if (!stored) return std::unexpected(stored.error());
    Given out {.from = plain(directory), .self = std::move(stored->self), .head = std::move(stored->head), .history = std::string{whole_lines(stored->history)}, .memory = {}, .definition = {}, .program = {}, .skills = {}, .left_out = {}};
    for (const auto& [name, into] : {std::pair{"memory.json", &out.memory}, std::pair{"agent.toml", &out.definition}}) {
        auto text = read_file(directory / name);
        if (!text) return refused((directory / name).string(), text.error());
        *into = std::move(*text);
    }
    if (out.memory && !parse_book(*out.memory)) return refused((directory / "memory.json").string(), "does not read");
    auto left_out = read_left_out(directory);
    if (!left_out) return std::unexpected(left_out.error());
    out.left_out = std::move(*left_out);
    if (out.definition) {
        const auto is = read_identity("given", *out.definition);
        if (!is) {
            auto problems = is.error();
            for (auto& p : problems) p.where = std::format("{}: {}", (directory / "agent.toml").string(), p.where);
            return std::unexpected(std::move(problems));
        }
        out.program = is->program;
    }
    // All that is among the skills is one, or nothing is brought: none is left behind unsaid.
    const auto from = directory / "skills";
    if (fs::symlink_status(from, wrong).type() == fs::file_type::not_found) return out;
    const auto names = skills_in(from);
    wrong.clear();
    for (const auto& one : fs::directory_iterator{from, wrong})
        if (const auto file = one.path().filename().string(); file != "pkgs" && !std::ranges::contains(names, file))
            return refused(one.path().string(), "is no skill: a link, or no directory with a skill's name");
    if (wrong) return refused(from.string(), wrong.message());
    for (const auto& name : names) {
        auto files = files_of_skill(from / name);
        if (!files) return std::unexpected(files.error());
        out.skills.emplace(name, std::move(*files));
    }
    return out;
}

Selves::Selves(Home home, System& system, Steps steps) : home_(std::move(home)), system_(system), steps_(std::move(steps)) {
    // What cannot be finished now is said when that agent is asked for.
    for (const auto& name : agents_of(home_)) static_cast<void>(finish_replacing(home_, name));
}

void Selves::removed(std::string_view name) {
    const auto      held = hold();
    std::error_code ignored;
    for (const auto& one : left_beside(home_, name)) fs::remove_all(one, ignored);
}

Result<Self> Selves::of(std::string_view name, std::string_view by) {
    const auto held = hold();
    return stored_of(home_, system_, name, by).transform([](Stored stored) { return std::move(stored.self); });
}

Result<void> Selves::ready(std::string_view name) {
    if (!is_agent(home_, name)) return {};    // nobody's, or of an agent that is not there yet
    return of(name).transform([](const Self&) {});
}

Result<void> Selves::add(std::string_view name, Entry::Kind kind, std::string_view what, Json with) {
    if (what.empty() || !with.is_object()) return refused("a line of a history", "is a word and an object");
    const auto held   = hold();
    const auto stored = stored_of(home_, system_, name, "system");
    if (!stored) return std::unexpected(stored.error());
    const Entry entry {.n = stored->self.history.size() + 1, .before = stored->self.tip, .when = now(), .kind = kind,
                       .what = system_.without_secrets(what), .with = cleaned(system_, std::move(with))};
    const auto file  = home_.self(name) / kHistory;
    const auto whole = whole_lines(stored->history);
    // A line that was never finished goes before the next one is written.
    if (whole.size() != stored->history.size())
        if (auto done = put(file, whole); !done) return done;
    if (const auto added = disk::append(file, written_entry(entry) + "\n"); !added) return refused(file.string(), added.error().message());
    if (const auto synced = disk::sync(file); !synced) return refused(file.string(), synced.error().message());
    return {};
}

Result<Self> Selves::fork(std::string_view parent, std::string_view name, const Passing& passing, std::string_view by) {
    if (!is_agents_name(parent) || !is_agents_name(name)) return refused(std::format("a fork of {} as {}", parent, name), "needs two names of agents");
    const auto held = hold();
    if (!is_agent(home_, parent)) return refused(std::format("agent {}", parent), std::string{kNotThere});
    const auto from = of(parent);
    if (!from) return from;
    if (const auto done = finish_replacing(home_, name); !done) return std::unexpected(done.error());
    if (has_of_a_self(home_, name)) return refused(std::format("agent {}", name), "has a self, or memory or skills of its own, already", "another name");
    const auto number = new_number();
    if (!number) return std::unexpected(number.error());
    const auto built = aside(home_, name);
    if (!built) return std::unexpected(built.error());
    Json head      = new_head(*number, "forked", system_.without_secrets(by));
    head["parent"] = {{"number", from->number}, {"tip", from->tip}};
    auto done      = write_new_self(*built / "self", head, Json{{"name", name}, {"from", parent}});
    if (done && (passing.all || !passing.words.empty())) {
        done = pass_memory(home_, parent, passing, *built);
        if (done) done = pass_skills(home_, parent, name, passing, *built);
    }
    if (!done) {
        std::error_code ignored;
        fs::remove_all(*built, ignored);
        return std::unexpected(done.error());
    }
    if (auto placed = put_in_place(home_, name, *built, steps_); !placed) return std::unexpected(placed.error());
    if (auto told = add(parent, Entry::Kind::fact, "forked", {{"name", name}, {"number", *number}}); !told) return std::unexpected(told.error());
    return of(name);
}

Result<Problems> Selves::give(std::string_view name, const std::filesystem::path& directory) {
    const auto held = hold();
    if (!is_agents_name(name) || !is_agent(home_, name)) return refused(std::format("agent {}", name), std::string{kNotThere});
    const auto stored = stored_of(home_, system_, name, "system");
    if (!stored) return std::unexpected(stored.error());
    std::error_code wrong;
    const bool      there = fs::exists(directory, wrong);
    if (there && !(fs::is_directory(directory, wrong) && fs::is_empty(directory, wrong)))
        return refused(directory.string(), "is not an empty directory", "one that is empty, or not there yet");
    fs::create_directories(directory, wrong);
    if (wrong) return refused(directory.string(), wrong.message());
    auto left = write_given(home_, system_, name, *stored, directory);
    if (!left) {
        // It was empty: all that is in it now is what was written here.
        std::vector<fs::path> written_so_far;
        for (const auto& one : fs::directory_iterator{directory, wrong}) written_so_far.push_back(one.path());
        for (const auto& one : written_so_far) fs::remove_all(one, wrong);
        if (!there) fs::remove(directory, wrong);
        return left;
    }
    system_.note({{"what", "self given"}, {"agent", name}, {"number", stored->self.number}, {"to", plain(directory)}});
    return left;
}

Result<Brought> Selves::bring(const Given& given, std::string_view by, std::string_view name) {
    const Self& self = given.self;
    std::string to   = name.empty() ? self.name() : std::string{name};
    if (!is_agents_name(to)) return refused(given.from, std::format("cannot be put under the name `{}`", to), "give it a name");
    const auto held = hold();
    const auto here = name_here(home_, self.number);
    if (!here) return std::unexpected(here.error());
    if (*here) {
        if (!name.empty() && name != **here) return refused(std::format("agent {}", name), std::format("cannot be it: that self is here as `{}`", **here), "bring it without a name");
        to = **here;
        const auto local = stored_in(home_.self(to));
        if (!local) return std::unexpected(local.error());
        // It is not newer where its last line is one of the lines here: then it is a beginning of what is here, and nothing
        // of it is taken. The lines say which one each follows, so that one line in common is all before it in common.
        const bool further = std::ranges::contains(local->self.history, self.tip, &Entry::before);
        if (further || local->self.tip == self.tip) return Brought{to, false, further};
        // It goes on from here if the last line here is one of its own.
        if (!std::ranges::contains(self.history, local->self.tip, &Entry::before))
            return refused(std::format("agent {}", to), "is here, and both went their own way: what is brought does not go on from its last line",
                           "there are never two of one: go on with one of them, or fork it");
    } else if (has_of_a_self(home_, to)) {
        return refused(std::format("agent {}", to), "is another self's name here, or has memory or skills of its own", "bring it under another name");
    } else if (to == kAdmin && name != kAdmin) {
        return refused(given.from, "is the self of an agent that looked after a system, and would be the one that looks after this", "say that it is to be, or another name: luban agent import <directory> --as admin");
    }
    std::string history = given.history;
    if (!*here && !self.name().empty() && to != self.name()) {
        const Entry renamed {.n = self.history.size() + 1, .before = self.tip, .when = now(), .kind = Entry::Kind::fact, .what = "renamed",
                             .with = cleaned(system_, {{"name", to}, {"was", self.name()}, {"by", by}})};
        history += written_entry(renamed) + "\n";
    }
    Brought out {to, true};
    for (const auto there = skills_in(home_.skills(to)); const auto& one : given.left_out)
        out.left_out.push_back({std::format("skill {}", one), std::format("was left out of what was brought, where a secret was in it: {}", std::ranges::contains(there, one) ? "the one that is here stays as it is" : "it is not here"), {}});
    const auto built = aside(home_, to);
    if (!built) return std::unexpected(built.error());
    if (auto done = write_brought(home_, given, history, to, *built); !done) {
        std::error_code ignored;
        fs::remove_all(*built, ignored);
        return std::unexpected(done.error());
    }
    if (auto placed = put_in_place(home_, to, *built, steps_); !placed) return std::unexpected(placed.error());
    system_.note({{"what", "self brought"}, {"agent", to}, {"number", self.number}, {"by", system_.without_secrets(by)}, {"from", given.from}});
    return out;
}

}  // namespace luban::agentsys
