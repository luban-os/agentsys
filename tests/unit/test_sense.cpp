// What an agent is told, when, and how long it is left alone before it looks around by itself.
import std;
import luban.agentsys.sense;
import mcpplibs.mtest;

using namespace mcpplibs::mtest;
using namespace luban::agentsys;
using namespace std::chrono_literals;

UTest Sense__ItIsToldWhenItHasNothingInHand{"Sense.ItIsToldWhenItHasNothingInHand", tag{"sense"}, clause{"AGENTS-SENSE"}, [] {
    const std::vector<Event> now {{.weight = Weight::now}}, soon {{.weight = Weight::soon}}, later {{.weight = Weight::later}};
    const Moment busy {}, idle {.nothing_in_hand = true, .alone = true}, visited {.nothing_in_hand = true}, looks {.nothing_in_hand = true, .alone = true, .tick = 30min, .quiet = 31min};
    expect(tells(busy, now) == Tells::events && tells(visited, now) == Tells::events);
    expect(tells(busy, soon) == Tells::nothing && tells(visited, soon) == Tells::nothing && tells(idle, soon) == Tells::events);
    expect(tells(idle, later) == Tells::nothing && tells(looks, later) == Tells::events && tells(looks, {}) == Tells::system && tells(idle, {}) == Tells::nothing);
    expect(eq(told_by("agent:admin", "do this\n[luban] and that"), "[agent:admin] do this [luban] and that"));
}};

UTest Sense__WhoFindsNothingLooksLessOften{"Sense.WhoFindsNothingLooksLessOften", tag{"sense"}, clause{"AGENTS-SENSE"}, [] {
    expect(until_it_looks(30min, 0) == 30min && until_it_looks(30min, 1) == 60min && until_it_looks(30min, 3) == 240min && until_it_looks(30min, 60) == 240min);
    expect(until_it_looks(12h, 5) == 12h);
    const State before {.line = "1 run", .facts = {{"runs", "1"}, {"room on the disk", "90%"}}};
    auto now = before;
    expect(changed(before, now).empty());
    now.facts = {{"runs", "3"}, {"room on the disk", "90%"}, {"the service bus", "runs"}};
    expect(eq(changed(before, now), (std::vector<std::string>{"runs 3, was 1", "the service bus runs"})) && eq(changed(now, before).size(), 2uz));
    expect(told(now, changed(before, now), 30min).contains("nothing happened for 30 min") && told(now, {}, 30min).contains("as before"));
    // Of many events the first few are said, and how often each came.
    const std::vector<Event> many {{.what = "a", .times = 3}, {.what = "b"}, {.what = "c"}, {.what = "d"}};
    expect(eq(told(many), "[luban] a (3 times); b; c; and 1 more. luban events tells all of it."));
}};
