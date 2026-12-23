# agentsys

The agents of a system: who they are, what they lived through, which program is their body, how they are started, told
what happens, and what they learn.

The agent subsystem of [Luban OS](https://github.com/luban-os/luban), as a C++23 module library over
[openkal](https://github.com/openkal-org/openkal). It gives mechanisms and thinks for nobody: a body is an agent program
that exists already.

> **Status: in development.** Interfaces may change.

| | |
|---|---|
| **identity** | a name, what it is for, what it was let. Whoever starts an agent says which it is; no program says so of itself |
| **self** | its number, where it comes from, its history, what it knows and can do ([openself 0.1](docs/self.md)): only ever longer, and never two of one |
| **body** | an agent program with a model: one at a time, and another tomorrow |

```cpp
class Mine : public luban::agentsys::System { /* start a program, judge who may, say what happens */ };

luban::agentsys::Agents agents {{.root = "/var/lib/mine"}, mine};       // import luban.agentsys;
agents.answer("agent-new", {{"name", "dev"}, {"purpose", "to write the tests"}}, who_asks);
agents.answer("recall", {{"words", {"release"}}}, who_asks);
agents.look(news);                                                      // from time to time: starts, tells, looks after
```

What it needs of the system it is in is one interface, [src/system.cppm](src/system.cppm). Whether somebody may is asked
there, and what an agent says of itself is content and never a fact.

| Module | Answers |
|---|---|
| `identity`, `body` | who an agent is; which program does its work, and how that is told and goes on |
| `self`, `memory`, `skills` | what it lived through, learnt and can do; what a fork takes along |
| `roster`, `control`, `sense` | which there are; what keeps them there; what they are told, and when |
| `notices`, `sessions` | what their owner should know; what agent programs wrote down |

## Build and test

```bash
xlings install                          # the tools of .xlings.json
mcpp test                               # natively
mcpp test --target x86_64-openkal       # the same tests as an ok image
```

## License

Apache-2.0.
