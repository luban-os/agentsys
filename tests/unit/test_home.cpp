// Where the agents are kept, and which names one can have.
import std;
import luban.agentsys.base;
import luban.agentsys.home;
import luban.agentsys.written;
import mcpplibs.mtest;

using namespace mcpplibs::mtest;
using namespace luban::agentsys;
namespace fs = std::filesystem;

UTest Home__AnAgentIsADirectoryWithAName{"Home.AnAgentIsADirectoryWithAName", tag{"home"}, clause{"AGENTS-IDENTITY"}, [] {
    const Home home {temp_dir() / "agents-of"};
    expect(eq(agents_of(home), std::vector<std::string>{"admin"}) && is_agent(home, "admin") && !is_agent(home, "dev"));
    fs::create_directories(home.agent("dev"));
    fs::create_directories(home.agent("Not one"));
    expect(eq(agents_of(home), (std::vector<std::string>{"admin", "dev"})) && is_agent(home, "dev"));
    for (const auto* name : {"", "Dev", "a/b", "..", "a b"}) expect(!is_agents_name(name)) << name;
}};

UTest Home__AWordNobodyKnowsIsSaid{"Home.AWordNobodyKnowsIsSaid", tag{"home"}, clause{"AGENTS-DEFINITION-READS"}, [] {
    Written file {"purpose = \"x\"\nwhim = 1\n"};
    expect(eq(file.word("purpose").value_or(""), "x"));
    const auto wrong = file.problems();
    expect(fatal(eq(wrong.size(), 1uz)));
    expect(wrong[0].where.contains("whim (line 2)"));
    expect(eq(without_word("a = 1\nb = \"\"\"x\ny\"\"\"  # why\nc = 2\n", "b").value_or(""), "a = 1\nc = 2\n"));
    expect(eq(called("C:\\tools\\omp.exe"), "omp") && eq(line_of("one\ntwo"), "one") && eq(line_of("ab\xc3\xa9", 3), "ab"));
}};
