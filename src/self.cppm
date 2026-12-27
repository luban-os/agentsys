// luban.agentsys.self: the self of an agent (docs/self.md, openself 7) as it is kept here: a number that is its own for good,
// where it comes from, a history that is only ever added to, and the name it signs by, whose keys the system keeps. Its
// memory and its skills go with it. What it is called may change and its body be another; what does not go on from its last
// line is not it.
export module luban.agentsys.self;

import std;
export import luban.agentsys.home;
export import luban.agentsys.system;
export import luban.oself;

export namespace luban::agentsys {

using oself::Entry;
using oself::Self;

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
    std::string                keys;                   // its key line; empty: it has no name to sign by
    std::optional<std::string> memory, definition, relations;
    std::vector<std::string>   program;                // the one its definition names
    std::map<std::string, std::map<std::string, std::string, std::less<>>> skills;    // their files, by the skills' names
    std::vector<std::string>   left_out;               // the skills it had besides, which could not be given

    std::string digest() const;    // the SHA-256 of all of it
};
// The whole of its history follows line by line, its keys are the ones its history names, and all of it reads, or it is said
// what does not. Nothing is followed through a link: what is brought is what lies there.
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

    // The self of an agent; one that has none yet gets one, made `by`. One that has no name to sign by, as those of openself
    // 0.1, gets one where the system keeps keys: nothing that was written changes.
    Result<Self> of(std::string_view name, std::string_view by = "system");
    // Its key line, for whoever is to check what it signs; empty where it has none.
    Result<std::string> keys(std::string_view name);
    // The next key takes the place of the current one: that was lost, or another has it, or two went on from one place and
    // these are the statements that hold.
    Result<void> rekey(std::string_view name, std::span<const std::string> holds, std::string_view by);
    // What was said so far, signed: with it lines that were taken from the end are missed. Empty where it cannot sign.
    Result<std::string> tip(std::string_view name);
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
import mcpplibs.os.fs;
import mcpplibs.os.random;

namespace luban::agentsys {

namespace {

namespace fs   = std::filesystem;
namespace disk = mcpplibs::os::fs;

constexpr std::string_view kHead = "self.json", kHistory = "history", kKeys = "keys", kTip = "tip";
constexpr std::string_view kLeftOut = "left-out.json";    // the skills a self has and that are not with it: `{"skills": [<name>…]}`
// What in an agent's directory is its self. All else there is its definition, or its body's, and stays where it is.
constexpr std::string_view kOfASelf[] = {"self", "memory.json", "relations.json", "skills"};
// The order in which what was built takes its place: all that goes with the self before the self.
constexpr std::string_view kInOrder[] = {"skills", "memory.json", "relations.json", "agent.toml", "self"};

// The files of a self, and what they say.
struct Stored {
    std::string head, history, keys;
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
    // Its keys are of the name its history says. Without them it is who it was, and nobody can check what it signed.
    auto keys = read_file(directory / kKeys);
    if (!keys) return refused((directory / kKeys).string(), keys.error());
    if (*keys) {
        const auto line = oself::KeyLine::read(**keys);
        if (!line || (!self->subject().empty() && line->name() != self->subject())) return refused((directory / kKeys).string(), "is not the key line of the name in its history");
    }
    return Stored{std::move(*head), std::move(*history), keys->value_or(""), std::move(*self)};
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

// A new self: its head, and the line that says it was made, and what it was called.
Result<void> write_new_self(const fs::path& directory, const oself::Head& head, Json with) {
    const auto text = oself::written(head);
    if (auto done = put(directory / kHead, text); !done) return done;
    return put(directory / kHistory, oself::written(oself::first_entry(text, Entry::Kind::fact, "made", std::move(with), head.when)) + "\n");
}

// One line more; a line that was never finished goes before the next one is written.
Result<void> add_line(const fs::path& directory, const Stored& stored, const Entry& entry) {
    const auto file  = directory / kHistory;
    const auto whole = oself::whole_lines(stored.history);
    if (whole.size() != stored.history.size())
        if (auto done = put(file, whole); !done) return done;
    if (const auto added = disk::append(file, oself::written(entry) + "\n"); !added) return refused(file.string(), added.error().message());
    if (const auto synced = disk::sync(file); !synced) return refused(file.string(), synced.error().message());
    return {};
}

// It gets a name to sign by (openself 7.6): the keys are there before the line that names them, and one that was ended
// between the two finds them and says the line. Where the system keeps no keys, it stays without.
Result<Stored> with_a_name(System& system, const fs::path& directory, Stored stored, Json more = Json::object()) {
    if (!stored.self.subject().empty()) return stored;
    auto kept = read_file(directory / kKeys);
    if (!kept) return refused((directory / kKeys).string(), kept.error());
    auto line = *kept ? oself::KeyLine::read(**kept) : oself::Result<oself::KeyLine>{std::unexpected(oself::Fault::malformed)};
    if (!line) {
        more["was"] = {{"number", stored.self.number}, {"tip", stored.self.tip}};
        const auto made = system.new_subject(openself::Subject::agent, stored.self.name(), more);
        if (!made) return stored;
        line = oself::KeyLine::read(*made);
        if (!line) return refused("the keys of an agent", "do not read as the system gave them");
        if (auto done = put(directory / kKeys, *made); !done) return std::unexpected(done.error());
    }
    if (auto done = add_line(directory, stored, oself::next_entry(stored.self, Entry::Kind::fact, "named", {{"name", line->name()}}, now())); !done) return std::unexpected(done.error());
    return stored_in(directory);
}

bool there(const fs::path& at) {
    std::error_code none;
    return fs::exists(fs::symlink_status(at, none));
}

// Where what is being built for an agent, or was replaced of it, lies: beside all of them, in a place for each, so that nobody
// looks through thousands for one.
fs::path              all_beside(const Home& home) { return home.agents() / ".beside"; }
fs::path              beside(const Home& home, std::string_view name) { return all_beside(home) / name; }
std::vector<fs::path> left_beside(const Home& home, std::string_view name) {
    std::vector<fs::path> out;
    std::error_code       none;
    for (const auto& one : fs::directory_iterator{beside(home, name), none}) out.push_back(one.path());
    return out;
}
// It is no longer needed, nor is the place, once nothing is in it.
void drop(const Home& home, std::string_view name, const fs::path& built) {
    std::error_code none;
    fs::remove_all(built, none);
    fs::remove(beside(home, name), none);
    fs::remove(all_beside(home), none);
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
        if (begun) drop(home, name, left);    // each part is in its place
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
    const auto named = [&](Stored stored) { return with_a_name(system, at, std::move(stored)); };
    if (type != fs::file_type::not_found) return stored_in(at).and_then(named);
    if (!is_agent(home, name)) return refused(std::format("agent {}", name), std::string{kNotThere});
    const auto number = new_number();
    if (!number) return std::unexpected(number.error());
    // Whole or not at all.
    const auto built = home.agent(name) / ".self.new";
    fs::remove_all(built, wrong);
    if (auto done = write_new_self(built, {.number = *number, .origin = "made", .by = system.without_secrets(by), .when = now(), .parent = {}, .parent_tip = {}}, Json{{"name", name}}); !done) return std::unexpected(done.error());
    if (const auto moved = disk::rename(built, at); !moved) return refused(at.string(), moved.error().message());
    if (const auto synced = disk::sync(home.agent(name)); !synced) return refused(at.string(), synced.error().message());
    return stored_in(at).and_then(named);
}

// Every text in it as it may be told.
Json cleaned(System& system, Json json) {
    if (json.is_string()) return system.without_secrets(json.get_ref<const std::string&>());
    if (json.is_structured())
        for (auto& one : json) one = cleaned(system, std::move(one));
    return json;
}

// A directory to build in.
Result<fs::path> aside(const Home& home, std::string_view name) {
    std::error_code wrong;
    // What one that was ended left there is a copy, or was replaced, once nothing of the agent is only there.
    if (const auto done = finish_replacing(home, name); !done) return std::unexpected(done.error());
    for (const auto& one : left_beside(home, name)) fs::remove_all(one, wrong);
    wrong.clear();
    fs::create_directories(beside(home, name), wrong);
    for (int n = 0; n < 100 && !wrong; ++n)
        if (auto at = beside(home, name) / std::format("{}.{}", now(), n); fs::create_directory(at, wrong)) return at;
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
    const auto      fails = [&](std::string why) {
        // What is not back in its place is all there is of it, and stays until it is.
        if (finish_replacing(home, name)) drop(home, name, built);
        return refused(to.string(), std::move(why));
    };
    const auto step = [&](auto moved) {
        if (moved && steps.taken) steps.taken();
        return moved;
    };
    if (type == fs::file_type::not_found) {
        if (const auto moved = step(disk::rename(built, to, false)); !moved) return fails(moved.error().message());
        drop(home, name, built);
        return {};
    }
    if (type != fs::file_type::directory) return fails("is a link, or no directory");
    for (const auto part : kInOrder) {
        const auto anew = built / part, old = to / part;
        if (!there(anew) || (part == "agent.toml" && there(old))) continue;    // a definition that is here stays
        const auto kept = built / std::format("{}.was", part);
        if (there(old)) {
            // Where two names cannot be swapped in one step, the old one is moved aside first.
            if (steps.exchanges && step(disk::exchange(anew, old))) continue;
            if (const auto moved = step(disk::rename(old, kept, false)); !moved) return fails(moved.error().message());
        }
        if (const auto moved = step(disk::rename(anew, old, false)); !moved) return static_cast<void>(disk::rename(kept, old, false)), fails(moved.error().message());
    }
    drop(home, name, built);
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
    Said    kept {.purpose = said.word("purpose"), .in = {}, .when = {}, .tick = said.word("tick"), .limit = {}, .idle = {}, .program = {}, .wake = {}};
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

// How far its history has come, said by itself (openself 7.4); empty where it cannot sign.
std::string tip_of(System& system, const Stored& stored) {
    const auto name = stored.self.subject();
    if (name.empty()) return {};
    const auto said = system.sign(name, {.kind = std::string{openself::kind::tip}, .from = name, .when = now(), .body = {{"n", stored.self.history.size()}, {"tip", stored.self.tip}}});
    return said ? said->text() : std::string{};
}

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
    const auto relations = read_file(home.relations(name));
    if (!relations) return refused(home.relations(name).string(), relations.error());
    if (*relations)
        if (auto done = put(to / "relations.json", system.without_secrets(**relations)); !done) return std::unexpected(done.error());
    if (!stored.keys.empty())
        if (auto done = put(to / kKeys, stored.keys); !done) return std::unexpected(done.error());
    if (const auto tip = tip_of(system, stored); !tip.empty())
        if (auto done = put(to / kTip, tip); !done) return std::unexpected(done.error());
    if (auto done = put(to / kHistory, oself::whole_lines(stored.history)); !done) return std::unexpected(done.error());
    return put(to / kHead, stored.head).transform([&] { return std::move(left); });
}

// What was given, as the directory of an agent is, to lie at `name`'s.
Result<void> write_brought(const Home& home, const Given& given, std::string_view history, std::string_view name, const fs::path& built) {
    if (auto done = put(built / "self" / kHead, given.head); !done) return done;
    if (auto done = put(built / "self" / kHistory, history); !done) return done;
    if (!given.keys.empty())
        if (auto done = put(built / "self" / kKeys, given.keys); !done) return done;
    // What is here gets something that takes its place, if an empty one: nothing is moved away that has nothing to
    // follow it, so that a replacement that was ended can always be finished.
    std::error_code none;
    if (given.memory || there(home.memory(name)))
        if (auto done = put(built / "memory.json", given.memory ? *given.memory : written(Book{})); !done) return done;
    if (given.relations || there(home.relations(name)))
        if (auto done = put(built / "relations.json", given.relations.value_or("{}")); !done) return done;
    if (there(home.skills(name))) fs::create_directories(built / "skills", none);
    if (auto done = bring_skills(given, built / "skills", home.skills(name)); !done) return done;
    const auto have = skills_in(built / "skills");
    if (auto done = put_left_out(built / "self", given.left_out | std::views::filter([&](const auto& one) { return !std::ranges::contains(have, one); }) | std::ranges::to<std::vector>()); !done) return done;
    // A definition that is here was written here, and stays.
    if (!given.definition || fs::exists(home.definition(name), none)) return {};
    return definition_brought(name, given).and_then([&](const std::string& toml) { return put(built / "agent.toml", toml); });
}

}  // namespace

Result<Self> read_self(std::string_view head, std::string_view history) {
    auto self = oself::read_self(head, history);
    if (self) return std::move(*self);
    const auto [fault, line] = self.error();
    if (line == 0) return refused("self.json", "does not say all of openself (0.1 or 0.2), number, origin, by and when (and of a fork its parent)");
    if (line == 1 && oself::whole_lines(history).empty()) return refused("history", "has no line, and a self has the one that says it was made");
    if (fault == oself::Fault::follows)
        return refused(std::format("history line {}", line), std::format("does not follow from {}", line == 1 ? std::string{"self.json"} : std::format("line {}", line - 1)),
                       "a history is only ever added to: something in it was changed, removed or put in");
    return refused(std::format("history line {}", line), "does not read");
}

std::string Given::digest() const {
    // Each part with its length, so that no two of them read as others.
    std::string all;
    const auto  add = [&](std::string_view part) { all += std::format("{}:{}\n", part.size(), part); };
    add(head), add(history), add(keys), add(memory.value_or("")), add(definition.value_or("")), add(relations.value_or(""));
    for (const auto& [name, files] : skills) {
        add(name);
        for (const auto& [file, text] : files) add(file), add(text);
        add({});
    }
    for (const auto& name : left_out) add(name);
    return oself::sha256(all);
}

Result<Given> read_given(const std::filesystem::path& directory) {
    std::error_code wrong;
    for (const std::string_view name : {kHead, kHistory, kKeys, kTip, kLeftOut, std::string_view{"memory.json"}, std::string_view{"relations.json"}, std::string_view{"skills"}, std::string_view{"agent.toml"}})
        if (fs::is_symlink(directory / name, wrong)) return refused((directory / name).string(), "is a link, and what is brought is brought as it lies there");
    auto stored = stored_in(directory);
    if (!stored) return std::unexpected(stored.error());
    if (stored->self.subject().empty() != stored->keys.empty()) return refused((directory / kKeys).string(), stored->keys.empty() ? "is not there, and its history has a name" : "is there, and its history has no name");
    Given out {.from = plain(directory), .self = std::move(stored->self), .head = std::move(stored->head), .history = std::string{oself::whole_lines(stored->history)}, .keys = std::move(stored->keys), .memory = {}, .definition = {}, .relations = {}, .program = {}, .skills = {}, .left_out = {}};
    // It says itself how far it has come: a line that was taken from its end is missed.
    const auto tip = read_file(directory / kTip);
    if (!tip) return refused((directory / kTip).string(), tip.error());
    if (*tip) {
        const auto line = oself::KeyLine::read(out.keys);
        const auto said = line ? oself::check(**tip, &*line, now(), true) : oself::Result<oself::Statement>{std::unexpected(oself::Fault::author)};
        if (!said || said->kind != openself::kind::tip) return refused((directory / kTip).string(), "is not signed by it");
        if (oself::number_in(said->body, "n") != std::optional{static_cast<std::int64_t>(out.self.history.size())} || oself::text_in(said->body, "tip") != out.self.tip)
            return refused((directory / kTip).string(), "says another last line than the history has", "a history is given whole: lines of it were taken away, or put to it");
    }
    for (const auto& [name, into] : {std::pair{"memory.json", &out.memory}, std::pair{"agent.toml", &out.definition}, std::pair{"relations.json", &out.relations}}) {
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
    std::vector<std::string> begun;
    std::error_code          none;
    for (const auto& one : fs::directory_iterator{all_beside(home_), none}) begun.push_back(one.path().filename().string());
    for (const auto& name : begun)
        if (is_agents_name(name)) static_cast<void>(finish_replacing(home_, name));
}

void Selves::removed(std::string_view name) {
    const auto held = hold();
    drop(home_, name, beside(home_, name));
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
    return add_line(home_.self(name), *stored, oself::next_entry(stored->self, kind, system_.without_secrets(what), cleaned(system_, std::move(with)), now()));
}

Result<std::string> Selves::keys(std::string_view name) {
    const auto held = hold();
    return stored_of(home_, system_, name, "system").transform([](Stored stored) { return std::move(stored.keys); });
}

Result<std::string> Selves::tip(std::string_view name) {
    const auto held = hold();
    return stored_of(home_, system_, name, "system").transform([&](const Stored& stored) { return tip_of(system_, stored); });
}

Result<void> Selves::rekey(std::string_view name, std::span<const std::string> holds, std::string_view by) {
    const auto held   = hold();
    const auto stored = stored_of(home_, system_, name, by);
    if (!stored) return std::unexpected(stored.error());
    const auto called = std::format("agent {}", name);
    if (stored->keys.empty()) return refused(called, "has no keys: this system keeps none");
    const auto next = system_.next_key(stored->keys, holds);
    if (!next) return std::unexpected(next.error());
    const auto was = oself::KeyLine::read(stored->keys), is = oself::KeyLine::read(*next);
    if (!was || !is || !was->begins(*is) || is->keys().size() != was->keys().size() + 1) return refused(called, "got keys that do not go on from those it has");
    if (auto done = put(home_.self(name) / kKeys, *next); !done) return done;
    return add(name, Entry::Kind::fact, "rekeyed", {{"key", is->key()}, {"by", by}});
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
    auto done = write_new_self(*built / "self", {.number = *number, .origin = "forked", .by = system_.without_secrets(by), .when = now(), .parent = from->number, .parent_tip = from->tip}, Json{{"name", name}, {"from", parent}});
    // It has a name of its own, which says from whom it was forked.
    if (done) done = stored_in(*built / "self").and_then([&](Stored stored) {
        return with_a_name(system_, *built / "self", std::move(stored), from->subject().empty() ? Json::object() : Json{{"parent", {{"name", from->subject()}, {"tip", from->tip}}}});
    }).transform([](const Stored&) {});
    if (done && (passing.all || !passing.words.empty())) {
        done = pass_memory(home_, parent, passing, *built);
        if (done) done = pass_skills(home_, parent, name, passing, *built);
    }
    if (!done) {
        drop(home_, name, *built);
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
        const auto stands = oself::stands(self, local->self);
        if (stands == oself::Stands::begins) return Brought{to, false, local->self.tip != self.tip};
        // It goes on from here if the last line here is one of its own, and its keys are those that are here, or go on from
        // them: a history anybody could write is not enough where it has a name.
        const auto keys_here = oself::KeyLine::read(local->keys), its_keys = oself::KeyLine::read(given.keys);
        if (stands == oself::Stands::apart || (keys_here && !(its_keys && keys_here->begins(*its_keys))))
            return refused(std::format("agent {}", to), "is here, and both went their own way: what is brought does not go on from its last line",
                           "there are never two of one: go on with one of them, or fork it");
    } else if (has_of_a_self(home_, to)) {
        return refused(std::format("agent {}", to), "is another self's name here, or has memory or skills of its own", "bring it under another name");
    } else if (to == kAdmin && name != kAdmin) {
        return refused(given.from, "is the self of an agent that looked after a system, and would be the one that looks after this", "say that it is to be, or another name: luban agent import <directory> --as admin");
    }
    std::string history = given.history;
    if (!*here && !self.name().empty() && to != self.name()) {
        history += oself::written(oself::next_entry(self, Entry::Kind::fact, "renamed", cleaned(system_, {{"name", to}, {"was", self.name()}, {"by", by}}), now())) + "\n";
    }
    Brought out {to, true};
    for (const auto there = skills_in(home_.skills(to)); const auto& one : given.left_out)
        out.left_out.push_back({std::format("skill {}", one), std::format("was left out of what was brought, where a secret was in it: {}", std::ranges::contains(there, one) ? "the one that is here stays as it is" : "it is not here"), {}});
    const auto built = aside(home_, to);
    if (!built) return std::unexpected(built.error());
    if (auto done = write_brought(home_, given, history, to, *built); !done) {
        drop(home_, to, *built);
        return std::unexpected(done.error());
    }
    if (auto placed = put_in_place(home_, to, *built, steps_); !placed) return std::unexpected(placed.error());
    system_.note({{"what", "self brought"}, {"agent", to}, {"number", self.number}, {"by", system_.without_secrets(by)}, {"from", given.from}});
    return out;
}

}  // namespace luban::agentsys
