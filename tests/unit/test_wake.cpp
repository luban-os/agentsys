// What wakes an agent that is not there, and how often.
import std;
import luban.agentsys.identity;
import luban.agentsys.wake;
import mcpplibs.mtest;

using namespace mcpplibs::mtest;
using namespace luban::agentsys;
using namespace std::chrono_literals;

UTest Wake__ItIsSaidInAWordOrTwo{"Wake.ItIsSaidInAWordOrTwo", tag{"wake"}, clause{"AGENTS-WAKE"}, [] {
    const auto is = read_identity("dev", "wake = [\"message\", \"run failed\", \"every 30m\"]\nlimit = \"5/day\"\nidle = \"10m\"\ntrusts = \"3/month\"\n[carrier]\nisolation = \"machine\"\n");
    expect(fatal(is.has_value()));
    expect(eq(is->wakes.on, (std::vector<std::string>{"message", "run failed"})) && is->wakes.every == 30min && eq(is->wakes.most, 5u) && is->wakes.idle == 10min && eq(is->trusts, 3u));
    expect(is->description.contains("isolation") && !is->description.contains("wake")) << "the rest is the system's";
    expect(!read_identity("dev", "")->wakes.any() && eq(read_identity("dev", "")->wakes.most, 40u));
    for (const auto* wrong : {"wake = [\"every now\"]", "wake = [\"every 1m\", \"every 2m\"]", "limit = \"5\"", "limit = \"x/day\"", "limit = \"5/week\"", "trusts = \"many\"", "idle = 5"}) expect(!read_identity("dev", wrong).has_value()) << wrong;
    // Said from outside, and as it is told.
    const auto text = with_said("purpose = \"x\"\n", said_in({{"wake", {"message"}}, {"limit", "2/day"}, {"idle", "1h"}}));
    expect(fatal(text.has_value()));
    const auto again = read_identity("dev", *text);
    expect(fatal(again.has_value()));
    const auto told = to_json(*again);
    expect(eq(told["wake"], Json{"message"}) && eq(told["limit"], 2) && eq(told["idle"], 3600));
}};

UTest Wake__ItIsWokenByWhatWasSaid{"Wake.ItIsWokenByWhatWasSaid", tag{"wake"}, clause{"AGENTS-WAKE"}, [] {
    const Event message {.weight = Weight::later, .kind = "message"}, stranger {.weight = Weight::now, .kind = "stranger"};
    const Wakes asked {.on = {"message"}}, timed {.on = {"message"}, .every = 30min}, none;
    expect(calls(asked, false, message) && !calls(asked, false, stranger) && !calls(none, false, stranger));
    expect(wakened(asked, {}, true) == Wakened::by_event && wakened(asked, {}, false) == Wakened::no);
    expect(wakened(timed, {.quiet = 29min}, false) == Wakened::no && wakened(timed, {.quiet = 30min}, false) == Wakened::by_time);
    expect(wakened(timed, {.quiet = 30min, .today = 40}, true) == Wakened::spent) << "each time costs something";
    // One that is to be there is woken by whatever it would be told, unless it says by what.
    expect(calls(none, true, stranger) && !calls(none, true, message) && !calls(asked, true, stranger));
    expect(wakened(none, {.quiet = 31min, .always = true, .looks = 30min}, false) == Wakened::by_time);
}};
