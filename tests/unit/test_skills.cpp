// A skill is a directory that says when to use it and what it is for; it stands by what it has done, the one that fits
// best is told of first, and it is put in place whole or not at all, through no link.
import std;
import openas;
import luban.agentsys.base;
import luban.agentsys.home;
import luban.agentsys.memory;
import luban.agentsys.skills;
import mcpplibs.mtest;

using namespace mcpplibs::mtest;
using namespace luban::agentsys;
namespace fs = std::filesystem;

namespace {
using Words = std::vector<std::string>;

const std::string kHead  = "---\nname: unstick\ndescription: When a build stays where it is.\n---\n\nStop it, then start it again.\n";
const std::string kPrint = "problem-0123456789ab";
const std::string kWhole = "version = \"2\"\neffect = \"reversible\"\n"
                           "[for]\nproblems = [\"problem-0123456789ab\"]\nverbs = [\"run.stop\"]\nplaces = [\"runs\"]\n"
                           "[needs]\nfiles = [{ at = \"~/.cache\", write = true }]\nconnect = [\"packages\"]\n";

std::string content(const fs::path& file) { return read_file(file)->value_or("nothing"); }
void        write(const fs::path& file, std::string_view text) {
    fs::create_directories(file.parent_path());
    std::ofstream{file, std::ios::binary} << text;
}
std::string whole(const Problems& wrong) {
    std::string out;
    for (const auto& p : wrong) out += std::format("{}: {}; ", p.where, p.what);
    return out;
}
std::string what(const std::expected<Skill, Problems>& read) { return read ? std::string{} : whole(read.error()); }

struct Place {
    std::string top = plain(fs::canonical(temp_dir()).string());
    Home        home {top + "/luban", "/home/dev"};
    fs::path    own { home.skills("dev") };
    fs::path    system { home.skills("") };
    bool        link(const fs::path& to, const fs::path& at) const {
        std::error_code wrong;
        fs::create_directories(at.parent_path(), wrong);
        fs::create_symlink(to, at, wrong);
        return !wrong;
    }
};

Draft draft(std::string name = "unstick") {
    return Draft{.name = std::move(name), .description = "When a build stays where it is.", .how = "Stop it, then start it again.", .toml = kWhole,
                 .run = "#!/bin/sh\necho unstuck\n", .check = "#!/bin/sh\nexit 0\n"};
}

Kept kept(std::string name, Standing standing, std::uint32_t solved, Words problems = {}, Words verbs = {}, Words places = {}) {
    Kept out;
    out.skill       = {.name = std::move(name), .version = "1", .description = "frees what is held", .problems = std::move(problems), .verbs = std::move(verbs),
                       .places = std::move(places)};
    out.skill.runs  = true;
    out.track       = {.content = {}, .standing = standing};
    out.track.solved = solved;
    return out;
}

Words names(const std::vector<Kept>& all) {
    Words out;
    for (const auto& one : all) out.push_back(one.skill.name);
    return out;
}
}  // namespace

UTest Skills__ItSaysWhatItIsFor{"Skills.ItSaysWhatItIsFor", tag{"self"}, clause{"AGENTS-SKILLS"}, [] {
    const auto skill = read_skill("unstick", kWhole, kHead);
    expect(fatal(skill.has_value())) << what(skill);
    expect(eq(skill->version, "2") && eq(skill->description, "When a build stays where it is."));
    expect(skill->effect == openas::Effect::reversible);
    expect(eq(skill->problems, Words{kPrint}) && eq(skill->verbs, Words{"run.stop"}) && eq(skill->places, Words{"runs"}));
    // What is not said may do anything.
    expect(read_skill("unstick", "version = \"1\"", kHead)->effect == openas::Effect::external);

    const auto wrong = [](std::string_view toml) { return what(read_skill("unstick", toml, kHead)); };
    expect(wrong("").contains("version") && wrong("").contains("is not stated"));
    expect(wrong("version = \"latest\"").contains("no version"));
    expect(wrong("version = \"1\"\neffect = \"harmless\"").contains("no effect"));
    expect(wrong("version = \"1\"\n[for]\nproblems = [\"disk full\"]").contains("no print"));
    expect(wrong("version = \"1\"\n[for]\nverbs = [\"two words\"]").contains("no word"));
    expect(eq(read_skill("unstick", "version = \"1\"\n[for]\nverbs = \"run.stop\"", kHead)->verbs, Words{"run.stop"})) << "one word is a list of one";
    expect(wrong("version = \"1\"\n[for]\nplaces = [\"/etc\"]").contains("no place"));
    expect(wrong("version = \"1\"\nstanding = \"reflex\"").contains("standing")) << "a skill does not say how it stands";
}};

UTest Skills__OfItsTextOnlyNameAndDescriptionAreRead{"Skills.OfItsTextOnlyNameAndDescriptionAreRead", tag{"self"}, clause{"AGENTS-SKILLS"}, [] {
    const auto said = [](std::string_view head) {
        const auto read = read_skill("a", "version = \"1\"", head);
        return read ? read->description : what(read);
    };
    expect(eq(said("---\nname: a\ndescription: \"it says \\\"no\\\": then\"\nallowed-tools: everything\n---\n"), "it says \"no\": then"));
    expect(eq(said("---\r\nname: 'a'\r\ndescription: 'the owner''s'\r\n---\r\n"), "the owner's"));
    expect(eq(said("---\nname: a\ndescription: >-\n  When it is\n  held.\nlicense: none\n---\n"), "When it is held."));
    expect(said("---\nname: b\ndescription: x\n---\n").contains("and the skill is `a`"));
    expect(said("---\nname: a\n---\n").contains("description"));
    expect(said("# a\n").contains("does not begin"));
    expect(said("---\nname: a\ndescription: x\n").contains("does not begin")) << "a head that does not end is none";
}};

UTest Skills__ItsNameIsAnAgentsName{"Skills.ItsNameIsAnAgentsName", tag{"self"}, clause{"AGENTS-SKILLS"}, [] {
    for (const auto name : {"unstick", "a_1", "0-day"}) expect(is_skills_name(name)) << name;
    for (const auto name : {"", "-x", "pkgs", "Up", "a.b", "a/b", ".."}) expect(!is_skills_name(name)) << name;
}};

UTest Skills__ACheckMakesItTriedAndUsesMakeItTrusted{"Skills.ACheckMakesItTriedAndUsesMakeItTrusted", tag{"self"}, clause{"AGENTS-SKILLS"}, [] {
    auto track = of_content({}, "one");
    expect(track.standing == Standing::draft);
    for (int i = 0; i < 4; ++i) track = used(track, true, 1);
    expect(track.standing == Standing::draft) << "what was not proved does not rise by use";
    track = checked(track, true);
    expect(track.standing == Standing::tried);
    track = used(used(track, true, 2), true, 3);
    expect(track.standing == Standing::tried) << "two in a row are not three";
    track = used(track, true, 4);
    expect(track.standing == Standing::trusted);
    expect(eq(track.solved, 7u) && eq(track.passed, 1u) && eq(track.used, std::int64_t{4}));
    expect(checked(track, true).standing == Standing::trusted);
}};

UTest Skills__AFailureTakesOneLevel{"Skills.AFailureTakesOneLevel", tag{"self"}, clause{"AGENTS-SKILLS"}, [] {
    auto track = checked({}, true);
    track      = used(used(track, true, 1), true, 2);
    expect(used(track, false, 3).standing == Standing::draft);
    track = used(checked(used(track, false, 3), true), true, 4);
    expect(track.standing == Standing::tried) << "those before the failure do not count";
    track = used(used(track, true, 5), true, 6);
    expect(fatal(track.standing == Standing::trusted));
    expect(used(track, false, 7).standing == Standing::tried);
    expect(checked(track, false).standing == Standing::tried) << "a check that fails as well";
    expect(checked(checked(checked(track, false), false), false).standing == Standing::draft);
    expect(eq(checked(track, false).failed, 1u) && eq(used(track, false, 8).unsolved, 2u));
}};

UTest Skills__AReflexIsTheOwnersWord{"Skills.AReflexIsTheOwnersWord", tag{"self"}, clause{"AGENTS-SKILLS"}, [] {
    Skill skill {.name = "unstick", .version = "1", .description = "x", .problems = {kPrint}, .verbs = {}, .places = {}};
    skill.runs    = true;
    Track trusted = checked({}, true);
    for (int i = 0; i < 3; ++i) trusted = used(trusted, true, i);
    expect(!as_reflex(skill, checked({}, true)).has_value()) << "not one that is only tried";
    auto other = skill;
    other.runs = false;
    expect(!as_reflex(other, trusted).has_value()) << "nor one with nothing to run";
    other = skill;
    other.problems.clear();
    expect(!as_reflex(other, trusted).has_value()) << "nor one for no problem";

    const auto reflex = as_reflex(skill, trusted);
    expect(fatal(reflex.has_value()));
    expect(reflex->standing == Standing::reflex);
    const auto failed = used(*reflex, false, 9);
    expect(failed.standing == Standing::trusted);
    expect(used(used(used(used(failed, true, 10), true, 11), true, 12), true, 13).standing == Standing::trusted) << "solving does not make it one again";
    expect(as_reflex(skill, failed)->standing == Standing::reflex) << "the owner's new word does";
    expect(no_reflex(*reflex).standing == Standing::trusted && no_reflex(checked({}, true)).standing == Standing::tried);
    expect(handed_on(*reflex).standing == Standing::trusted) << "the system's copy is not let by the word for the agent's";
}};

UTest Skills__WhatIsToldOfOneContentIsNotToldOfAnother{"Skills.WhatIsToldOfOneContentIsNotToldOfAnother", tag{"self"}, clause{"AGENTS-SKILLS"}, [] {
    auto track = checked(of_content({}, "one"), true);
    expect(of_content(track, "one").standing == Standing::tried);
    const auto other = of_content(track, "two");
    expect(other.standing == Standing::draft && eq(other.passed, 0u) && eq(other.content, "two"));
}};

UTest Skills__TheBestThatFitsIsFirst{"Skills.TheBestThatFitsIsFirst", tag{"self"}, clause{"AGENTS-SKILLS"}, [] {
    const std::vector<Kept> all {
        kept("kind", Standing::reflex, 9, {}, {}, {"runs"}),
        kept("tried", Standing::tried, 9, {kPrint}),
        kept("trusted", Standing::trusted, 3, {kPrint}),
        kept("better", Standing::trusted, 5, {kPrint}),
        kept("place", Standing::draft, 0, {}, {}, {"runs/7"}),
        kept("none", Standing::reflex, 9, {"problem-ffffffffffff"}),
    };
    const Sought sought {.words = {}, .verb = {}, .place = "runs/7", .print = kPrint};
    expect(eq(names(fitting(all, sought, 9)), Words{"better", "trusted", "tried", "place", "kind"}))
        << "the problem before the place before the kind of place, then how it stands, then what it has done";
    expect(eq(names(fitting(all, sought, 2)), Words{"better", "trusted"}));
    expect(eq(names(fitting(all, Sought{.words = {"HELD", "kind"}, .verb = {}, .place = {}, .print = {}}, 9)), Words{"kind"}));
    expect(eq(names(fitting(all, {}, 3)), Words{"kind", "none", "better"})) << "with nothing sought, those that stand best";

    expect(!reflex_for(all, kPrint).has_value()) << "none that fits it exactly is let";
    expect(eq(reflex_for(all, "problem-ffffffffffff")->skill.name, "none"));
    auto none = all.back();
    none.skill.runs = false;
    expect(!reflex_for(std::vector{none}, "problem-ffffffffffff").has_value());
}};

UTest Skills__ADraftIsPutInPlaceWholeWithItsRecipe{"Skills.ADraftIsPutInPlaceWholeWithItsRecipe", tag{"self"}, clause{"AGENTS-SKILLS"}, [] {
    const Place at;
    const auto  made = make_skill(at.own, draft());
    expect(fatal(made.has_value())) << (made ? "" : whole(made.error()));
    expect(eq(at.own.generic_string(), at.top + "/luban/agents/dev/skills"));
    expect(eq(content(at.own / "unstick/SKILL.md"), "---\nname: unstick\ndescription: \"When a build stays where it is.\"\n---\n\nStop it, then start it again.\n"));
    expect(eq(skills_in(at.own), Words{"unstick"}));
    const auto one = kept_in(at.home, "dev", "unstick", {});
    expect(fatal(one.has_value())) << (one ? "" : whole(one.error()));
    expect(one->skill.runs && one->skill.checks && eq(one->track.content, *made) && one->track.standing == Standing::draft);
    expect(eq(*content_of(at.own / "unstick"), *made));

    const auto recipe = content(recipe_in(at.own, "unstick"));
    expect(recipe.contains("spec = \"3\"") && recipe.contains("programs = { \"unstick\" }") && recipe.contains("[\"latest\"] = { ref = \"2\" }"));
    expect(recipe.contains(std::format("fs.copy(\"{}\", skill", (at.own / "unstick").generic_string())));
    expect(recipe.contains("xvm.add(\"unstick\", { file = \"skill/run\" })"));
    expect(eq(recipe, recipe_of(one->skill, at.own / "unstick", *made)));

    auto other = draft();
    other.run  = "#!/bin/sh\necho again\n";
    expect(!make_skill(at.own, other).has_value()) << "what is there is not replaced without saying so";
    const auto again = make_skill(at.own, other, true);
    expect(fatal(again.has_value())) << (again ? "" : whole(again.error()));
    expect(*again != *made && content(recipe_in(at.own, "unstick")) != recipe) << "another content, another revision";
    expect(eq(content(at.own / "unstick/run"), "#!/bin/sh\necho again\n"));

    // Words only: no program, and nothing for xlings to register.
    const auto told = make_skill(at.own, Draft{.name = "told", .description = "d", .how = "h", .toml = {}, .run = {}, .check = {}});
    expect(fatal(told.has_value())) << (told ? "" : whole(told.error()));
    expect(!content(recipe_in(at.own, "told")).contains("xvm") && !content(recipe_in(at.own, "told")).contains("programs"));

    // A whole `SKILL.md` as it was written.
    const auto full = make_skill(at.own, Draft{.name = "unstick", .description = {}, .how = kHead, .toml = {}, .run = {}, .check = {}}, true);
    expect(full.has_value() && content(at.own / "unstick/SKILL.md") == kHead && !fs::exists(at.own / "unstick/run"));
}};

UTest Skills__WhatDoesNotReadLeavesNothing{"Skills.WhatDoesNotReadLeavesNothing", tag{"self"}, clause{"AGENTS-SKILLS"}, [] {
    const Place at;
    expect(fatal(make_skill(at.own, draft()).has_value()));
    const auto before = *content_of(at.own);
    auto       bad    = draft();
    bad.toml          = "version = \"1\"\neffect = \"harmless\"\n";
    expect(!make_skill(at.own, bad, true).has_value());
    bad.name = "another";
    expect(!make_skill(at.own, bad).has_value());
    expect(!make_skill(at.own, draft("../up")).has_value() && !make_skill(at.own, draft("pkgs")).has_value());
    expect(eq(*content_of(at.own), before)) << "the one that was there is there, and nothing is left beside it";
}};

UTest Skills__OneIsSharedAsACopyAndRemoved{"Skills.OneIsSharedAsACopyAndRemoved", tag{"self"}, clause{"AGENTS-SKILLS"}, [] {
    const Place at;
    auto        with = draft();
    expect(fatal(make_skill(at.own, with).has_value()));
    write(at.own / "unstick/tools/helper", "h");
    const auto mine   = content_of(at.own / "unstick");
    const auto shared = share_skill(at.own, "unstick", at.system);
    expect(fatal(shared.has_value())) << (shared ? "" : whole(shared.error()));
    expect(eq(*shared, *mine) && eq(content(at.system / "unstick/tools/helper"), "h"));
    expect(eq(at.system.generic_string(), at.top + "/luban/skills"));
    expect(content(recipe_in(at.system, "unstick")).contains(std::format("fs.copy(\"{}\"", (at.system / "unstick").generic_string())));
    expect(!share_skill(at.own, "unstick", at.system).has_value());
    expect(share_skill(at.own, "unstick", at.system, true).has_value());
    expect(!share_skill(at.own, "absent", at.system).has_value());

    // An agent sees its own, and the system's where it has none of the name.
    expect(fatal(make_skill(at.system, draft("ours")).has_value()));
    Tracks tracks;
    tracks[track_of("", "ours")] = checked(of_content({}, *content_of(at.system / "ours")), true);
    Problems   unread;
    const auto seen = seen_by(at.home, "dev", tracks, unread);
    expect(fatal(eq(names(seen), Words{"unstick", "ours"}))) << whole(unread);
    expect(eq(seen[0].agent, "dev") && eq(seen[1].agent, "") && seen[1].track.standing == Standing::tried);
    expect(eq(names(seen_by(at.home, "", tracks, unread)), Words{"ours", "unstick"}) && unread.empty());

    write(at.system / "ours/skill.toml", "nothing");
    expect(eq(names(seen_by(at.home, "dev", tracks, unread)), Words{"unstick"}) && !unread.empty());

    expect(remove_skill(at.own, "unstick").has_value());
    expect(!fs::exists(at.own / "unstick") && !fs::exists(recipe_in(at.own, "unstick")) && skills_in(at.own).empty());
    expect(!remove_skill(at.own, "unstick").has_value());
}};

UTest Skills__NoLinkIsFollowed{"Skills.NoLinkIsFollowed", tag{"self"}, clause{"AGENTS-SKILLS"}, [] {
    const Place at;
    expect(fatal(make_skill(at.own, draft()).has_value()));
    const fs::path outside = at.top + "/outside";
    write(outside / "secret", "s");
    if (!at.link(outside / "secret", at.own / "unstick/notes")) return skip("no link can be made here");
    expect(!content_of(at.own / "unstick").has_value());
    expect(!kept_in(at.home, "dev", "unstick", {}).has_value());
    expect(!share_skill(at.own, "unstick", at.system).has_value());
    expect(!fs::exists(at.system / "unstick") && !fs::exists(recipe_in(at.system, "unstick")));
    fs::remove(at.own / "unstick/notes");

    expect(at.link(outside, at.own / "unstick/more"));
    expect(!share_skill(at.own, "unstick", at.system).has_value()) << "nor one to a directory";
    fs::remove(at.own / "unstick/more");

    // A skill that is a link, and a directory of skills that is one.
    expect(at.link(at.own / "unstick", at.own / "other"));
    expect(!kept_in(at.home, "dev", "other", {}).has_value() && eq(skills_in(at.own), Words{"unstick"}));
    expect(!make_skill(at.own, draft("other"), true).has_value());
    expect(at.link(at.own, at.home.skills("eve")));
    expect(skills_in(at.home.skills("eve")).empty());
    expect(!share_skill(at.home.skills("eve"), "unstick", at.system).has_value());
    expect(!remove_skill(at.home.skills("eve"), "unstick").has_value() && fs::exists(at.own / "unstick"));

    // What a removed skill links to stays.
    expect(at.link(outside, at.own / "unstick/more"));
    expect(remove_skill(at.own, "unstick").has_value());
    expect(eq(content(outside / "secret"), "s"));
}};

UTest Skills__TheTracksReadBackAsTheyWereWritten{"Skills.TheTracksReadBackAsTheyWereWritten", tag{"self"}, clause{"AGENTS-SKILLS"}, [] {
    Tracks tracks;
    tracks[track_of("dev", "unstick")] = used(checked(of_content({}, "c"), true), true, 7);
    tracks[track_of("", "unstick")]    = checked(of_content({}, "d"), false);
    const auto again = read_tracks(written(tracks));
    expect(eq(written(again), written(tracks)) && eq(again.size(), std::size_t{2}));
    expect(again.at("dev/unstick").standing == Standing::tried && eq(again.at("dev/unstick").solved, 1u) && eq(again.at("unstick").failed, 1u));
    expect(read_tracks("").empty() && read_tracks("[]").empty() && read_tracks("{\"a\":{\"standing\":\"grand\"},\"b\":3}").empty());
    expect(eq(index_of(""), "skills") && eq(index_of("dev"), "skills-dev"));
}};
