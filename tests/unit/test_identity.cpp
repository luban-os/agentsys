// Who an agent is: what is written of it, what is said here of the one that looks after the system, how a word of a
// definition is changed without losing the others, and what a program is told as its body.
import std;
import luban.agentsys.body;
import luban.agentsys.identity;
import luban.agentsys.test;
import mcpplibs.mtest;

using namespace mcpplibs::mtest;
using namespace luban::agentsys;
using namespace std::chrono_literals;
using Words = std::vector<std::string>;

UTest Identity__ADefinitionSaysWhoItIsAndTheRestIsTheSystems{"Identity.ADefinitionSaysWhoItIsAndTheRestIsTheSystems", tag{"identity"}, clause{"AGENTS-IDENTITY"}, clause{"AGENTS-DEFINITION-READS"}, [] {
    const auto dev = read_identity("dev", "purpose = \"keep the tests green\"\nprogram = [\"omp\", \"--model\", \"x\"]\nin = \"branch\"\nmemory = \"4G\"\ntick = \"2h\"\n[needs]\ntools = [\"git\"]\n");
    expect(fatal(dev.has_value()));
    expect(eq(dev->purpose, "keep the tests green") && eq(dev->program.size(), 3uz) && eq(dev->in, "branch") && !dev->always && dev->tick == 2h);
    expect(eq(dev->description, "in = \"branch\"\nmemory = \"4G\"\n[needs]\ntools = [\"git\"]\n")) << dev->description;
    expect(told_of(*dev).starts_with("keep the tests green") && told_of(*dev).contains("You are `dev`"));
    const auto wrong = read_identity("dev", "purpose = 1\nwhen = \"often\"\ntick = \"soon\"\n");
    expect(fatal(!wrong.has_value()));
    expect(eq(wrong.error().size(), 3uz));
}};

UTest Identity__TheAdminIsThereWithoutAWord{"Identity.TheAdminIsThereWithoutAWord", tag{"identity"}, clause{"AGENTS-IDENTITY"}, [] {
    const auto bare = read_identity("admin", "");
    expect(fatal(bare.has_value()));
    expect(bare->always && bare->tick == 30min && bare->program.empty() && eq(bare->in, "confined") && bare->purpose.contains("look after"));
    expect(bare->otherwise.contains("confined") && bare->description.empty()) << "what nobody wrote is told apart";
    // What to do with what it is told of: look at it, judge, act or tell, and keep what helped.
    for (const auto* word : {"`luban show N`", "`luban notify`", "`luban remember`"}) expect(told_of(*bare).contains(word) && bare->purpose.contains(word)) << word;
    // A person's words come first, one by one.
    const auto said = read_identity("admin", "program = [\"omp\"]\ntick = \"never\"\npurpose = \"mine\"\n");
    expect(fatal(said.has_value()));
    expect(said->always && !said->tick && eq(said->purpose, "mine") && eq(said->program.front(), "omp") && eq(said->in, "confined"));
    expect(!read_identity("admin", "when = \"asked\"")->always && eq(read_identity("dev", "")->in, ""));
    for (const auto* where : {"in = \"direct\"\n", "files = \"original\"\n"}) expect(eq(read_identity("admin", where)->description, where) && read_identity("admin", where)->otherwise.empty()) << where;
}};

UTest Identity__AWordIsChangedAndTheRestStays{"Identity.AWordIsChangedAndTheRestStays", tag{"identity"}, clause{"AGENTS-IDENTITY"}, [] {
    const std::string text = "# mine\npurpose = \"看着它\"   # why\nprogram = [\n  \"omp\",   # the body\n  \"--model\", \"a\",\n]\n\n[needs]\ntools = [\"git\"]\n";
    const auto changed = with_said(text, said_in({{"in", "branch"}, {"program", {"codex", "say \"x\"\\"}}}));
    expect(fatal(changed.has_value()));
    expect(changed->contains("# mine") && changed->contains("# why") && changed->contains("看着它") && !changed->contains("omp")) << *changed;
    const auto read = read_identity("dev", *changed);
    expect(fatal(read.has_value())) << *changed;
    expect(eq(read->program, (Words{"codex", "say \"x\"\\"})) && eq(read->in, "branch") && read->description.contains("tools"));
    expect(eq(read_identity("dev", with_said("", {.purpose = "a\nb", .in = {}, .when = {}, .tick = {}, .program = {}}).value())->purpose, "a\nb"));
    expect(!with_said("= x", {.purpose = "y", .in = {}, .when = {}, .tick = {}, .program = {}}).has_value());
}};

UTest Identity__ItSaysWhoCanGoOnWithIt{"Identity.ItSaysWhoCanGoOnWithIt", tag{"identity"}, clause{"AGENTS-IDENTITY"}, [] {
    const auto dev = read_identity("dev", "program = [\"omp\"]\nstandby = \"study\"\nlease = \"10m\"\n");
    expect(fatal(dev.has_value()));
    expect(dev->standby == Standby{"study", 600s} && dev->description.empty()) << dev->description;
    expect(eq(to_json(*dev)["standby"].get<std::string>(), "study") && eq(to_json(*dev)["lease"].get<int>(), 600));
    expect(!read_identity("dev", "")->standby && !read_identity("dev", "standby = \"study\"\n")->standby->lease);
    for (const auto* wrong : {"lease = \"10m\"\n", "standby = \"study\"\nlease = \"5s\"\n", "standby = 3\n"}) expect(!read_identity("dev", wrong)) << wrong;
    const auto named = with_said("in = \"branch\"\n", said_in({{"standby", "study"}, {"lease", "2h"}})).value();
    expect(read_identity("dev", named)->standby == Standby{"study", 7200s});
    expect(eq(with_said(named, said_in({{"standby", "none"}})).value(), "in = \"branch\"\n")) << "without a standby there is no lease";
    expect(read_identity("dev", with_said(named, said_in({{"lease", "none"}})).value())->standby == Standby{"study", std::nullopt});
}};

UTest Body__EachProgramIsToldInItsOwnManner{"Body.EachProgramIsToldInItsOwnManner", tag{"body"}, clause{"AGENTS-BODY"}, [] {
    const Home home {temp_dir() / "luban"};
    FakeSystem system;
    static_cast<void>(write_file(home.definition("dev"), "purpose = \"to test\"\nprogram = [\"/opt/omp\", \"-x\"]\n"));
    const auto first = embodied(home, system, "dev", {}, true);
    expect(fatal(first.has_value()));
    expect(eq(first->arguments.size(), 4uz) && eq(first->arguments[1], "-x") && first->arguments[2].starts_with("--append-system-prompt=to test") && eq(first->arguments[3], "--continue"));
    expect(std::filesystem::is_directory(home.skills("dev")) && first->work.ends_with("agents/dev/work"));
    // Another body is told as that one is, or not at all; and what a person wrote comes before what is known.
    expect(eq(embodied(home, system, "dev", {"codex", "exec"})->arguments, (Words{"codex", "exec"})));
    system.written = {{"codex", {.told = {"--about", "{}"}, .again = {}, .sessions = {}}}};
    const auto told = embodied(home, system, "dev", {"codex"})->arguments;
    expect(eq(told.size(), 3uz) && told[2].contains("You are `dev`"));
    expect(eq(manners_known(system.manners()).at("codex").sessions, "~/.codex/sessions"));
    // Who has no program yet, and who is not there.
    expect(embodied(home, system, "admin", {}).error().front().what.contains("no program") && embodied(home, system, "nobody", {"x"}).error().front().what.contains("there is no agent"));
}};
