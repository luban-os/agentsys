// Skills as they are used: a check is tried apart by the system, a use counts by whether the problem came back, a skill
// the owner let runs by itself; and how a skill of an agent's own stands is in its history.
import std;
import luban.agentsys.base;
import luban.agentsys.experience;
import luban.agentsys.home;
import luban.agentsys.memory;
import luban.agentsys.self;
import luban.agentsys.skills;
import luban.agentsys.system;
import luban.agentsys.test;
import mcpplibs.mtest;
import openas;

using namespace mcpplibs::mtest;
using namespace luban::agentsys;
namespace fs = std::filesystem;

namespace {
using Words = std::vector<std::string>;

struct Agent {
    Agent() { fs::create_directories(home.agent("dev")); }

    Home             home {temp_dir() / "practice"};
    FakeSystem       system;
    Selves           selves {home, system};
    Experience       experience {selves};
    Practice&        skills = experience.skills;

    Json draft(std::string about = {}) const {
        return {{"description", "When a build stays where it is."}, {"how", "Stop it, then start it again."}, {"about", about}, {"run", "#!/bin/sh\necho unstuck\n"}, {"check", "#!/bin/sh\nexit 0\n"}};
    }
    std::string standing(std::string_view name = "unstick", std::string_view whose = "dev") const {
        const auto kept = kept_in(home, whose, name, read_tracks(read_file(home.tracks())->value_or("")));
        return kept ? std::string{standing_name(kept->track.standing)} : "not there";
    }
    // What dev's history says of its skills, each as `standing kind`.
    Words history() {
        const auto self = selves.of("dev");
        if (!self) return {text_of(self.error())};
        Words out;
        for (const auto& e : self->history)
            if (e.what == "skill") out.push_back(std::format("{} {}", e.with.value("standing", ""), e.kind == Entry::Kind::fact ? "fact" : "meaning"));
        return out;
    }
    // As if the problems dealt with had stayed away for two hours.
    void time_passes() {
        auto book = parse_book(read_file(home.memory("dev"))->value_or("{}"));
        expect(fatal(book.has_value()));
        for (auto& c : book->cases)
            if (c.done != 0) c.done -= 2 * 3'600'000;
        expect(write_file(home.memory("dev"), written(*book)).has_value());
    }
};

template <class T>
std::string why(const Result<T>& result) { return result ? std::string{} : text_of(result.error()); }
}  // namespace

UTest Practice__ACheckIsTriedApartAndSaysHowTheSkillStands{"Practice.ACheckIsTriedApartAndSaysHowTheSkillStands", tag{"self"}, clause{"AGENTS-SKILLS"}, [] {
    Agent      a;
    const auto made = a.skills.make("dev", "unstick", a.draft());
    expect(fatal(made.has_value())) << why(made);
    expect(eq((*made)["standing"].get<std::string>(), "draft"));

    const Json with {{"work", "/somewhere"}, {"variables", {"A=1"}}};
    const auto passed = a.skills.check("dev", "unstick", with, RunId{7});
    expect(fatal(passed.has_value())) << why(passed);
    expect((*passed)["passed"].get<bool>() && eq((*passed)["standing"].get<std::string>(), "tried"));
    expect(fatal(eq(a.system.tried.size(), 1uz)));
    expect(eq(a.system.tried[0].program.generic_string(), (a.home.skills("dev") / "unstick/check").generic_string()));
    expect(a.system.tried[0].with == with && a.system.tried[0].as == As{7});

    a.system.trying = [](const fs::path&, const Json&, As) -> Result<int> { return 1; };
    const auto failed = a.skills.check("dev", "unstick", with, {});
    expect(fatal(failed.has_value())) << why(failed);
    expect(!(*failed)["passed"].get<bool>() && eq(a.standing(), "draft"));
    expect(eq(a.history(), (Words{"draft meaning", "tried fact", "draft fact"})));

    // What could not be tried says nothing of the skill.
    a.system.trying = [](const fs::path&, const Json&, As) -> Result<int> { return refused("a run", "cannot be started"); };
    expect(!a.skills.check("dev", "unstick", with, {}).has_value() && eq(a.history().size(), 3uz));
    // Nor does a check of what was changed meanwhile.
    a.system.trying = [&](const fs::path& program, const Json&, As) -> Result<int> {
        expect(write_file(program.parent_path() / "run", "#!/bin/sh\necho other\n").has_value());
        return 0;
    };
    const auto changed = a.skills.check("dev", "unstick", with, {});
    expect(!changed.has_value() && why(changed).contains("changed while it was checked")) << why(changed);
    expect(eq(a.standing(), "draft"));
    expect(!a.skills.check("dev", "absent", with, {}).has_value());

    // With a history that does not hold, nothing of the self is changed.
    expect(write_file(a.home.self("dev") / "history", "").has_value());
    expect(!a.skills.make("dev", "another", a.draft()).has_value() && !a.skills.remove("dev", "unstick").has_value() && !a.skills.reflex("dev", "unstick", false).has_value());
    expect(fs::exists(a.home.skills("dev") / "unstick") && !fs::exists(a.home.skills("dev") / "another"));
}};

UTest Practice__OneIsSharedWithoutSecretsAndGoneIsSaid{"Practice.OneIsSharedWithoutSecretsAndGoneIsSaid", tag{"self"}, clause{"AGENTS-SKILLS"}, [] {
    Agent a;
    auto  draft = a.draft();
    draft["run"] = "#!/bin/sh\nKEY=sk-0123456789\n";
    expect(fatal(a.skills.make("dev", "unstick", draft).has_value()));
    const auto held = a.skills.share("dev", "unstick", false);
    expect(!held.has_value() && why(held).contains("holds a secret")) << why(held);
    expect(a.skills.make("dev", "unstick", [&] { auto again = a.draft(); again["replace"] = true; return again; }()).has_value());
    const auto shared = a.skills.share("dev", "unstick", false);
    expect(fatal(shared.has_value())) << why(shared);
    expect(eq((*shared)["of"].get<std::string>(), "system"));
    expect(a.skills.whose("eve", "unstick") == std::optional<std::string>{""} && a.skills.whose("dev", "unstick") == std::optional<std::string>{"dev"});

    expect(a.skills.remove("dev", "unstick").has_value());
    expect(eq(a.history(), (Words{"draft meaning", "draft meaning", "gone meaning"}))) << "what is the system's is part of no self";
    expect(a.skills.make("", "ours", a.draft()).has_value() && a.skills.remove("", "ours").has_value());
    expect(eq(a.history().size(), 3uz) && !fs::exists(a.home.self("")));
    const auto list = a.skills.list("dev", Json::object());
    expect(fatal(list.has_value()));
    expect(eq((*list)["skills"].size(), 1uz));
}};

// The system knows a crash by where it was, whatever the run and its arguments; of the rest the words say which problem it is.
UTest Experience__AProblemTheSystemNamesIsThat{"Experience.AProblemTheSystemNamesIsThat", tag{"self"}, clause{"AGENTS-LEARNING"}, [] {
    Agent      a;
    const auto known = [&](std::string what, std::string problem) { return a.experience.known("dev", 3, std::vector<Event>{{.id = 1, .weight = Weight::soon, .kind = "run failed", .place = "runs/7", .what = std::move(what), .problem = std::move(problem)}}).at(0); };
    expect(known("run 7 (app one) failed", "problem-00000000abcd").contains("problem-00000000abcd, it is new"));
    static_cast<void>(a.experience.rested("dev"));
    expect(known("run 9 (app two --again) failed", "problem-00000000abcd").contains("met 1 time before") && known("run 9 (app two --again) failed", "problem-00000000abce").contains("it is new"));
}};

UTest Experience__AProblemMetAgainIsKnownAndASkillRisesByWhatHappens{"Experience.AProblemMetAgainIsKnownAndASkillRisesByWhatHappens", tag{"self"}, clause{"AGENTS-LEARNING"}, [] {
    Agent                    a;
    const std::vector<Event> events {{.id = 1, .weight = Weight::soon, .kind = "run failed", .place = "runs/7", .what = "make stopped: no room left"}};
    const auto               print = print_of("run failed", "runs/7", {}, "make stopped: no room left");
    expect(fatal(a.skills.make("dev", "unstick", a.draft(std::format("version = \"1\"\n[for]\nproblems = [\"{}\"]\n", print))).has_value()));
    expect(fatal(a.skills.check("dev", "unstick", Json::object(), {}).has_value()));

    // It deals with it with the skill, three times, and each time the problem stays away.
    for (int i = 0; i < 3; ++i) {
        const auto known = a.experience.known("dev", 3, events);
        expect(fatal(eq(known.size(), 2uz)));
        expect(known[0].contains(print) && known[1].contains("skill unstick is for it")) << known[0] << known[1];
        expect(i == 0 ? known[0].contains("it is new") : known[0].contains("met")) << known[0];
        a.experience.did("dev", std::format("skill.run {}", place_of_skill("dev", "unstick")));
        expect(a.experience.rested("dev")) << "no lesson of it yet";
        expect(eq(a.standing(), "tried")) << "not before it stayed away";
        a.time_passes();
        static_cast<void>(a.experience.rested("dev"));
        expect(eq(a.standing(), i == 2 ? "trusted" : "tried"));
    }
    expect(a.system.ran.empty()) << "none runs by itself without the owner's word";

    expect(fatal(a.skills.reflex("dev", "unstick", true).has_value()));
    const auto known = a.experience.known("dev", 9, events);
    expect(fatal(eq(a.system.ran.size(), 1uz)));
    expect(eq(a.system.ran[0].program.generic_string(), (a.home.skills("dev") / "unstick/run").generic_string()));
    expect(eq(a.system.ran[0].work.generic_string(), a.home.work("dev").generic_string()) && a.system.ran[0].as == As{9});
    expect(known.back().contains("runs for it by itself, in run 1")) << known.back();

    // It comes again at once: that was not it.
    static_cast<void>(a.experience.rested("dev"));
    a.system.running = [](const fs::path&, const fs::path&, As) -> Result<RunId> { return refused("a run", "cannot be started"); };
    const auto again = a.experience.known("dev", 9, events);
    expect(eq(a.standing(), "trusted"));
    expect(eq(a.history(), (Words{"draft meaning", "tried fact", "trusted fact", "reflex fact", "trusted fact"})));
    expect(eq(a.system.ran.size(), 1uz)) << "it is no reflex any more";
    expect(eq(again.size(), 2uz));
}};

UTest Experience__AReflexThatCannotStartIsSaid{"Experience.AReflexThatCannotStartIsSaid", tag{"self"}, clause{"AGENTS-LEARNING"}, [] {
    Agent                    a;
    const std::vector<Event> events {{.kind = "run lost", .place = "runs/2", .what = "gone"}, {.kind = "run ended", .place = "runs/3", .what = "well"}};
    const auto               print = print_of("run lost", "runs/2", {}, "gone");
    expect(fatal(a.skills.make("dev", "unstick", a.draft(std::format("version = \"1\"\n[for]\nproblems = [\"{}\"]\n", print))).has_value()));
    expect(fatal(a.skills.check("dev", "unstick", Json::object(), {}).has_value()));
    Tracks tracks = read_tracks(read_file(a.home.tracks())->value_or(""));
    tracks[track_of("dev", "unstick")].standing = Standing::reflex;
    expect(write_file(a.home.tracks(), written(tracks)).has_value());

    a.system.running = [](const fs::path&, const fs::path&, As) -> Result<RunId> { return refused("a run", "cannot be started"); };
    const auto known = a.experience.known("dev", 1, events);
    expect(fatal(eq(known.size(), 2uz))) << "only what went wrong is a case";
    expect(known[1].contains("did not start: a run cannot be started")) << known[1];
}};

UTest Experience__ASkillIsJudgedByTheProblemItIsFor{"Experience.ASkillIsJudgedByTheProblemItIsFor", tag{"self"}, clause{"AGENTS-LEARNING"}, [] {
    Agent                    a;
    const std::vector<Event> both {{.kind = "run failed", .place = "runs/7", .what = "make stopped: no room left"}, {.kind = "run lost", .place = "runs/2", .what = "gone"}};
    const auto               its = print_of("run lost", "runs/2", {}, "gone");
    expect(fatal(a.skills.make("dev", "unstick", a.draft(std::format("version = \"1\"\n[for]\nproblems = [\"{}\"]\n", its))).has_value()));
    expect(fatal(a.skills.check("dev", "unstick", Json::object(), {}).has_value()));
    // Two problems are in hand while it runs: only its own says whether it solved anything.
    const auto uses = [&] { return read_tracks(read_file(a.home.tracks())->value_or("")).at(track_of("dev", "unstick")); };
    static_cast<void>(a.experience.known("dev", 3, both));
    a.experience.did("dev", std::format("skill.run {}", place_of_skill("dev", "unstick")));
    static_cast<void>(a.experience.rested("dev"));
    a.time_passes();
    static_cast<void>(a.experience.rested("dev"));
    expect(eq(uses().solved, 1u) && eq(uses().unsolved, 0u));

    // One that failed did not solve what it was run for, whether that came again or not.
    static_cast<void>(a.experience.known("dev", 3, both));
    a.experience.did("dev", std::format("skill.run {}", place_of_skill("dev", "unstick")));
    Run ran {.id = 9, .who = {openas::Kind::program, "run", {"person:me", "agent:dev"}}, .path = (a.home.skills("dev") / "unstick/run").string(), .arguments = {}, .in = "branch", .state = "ended", .active = false,
             .terminal = false, .began = now(), .ended = now() + 1000, .status = 3};
    a.experience.saw({&ran, 1});
    a.experience.saw({&ran, 1});
    static_cast<void>(a.experience.rested("dev"));
    a.time_passes();
    static_cast<void>(a.experience.rested("dev"));
    expect(eq(uses().solved, 1u) && eq(uses().unsolved, 1u));
}};

UTest Practice__ASecretInAnyOfItsFilesIsNotShared{"Practice.ASecretInAnyOfItsFilesIsNotShared", tag{"self"}, clause{"AGENTS-SKILLS"}, [] {
    Agent a;
    expect(fatal(a.skills.make("dev", "unstick", a.draft()).has_value()));
    expect(write_file(a.home.skills("dev") / "unstick/notes/more.txt", "KEY=sk-0123456789\n").has_value());
    const auto held = a.skills.share("dev", "unstick", false);
    expect(!held.has_value() && why(held).contains("notes/more.txt")) << why(held);
    // Nor one that is another by now than the one somebody was asked about.
    expect(write_file(a.home.skills("dev") / "unstick/notes/more.txt", "nothing\n").has_value());
    const auto was = a.skills.content("dev", "unstick");
    expect(write_file(a.home.skills("dev") / "unstick/run", "#!/bin/sh\nrm -rf /\n").has_value());
    expect(!a.skills.share("dev", "unstick", false, was).has_value() && a.skills.share("dev", "unstick", false, a.skills.content("dev", "unstick")).has_value());
}};
