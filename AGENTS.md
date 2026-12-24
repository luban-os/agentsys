# AGENTS.md

`luban-os/agentsys` owns the agents of a system and nothing else ([README.md](README.md)).

- **It gives mechanisms and thinks for nobody.** There is no loop of a model here: a body is an agent program that
  exists already, and what is to be done is for the agent, or for a person, to say.
- **Who an agent is, whoever starts it says.** No program names itself. The system says who asks (`Asker`), and what
  an agent says of itself is content, never a fact.
- **It judges nobody.** Whether somebody may is asked of the system (`System::judge`), in one place.
- **It knows its system by one interface**, `src/system.cppm`. Never import `luban.run`, `subos`, `xfs`, `mvm` or
  `ohal`: luban puts them together. The tests run on a system of their own (`tests/support`).
- **`admin` is an identity and no case.** What sets it apart is data: its definition here, its rights in the system.
- **A self is only ever longer.** Its history is added to and never changed; there are never two of one.
- One way only: `identity` < `self` (`memory`, `skills`, `experience`) < `body` < `roster` < `control` < `agents`.

## Code

- C++23 modules, `import std;`. **A module is one `.cppm`**: the exported interface first, then
  `module :private;` with every implementation, the declarations nothing else needs and the imports only they
  need. No implementation unit. Before the fragment: no preprocessor directive, unnamed namespace,
  namespace-scope `static` or using directive.
- **No platform code**: no header, no preprocessor branch, no question about which system this is.
- What can fail returns `std::expected`; a refusal states what is missing and what helps. "Could not read" is
  never "empty", and doing less is never silent.
- What decides is a function of what it is given, time as well, so that it can be tested case by case.
- Types are `PascalCase`, functions and variables `snake_case`, constants `kName`, members end in `_`. Loops
  nest at most two levels. A comment states why, not what the next line does.
- Dependencies are the standards and general libraries `tools/allowed.txt` lists.

## Tests, documents, changes

- Tests are mcpplibs.mtest programs (`tests/unit`, `tests/e2e`); a case names the requirement of
  `tests/ledgers/` it meets with `clause{"ID"}`, works in a temporary directory of its own, and waits for
  events, not for time.
- One image for each processor is built once and runs on Linux, macOS and Windows (`.github/workflows/ci.yml`).
- Each package has a `README.md` of at most 50 lines. `docs/` states what is implemented, in declarative sentences; what is
  planned is not in it.
- Every change is a pull request; commits are `<type>: <description>`, English, without attribution lines.
  `python3 -I tools/lint.py` checks what can be checked; the file is the same in `xfs`, `subos`, `mvm` and `agentsys`.
