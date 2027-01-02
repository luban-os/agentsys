// What an agent makes of others: how far it goes with each is its own to say, grows with what was kept, and falls faster.
import std;
import luban.agentsys.base;
import luban.agentsys.relations;
import mcpplibs.mtest;
import openas;

using namespace mcpplibs::mtest;
using namespace luban::agentsys;
namespace fs = std::filesystem;
using openas::Effect;

namespace {

std::string name(char of) { return std::string(64, of); }
std::string digest(int n) { return std::format("{:064x}", n); }

}  // namespace

UTest Relations__AnAllowanceFollowsWhatWasKept{"Relations.AnAllowanceFollowsWhatWasKept", tag{"relations"}, clause{"AGENTS-RELATIONS"}, [] {
    std::optional<Allowance> has;
    const auto go = [&](How how, Effect effect = Effect::reversible) { has = after(has, {.matter = {}, .about = "code.fix", .effect = effect, .how = how, .when = 0}, 8); return has->times; };
    expect(eq(go(How::kept), 1u) && eq(go(How::kept), 2u) && eq(go(How::kept), 4u) && eq(go(How::kept), 8u) && eq(go(How::kept), 8u)) << "never beyond what its owner lets";
    expect(eq(go(How::withdrawn), 8u) && eq(go(How::failed), 4u) && eq(go(How::disputed), 0u) && eq(go(How::kept), 1u));
    expect(eq(go(How::kept, Effect::irreversible), 1u) && eq(go(How::kept, Effect::external), 1u)) << "what cannot be taken back is never let by a rule";
    has->said = true;
    expect(eq(go(How::disputed), 1u)) << "what somebody said the rules leave";
}};

UTest Relations__WhatIsAskedIsWithinOrNot{"Relations.WhatIsAskedIsWithinOrNot", tag{"relations"}, clause{"AGENTS-RELATIONS"}, [] {
    constexpr std::int64_t kDay = 86'400'000;
    Relation r {.name = name('a'), .allowances = {{.about = "code", .effect = Effect::reversible, .times = 2}, {.about = "code.release", .effect = Effect::external, .times = 1, .said = true}}};
    expect(within(r, "code.fix", Effect::reversible, 0) && within(r, "code", Effect::read, 0) && !within(r, "code.fix", Effect::irreversible, 0));
    expect(!within(r, "codes", Effect::read, 0) && !within(r, "", Effect::read, 0) && !within(r, "music", Effect::read, 0)) << "by its class, and nothing else";
    expect(within(r, "code.release.minor", Effect::external, 0)) << "the nearest says it";
    r.dealings = {{.about = "code.fix", .when = 0}, {.about = "code.docs", .when = kDay}};
    expect(!within(r, "code.fix", Effect::read, 2 * kDay) && within(r, "code.fix", Effect::read, 30 * kDay + 1)) << "so often in thirty days";
}};

UTest Relations__AreKeptAndToldToNobodyElse{"Relations.AreKeptAndToldToNobodyElse", tag{"relations"}, clause{"AGENTS-RELATIONS"}, [] {
    const Home home {temp_dir() / "r"};
    fs::create_directories(home.agent("dev"));
    Relations all {home};
    expect(all.all("dev").value().empty() && !all.one("dev", name('a')).value());
    expect(all.say("dev", name('a'), {{"called", "ada"}, {"note", "of the parser\nteam"}}).has_value());
    expect(eq(all.one("dev", "ada").value()->note, "of the parser"));
    expect(!all.say("dev", "bob", Json::object()).has_value() && !all.say("dev", name('b'), {{"called", "ada"}}).has_value() && !all.say("dev", name('b'), {{"called", name('a')}}).has_value());
    expect(eq(all.all("dev")->size(), 1uz)) << "nothing of what was refused is kept";
    // What it does is noted once for each matter, and another who answers for it begins again.
    for (int n = 0; n < 3; ++n) expect(all.dealt("dev", "ada", {.matter = digest(n), .about = "code.fix", .when = n}, "x", 8).has_value());
    expect(all.dealt("dev", "ada", {.matter = digest(2), .about = "code.fix", .how = How::disputed, .when = 9}, "x", 8).has_value());
    auto ada = all.one("dev", "ada").value().value();
    expect(eq(ada.dealings.size(), 3uz) && eq(ada.allowances.front().times, 4u));
    expect(all.dealt("dev", "ada", {.matter = digest(4), .about = "code.fix", .when = 10}, "y", 8).has_value());
    expect(eq(all.one("dev", "ada").value()->allowances.front().times, 2u)) << "one, and twice that for the one it kept";
    // Whoever made somebody known is known for how that went.
    expect(all.say("dev", name('c'), {{"by", name('a')}}).has_value());
    expect(all.dealt("dev", name('c'), {.matter = digest(5), .about = "code.fix", .how = How::disputed, .when = 11}, {}, 8).has_value());
    ada = all.one("dev", "ada").value().value();
    expect(eq(ada.dealings.back().about, "introduce") && ada.dealings.back().how == How::failed);
    // Said by somebody, in place of what the rules make.
    expect(all.say("dev", "ada", {{"about", "code.fix"}, {"times", 20}, {"effect", "external"}, {"why", "my own"}}).has_value());
    expect(eq(all.one("dev", "ada").value()->allowances.size(), 1uz) && all.one("dev", "ada").value()->allowances.front().said);
    expect(!all.say("dev", "ada", {{"about", "x"}, {"times", 1}, {"effect", "much"}}).has_value());
    expect(all.forget("dev", "ada").has_value() && !all.forget("dev", "ada").has_value() && !all.one("dev", "ada").value());
    // The owner's are the system's own, apart from everybody's; a file that does not read is not written over.
    expect(all.say({}, name('a'), {{"called", "ada"}}).has_value() && fs::exists(home.root / "relations.json"));
    // They may be kept apart from the agents, with all else that is written for all of them; an agent's own stay with it.
    auto apart = home;
    apart.state = home.root / "state";
    expect(Relations{apart}.say({}, name('b'), {{"called", "ben"}}).has_value() && fs::exists(apart.state / "relations.json") && !read_file(home.relations({})).value()->contains("ben"));
    for (const auto& one : {apart.memory({}), apart.tracks(), apart.notices()}) expect(eq(one.parent_path().string(), apart.state.string()));
    expect(eq(apart.relations("dev").string(), home.relations("dev").string()) && eq(apart.skills({}).string(), home.skills({}).string()));
    expect(write_file(home.relations("dev"), "{\"relations\": [{\"name\": \"x\"}]}").has_value());
    expect(!all.say("dev", name('a'), Json::object()).has_value() && read_file(home.relations("dev")).value()->contains("\"x\""));
}};
