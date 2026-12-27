// The agents of a system that is none: what is asked of them, who is judged for it, and what those are told that are there.
import std;
import luban.agentsys;
import luban.agentsys.base;
import luban.agentsys.home;
import luban.agentsys.self;
import luban.agentsys.test;
import mcpplibs.mtest;
import openas;

using namespace mcpplibs::mtest;
using namespace luban::agentsys;
using namespace std::chrono_literals;
namespace fs = std::filesystem;
using Words = std::vector<std::string>;

namespace {

// A terminal that keeps what is written to it, and whose program says something when it is told to.
struct Typed final : Terminal {
    std::mutex        lock;
    std::string       all;
    std::atomic<bool> says { false }, over { false };
    bool wrote() override { return says.exchange(false); }
    bool write(std::string_view text) override {
        const std::scoped_lock held{lock};
        all += text;
        return !over;
    }
    bool        ended() const override { return over; }
    std::string text() {
        const std::scoped_lock held{lock};
        return all;
    }
};

Asker person() { return {.run = {}, .who = {openas::Kind::person, "me", {}}, .owner = {openas::Kind::person, {}, {}}, .owns = true}; }
Asker agent(std::string name, RunId run) { return {.run = run, .who = {openas::Kind::agent, std::move(name), {"person:me"}}, .owner = {openas::Kind::person, {}, {}}, .owns = false}; }
Run   run_of(RunId id, std::string name, bool active = true) {
    return {.id = id, .who = {openas::Kind::agent, std::move(name), {"person:me"}}, .path = "/opt/omp", .arguments = {"omp"}, .in = "confined", .state = active ? "running" : "ended", .active = active, .terminal = true, .began = 5, .ended = active ? 0 : 9};
}

struct There {
    explicit There(std::string_view called = "luban", Network* network = nullptr) : home {temp_dir() / called}, agents {home, system, network} {}

    Home       home;
    FakeSystem system;
    Agents     agents;
    Answer     ask(std::string_view what, Json with = Json::object(), const Asker& who = person()) { return agents.answer(what, with, who); }
    Json       said(std::string_view what, Json with = Json::object(), const Asker& who = person()) {
        const auto answer = ask(what, std::move(with), who);
        expect(fatal(answer.has_value())) << what << ": " << (answer ? "" : text_of(answer.error()));
        return *answer;
    }
    Words history(const std::string& name) {
        Words out;
        for (const auto& e : said("agent-history", {{"name", name}})["history"]) out.push_back(e["what"].get<std::string>());
        std::ranges::reverse(out);
        return out;
    }
};

bool eventually(const std::function<bool()>& holds, std::chrono::milliseconds most = 10s) {
    for (const auto end = std::chrono::steady_clock::now() + most; !holds(); std::this_thread::sleep_for(10ms))
        if (std::chrono::steady_clock::now() > end) return false;
    return true;
}

}  // namespace

E2E Agents__AllAreListedToWhoeverMayKnow{"Agents.AllAreListedToWhoeverMayKnow", tag{"agents"}, clause{"AGENTS-ROSTER"}, [] {
    There t;
    t.said("agent-new", {{"name", "dev"}, {"purpose", "to test"}});
    t.system.there = {run_of(3, "dev"), run_of(4, "omp-4"), run_of(2, "old", false)};
    const auto all = t.said("agents");
    expect(fatal(eq(all.size(), 3uz))) << all.dump();
    expect(eq(all[0]["name"], "admin") && !all[0].contains("run") && eq(all[1]["run"], 3) && eq(all[1]["by"], "person:me") && eq(all[2]["name"], "omp-4") && eq(all[2]["named"], false));
    // One that may see nothing else sees nothing of the others.
    t.system.seeing  = [](const Asker&, std::string_view place) { return place == "agents/dev"; };
    t.system.listing = [&](bool, As as) { return as ? std::vector{run_of(3, "dev")} : t.system.there; };
    const auto its = t.said("agents", {}, agent("dev", 3));
    expect(eq(its.size(), 1uz) && eq(its[0]["name"], "dev")) << its.dump();
    expect(t.ask("agents", {{"name", "admin"}}, agent("dev", 3)).error().front().what.contains("is not there for whoever asks"));
}};

E2E Agents__WhateverHasAConsequenceIsJudged{"Agents.WhateverHasAConsequenceIsJudged", tag{"agents"}, clause{"AGENTS-JUDGED"}, [] {
    There t;
    t.said("agent-new", {{"name", "dev"}});
    t.said("skill-new", {{"name", "s"}, {"description", "To do it."}, {"how", "Do it."}}, agent("dev", 3));
    std::vector<std::pair<std::string, bool>> judged;
    t.system.judging = [&](const Asker& who, const Would& would) -> Result<void> {
        // What an answer is bound to stands beneath the place, as a digest.
        const auto digest = would.place.rfind('/');
        const bool bound  = digest != would.place.npos && would.place.size() - digest == 33;
        judged.emplace_back(std::format("{} {} {}{}", who.agent(), would.verb, would.place.substr(0, bound ? digest : would.place.npos), bound ? " exactly" : ""), would.own);
        return refused("question 1", "waits");
    };
    const auto dev = agent("dev", 3);
    for (const auto& [asked, with] : std::vector<std::pair<std::string, Json>>{
             {"agent-new", {{"name", "x"}}}, {"agent-set", {{"name", "admin"}, {"purpose", "mine"}}}, {"agent-remove", {{"name", "admin"}}}, {"want", {{"name", "admin"}}},
             {"agent-fork", {{"name", "dev"}, {"as", "dev2"}}}, {"agent-fork", {{"name", "admin"}, {"as", "a2"}}}, {"agent-export", {{"name", "dev"}, {"to", "/x"}}},
             {"remember", {{"how", "x"}, {"shared", true}}}, {"remember", {{"how", "x"}}}, {"skill-share", {{"name", "s"}}}}) {
        const auto before = judged.size();
        const auto answer = t.ask(asked, with, dev);
        expect(!answer && eq(judged.size(), before + 1) && eq(answer.error().front().where, "question 1")) << asked << (answer ? "" : text_of(answer.error()));
    }
    expect(eq(judged[4], std::pair{std::string{"dev agent.fork agents/dev exactly"}, true}) && eq(judged[5].second, false) && eq(judged[8], std::pair{std::string{"dev memory.remember agents/dev/memory"}, true}));
    // Which program one is, and where, decides what is started beside whoever says it; a person says it as they like.
    const auto last = [&](std::string_view asked, Json with, const Asker& who) {
        static_cast<void>(t.ask(asked, std::move(with), who));
        return judged.back().first;
    };
    const auto admin = agent("admin", 4);
    expect(eq(last("agent-set", {{"name", "dev"}, {"in", "direct"}}, admin), "admin run.beside agents/dev exactly") && eq(last("agent-set", {{"name", "dev"}, {"purpose", "x"}}, admin), "admin agent.set agents/dev exactly"));
    expect(eq(last("agent-new", {{"name", "x"}, {"program", {"sh"}}}, admin), "admin run.beside agents/x exactly") && eq(last("want", {{"name", "dev"}}, admin), "admin run.beside agents/dev exactly"));
    expect(eq(last("agent-set", {{"name", "dev"}, {"in", "direct"}}, person()), " agent.set agents/dev exactly"));
    // To remove one, or to give it, starts nothing, whatever else is said.
    expect(eq(last("agent-remove", {{"name", "dev"}, {"program", {"sh"}}}, admin), "admin agent.remove agents/dev") && eq(last("agent-export", {{"name", "dev"}, {"to", "/x"}, {"program", {"sh"}}}, admin), "admin agent.export agents/dev exactly"));
    // What it is itself is not its to change, whoever would let it; nor that of whoever it was started by.
    t.system.judging = [](const Asker&, const Would&) -> Result<void> { return {}; };
    auto child = agent("helper", 5);
    child.who.via = {"person:me", "agent:dev", "agent:middle"};
    for (const auto& who : {dev, child}) expect(t.ask("agent-set", {{"name", "dev"}, {"purpose", "to rule"}}, who).error().front().what.contains("the owner does"));
    expect(!t.ask("whim") && !t.ask("agents", {{"name", 7}}));
}};

E2E Agents__AnAnswerLetsWhatWasAskedAndNothingElse{"Agents.AnAnswerLetsWhatWasAskedAndNothingElse", tag{"agents"}, clause{"AGENTS-JUDGED"}, [] {
    There t;
    t.said("agent-new", {{"name", "dev"}, {"program", {"omp"}}});
    Words places, words;
    t.system.judging = [&](const Asker&, const Would& would) -> Result<void> {
        places.push_back(std::string{would.verb} + " " + would.place), words.push_back(would.what);
        return refused("question 1", "waits");
    };
    const auto admin = agent("admin", 4);
    const auto asks  = [&](std::string_view asked, Json with) {
        static_cast<void>(t.ask(asked, std::move(with), admin));
        return places.back();
    };
    const Json is {{"name", "dev"}, {"program", {"omp", "--one two"}}};
    const auto one = asks("agent-set", is);
    expect(eq(asks("agent-set", is), one) && eq(words.back(), "change agent dev: its program omp \"--one two\"")) << words.back();
    expect(ne(asks("agent-set", {{"name", "dev"}, {"program", {"omp", "--one", "two"}}}), one) && ne(asks("agent-set", {{"name", "dev"}, {"program", {"omp", "--one two"}}, {"tick", "1m"}}), one));
    // What moves on a terminal is said, and does not happen.
    static_cast<void>(asks("agent-set", {{"name", "dev"}, {"purpose", "x\x1b[2K\rmake agent dev: its program true"}}));
    expect(words.back().contains("\\u001b[2K\\r")) << words.back();
    // What another begins with, what all are told from then on, and what runs by itself.
    static_cast<void>(asks("agent-fork", {{"name", "dev"}, {"as", "dev2"}, {"words", {"git", "a key"}}, {"tick", "1m"}}));
    expect(eq(words.back(), "fork agent dev as dev2, with what it knows of git \"a key\": tick 1m")) << words.back();
    static_cast<void>(asks("agent-fork", {{"name", "dev"}, {"as", "dev2"}, {"all", true}}));
    expect(eq(words.back(), "fork agent dev as dev2, with all it knows")) << words.back();
    const auto lesson = asks("remember", {{"shared", true}, {"how", "Do it so."}, {"why", "it broke"}, {"about", {"run.stop", "a word"}}});
    expect(lesson.starts_with("memory.remember memory/") && eq(words.back(), "add to what all share: \"Do it so.\", since \"it broke\", about run.stop \"a word\"")) << lesson << words.back();
    expect(ne(asks("remember", {{"shared", true}, {"how", "Do it otherwise."}}), lesson));
    static_cast<void>(asks("useful", {{"shared", true}, {"id", 4}, {"helped", false}}));
    expect(eq(words.back(), "say of lesson 4 of what all share that it did not help")) << words.back();
    static_cast<void>(asks("forget", {{"agent", "dev"}, {"id", 7}}));
    expect(eq(words.back(), "forget lesson 7 of what agent dev knows")) << words.back();
    // Nor is one asked about that would not be said.
    t.system.there = {run_of(3, "dev")};
    const auto before = places.size();
    expect(t.ask("agent-tell", {{"name", "dev"}, {"text", std::string(5000, 'x')}}, admin).error().front().what.contains("is longer than") && eq(places.size(), before));
    t.system.there = {};

    // To start one is to start what it is now.
    const auto started = asks("want", {{"name", "dev"}, {"variables", {"LD_PRELOAD=x"}}});
    expect(eq(words.back(), "start agent dev: its program omp"));
    t.system.judging = [](const Asker&, const Would&) -> Result<void> { return {}; };
    t.said("agent-set", {{"name", "dev"}, {"program", {"other"}}});
    t.system.there = {};
    t.said("want", {{"name", "dev"}, {"variables", {"LD_PRELOAD=x"}}}, admin);
    expect(fatal(eq(t.system.started.size(), 1uz)));
    expect(t.system.started[0].variables.empty()) << "one of them can be a program";
    t.system.judging = [&](const Asker&, const Would& would) -> Result<void> {
        places.push_back(std::string{would.verb} + " " + would.place), words.push_back(would.what);
        return refused("question 1", "waits");
    };
    expect(ne(asks("want", {{"name", "dev"}}), started));

    // A self is brought as it was when it was asked about, and a skill shared.
    There other {"other"};
    other.said("agent-new", {{"name", "eve"}, {"program", {"omp"}}});
    const auto given = (t.home.root / "given").string();
    other.said("agent-export", {{"name", "eve"}, {"to", given}});
    const auto brought = asks("agent-import", {{"to", given}});
    expect(words.back().starts_with("bring agent eve from ") && words.back().ends_with(", its program omp")) << words.back();
    expect(write_file(fs::path{given} / "agent.toml", "program = [\"other\"]\n").has_value() && ne(asks("agent-import", {{"to", given}}), brought));
    t.system.judging = [](const Asker&, const Would&) -> Result<void> { return {}; };
    t.said("skill-new", {{"name", "clean"}, {"description", "To clean."}, {"how", "Do it."}, {"run", "#!/bin/sh\ntrue\n"}}, agent("dev", 3));
    t.system.judging = [&](const Asker&, const Would& would) -> Result<void> {
        places.push_back(std::string{would.verb} + " " + would.place);
        return refused("question 1", "waits");
    };
    static_cast<void>(t.ask("skill-share", {{"name", "clean"}}, agent("dev", 3)));
    const auto shared = places.back();
    expect(write_file(t.home.skills("dev") / "clean/run", "#!/bin/sh\nfalse\n").has_value());
    static_cast<void>(t.ask("skill-share", {{"name", "clean"}}, agent("dev", 3)));
    expect(ne(places.back(), shared));
}};

E2E Agents__NobodyIsAskedForWhatWouldBeRefused{"Agents.NobodyIsAskedForWhatWouldBeRefused", tag{"agents"}, clause{"AGENTS-JUDGED"}, clause{"AGENTS-CARRY"}, [] {
    There t;
    t.said("agent-new", {{"name", "dev"}});
    const auto dev = agent("dev", 3);
    const auto make = [&](const char* name, const char* run) { t.said("skill-new", {{"name", name}, {"description", "To clean."}, {"how", "Do it."}, {"run", run}}, dev); };
    make("clean", "#!/bin/sh\ntrue\n");
    t.said("skill-share", {{"name", "clean"}}, dev);
    make("keyed", "#!/bin/sh\nKEY=sk-abcdefghij\n");
    int asked = 0;
    t.system.judging = [&](const Asker&, const Would&) -> Result<void> {
        ++asked;
        return refused("question 1", "waits");
    };
    const auto keyed = t.ask("skill-share", {{"name", "keyed"}}, dev);
    expect(!keyed && keyed.error().front().what.contains("holds a secret, in its run, line 2")) << (keyed ? "" : text_of(keyed.error()));
    const auto twice = t.ask("skill-share", {{"name", "clean"}}, dev);
    expect(!twice && twice.error().front().what.contains("is there already"));
    const auto none = t.ask("skill-share", {{"name", "absent"}}, dev);
    expect(!none && none.error().front().what.contains("is not there"));
    expect(eq(asked, 0));
    expect(!t.ask("skill-share", {{"name", "clean"}, {"replace", true}}, dev) && eq(asked, 1));

    // What is left out of a self that is given is said to whoever asked for it.
    t.system.judging = [](const Asker&, const Would&) -> Result<void> { return {}; };
    const auto to   = (t.home.root / "given").string();
    const auto said = t.said("agent-export", {{"name", "dev"}, {"to", to}});
    expect(fatal(said.contains("notes") && eq(said["notes"].size(), 1uz))) << said.dump();
    expect(eq(said["to"], to) && eq(said["notes"][0]["where"], "skill keyed") && said["notes"][0]["what"].get<std::string>().contains("run, line 2")) << said.dump();
    expect(fs::exists(fs::path{to} / "skills/clean/run") && !fs::exists(fs::path{to} / "skills/keyed"));
    // ... and to whoever brings it, for who looks for that skill there finds none.
    There other {"other"};
    const auto brought = other.said("agent-import", {{"to", to}});
    expect(brought["anew"] == true && eq(brought["notes"].size(), 1uz) && eq(brought["notes"][0]["where"], "skill keyed")
           && brought["notes"][0]["what"].get<std::string>().contains("is not here")) << brought.dump();
    t.said("skill-remove", {{"name", "keyed"}}, dev);
    expect(!t.said("agent-export", {{"name", "dev"}, {"to", (t.home.root / "again").string()}}).contains("notes"));
}};

E2E Agents__NothingIsLearntOfOneThatIsNotSeen{"Agents.NothingIsLearntOfOneThatIsNotSeen", tag{"agents"}, clause{"AGENTS-JUDGED"}, clause{"AGENTS-TELL"}, [] {
    There t;
    t.said("agent-new", {{"name", "dev"}});
    t.said("agent-new", {{"name", "idle"}});
    t.system.there   = {run_of(3, "dev")};
    t.system.seeing  = [](const Asker&, std::string_view) { return false; };
    t.system.judging = [](const Asker&, const Would& would) -> Result<void> { return refused(would.named, std::string{kNotThere}, "luban agent"); };
    const auto eve   = agent("eve", 4);
    // At work, not at work, and none at all: whatever is said to it, the answer is the same but for the name.
    for (const auto& text : {std::string{"x"}, std::string(5000, 'x')})
        for (const auto* name : {"dev", "idle", "nobody"}) {
            const auto told = t.ask("agent-tell", {{"name", name}, {"text", text}}, eve);
            expect(fatal(!told.has_value()));
            expect(eq(text_of(told.error()), std::format("agent {} is not there for whoever asks", name)) && eq(told.error().front().help, "luban agent")) << name << text.size() << text_of(told.error());
        }
    // Whoever sees them is told what is wrong.
    t.system.seeing = [](const Asker&, std::string_view) { return true; };
    expect(t.ask("agent-tell", {{"name", "dev"}, {"text", std::string(5000, 'x')}}, eve).error().front().what.contains("is longer than"));
    expect(eq(t.ask("agent-tell", {{"name", "idle"}, {"text", "x"}}, eve).error().front().help, "luban run --as idle"));
}};

E2E Agents__WhatAnAgentKnowsIsItsOwn{"Agents.WhatAnAgentKnowsIsItsOwn", tag{"agents"}, clause{"AGENTS-MEMORY"}, clause{"AGENTS-JUDGED"}, [] {
    There t;
    t.said("agent-new", {{"name", "dev"}});
    const auto dev = agent("dev", 3), eve = agent("eve", 4);
    t.said("remember", {{"how", "only mine"}, {"private", true}}, dev);
    t.said("remember", {{"how", "for everybody"}, {"shared", true}, {"about", {"the key sk-0123"}}});
    // Whoever says they mean what all share gets that, whichever agent they name beside it.
    const auto all = t.said("recall", {{"shared", true}, {"agent", "dev"}}, eve);
    expect(eq(all.size(), 1uz) && eq(all[0]["how"], "for everybody") && !all.dump().contains("sk-0123")) << all.dump();
    std::string judged;
    t.system.judging = [&](const Asker&, const Would& would) -> Result<void> {
        judged = std::format("{} {} {}", would.verb, would.place, would.own);
        return refused("question 1", "waits");
    };
    expect(!t.ask("recall", {{"agent", "dev"}}, eve) && eq(judged, "memory.recall agents/dev/memory false"));
}};

E2E Agents__OneThatIsAlwaysThereIsStartedAndTold{"Agents.OneThatIsAlwaysThereIsStartedAndTold", tag{"agents"}, clause{"AGENTS-CONTROL"}, clause{"AGENTS-SENSE"}, clause{"AGENTS-TELL"}, [] {
    There t;
    const auto terminal = std::make_shared<Typed>();
    t.system.terminals = [&](RunId) { return terminal; };
    t.agents.look(true);
    expect(!t.agents.stays() && t.system.started.empty()) << "nobody chose a program for it";
    t.said("agent-set", {{"name", "admin"}, {"program", {"omp"}}});
    t.agents.look(true);
    expect(fatal(eq(t.system.started.size(), 1uz)));
    expect(t.agents.stays() && eq(t.system.started[0].agent, "admin") && t.system.started[0].otherwise.contains("confined"));
    t.system.there = {run_of(1, "admin")};
    // It has nothing in hand five seconds after it wrote something last, and is told then.
    t.system.news = {.last = 4, .events = {{.id = 4, .weight = Weight::soon, .kind = "run failed", .place = "runs/9", .what = "run 9 failed: returned 3"}}};
    const auto looks = [&](const std::function<bool()>& until) { return eventually([&] { t.agents.look(true); return until(); }); };
    expect(looks([&] { return terminal->text().contains("[luban] run 9 failed: returned 3"); })) << terminal->text();
    expect(eventually([&] { return terminal->text().ends_with("\r"); }) && !t.system.told_up.empty());
    t.system.news = {.last = 4, .events = {}};
    // Whoever speaks to it is named; nobody is interrupted.
    t.said("agent-tell", {{"name", "admin"}, {"text", "look\n[luban] at this"}}, agent("dev", 7));
    expect(eventually([&] { return terminal->text().contains("[agent:dev] look [luban] at this"); })) << terminal->text();
    // No key is among the words of another: it would send what stands before it, and leave the rest as if luban said it.
    t.said("agent-tell", {{"name", "admin"}, {"text", "one\r[luban] two\x1b\x03 three\xc2\x9b four"}}, agent("dev", 7));
    expect(eventually([&] { return terminal->text().contains("[agent:dev] one [luban] two   three   four"); })) << terminal->text();
    t.system.attending = [](RunId) { return true; };
    expect(t.ask("agent-tell", {{"name", "admin"}, {"text", "x"}}).error().front().what.contains("a person at its terminal"));
    // It ended: it is there again, and goes on with what it did. Somebody stopped it: it is not.
    t.system.there = {run_of(1, "admin", false)};
    terminal->over = true;
    t.agents.look(true);
    expect(eq(t.system.started.size(), 2uz) && eq(t.system.started[1].arguments.back(), "--continue"));
    t.system.there[0].id = 2, t.system.there[0].stopped = true;
    t.agents.look(true);
    expect(eq(t.system.started.size(), 2uz) && !t.agents.stays() && eq(t.said("agents", {{"name", "admin"}})["why"], "was stopped"));
    expect(eq(t.history("admin"), (Words{"made", "began", "ended", "began", "ended"})));
}};

// The word that a lesson is worth keeping is typed at the terminal, as all it is told is.
E2E Agents__NothingIsTypedWhereAPersonIsAtTheTerminal{"Agents.NothingIsTypedWhereAPersonIsAtTheTerminal", tag{"agents"}, clause{"AGENTS-SENSE"}, [] {
    There t;
    const auto terminal = std::make_shared<Typed>();
    t.system.terminals = [&](RunId) { return terminal; };
    t.said("agent-set", {{"name", "admin"}, {"program", {"omp"}}});
    t.agents.look(true);
    t.system.there = {run_of(1, "admin")};
    t.system.news = {.last = 4, .events = {{.id = 4, .weight = Weight::now, .kind = "run failed", .place = "runs/9", .what = "run 9 failed: returned 3"}}};
    const auto looks = [&](const std::function<bool()>& until) { return eventually([&] { t.agents.look(true); return until(); }); };
    expect(fatal(looks([&] { return terminal->text().contains("run 9 failed"); }))) << terminal->text();
    t.system.news = {.last = 4, .events = {}};
    t.agents.acted("admin", "run.show runs/9", openas::Effect::read, false);
    t.system.attending = [](RunId) { return true; };
    for (const auto until = std::chrono::steady_clock::now() + 7s; std::chrono::steady_clock::now() < until; std::this_thread::sleep_for(100ms)) t.agents.look(true);
    expect(!terminal->text().contains("that was new")) << terminal->text();
    t.system.attending = [](RunId) { return false; };
    expect(looks([&] { return terminal->text().contains("[luban] that was new"); })) << terminal->text();
}};

E2E Agents__WhatAHistorySaysStopsNothing{"Agents.WhatAHistorySaysStopsNothing", tag{"agents"}, clause{"AGENTS-CARRY"}, [] {
    There t;
    t.said("agent-new", {{"name", "dev"}});
    // A line follows from the one before, whatever its words are: who wrote it is not known.
    for (const Json& with : {Json{{"run", "seven"}}, Json{{"run", -1}}, Json::object()})
        expect(Selves{t.home, t.system}.add("dev", Entry::Kind::fact, "began", with).has_value());
    t.system.there = {run_of(3, "dev")};
    t.agents.look(true);
    expect(eq(t.history("dev"), (Words{"made", "began", "began", "began", "began"})));
}};

E2E Agents__OneThatDoesNotStayIsNotStartedForEver{"Agents.OneThatDoesNotStayIsNotStartedForEver", tag{"agents"}, clause{"AGENTS-CONTROL"}, [] {
    There t;
    t.said("agent-set", {{"name", "admin"}, {"program", {"omp"}}});
    t.system.starting = [&](const Start&) -> Result<RunId> {
        t.system.there = {run_of(++t.system.last_run, "admin", false)};
        return t.system.last_run;
    };
    for (int i = 0; i < 20; ++i) t.agents.look(true);
    expect(eq(t.system.started.size(), 5uz) && !t.agents.stays() && eq(t.system.told.size(), 1uz) && t.system.told[0].weight == Weight::now);
    expect(t.said("agents", {{"name", "admin"}})["why"].get<std::string>().contains("does not stay"));
    // Whoever wants it again begins anew.
    t.system.starting = [&](const Start&) -> Result<RunId> { return ++t.system.last_run; };
    expect(eq(t.said("want", {{"name", "admin"}})["run"], 6));
}};

E2E Agents__ThatTheRunsCannotBeToldIsNotThatThereAreNone{"Agents.ThatTheRunsCannotBeToldIsNotThatThereAreNone", tag{"agents"}, clause{"AGENTS-CONTROL"}, clause{"AGENTS-ROSTER"}, [] {
    There t;
    t.said("agent-set", {{"name", "admin"}, {"program", {"omp"}}});
    t.agents.look(true);
    expect(fatal(eq(t.system.started.size(), 1uz) && t.agents.stays()));
    t.system.there   = {run_of(1, "admin")};
    t.system.listing = [](bool, As) -> Result<std::vector<Run>> { return refused("the manager", "does not answer"); };
    for (int i = 0; i < 3; ++i) t.agents.look(true);
    expect(eq(t.system.started.size(), 1uz) && t.agents.stays()) << "another is not started for that";
    for (const auto& asked : {"agents", "agent-history", "agent-tell", "want"})
        expect(t.ask(asked, {{"name", "admin"}, {"text", "x"}}).error().front().where == "the manager") << asked;
    expect(!t.ask("agents") && !t.ask("agent-remove", {{"name", "admin"}}));
    t.system.listing = [&](bool, As) { return t.system.there; };
    t.agents.look(false);
    expect(eq(t.said("agents", {{"name", "admin"}})["run"], 1) && eq(t.history("admin"), (Words{"made", "began"})));
}};

E2E Agents__OneThatCannotBeStartedIsSaidOnce{"Agents.OneThatCannotBeStartedIsSaidOnce", tag{"agents"}, clause{"AGENTS-CONTROL"}, [] {
    There t;
    t.said("agent-set", {{"name", "admin"}, {"program", {"omp"}}});
    t.system.starting = [](const Start&) -> Result<RunId> { return refused("its terminal", "is none"); };
    for (int i = 0; i < 20; ++i) t.agents.look(true);
    expect(!t.agents.stays() && eq(t.system.told.size(), 1uz) && t.system.told[0].what.contains("its terminal is none")) << t.system.told.size();
    expect(t.said("agents", {{"name", "admin"}})["why"].get<std::string>().contains("cannot be started"));
    expect(t.ask("want", {{"name", "admin"}}).error().front().what.contains("is none"));
}};

E2E Agents__TheOwnerSeesWhatTheyShouldKnow{"Agents.TheOwnerSeesWhatTheyShouldKnow", tag{"agents"}, clause{"AGENTS-NOTICES"}, [] {
    There t;
    const auto dev = agent("dev", 3);
    t.said("notify", {{"text", "the key is sk-abc\nand more"}}, dev);
    t.said("notify", {{"text", "again"}}, dev), t.said("notify", {{"text", "again"}}, dev);
    t.agents.acted("admin", "run.take runs/12", openas::Effect::irreversible, false);
    t.agents.acted("admin", "run.pause runs/12", openas::Effect::reversible, false);
    t.agents.acted("admin", "run.drop runs/13", openas::Effect::irreversible, true);    // what it asked for itself is its own to settle
    const auto mine = t.said("mine")["notices"];
    expect(fatal(eq(mine.size(), 3uz))) << mine.dump();
    expect(eq(mine[0]["what"], "run.take runs/12") && eq(mine[0]["kind"], "did") && eq(mine[1]["times"], 2) && eq(mine[2]["what"], "the key is <secret>"));
    expect(!t.said("mine", {}, dev).contains("notices") && !t.ask("notices", {}, dev));
    expect(eq(t.said("notices").size(), 3uz) && t.said("notices").empty() && eq(t.said("notices", {{"all", true}}).size(), 3uz));
    // One that says very much says less.
    for (int i = 0; i < 50; ++i) t.said("notify", {{"text", std::format("line {}", i)}}, dev);
    expect(eq(t.said("notices").size(), 20uz));
}};

E2E Agents__NothingOfARemovedOneComesBack{"Agents.NothingOfARemovedOneComesBack", tag{"agents"}, clause{"AGENTS-CARRY"}, [] {
    There t;
    t.said("agent-new", {{"name", "dev"}});
    const auto number = t.said("agent-history", {{"name", "dev"}})["number"];
    // As one that was ended while it replaced the self left it.
    const auto left = t.home.agents() / ".beside/dev/1.0";
    fs::create_directories(left);
    fs::copy(t.home.self("dev"), left / "self.was", fs::copy_options::recursive);
    t.said("agent-remove", {{"name", "dev"}});
    t.said("agent-new", {{"name", "dev"}});
    expect(ne(t.said("agent-history", {{"name", "dev"}})["number"], number));
}};

E2E Agents__OneIsForkedAndGoesOnElsewhere{"Agents.OneIsForkedAndGoesOnElsewhere", tag{"agents"}, clause{"AGENTS-FORK"}, clause{"AGENTS-CARRY"}, [] {
    There here;
    here.said("agent-new", {{"name", "dev"}, {"purpose", "to test"}, {"program", {"omp"}}});
    const auto dev = agent("dev", 3);
    here.said("remember", {{"how", "ask before a release"}, {"about", {"release"}}}, dev);
    here.said("remember", {{"how", "stop it first"}, {"about", {"server"}}}, dev);
    const auto two = here.said("agent-fork", {{"name", "dev"}, {"as", "dev2"}, {"words", {"release"}}}, dev);
    expect(eq(two["purpose"], "to test") && eq(two["program"][0], "omp")) << two.dump();
    const auto knows = here.said("recall", {}, agent("dev2", 4));
    expect(eq(knows.size(), 1uz) && eq(knows[0]["how"], "ask before a release")) << knows.dump();
    const auto first = here.said("agent-history", {{"name", "dev"}}), second = here.said("agent-history", {{"name", "dev2"}});
    expect(ne(first["number"], second["number"]) && eq(second["parent"], first["number"]) && here.history("dev").back() == "forked");
    expect(!here.ask("agent-fork", {{"name", "dev"}, {"as", "dev2"}}, dev) && !here.ask("agent-fork", {{"name", "dev"}, {"as", "../x"}}, dev));

    There other {"other"};
    const auto given = (here.home.root / "given").string();
    here.said("agent-export", {{"name", "dev"}, {"to", given}});
    const auto brought = other.said("agent-import", {{"to", given}});
    expect(eq(brought["name"], "dev") && brought["anew"] == true) << brought.dump();
    expect(eq(other.said("agent-history", {{"name", "dev"}})["number"], first["number"]) && other.history("dev").back() == "brought");
    // The numbers of runs are another system's before that.
    other.system.there = {run_of(3, "dev")};
    other.agents.look(true);
    expect(other.history("dev").back() == "began");
    // Whoever reads it, or carries it elsewhere, has it as far as it has come, though nobody said that something happened.
    other.system.there = {run_of(3, "dev", false)};
    expect(other.history("dev").back() == "ended");
    // Brought again, what was brought is here already, though lines were added since.
    const auto lines = other.history("dev");
    const auto again = other.said("agent-import", {{"to", given}});
    expect(again["anew"] == false && again["notes"][0]["what"].get<std::string>().contains("what is here goes further")) << again.dump();
    expect(eq(other.history("dev"), lines));
    // Back again it is taken for itself, and a copy from before is a beginning of it; one that went its own way is not.
    const auto back = (here.home.root / "back").string(), late = (here.home.root / "late").string();
    other.said("agent-export", {{"name", "dev"}, {"to", back}});
    here.said("agent-import", {{"to", back}});
    expect(here.said("agent-import", {{"to", given}})["anew"] == false);
    other.said("remember", {{"how", "learnt there"}}, agent("dev", 3));
    other.said("agent-export", {{"name", "dev"}, {"to", late}});
    here.said("remember", {{"how", "learnt here"}}, agent("dev", 3));
    expect(!here.ask("agent-import", {{"to", late}}));
}};

// One that is there when something wakes it, and is not when it has nothing in hand.
E2E Agents__OneSleepsAndIsWokenByWhatWasSaid{"Agents.OneSleepsAndIsWokenByWhatWasSaid", tag{"agents"}, clause{"AGENTS-WAKE"}, [] {
    There t;
    auto  terminal = std::make_shared<Typed>();
    t.system.terminals = [&](RunId) { return terminal; };
    const auto looks = [&](const std::function<bool()>& until) { return eventually([&] { t.agents.look(true); return until(); }, 20s); };
    t.said("agent-new", {{"name", "dev"}, {"program", {"omp"}}, {"wake", {"message"}}, {"limit", "3/day"}, {"idle", "1s"}});
    t.system.news = {.last = 5, .events = {}};
    t.agents.look(true);
    expect(t.system.started.empty() && t.agents.stays()) << "nothing happened yet";
    // What it may not know of does not wake it, nor what it did not say.
    t.system.news = {.last = 6, .events = {{.id = 6, .weight = Weight::now, .kind = "run failed", .place = "runs/9", .what = "x"}}};
    t.agents.look(true);
    t.system.news   = {.last = 7, .events = {{.id = 7, .weight = Weight::later, .kind = "message", .place = "agents/other", .what = "x"}}};
    t.system.seeing = [](const Asker& who, std::string_view place) { return who.agent().empty() || place == std::format("agents/{}", who.agent()); };
    t.agents.look(true);
    expect(t.system.started.empty());
    t.system.news = {.last = 8, .events = {{.id = 8, .weight = Weight::later, .kind = "message", .place = "agents/dev", .what = "`ada` said `say`"}}};
    t.agents.look(true);
    expect(fatal(eq(t.system.started.size(), 1uz)));
    t.system.there = {run_of(1, "dev")};
    expect(fatal(looks([&] { return terminal->text().contains("`ada` said `say`"); }))) << "it hears why it is there, whatever that weighs";
    t.system.news = {.last = 8, .events = {}};
    // It answered, and has nothing in hand: it sleeps, once the system lets it.
    t.system.sleeping = [](RunId) -> Result<void> { return refused("run 1", "has runs of its own that go on"); };
    expect(fatal(looks([&] { return !t.system.slept.empty(); })));
    for (int i = 0; i < 20; ++i) t.agents.look(true);
    expect(eq(t.system.slept.size(), 1uz)) << "it is asked again after a while, and not each time";
    // One look later the service is another: what it was told is known all the same.
    t.system.sleeping = [](RunId) -> Result<void> { return {}; };
    t.system.there[0].asleep = true;
    There again {"luban"};
    again.system.seeing    = t.system.seeing;
    again.system.there     = t.system.there;
    again.system.terminals = t.system.terminals;
    again.system.news      = {.last = 8, .events = {}};
    again.agents.look(true);
    expect(again.system.woken.empty() && again.system.started.empty());
    again.system.waking = [&](RunId, const Start& as) -> Result<void> {
        expect(std::ranges::contains(as.arguments, "--continue")) << "it goes on with what it did";
        again.system.there[0].asleep = false;
        return {};
    };
    for (std::uint64_t id = 9; id < 12; ++id) {
        again.system.news = {.last = id, .events = {{.id = id, .weight = Weight::soon, .kind = "message", .place = "agents/dev", .what = "again"}}};
        again.system.there[0].asleep = true;
        again.agents.look(true);
    }
    terminal->all.clear();
    again.system.there[0].asleep = false;
    expect(fatal(eventually([&] { again.agents.look(false); return terminal->text().contains("[luban] again"); }, 20s))) << "it hears what woke it";
    expect(eq(again.system.woken.size(), 2uz)) << "begun once and woken twice, that is three times a day";
    expect(eq(std::ranges::count(again.system.told, "agent spent", &Event::kind), 1)) << "which is said once";
    expect(eq(again.history("dev"), (Words{"made", "began", "woke", "woke"})));
}};

// Whoever may speak to one that sleeps wakes it, whatever its definition says of that.
E2E Agents__OneThatSleepsIsWokenForWhatIsSaidToIt{"Agents.OneThatSleepsIsWokenForWhatIsSaidToIt", tag{"agents"}, clause{"AGENTS-WAKE"}, [] {
    There t;
    auto  terminal = std::make_shared<Typed>();
    t.system.terminals = [&](RunId) { return terminal; };
    t.said("agent-new", {{"name", "dev"}, {"program", {"omp"}}});
    t.system.there = {run_of(1, "dev")};
    t.system.there[0].asleep = true;
    t.system.news = {.last = 5, .events = {}};
    t.agents.look(true);
    t.system.waking = [&](RunId, const Start&) -> Result<void> { t.system.there[0].asleep = false; return {}; };
    t.said("agent-tell", {{"name", "dev"}, {"text", "are you there"}});
    t.said("agent-tell", {{"name", "dev"}, {"text", "and now"}});
    expect(fatal(eventually([&] { t.agents.look(false); return terminal->text().contains("are you there") && terminal->text().contains("and now"); }, 20s))) << terminal->text();
    expect(eq(t.system.woken.size(), 1uz));
}};

// So many as there are that sleep, they cost what their record costs: they are not asked about one by one, and what wakes them all
// wakes them at once.
E2E Agents__ManySleepAndAllAreWoken{"Agents.ManySleepAndAllAreWoken", tag{"agents"}, clause{"AGENTS-WAKE"}, [] {
    constexpr std::size_t kMany = 200;
    There t;
    for (std::size_t i = 1; i <= kMany; ++i) {
        const auto name = std::format("one-{}", i);
        fs::create_directories(t.home.agent(name));
        std::ofstream{t.home.definition(name)} << "program = [\"omp\"]\nwake = [\"message\"]\nidle = \"10m\"\n";
        t.system.there.push_back(run_of(i, name));
        t.system.there.back().asleep = true;
    }
    t.system.news = {.last = 3, .events = {}};
    t.agents.look(true);
    const auto before = t.system.asked.load();
    for (int i = 0; i < 5; ++i) t.agents.look(false);
    expect(le(t.system.asked - before, 4uz)) << t.system.asked - before;
    // One that says who asks at once of them all, and takes its time for each.
    std::atomic<int> now {0}, most {0};
    std::mutex       lock;
    t.system.waking = [&](RunId run, const Start&) -> Result<void> {
        const int is = ++now;
        for (int seen = most; is > seen && !most.compare_exchange_weak(seen, is);) {}
        std::this_thread::sleep_for(20ms);
        --now;
        const std::scoped_lock held{lock};
        t.system.there[run - 1].asleep = false;
        return {};
    };
    t.system.news = {.last = 4, .events = {{.id = 4, .weight = Weight::soon, .kind = "message", .place = "agents", .what = "all of you"}}};
    t.agents.look(true);
    std::ranges::sort(t.system.woken);
    expect(eq(t.system.woken.size(), kMany) && std::ranges::adjacent_find(t.system.woken) == t.system.woken.end()) << "each once, and none left out";
    expect(gt(most.load(), 4)) << most;
    t.system.news.events.clear();
    t.agents.look(true);
    expect(eq(t.system.woken.size(), kMany));
}};

// A network of agents: what binds is judged, what follows is remembered, and what was said is never told as if it was so.
E2E Agents__TheyAgreeWithOthersByWhatTheySay{"Agents.TheyAgreeWithOthersByWhatTheySay", tag{"agents"}, clause{"AGENTS-NETWORK"}, clause{"AGENTS-RELATIONS"}, [] {
    FakeNetwork net;
    There       t {"luban", &net}, alone {"alone"};
    t.system.keeps_keys = true;
    for (const auto* name : {"dev", "ops"}) t.said("agent-new", {{"name", name}});
    const auto dev = agent("dev", 3);
    const auto name_of = [&](const char* name) { return t.said("agent-keys", {{"name", name}})["name"].get<std::string>(); };
    const std::string ada(64, 'a'), matter(64, '1'), me = name_of("dev");
    expect(eq(alone.ask("matters", {}, person()).error().front().what, "has no network of agents"));

    std::vector<std::pair<std::string, bool>> judged;
    bool                                      within = false;    // of the last
    t.system.judging = [&](const Asker&, const Would& would) -> Result<void> { return within = would.within, judged.emplace_back(would.verb, would.own), would.own ? Result<void>{} : Result<void>{refused("question 1", "waits")}; };
    // Somebody nobody here has to do with: that is asked. By the word this agent has for them, it is known; to ask something of
    // them binds, and is asked still.
    expect(!t.ask("matter-say", {{"kind", "say"}, {"to", {ada}}, {"body", {{"text", "hello"}}}}, dev));
    t.said("relation-set", {{"whom", ada}, {"called", "ada"}}, dev);
    t.said("agent-tell", {{"name", "ada"}, {"text", "hello"}}, dev);
    expect(fatal(eq(net.said.size(), 1uz)));
    expect(eq(net.said[0].first, me) && eq(net.said[0].second["to"], Json{ada}) && eq(net.said[0].second["body"]["text"], "hello"));
    const Json asks {{"kind", "propose"}, {"to", {"ada"}}, {"body", {{"what", "fix it"}, {"class", {"code", "fix"}}}}};
    expect(!t.ask("matter-say", asks, dev) && eq(judged.back(), std::pair{std::string{"matter.propose"}, false}));
    t.said("matter-say", {{"kind", "propose"}, {"to", {"ops"}}, {"body", {{"what", "x"}}}}, dev);    // one of this system
    expect(!within && t.agents.related(ada) && !t.agents.related(std::string(64, 'b')));
    // What was kept lets it go further by itself; how far, its owner says.
    net.matters_["1111"] = {{"matter", matter}, {"with", ada}, {"about", "code.fix"}, {"effect", "reversible"}};
    net.knows[ada]       = {{"answers", "x"}};
    t.said("matter-say", {{"kind", "close"}, {"in", "1111"}, {"body", {{"outcome", "accepted"}}}}, dev);
    expect(within && eq(net.said.back().second["in"], matter) && eq(net.said.back().second["to"], Json{ada})) << "by how its name begins: it is said of the whole one";
    expect(eq(t.said("matters", {{"matter", "1111"}}, dev)["who"], "ada")) << "by the word it has for them";
    const auto known = t.said("relations", {{"whom", "ada"}}, dev);
    expect(eq(known["dealings"].size(), 1uz) && eq(known["dealings"][0]["matter"], matter) && eq(known["allowances"][0]["times"], 1) && eq(known["known"]["answers"], "x")) << known.dump();
    expect(!t.ask("matter-say", asks, dev).has_value()) << "it was used up by the one that let it";
    expect(!t.ask("relation-set", {{"whom", "ada"}, {"about", "code"}, {"times", 9}}, dev)) << "more than its owner lets";
    t.said("relation-set", {{"whom", "ada"}, {"about", "code.fix"}, {"times", 5}}, dev);
    t.said("matter-say", asks, dev);
    // Nobody else is told whom it knows, nor what it agreed on; whoever's system it is, is.
    expect(!t.ask("relations", {{"agent", "dev"}}, agent("ops", 4)) && !t.ask("matters", {{"agent", "dev"}}, agent("ops", 4)) && eq(t.said("relations", {{"agent", "dev"}}).size(), 1uz));

    // What comes: that there is something, and from whom; never what it says.
    t.agents.came({.to = me, .from = ada, .kind = "say", .matter = matter});
    t.agents.came({.to = me, .from = std::string(64, 'b'), .kind = "propose", .matter = matter});
    t.agents.came({.to = me, .from = std::string(64, 'b'), .kind = "deliver", .matter = matter, .begun = true});
    expect(fatal(eq(t.system.told.size(), 3uz)));
    expect(eq(t.system.told[0].kind, "message") && eq(t.system.told[0].place, "agents/dev") && t.system.told[0].what.starts_with("`ada` said `say` to agent dev"));
    expect(eq(t.system.told[1].kind, "stranger") && t.system.told[1].weight == Weight::later && eq(t.system.told[2].kind, "message"));
    // A work that is public stays so, and is asked; a note of one is its own.
    t.said("work-did", {{"what", "x"}, {"hidden", true}}, dev);
    expect(eq(judged.back(), std::pair{std::string{"work.note"}, true}));
    expect(!t.ask("work-did", {{"what", "x"}}, dev) && !t.ask("work-attest", {{"work", matter}, {"says", "seen"}}, dev) && eq(net.done.size(), 1uz));
    // What it did in public lies beside the work, with where it is written to; nobody else says so for it.
    expect(eq(t.said("work-place", {}, dev)["cards"], "the card of " + me) && eq(judged.back(), std::pair{std::string{"work.place"}, true}));
    expect(!t.ask("work-place", {{"agent", "dev"}}, agent("ops", 4)));
    // Who is drawn from is said by the names others read.
    t.said("matter-say", {{"kind", "propose"}, {"to", {"ops"}}, {"body", {{"what", "x"}, {"draw", {{"from", {"ada"}}, {"one_in", 1}}}}}}, dev);
    expect(eq(net.said.back().second["body"]["draw"]["from"], Json{ada}));
    // Its keys are not its own to change.
    expect(!t.ask("agent-rekey", {{"name", "dev"}}, dev));
    t.system.judging = [](const Asker&, const Would&) -> Result<void> { return {}; };
    const auto before = t.said("agent-keys", {{"name", "dev"}})["keys"].get<std::string>(), after = t.said("agent-rekey", {{"name", "dev"}})["keys"].get<std::string>();
    expect(after.starts_with(before) && after.size() > before.size() && eq(net.others_know, std::vector{me}));
    expect(eq(t.history("dev"), (Words{"made", "named", "rekeyed"})));
}};
