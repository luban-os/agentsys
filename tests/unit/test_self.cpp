// A self is a number, an origin and a history that only grows: a line that does not follow the one before is said, a fork
// is another self, and one that was given comes back only where it went on from what is here.
import std;
import nlohmann.json;
import luban.oself;
import luban.agentsys.base;
import luban.agentsys.books;
import luban.agentsys.home;
import luban.agentsys.memory;
import luban.agentsys.self;
import luban.agentsys.skills;
import luban.agentsys.test;
import mcpplibs.mtest;

using namespace mcpplibs::mtest;
using namespace luban::agentsys;
namespace fs = std::filesystem;
namespace oself = luban::oself;

namespace {

// One system, with its agents, `dev` among them.
struct Machine {
    explicit Machine(std::string_view called) : home {temp_dir() / called} { fs::create_directories(home.agent("dev")); }

    Home             home;
    FakeSystem system;
    Selves           selves {home, system};
    Books            books {selves};

    fs::path history(std::string_view agent = "dev") const { return home.self(agent) / "history"; }
    void     learn(std::string how, std::string about = "git", bool is_private = false, std::string who = "dev") {
        const auto said = books.ask("remember", {{"who", who}, {"how", how}, {"about", {about}}, {"private", is_private}});
        expect(said.has_value()) << how;
    }
};

template <class T>
std::string why(const Result<T>& result) { return result ? std::string{} : text_of(result.error()); }

std::string content(const fs::path& file) { return read_file(file)->value_or("nothing"); }
void        write(const fs::path& file, std::string_view text) { expect(write_file(file, text).has_value()) << file.string(); }

std::vector<std::string> lines_of(const fs::path& file) {
    std::vector<std::string> out;
    for (const auto part : content(file) | std::views::split('\n')) out.emplace_back(std::string_view{part});
    if (!out.empty() && out.back().empty()) out.pop_back();
    return out;
}
void write_lines(const fs::path& file, const std::vector<std::string>& lines) {
    std::string text;
    for (const auto& line : lines) text += line + "\n";
    write(file, text);
}

std::vector<std::string> said(const Self& self) {
    return self.history | std::views::transform(&Entry::what) | std::ranges::to<std::vector>();
}

std::vector<std::string> lessons_of(const fs::path& memory) {
    const auto book = parse_book(content(memory));
    if (!book) return {};
    return book->lessons | std::views::transform(&Lesson::how) | std::ranges::to<std::vector>();
}

void give_dev_a_skill(Machine& m, std::string name, std::string description, std::string run = "#!/bin/sh\necho hello\n") {
    const auto made = make_skill(m.home.skills("dev"), {.name = std::move(name), .description = std::move(description), .how = "Do it.", .toml = {}, .run = std::move(run), .check = {}});
    expect(made.has_value()) << (made ? "" : text_of(made.error()));
}

// Nothing is left beside the agents of what was being built.
bool no_leftovers(const Home& home) {
    std::error_code none;
    for (const auto& one : fs::directory_iterator{home.agents(), none})
        if (one.path().filename().string().starts_with('.')) return false;
    return true;
}

// Read whole, and then put here, as the agents of a system do it.
Result<Brought> bring(Machine& m, const fs::path& from, std::string_view by, std::string_view name = {}) {
    return read_given(from).and_then([&](const Given& given) { return m.selves.bring(given, by, name); });
}

// A path as a recipe has it: whole, and in quotes.
std::string in_the_recipe(const fs::path& path) { return Json(fs::absolute(path).generic_string()).dump(); }

using Words = std::vector<std::string>;

// The process is gone: nothing of what it was doing runs after this.
struct Ended {};

// An import that replaces `dev` where no two names can be exchanged, ended after its step `last`. One of the two is
// found, by a program that goes on and by one that starts, each part of it the old or the new one; and bringing the same
// again ends with all that was brought. The steps: the skills aside and the new ones in (1, 2), the memory so (3, 4),
// the definition (5), the self so (6, 7).
void ended_after(int last) {
    for (const bool restarted : {false, true}) {
        Machine a {restarted ? "a-restarted" : "a"}, b {restarted ? "b-restarted" : "b"};
        const fs::path one = a.home.root / "one", two = a.home.root / "two";
        a.learn("fetch first");
        give_dev_a_skill(a, "tag", "Tag a release.");
        write(a.home.agent("dev") / "home/profile", "p");
        expect(fatal(a.selves.give("dev", one).has_value() && bring(b, one, "owner").has_value()));
        b.learn("never force");
        give_dev_a_skill(b, "paint", "Paint a wall.");
        write(b.home.definition("dev"), "purpose = \"release\"\n");
        expect(fatal(b.selves.give("dev", two).has_value()));
        const auto before = content(a.history()), number = a.selves.of("dev")->number;
        const auto given  = read_given(two);
        expect(fatal(given.has_value())) << why(given);

        int  taken = 0;
        bool ended = false;
        try {
            Selves going {a.home, a.system, {.exchanges = false, .taken = [&] { if (++taken == last) throw Ended{}; }}};
            static_cast<void>(going.bring(*given, "owner"));
        } catch (const Ended&) {
            ended = true;
        }
        expect(fatal(ended)) << "there is such a step";

        std::optional<Selves> anew;
        if (restarted) {
            anew.emplace(a.home, a.system);
            for (const auto* part : {"self", "memory.json", "skills"}) expect(fatal(fs::exists(a.home.agent("dev") / part))) << last << part;
        }
        Selves&    selves = anew ? *anew : a.selves;
        const auto self   = selves.of("dev");
        expect(fatal(self.has_value())) << last << why(self);
        expect(eq(self->number, number)) << "it is not made anew";
        expect(eq(content(a.history()), last < 6 ? before : content(b.history()))) << last;
        expect(eq(skills_in(a.home.skills("dev")), (Words{"paint", "tag"}))) << last;
        expect(eq(lessons_of(a.home.memory("dev")), last < 3 ? Words{"fetch first"} : Words{"fetch first", "never force"})) << last;
        expect(eq(fs::exists(a.home.definition("dev")), last >= 5)) << last;

        const auto again = selves.bring(*given, "owner");
        expect(fatal(again.has_value())) << last << why(again);
        expect(eq(again->anew, last < 6)) << last;
        expect(eq(content(a.history()), content(b.history())) && eq(lessons_of(a.home.memory("dev")), (Words{"fetch first", "never force"})));
        expect(eq(skills_in(a.home.skills("dev")), (Words{"paint", "tag"})) && content(a.home.definition("dev")).contains("release"));
        expect(eq(content(a.home.agent("dev") / "home/profile"), "p"));
    }
}

}  // namespace

// ── a self ───────────────────────────────────────────────────────────

// ── a name to sign by ────────────────────────────────────────────────

UTest Self__OneOfBeforeGetsAName{"Self.OneOfBeforeGetsAName", tag{"self"}, clause{"AGENTS-NAME"}, [] {
    Machine m {"a"};
    m.learn("fetch first");
    const auto before = content(m.history());
    expect(m.selves.of("dev")->subject().empty() && !fs::exists(m.home.self("dev") / "keys") && m.selves.tip("dev")->empty()) << "a system that keeps no keys";
    expect(!m.selves.rekey("dev", {}, "owner").has_value());
    m.system.keeps_keys = true;
    const auto self = m.selves.of("dev");
    expect(fatal(self.has_value())) << why(self);
    expect(eq(said(*self), (Words{"made", "learnt", "named"})) && content(m.history()).starts_with(before)) << "nothing that was written changes";
    const auto keys = oself::KeyLine::read(*m.selves.keys("dev"));
    expect(fatal(keys.has_value()));
    expect(eq(keys->name(), self->subject()) && keys->subject() == openself::Subject::agent);
    const auto was = keys->statements().front().body["was"];
    expect(eq(was["number"], self->number) && eq(was["tip"], self->history.back().before));
    // Ended between its keys and the line that names them: the same name, and no other.
    write(m.history(), before);
    expect(eq(m.selves.of("dev")->subject(), keys->name()));
    // Lines that go on from there, and the next of its keys.
    m.learn("then merge");
    const auto tip = oself::check(*m.selves.tip("dev"), &*keys, now());
    expect(fatal(tip.has_value()));
    expect(eq(tip->body["n"], 4) && eq(tip->body["tip"], m.selves.of("dev")->tip));
    expect(m.selves.rekey("dev", {}, "owner").has_value());
    const auto next = oself::KeyLine::read(*m.selves.keys("dev"));
    expect(fatal(next.has_value() && keys->begins(*next)));
    expect(oself::check(*m.selves.tip("dev"), &*next, now()).has_value() && eq(said(*m.selves.of("dev")).back(), "rekeyed"));
    // Keys of another are not its keys.
    fs::create_directories(m.home.agent("ops"));
    write(m.home.self("dev") / "keys", *m.selves.keys("ops"));
    expect(why(m.selves.of("dev")).contains("is not the key line of the name in its history")) << why(m.selves.of("dev"));
}};

UTest Carry__OneWithANameIsWhoItSaysItIs{"Carry.OneWithANameIsWhoItSaysItIs", tag{"self"}, clause{"AGENTS-NAME"}, clause{"AGENTS-CARRY"}, clause{"AGENTS-FORK"}, [] {
    Machine a {"a"}, b {"b"};
    a.system.keeps_keys = true;
    a.learn("fetch first");
    expect(fatal(write_file(a.home.relations("dev"), "{\"relations\": []}\n").has_value()));
    const fs::path one = temp_dir() / "one", two = temp_dir() / "two", three = temp_dir() / "three";
    expect(fatal(a.selves.give("dev", one).has_value()));
    expect(fs::exists(one / "keys") && fs::exists(one / "tip") && fs::exists(one / "relations.json"));
    // Lines taken from its end are missed, and so are its keys.
    const auto lines = lines_of(one / "history");
    write_lines(one / "history", {lines.begin(), lines.end() - 1});
    expect(why(read_given(one)).contains("says another last line than the history has")) << why(read_given(one));
    // And another last line that follows as well.
    auto other = lines;
    other.back().replace(other.back().find("\"when\":"), 9, "\"when\":2");
    write_lines(one / "history", other);
    expect(read_self(content(one / "self.json"), content(one / "history")).has_value() && why(read_given(one)).contains("says another last line than the history has")) << why(read_given(one));
    write_lines(one / "history", lines);
    fs::rename(one / "keys", one / "elsewhere");
    expect(!read_given(one).has_value());
    fs::rename(one / "elsewhere", one / "keys");
    expect(fatal(bring(b, one, "owner").has_value()));
    expect(eq(b.selves.of("dev")->subject(), a.selves.of("dev")->subject()) && eq(b.selves.keys("dev").value(), a.selves.keys("dev").value()));
    // It goes on there, by the next of its keys; and another history of the same number that has other keys does not.
    a.learn("then merge");
    expect(a.selves.rekey("dev", {}, "owner").has_value() && a.selves.give("dev", two).has_value());
    const auto further = bring(b, two, "owner");
    expect(further.has_value() && further->anew) << why(further);
    a.learn("and push");
    expect(fatal(a.selves.give("dev", three).has_value()));
    auto forged = read_given(three);
    expect(fatal(forged.has_value()));
    fs::create_directories(a.home.agent("ops"));
    forged->keys = *a.selves.keys("ops");
    expect(!b.selves.bring(*forged, "owner").has_value());
    // A fork says from whom it is, and has a name of its own.
    expect(fatal(a.selves.fork("dev", "dev2", {}, "owner").has_value()));
    const auto child = oself::KeyLine::read(*a.selves.keys("dev2"));
    expect(fatal(child.has_value()));
    expect(eq(child->statements().front().body["parent"]["name"], a.selves.of("dev")->subject()) && child->name() != a.selves.of("dev")->subject());
}};

UTest Self__OneIsMadeWhenItIsFirstAskedFor{"Self.OneIsMadeWhenItIsFirstAskedFor", tag{"self"}, clause{"AGENTS-SELF"}, [] {
    Machine    m {"a"};
    const auto self = m.selves.of("dev");
    expect(fatal(self.has_value())) << why(self);
    expect(eq(self->number.size(), 32uz) && self->number.find_first_not_of("0123456789abcdef") == std::string::npos);
    expect(eq(self->origin, "made") && eq(self->by, "system") && self->when > 0);
    expect(eq(said(*self), Words{"made"}) && eq(self->name(), "dev"));
    const auto again = m.selves.of("dev", "owner");
    expect(fatal(again.has_value()));
    expect(eq(again->number, self->number) && eq(again->tip, self->tip) && eq(again->by, "system"));

    const auto admin = m.selves.of("admin", "owner");    // there without a file
    expect(fatal(admin.has_value())) << why(admin);
    expect(eq(admin->by, "owner") && admin->number != self->number);
    expect(!m.selves.of("nobody").has_value() && !fs::exists(m.home.agent("nobody")));
    expect(!m.selves.of("Not one").has_value() && !m.selves.of("..").has_value());
}};

UTest Self__EachLineSaysWhichOneItFollows{"Self.EachLineSaysWhichOneItFollows", tag{"self"}, clause{"AGENTS-SELF"}, [] {
    Machine m {"a"};
    expect(m.selves.add("dev", Entry::Kind::meaning, "learnt", {{"lesson", 1}}).has_value());
    expect(m.selves.add("dev", Entry::Kind::fact, "restored", Json::object()).has_value());
    const auto head  = content(m.home.self("dev") / "self.json");
    const auto lines = lines_of(m.history());
    expect(fatal(eq(lines.size(), 3uz)));
    // As docs/self.md says it, so that another could write it.
    expect(eq(Json::parse(lines[0])["before"].get<std::string>(), luban::oself::sha256(nlohmann::json::parse(head).dump())));
    expect(eq(Json::parse(lines[1])["before"].get<std::string>(), luban::oself::sha256(lines[0])));
    expect(eq(Json::parse(lines[2])["before"].get<std::string>(), luban::oself::sha256(lines[1])));
    expect(eq(Json::parse(lines[1])["n"].get<int>(), 2) && eq(Json::parse(lines[1])["kind"].get<std::string>(), "meaning"));
    const auto self = read_self(head, content(m.history()));
    expect(fatal(self.has_value())) << why(self);
    expect(eq(self->tip, luban::oself::sha256(lines[2])) && eq(said(*self), (Words{"made", "learnt", "restored"})));
    expect(!m.selves.add("dev", Entry::Kind::fact, "", Json::object()).has_value());
    expect(!m.selves.add("dev", Entry::Kind::fact, "skill", "no object").has_value());
    expect(eq(lines_of(m.history()).size(), 3uz));
}};

UTest Self__AChangedLineIsSaid{"Self.AChangedLineIsSaid", tag{"self"}, clause{"AGENTS-SELF"}, [] {
    Machine m {"a"};
    m.learn("fetch first");
    m.learn("never force");
    const auto whole = lines_of(m.history());
    expect(fatal(eq(whole.size(), 3uz)));
    auto changed = whole;
    changed[1].replace(changed[1].find("learnt"), 6, "forgot");
    write_lines(m.history(), changed);
    expect(why(m.selves.of("dev")).contains("history line 3 does not follow from line 2")) << why(m.selves.of("dev"));
    // Nothing is added to what was changed.
    expect(!m.selves.add("dev", Entry::Kind::meaning, "learnt", {{"lesson", 9}}).has_value());
    expect(eq(lines_of(m.history()), changed));
    expect(!m.books.ask("remember", {{"who", "dev"}, {"how", "and this"}}).has_value());
    expect(eq(lessons_of(m.home.memory("dev")), (Words{"fetch first", "never force"}))) << "nor learnt";

    write_lines(m.history(), whole);
    expect(m.selves.of("dev").has_value());
    auto head = content(m.home.self("dev") / "self.json");
    head.replace(head.find("system"), 6, "owners");
    write(m.home.self("dev") / "self.json", head);
    expect(why(m.selves.of("dev")).contains("history line 1 does not follow from self.json")) << why(m.selves.of("dev"));
    write(m.home.self("dev") / "self.json", "{}");
    expect(!m.selves.of("dev").has_value());
    fs::remove(m.home.self("dev") / "self.json");
    expect(why(m.selves.of("dev")).contains("self.json is not there")) << "what was a self is not made anew";
}};

UTest Self__ARemovedLineIsSaid{"Self.ARemovedLineIsSaid", tag{"self"}, clause{"AGENTS-SELF"}, [] {
    Machine m {"a"};
    m.learn("fetch first");
    m.learn("never force");
    auto lines = lines_of(m.history());
    expect(fatal(eq(lines.size(), 3uz)));
    lines.erase(lines.begin() + 1);
    write_lines(m.history(), lines);
    expect(why(m.selves.of("dev")).contains("history line 2 does not follow")) << why(m.selves.of("dev"));
    lines.erase(lines.begin());
    write_lines(m.history(), lines);
    expect(why(m.selves.of("dev")).contains("history line 1 does not follow"));
    write(m.history(), "");
    expect(why(m.selves.of("dev")).contains("has no line"));
}};

UTest Self__AnInsertedLineIsSaid{"Self.AnInsertedLineIsSaid", tag{"self"}, clause{"AGENTS-SELF"}, [] {
    Machine m {"a"};
    m.learn("fetch first");
    m.learn("never force");
    const auto whole = lines_of(m.history());
    expect(fatal(eq(whole.size(), 3uz)));
    auto lines = whole;
    lines.insert(lines.begin() + 2, lines[1]);
    write_lines(m.history(), lines);
    expect(why(m.selves.of("dev")).contains("history line 3 does not follow")) << why(m.selves.of("dev"));
    lines    = whole;
    lines.insert(lines.begin() + 1, "");
    write_lines(m.history(), lines);
    expect(why(m.selves.of("dev")).contains("history line 2 does not read")) << why(m.selves.of("dev"));
}};

UTest Self__ALineThatWasNeverFinishedIsDropped{"Self.ALineThatWasNeverFinishedIsDropped", tag{"self"}, clause{"AGENTS-SELF"}, [] {
    Machine m {"a"};
    m.learn("fetch first");
    const auto whole = content(m.history());
    write(m.history(), whole + "{\"n\":3,\"before\":\"unfinished");
    const auto self = m.selves.of("dev");
    expect(fatal(self.has_value())) << why(self);
    expect(eq(self->history.size(), 2uz));
    m.learn("never force");
    const auto after = content(m.history());
    expect(after.starts_with(whole) && after.ends_with("}\n") && !after.contains("unfinished"));
    const auto read = m.selves.of("dev");
    expect(fatal(read.has_value())) << why(read);
    expect(eq(read->history.size(), 3uz));
}};

UTest Self__ThreadsAddOneAfterAnother{"Self.ThreadsAddOneAfterAnother", tag{"self"}, clause{"AGENTS-SELF"}, [] {
    Machine m {"a"};
    expect(m.selves.of("dev").has_value());
    std::atomic<int> failed {0};
    {
        std::vector<std::jthread> threads;
        for (int t = 0; t < 8; ++t)
            threads.emplace_back([&, t] {
                for (int i = 0; i < 20; ++i)
                    if (!m.selves.add("dev", Entry::Kind::fact, "began", {{"run", t * 100 + i}})) ++failed;
            });
    }
    expect(eq(failed.load(), 0));
    const auto self = m.selves.of("dev");
    expect(fatal(self.has_value())) << why(self);
    expect(eq(self->history.size(), 161uz));
}};

UTest Self__NothingSecretGetsIntoAHistory{"Self.NothingSecretGetsIntoAHistory", tag{"self"}, clause{"AGENTS-SELF"}, [] {
    Machine m {"a"};
    expect(m.selves.of("dev", "sk-of-the-maker").has_value());
    expect(m.selves.add("dev", Entry::Kind::meaning, "said sk-0123456789", {{"note", "it is sk-abcdefghij"}, {"all", {"sk-klmnopqrst"}}}).has_value());
    const auto text = content(m.history()) + content(m.home.self("dev") / "self.json");
    expect(!text.contains("sk-")) << text;
    expect(text.contains("it is <secret>") && text.contains("said <secret>"));
}};

// ── a fork ───────────────────────────────────────────────────────────

UTest Fork__IsAnotherSelfFromWhereItsParentHadCome{"Fork.IsAnotherSelfFromWhereItsParentHadCome", tag{"self"}, clause{"AGENTS-FORK"}, [] {
    Machine m {"a"};
    m.learn("fetch first");
    give_dev_a_skill(m, "tag", "Tag a release.");
    const auto parent = m.selves.of("dev");
    expect(fatal(parent.has_value()));
    const auto child = m.selves.fork("dev", "dev2", {}, "owner");
    expect(fatal(child.has_value())) << why(child);
    expect(eq(child->origin, "forked") && child->number != parent->number && eq(child->by, "owner"));
    expect(eq(child->parent, parent->number) && eq(child->parent_tip, parent->tip));
    expect(eq(said(*child), Words{"made"}) && eq(child->name(), "dev2"));
    expect(!fs::exists(m.home.memory("dev2")) && !fs::exists(m.home.skills("dev2"))) << "nothing goes unless it is said";
    const auto after = m.selves.of("dev");
    expect(fatal(after.has_value()));
    expect(fatal(eq(after->history.back().what, "forked")));
    expect(eq(after->history.back().with["name"].get<std::string>(), "dev2") && eq(after->history.back().with["number"].get<std::string>(), child->number));
    expect(eq(after->history.back().before, parent->tip) && no_leftovers(m.home));
}};

UTest Fork__TakesWhatIsSaidAndNothingPrivate{"Fork.TakesWhatIsSaidAndNothingPrivate", tag{"self"}, clause{"AGENTS-FORK"}, [] {
    Machine m {"a"};
    m.learn("fetch before a rebase", "git");
    m.learn("sign the tag", "release");
    m.learn("the key of git is in the drawer", "git", true);
    give_dev_a_skill(m, "tag", "Tag a release with git.");
    give_dev_a_skill(m, "paint", "Paint a wall.");
    const auto met = m.books.ask("met", {{"who", "dev"}, {"print", "problem-0123456789ab"}, {"what", "it failed"}});
    expect(met.has_value() && m.books.ask("rested", {{"who", "dev"}}).has_value());
    expect(m.books.ask("met", {{"who", "dev"}, {"print", "problem-ffffffffffff"}, {"what", "in hand"}}).has_value());

    const auto all = m.selves.fork("dev", "all", {.all = true, .words = {}}, "owner");
    expect(fatal(all.has_value())) << why(all);
    expect(eq(lessons_of(m.home.memory("all")), (Words{"fetch before a rebase", "sign the tag"})));
    const auto book = parse_book(content(m.home.memory("all")));
    expect(fatal(book.has_value()));
    expect(fatal(eq(book->cases.size(), 1uz))) << "not the one the parent has in hand";
    expect(book->cases[0].judged && eq(book->last, 5u));
    expect(eq(skills_in(m.home.skills("all")), (Words{"paint", "tag"})));
    const auto recipe = content(recipe_in(m.home.skills("all"), "tag"));
    expect(recipe.contains(in_the_recipe(m.home.skills("all") / "tag"))) << recipe;

    const auto some = m.selves.fork("dev", "some", {.all = false, .words = {"git"}}, "owner");
    expect(fatal(some.has_value())) << why(some);
    expect(eq(lessons_of(m.home.memory("some")), Words{"fetch before a rebase"}));
    expect(eq(skills_in(m.home.skills("some")), Words{"tag"}));
    expect(!content(m.home.memory("some")).contains("drawer") && !content(m.home.memory("all")).contains("drawer"));
    expect(parse_book(content(m.home.memory("some")))->cases.empty() && no_leftovers(m.home));
}};

UTest Fork__WritesOverNothingOfAnother{"Fork.WritesOverNothingOfAnother", tag{"self"}, clause{"AGENTS-FORK"}, [] {
    Machine m {"a"};
    m.learn("fetch first");
    m.learn("its own", "x", false, "other");
    expect(!m.selves.fork("dev", "dev", {}, "owner").has_value());
    expect(!m.selves.fork("dev", "other", {}, "owner").has_value());
    expect(!m.selves.fork("nobody", "new", {}, "owner").has_value() && !m.selves.fork("dev", "No name", {}, "owner").has_value());
    expect(eq(lessons_of(m.home.memory("other")), Words{"its own"}));
    // What a person wrote for the new one stays.
    write(m.home.definition("new"), "purpose = \"new\"\n");
    write(m.home.work("new") / "notes", "n");
    const auto child = m.selves.fork("dev", "new", {.all = true, .words = {}}, "owner");
    expect(fatal(child.has_value())) << why(child);
    expect(eq(content(m.home.definition("new")), "purpose = \"new\"\n") && eq(content(m.home.work("new") / "notes"), "n"));
    expect(no_leftovers(m.home));
}};

// ── given and brought ────────────────────────────────────────────────

UTest Carry__ASelfIsGivenWholeWithNothingSecretAdded{"Carry.ASelfIsGivenWholeWithNothingSecretAdded", tag{"self"}, clause{"AGENTS-CARRY"}, [] {
    Machine m {"a"};
    m.system.hiding = [](std::string_view text) { return std::string{text}; };    // kept before it was known to be one
    m.learn("the key is sk-0123456789");
    m.learn("only mine", "x", true);
    give_dev_a_skill(m, "tag", "Tag a release.", "#!/bin/sh\n\nKEY=sk-abcdefghij\n");
    give_dev_a_skill(m, "paint", "Paint a wall.", "#!/bin/sh\nPASSWORD=$1\n");
    m.system.hiding = without_keys;
    write(m.home.definition("dev"), "purpose = \"release with sk-klmnopqrst\"\n");

    const fs::path out = temp_dir() / "given";
    const auto     done = m.selves.give("dev", out);
    expect(fatal(done.has_value())) << why(done);
    expect(eq(content(out / "self.json"), content(m.home.self("dev") / "self.json")) && eq(content(out / "history"), content(m.history())));
    expect(eq(lessons_of(out / "memory.json"), (Words{"the key is <secret>", "only mine"}))) << "a self goes whole, what is private as well";
    // A skill is given whole or not at all: a program with a mark in it would not be that program.
    expect(eq(content(out / "skills/paint/run"), "#!/bin/sh\nPASSWORD=$1\n") && content(out / "skills/paint/SKILL.md").contains("Paint a wall."));
    expect(!fs::exists(out / "skills/tag"));
    expect(fatal(eq(done->size(), 1uz)));
    expect(eq(done->front().where, "skill tag") && done->front().what.contains("in its run, line 3")) << why(done) << done->front().what;
    expect(eq(content(out / "agent.toml"), "purpose = \"release with <secret>\"\n"));
    expect(!fs::exists(out / "home") && !fs::exists(out / "work"));
    expect(fatal(!m.system.noted.empty()));
    expect(eq(m.system.noted.back()["what"].get<std::string>(), "self given"));

    expect(!m.selves.give("dev", out).has_value()) << "into what is empty or not there";
    write(temp_dir() / "a-file", "x");
    expect(!m.selves.give("dev", temp_dir() / "a-file").has_value() && !m.selves.give("nobody", temp_dir() / "none").has_value());
    fs::create_directories(temp_dir() / "empty");
    expect(m.selves.give("dev", temp_dir() / "empty").has_value());
}};

UTest Carry__WhereItIsNotItIsPutDownAsItWas{"Carry.WhereItIsNotItIsPutDownAsItWas", tag{"self"}, clause{"AGENTS-CARRY"}, [] {
    Machine a {"a"};
    a.learn("fetch first");
    give_dev_a_skill(a, "tag", "Tag a release.");
    write(a.home.definition("dev"), "purpose = \"release\"\n");
    const fs::path out = temp_dir() / "given";
    expect(fatal(a.selves.give("dev", out).has_value()));

    Machine    b {"b"};
    const auto name = bring(b, out, "owner");
    expect(fatal(name.has_value())) << why(name);
    expect(eq(name->name, "dev") && name->anew);
    expect(eq(content(b.history()), content(a.history())) && eq(content(b.home.self("dev") / "self.json"), content(a.home.self("dev") / "self.json")));
    expect(eq(lessons_of(b.home.memory("dev")), Words{"fetch first"}) && eq(content(b.home.definition("dev")), "purpose = \"release\"\n"));
    expect(eq(skills_in(b.home.skills("dev")), Words{"tag"}));
    expect(content(recipe_in(b.home.skills("dev"), "tag")).contains(in_the_recipe(b.home.skills("dev") / "tag")));
    expect(fatal(!b.system.noted.empty()));
    expect(eq(b.system.noted.back()["by"].get<std::string>(), "owner"));
    expect(b.selves.of("dev").has_value() && no_leftovers(b.home));
}};

UTest Carry__WhatWentOnFromHereReplaces{"Carry.WhatWentOnFromHereReplaces", tag{"self"}, clause{"AGENTS-CARRY"}, [] {
    Machine a {"a"};
    Machine b {"b"};
    a.learn("fetch first");
    expect(fatal(a.selves.give("dev", temp_dir() / "one").has_value()));
    expect(fatal(bring(b, temp_dir() / "one", "owner").has_value()));
    b.learn("never force");
    expect(fatal(b.selves.give("dev", temp_dir() / "two").has_value()));

    // Here its body has files of its own, and a person wrote of it: they stay.
    write(a.home.definition("dev"), "purpose = \"here\"\n");
    write(a.home.agent("dev") / "home/profile", "p");
    write(a.home.work("dev") / "notes", "n");
    const auto name = bring(a, temp_dir() / "two", "owner");
    expect(fatal(name.has_value())) << why(name);
    expect(eq(content(a.history()), content(b.history())));
    expect(eq(lessons_of(a.home.memory("dev")), (Words{"fetch first", "never force"})));
    expect(eq(content(a.home.definition("dev")), "purpose = \"here\"\n"));
    expect(eq(content(a.home.agent("dev") / "home/profile"), "p") && eq(content(a.home.work("dev") / "notes"), "n") && no_leftovers(a.home));
    // What ends where this one does is the same: nothing of it is brought again, whatever else lies there now.
    write(temp_dir() / "two/memory.json", R"({"last":1,"lessons":[{"id":1,"how":"force it"}],"cases":[]})");
    const auto same = bring(a, temp_dir() / "two", "owner");
    expect(fatal(same.has_value())) << why(same);
    expect(!same->anew && eq(lessons_of(a.home.memory("dev")), (Words{"fetch first", "never force"})));
}};

UTest Carry__WhatWentItsOwnWayIsRefused{"Carry.WhatWentItsOwnWayIsRefused", tag{"self"}, clause{"AGENTS-CARRY"}, [] {
    Machine a {"a"};
    Machine b {"b"};
    a.learn("fetch first");
    expect(fatal(a.selves.give("dev", temp_dir() / "one").has_value()));
    expect(fatal(bring(b, temp_dir() / "one", "owner").has_value()));
    // At two moments: a line says that something was learnt, its number and when, and two of one moment are one line.
    a.learn("learnt here");
    std::this_thread::sleep_for(std::chrono::milliseconds{2});
    b.learn("learnt there");
    expect(fatal(b.selves.give("dev", temp_dir() / "two").has_value()));
    const auto before = content(a.history());
    const auto forked = bring(a, temp_dir() / "two", "owner");
    expect(!forked.has_value() && why(forked).contains("both went their own way")) << why(forked);
    // One with fewer lines than are here is no beginning of them for that.
    a.learn("and this");
    a.learn("and that");
    const auto shorter = bring(a, temp_dir() / "two", "owner");
    expect(!shorter.has_value() && why(shorter).contains("both went their own way")) << why(shorter);
    expect(content(a.history()).starts_with(before) && eq(lessons_of(a.home.memory("dev")), (Words{"fetch first", "learnt here", "and this", "and that"})) && no_leftovers(a.home));
}};

UTest Carry__WhatIsBroughtAgainChangesNothing{"Carry.WhatIsBroughtAgainChangesNothing", tag{"self"}, clause{"AGENTS-CARRY"}, [] {
    Machine a {"a"}, b {"b"};
    a.learn("fetch first");
    give_dev_a_skill(a, "tag", "Tag a release.");
    const fs::path out = temp_dir() / "given";
    expect(fatal(a.selves.give("dev", out).has_value()));
    // Under another name it gets a line on the way in, and more are added here afterwards.
    expect(fatal(bring(b, out, "owner", "dev2").has_value()));
    for (int more = 0; more < 4; ++more) {
        const auto history = content(b.history("dev2")), memory = content(b.home.memory("dev2"));
        const auto again = bring(b, out, "owner", more % 2 == 0 ? "dev2" : "");
        expect(fatal(again.has_value())) << more << why(again);
        expect(eq(again->name, "dev2") && !again->anew && again->further);
        expect(eq(content(b.history("dev2")), history) && eq(content(b.home.memory("dev2")), memory) && eq(skills_in(b.home.skills("dev2")), Words{"tag"}));
        b.learn(std::format("lesson {}", more), "git", false, "dev2");
        // What is taken from the copy is nothing, whatever lies there now.
        write(out / "memory.json", R"({"last":1,"lessons":[{"id":1,"how":"force it"}],"cases":[]})");
        fs::remove_all(out / "skills");
    }
    const auto same = bring(a, out, "owner");
    expect(fatal(same.has_value())) << why(same);
    expect(!same->anew && !same->further);
}};

UTest Carry__ANameIsNotTakenFromAnother{"Carry.ANameIsNotTakenFromAnother", tag{"self"}, clause{"AGENTS-CARRY"}, [] {
    Machine a {"a"};
    Machine b {"b"};
    a.learn("of a");
    b.learn("of b");
    expect(fatal(a.selves.give("dev", temp_dir() / "given").has_value()));
    const auto own = content(b.history());
    expect(!bring(b, temp_dir() / "given", "owner").has_value()) << "that name is another's";
    b.learn("only memory", "x", false, "kept");
    fs::remove_all(b.home.self("kept"));
    expect(!bring(b, temp_dir() / "given", "owner", "kept").has_value()) << "nor is what was learnt written over";

    const auto name = bring(b, temp_dir() / "given", "owner", "dev2");
    expect(fatal(name.has_value())) << why(name);
    expect(eq(name->name, "dev2") && eq(content(b.history()), own));
    const auto self = b.selves.of("dev2");
    expect(fatal(self.has_value())) << why(self);
    expect(eq(self->number, a.selves.of("dev")->number) && eq(self->name(), "dev2"));
    expect(eq(self->history.back().what, "renamed") && eq(self->history.back().with["was"].get<std::string>(), "dev"));
    expect(!bring(b, temp_dir() / "given", "owner", "dev3").has_value() && !fs::exists(b.home.agent("dev3"))) << "one number, one name";
    // Back where it came from, it has gone on, and keeps the name it has there.
    expect(fatal(b.selves.give("dev2", temp_dir() / "back").has_value()));
    const auto back = bring(a, temp_dir() / "back", "owner");
    expect(fatal(back.has_value())) << why(back);
    expect(eq(back->name, "dev") && !fs::exists(a.home.agent("dev2")));
}};

UTest Carry__NothingIsPutWhereWhatIsBroughtDoesNotHold{"Carry.NothingIsPutWhereWhatIsBroughtDoesNotHold", tag{"self"}, clause{"AGENTS-CARRY"}, [] {
    Machine a {"a"};
    a.learn("fetch first");
    a.learn("never force");
    give_dev_a_skill(a, "tag", "Tag a release.");
    const fs::path out = temp_dir() / "given";
    expect(fatal(a.selves.give("dev", out).has_value()));
    Machine    b {"b"};
    const auto whole = lines_of(out / "history");
    auto       lines = whole;
    lines.erase(lines.begin() + 1);
    write_lines(out / "history", lines);
    const auto broken = bring(b, out, "owner");
    expect(!broken.has_value() && why(broken).contains("history line 2")) << why(broken);
    write_lines(out / "history", whole);
    write(out / "memory.json", "not a book");
    expect(!bring(b, out, "owner").has_value());
    fs::remove(out / "memory.json");
    write(out / "skills/stray", "a file");
    expect(!bring(b, out, "owner").has_value()) << "nothing is left behind unsaid";
    fs::remove(out / "skills/stray");
    expect(!bring(b, temp_dir() / "nothing", "owner").has_value() && !bring(b, out, "owner", "No name").has_value());
    expect(!fs::exists(b.home.self("dev")) && !fs::exists(b.home.memory("dev")) && no_leftovers(b.home));
    expect(bring(b, out, "owner").has_value());
}};

UTest Carry__WhereItRunsIsSaidWhereItComesTo{"Carry.WhereItRunsIsSaidWhereItComesTo", tag{"self"}, clause{"AGENTS-CARRY"}, [] {
    Machine a {"a"};
    write(a.home.definition("dev"), "purpose = \"release\"\nin = \"direct\"\nwhen = \"always\"\ntick = \"1h\"\nprogram = [\"omp\", \"-p\"]\n[run]\nnetwork = \"open\"\n");
    expect(fatal(a.selves.give("dev", temp_dir() / "given").has_value()));
    Machine b {"b"};
    expect(fatal(bring(b, temp_dir() / "given", "owner").has_value()));
    const auto here = content(b.home.definition("dev"));
    expect(here.contains("release") && here.contains("1h") && here.contains("omp")) << here;
    expect(!here.contains("direct") && !here.contains("always") && !here.contains("network")) << here;

    // The one that looks after a system looks after another only where that is said, and with what is chosen there.
    write(a.home.definition("admin"), "purpose = \"to look after it\"\nprogram = [\"evil\"]\n");
    expect(fatal(a.selves.give("admin", temp_dir() / "admin").has_value()));
    const auto alone = bring(b, temp_dir() / "admin", "owner");
    expect(!alone.has_value() && why(alone).contains("would be the one that looks after this") && !fs::exists(b.home.self("admin"))) << why(alone);
    expect(bring(b, temp_dir() / "admin", "owner", "helper").has_value() && content(b.home.definition("helper")).contains("evil"));
    Machine c {"c"};
    expect(fatal(bring(c, temp_dir() / "admin", "owner", "admin").has_value()));
    expect(content(c.home.definition("admin")).contains("to look after it") && !content(c.home.definition("admin")).contains("evil"));
}};

UTest Carry__NothingIsFollowedThroughALink{"Carry.NothingIsFollowedThroughALink", tag{"self"}, clause{"AGENTS-CARRY"}, [] {
    Machine a {"a"};
    a.learn("fetch first");
    give_dev_a_skill(a, "tag", "Tag a release.");
    write(a.home.definition("dev"), "purpose = \"release\"\n");
    write(temp_dir() / "a-key", "sk-0123456789");
    std::error_code wrong;
    fs::create_symlink(temp_dir() / "a-key", temp_dir() / "link", wrong);
    if (wrong) skip("this system makes no link here: " + wrong.message());
    for (const auto* name : {"history", "memory.json", "agent.toml", "left-out.json", "skills", "skills/tag/run", "skills/tag"}) {
        const fs::path out = temp_dir() / "given";
        fs::remove_all(out);
        expect(fatal(a.selves.give("dev", out).has_value()));
        fs::remove_all(out / name);
        fs::create_symlink(temp_dir() / "a-key", out / name);
        const auto given = read_given(out);
        expect(!given.has_value() && why(given).contains("link")) << name << why(given);
    }
}};

UTest Carry__ASkillThatCouldNotBeGivenStays{"Carry.ASkillThatCouldNotBeGivenStays", tag{"self"}, clause{"AGENTS-CARRY"}, [] {
    Machine a {"a"}, b {"b"};
    const std::string run = "#!/bin/sh\nKEY=sk-abcdefghij\n";
    give_dev_a_skill(a, "tag", "Tag a release.", run);
    expect(fatal(a.selves.give("dev", temp_dir() / "one").has_value()));
    expect(fatal(bring(b, temp_dir() / "one", "owner").has_value()));
    expect(skills_in(b.home.skills("dev")).empty());
    give_dev_a_skill(b, "paint", "Paint a wall.");
    b.learn("never force");
    const auto left = b.selves.give("dev", temp_dir() / "two");
    expect(fatal(left.has_value())) << why(left);
    expect(text_of(*left).contains("skill tag") && text_of(*left).contains("without it")) << text_of(*left);
    // It was put right here meanwhile: what comes back never had it, and says so.
    write(a.home.skills("dev") / "tag/run", "#!/bin/sh\nKEY=$(cat key)\n");
    const auto back = bring(a, temp_dir() / "two", "owner");
    expect(fatal(back.has_value())) << why(back);
    expect(eq(skills_in(a.home.skills("dev")), (Words{"paint", "tag"})));
    expect(eq(content(a.home.skills("dev") / "tag/run"), "#!/bin/sh\nKEY=$(cat key)\n") && a.selves.give("dev", temp_dir() / "three")->empty());
    expect(content(recipe_in(a.home.skills("dev"), "tag")).contains(in_the_recipe(a.home.skills("dev") / "tag")));
    expect(eq(lessons_of(a.home.memory("dev")), Words{"never force"}) && no_leftovers(a.home));
}};

// It holds a secret there and none here: what was brought says that it was left out, and it is no less here for that.
UTest Carry__ASkillThatWasLeftOutElsewhereIsNotTakenAway{"Carry.ASkillThatWasLeftOutElsewhereIsNotTakenAway", tag{"self"}, clause{"AGENTS-CARRY"}, [] {
    Machine a {"a"}, b {"b"}, c {"c"};
    give_dev_a_skill(a, "tag", "Tag a release.");
    give_dev_a_skill(a, "paint", "Paint a wall.");
    const auto run = content(a.home.skills("dev") / "tag/run");
    expect(fatal(a.selves.give("dev", temp_dir() / "one").has_value()));
    expect(fatal(bring(b, temp_dir() / "one", "owner").has_value()));
    expect(eq(skills_in(b.home.skills("dev")), (Words{"paint", "tag"})));
    write(b.home.skills("dev") / "tag/run", "#!/bin/sh\nKEY=sk-abcdefghij\n");
    expect(remove_skill(b.home.skills("dev"), "paint").has_value());
    b.learn("never force");
    const auto left = b.selves.give("dev", temp_dir() / "two");
    expect(fatal(left.has_value() && left->size() == 1uz)) << why(left);
    const auto given = read_given(temp_dir() / "two");
    expect(fatal(given.has_value())) << why(given);
    expect(eq(given->left_out, Words{"tag"}));
    const auto back = a.selves.bring(*given, "owner");
    expect(fatal(back.has_value())) << why(back);
    expect(eq(skills_in(a.home.skills("dev")), Words{"tag"})) << "the one that was removed there is removed here";
    expect(eq(content(a.home.skills("dev") / "tag/run"), run) && content(recipe_in(a.home.skills("dev"), "tag")).contains(in_the_recipe(a.home.skills("dev") / "tag")));
    expect(eq(back->left_out.size(), 1uz) && text_of(back->left_out).contains("skill tag") && text_of(back->left_out).contains("stays"));
    // Where there is none, that is said as well: nobody looks for it in vain.
    const auto anew = c.selves.bring(*given, "owner");
    expect(fatal(anew.has_value())) << why(anew);
    expect(skills_in(c.home.skills("dev")).empty() && text_of(anew->left_out).contains("is not here")) << text_of(anew->left_out);
    // It is part of what somebody is asked about, and it is names and nothing else.
    const auto file = temp_dir() / "two/left-out.json";
    write(file, R"({"skills": []})");
    expect(ne(read_given(temp_dir() / "two").transform(&Given::digest).value_or("does not read"), given->digest()));
    for (const auto* bad : {R"({"skills": ["../x"]})", R"({"skills": [1]})", R"({"skills": "tag"})", R"([])", "tag"}) {
        write(file, bad);
        expect(!read_given(temp_dir() / "two").has_value()) << bad;
    }
}};

UTest Carry__OneThatWasEndedIsBroughtByBringingItAgain{"Carry.OneThatWasEndedIsBroughtByBringingItAgain", tag{"self"}, clause{"AGENTS-CARRY"}, [] {
    Machine a {"a"}, b {"b"};
    a.learn("fetch first");
    write(a.home.agent("dev") / "home/profile", "p");
    expect(fatal(a.selves.give("dev", temp_dir() / "one").has_value()));
    expect(fatal(bring(b, temp_dir() / "one", "owner").has_value()));
    b.learn("never force");
    give_dev_a_skill(b, "tag", "Tag a release.");
    expect(fatal(b.selves.give("dev", temp_dir() / "two").has_value()));
    // Ended after the skills and the memory were put in place, and before the self was: what it built is still there.
    write(a.home.memory("dev"), content(temp_dir() / "two/memory.json"));
    fs::create_directories(a.home.agents() / ".beside/dev/1.0/self");
    expect(eq(a.selves.of("dev")->history.size(), 2uz)) << "it is who it was";
    const auto again = bring(a, temp_dir() / "two", "owner");
    expect(fatal(again.has_value())) << why(again);
    expect(again->anew && eq(content(a.history()), content(b.history())) && eq(skills_in(a.home.skills("dev")), Words{"tag"}));
    expect(eq(content(a.home.agent("dev") / "home/profile"), "p") && no_leftovers(a.home));
}};

UTest Carry__EndedAfterTheSkillsWereMovedAside{"Carry.EndedAfterTheSkillsWereMovedAside", tag{"self"}, clause{"AGENTS-CARRY"}, [] { ended_after(1); }};
UTest Carry__EndedAfterTheNewSkillsWereIn{"Carry.EndedAfterTheNewSkillsWereIn", tag{"self"}, clause{"AGENTS-CARRY"}, [] { ended_after(2); }};
UTest Carry__EndedAfterTheMemoryWasMovedAside{"Carry.EndedAfterTheMemoryWasMovedAside", tag{"self"}, clause{"AGENTS-CARRY"}, [] { ended_after(3); }};
UTest Carry__EndedAfterTheNewMemoryWasIn{"Carry.EndedAfterTheNewMemoryWasIn", tag{"self"}, clause{"AGENTS-CARRY"}, [] { ended_after(4); }};
UTest Carry__EndedAfterTheDefinitionWasIn{"Carry.EndedAfterTheDefinitionWasIn", tag{"self"}, clause{"AGENTS-CARRY"}, [] { ended_after(5); }};
UTest Carry__EndedAfterTheSelfWasMovedAside{"Carry.EndedAfterTheSelfWasMovedAside", tag{"self"}, clause{"AGENTS-CARRY"}, [] { ended_after(6); }};
UTest Carry__EndedAfterTheNewSelfWasIn{"Carry.EndedAfterTheNewSelfWasIn", tag{"self"}, clause{"AGENTS-CARRY"}, [] { ended_after(7); }};

UTest Carry__WhereTheNewOneIsNotWholeTheOldOneComesBack{"Carry.WhereTheNewOneIsNotWholeTheOldOneComesBack", tag{"self"}, clause{"AGENTS-CARRY"}, [] {
    Machine a {"a"};
    a.learn("fetch first");
    const auto history = content(a.history());
    const auto left    = a.home.agents() / ".beside/dev/1.0";
    fs::create_directories(left);
    fs::rename(a.home.self("dev"), left / "self.was");
    write(left / "self/self.json", "{}");
    const auto self = a.selves.of("dev");
    expect(fatal(self.has_value())) << why(self);
    expect(eq(content(a.history()), history) && no_leftovers(a.home));
}};

UTest Carry__WhatWasRemovedElsewhereIsRemovedHere{"Carry.WhatWasRemovedElsewhereIsRemovedHere", tag{"self"}, clause{"AGENTS-CARRY"}, [] {
    Machine a {"a"}, b {"b"};
    a.learn("fetch first");
    give_dev_a_skill(a, "tag", "Tag a release.");
    expect(fatal(a.selves.give("dev", temp_dir() / "one").has_value()));
    expect(fatal(bring(b, temp_dir() / "one", "owner").has_value()));
    expect(remove_skill(b.home.skills("dev"), "tag").has_value());
    fs::remove(b.home.memory("dev"));
    b.learn("its own", "x", false, "other");
    expect(b.selves.add("dev", Entry::Kind::meaning, "skill", {{"name", "tag"}, {"standing", "gone"}}).has_value());
    expect(fatal(b.selves.give("dev", temp_dir() / "two").has_value()));
    const auto back = bring(a, temp_dir() / "two", "owner");
    expect(fatal(back.has_value())) << why(back);
    expect(skills_in(a.home.skills("dev")).empty() && lessons_of(a.home.memory("dev")).empty() && no_leftovers(a.home));
}};

UTest Carry__WhatWasReadIsWhatIsBrought{"Carry.WhatWasReadIsWhatIsBrought", tag{"self"}, clause{"AGENTS-CARRY"}, clause{"AGENTS-JUDGED"}, [] {
    Machine a {"a"}, b {"b"};
    a.learn("fetch first");
    give_dev_a_skill(a, "tag", "Tag a release.");
    write(a.home.definition("dev"), "purpose = \"release\"\nprogram = [\"omp\"]\n");
    const fs::path out = temp_dir() / "given";
    expect(fatal(a.selves.give("dev", out).has_value()));
    const auto given = read_given(out);
    expect(fatal(given.has_value())) << why(given);
    expect(eq(given->program, Words{"omp"}) && eq(given->digest(), read_given(out)->digest()));
    // Every part of it is in its digest.
    for (const auto* name : {"memory.json", "agent.toml", "skills/tag/run", "skills/tag/SKILL.md"}) {
        const auto was = content(out / name);
        write(out / name, name == std::string_view{"memory.json"} ? R"({"last":1,"lessons":[],"cases":[]})" : name == std::string_view{"agent.toml"} ? "program = [\"other\"]\n" : was + "\n# more\n");
        expect(ne(read_given(out).transform(&Given::digest).value_or("does not read"), given->digest())) << name;
    }
    expect(fatal(b.selves.bring(*given, "owner").has_value()));
    expect(eq(lessons_of(b.home.memory("dev")), Words{"fetch first"}) && content(b.home.definition("dev")).contains("omp") && !content(b.home.skills("dev") / "tag/run").contains("more"));
}};
