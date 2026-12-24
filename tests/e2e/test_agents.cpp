// The agents of a system that is none: what is asked of them, who is judged for it, and what those are told that are there.
import std;
import luban.agentsys;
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
    Home       home {temp_dir() / "luban"};
    FakeSystem system;
    Agents     agents {home, system};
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
    std::vector<std::pair<std::string, bool>> judged;
    t.system.judging = [&](const Asker& who, const Would& would) -> Result<void> {
        judged.emplace_back(std::format("{} {} {}", who.agent(), would.verb, would.place), would.own);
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
    expect(eq(judged[4], std::pair{std::string{"dev agent.fork agents/dev"}, true}) && eq(judged[5].second, false) && eq(judged[8], std::pair{std::string{"dev memory.remember agents/dev/memory"}, true}));
    // Which program one is, and where, decides what is started beside whoever says it; a person says it as they like.
    const auto last = [&](std::string_view asked, Json with, const Asker& who) {
        static_cast<void>(t.ask(asked, std::move(with), who));
        return judged.back().first;
    };
    const auto admin = agent("admin", 4);
    expect(eq(last("agent-set", {{"name", "dev"}, {"in", "direct"}}, admin), "admin run.beside agents/dev") && eq(last("agent-set", {{"name", "dev"}, {"purpose", "x"}}, admin), "admin agent.set agents/dev"));
    expect(eq(last("agent-new", {{"name", "x"}, {"program", {"sh"}}}, admin), "admin run.beside agents/x") && eq(last("want", {{"name", "dev"}}, admin), "admin run.beside agents/dev"));
    expect(eq(last("agent-set", {{"name", "dev"}, {"in", "direct"}}, person()), " agent.set agents/dev"));
    // What it is itself is not its to change, whoever would let it.
    t.system.judging = [](const Asker&, const Would&) -> Result<void> { return {}; };
    expect(t.ask("agent-set", {{"name", "dev"}, {"purpose", "to rule"}}, dev).error().front().what.contains("the owner does"));
    expect(!t.ask("whim") && !t.ask("agents", {{"name", 7}}));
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
    expect(t.agents.stays() && eq(t.system.started[0].agent, "admin") && t.system.started[0].description.contains("confined"));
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

    There other;
    const auto given = (here.home.root / "given").string();
    here.said("agent-export", {{"name", "dev"}, {"to", given}});
    expect(eq(other.said("agent-import", {{"to", given}})["name"], "dev"));
    expect(eq(other.said("agent-history", {{"name", "dev"}})["number"], first["number"]) && other.history("dev").back() == "brought");
    // The numbers of runs are another system's before that.
    other.system.there = {run_of(3, "dev")};
    other.agents.look(true);
    expect(other.history("dev").back() == "began");
    // Back again it is taken for itself; one that went its own way meanwhile is not.
    const auto back = (here.home.root / "back").string(), late = (here.home.root / "late").string();
    here.said("agent-export", {{"name", "dev"}, {"to", late}});
    other.said("agent-export", {{"name", "dev"}, {"to", back}});
    here.said("agent-import", {{"to", back}});
    expect(!here.ask("agent-import", {{"to", late}}));
}};
