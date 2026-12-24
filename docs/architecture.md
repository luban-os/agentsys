# Architecture

`agentsys` answers what the agents of a system are: who each one is, which program does its work, what it has lived
through and learnt, and when it is told what happens. It is a library for the program that runs the system. An agent
is a directory of records that outlives the program acting as it, and the system around it is one interface, `System`.

## The problem

- The program and its model change; the name, the history and what was learnt have to stay.
- What an agent says of itself proves nothing: who it is and what it may do come from whoever starts and runs it.
- A terminal is what agent programs have in common: telling one something is typing where a person may be.
- One that is to be there is started again, but not for ever, and "cannot tell what runs" is not "nothing runs".

## The model

| Term | Definition |
|---|---|
| agent | a name and a directory `agents/<name>/` under the root (`home.cppm` draws the layout) |
| identity | `agent.toml`: purpose, program, where it runs (`in`), whether it is always there (`when`), `tick` |
| self | number, origin, history, tip: what makes it the same agent ([self.md](self.md)) |
| body | the program at a terminal that does its work; its `Manner` says how it is told who it is and goes on |
| run | one execution, known to the system; it is an agent's because whoever started it said so (`Start::agent`) |
| asker | who asks: run, actor, owner, and whether the system is theirs (`Asker`) |
| memory | lessons (what to do, why) and cases (a problem met), shared by all (at the root) or an agent's own |
| skill | a directory (`SKILL.md`, `run`, `check`), `draft` to `reflex`; an agent's own shadows a shared one |

## Parts

```
  agents                                             uses only what is on its own line or beneath
  control     roster     sessions     notices
  experience (books, practice)     life     sense     body
  self
  identity    skills     memory
  system      written    home     base
```

| Part | What it answers | Uses |
|---|---|---|
| `agents` (root `luban.agentsys`) | each question by its word; what is put to `System::judge`; `look` | all below |
| `control`, `life`, `sense` | who is kept there, told what and when | `experience`, `body`, `identity`, `self` |
| `roster` | which agents there are; one made, changed, removed | `identity`, `self`, `skills` |
| `sessions`, `notices` | what agent programs wrote down; what the owner should know | `body`, `system`, `home` |
| `self` | the history; fork, give, bring | `identity`, `memory`, `skills`, `written` |
| `identity`, `body` | who it is; the command that starts it | `system`, `written`, `home` |
| `memory`, `skills`, `experience`, `books`, `practice` | what was learnt and can be done | `self`, `system`, `base` |
| `system` | the one interface to the surroundings, which the caller implements | `base`, `home` |
| `home`, `base`, `written` | layout on disk; results and atomic files; TOML that says what does not read | |

## How it goes

A question, `Agents::answer(asked, with, who)`:

1. `asked` is looked up in `kAsks`. Who asks is the caller's `Asker`, never something in the request.
2. What has a consequence goes to `System::judge` as a `Would`: verb, place, whether it is their own, and in words
   all that would be done. Where an answer is to let that request only, `exactly()` adds its digest to the place.
3. Once let, `Roster`, `Selves`, `Books`, `Practice` or `Control` does it.

An agent that is there, `Agents::look(news)`, called by one thread:

1. `Control::see` reads `System::runs`; `Life::saw` writes `began` and `ended` into histories.
2. One whose identity says `when = "always"` is started if it has no run and was neither stopped nor given up on:
   `embodied` adds `again` only if the last run was the same program (`is_body`); `System::start` runs it.
3. To one of those that runs, `Control::converse` types what `tells` chooses: a `now` event at once; any other only
   with nothing in hand and nobody there, a `soon` one then, a `later` one with it or at the tick. With nothing new
   at the tick it is told how the system is, and the wait doubles while nothing changes, up to four hours.
4. A failure among the events gets a case and what is known of it (`Experience::known`), and may run a reflex skill.

A self that is carried or forked, in `self.cppm`:

1. `Selves::give` writes it into a directory without secrets (a skill holding one is left out), its history as is.
2. `Selves::bring` makes it anew, or replaces the one here only if it goes on from the last line here; where it runs,
   and that it is always there, are not brought.
3. `Selves::fork` makes a new self that names its parent's number and tip. Lessons and skills go only when asked, by
   words or all (all adds closed cases), and never a private lesson.

## Decisions

| Decision | Because | Instead of |
|---|---|---|
| Permission is asked of the system, in `agents.cppm` only | `agentsys` judges nobody | rules of its own |
| The judged place carries a digest of the request | an answer lets what was asked, nothing else | a right per verb |
| `program`, `in`, `when` said from a run: `run.beside` | they decide what starts beside the speaker | `agent.set` |
| Unless an owner, no agent redefines itself or its starters | who one is, is said from above | self-editing |
| Records go by the agent's name | another program or model has them from the next start | the program's session |
| Telling is typing at the terminal | any program at a terminal can be a body | a protocol to implement |
| `admin` is an identity, not a second kind | its definition and its rights set it apart | a class of its own |
| Rules are functions of what they are given, time too | they can be tested case by case | reading the clock |

## What holds it

Each requirement in `tests/ledgers/requirements.txt` needs a case that names it (`mtest gate` in CI, on Linux). The
test images also run on macOS and Windows. The cases bring a system of their own (`tests/support`).

| Guarantee | Fails when it no longer holds |
|---|---|
| A changed, removed or inserted line of a history is said | `Self.*` in `tests/unit/test_self.cpp` |
| An import ended at any step loses no self | `Carry.EndedAfter*` |
| A fork takes nothing private | `Fork.TakesWhatIsSaidAndNothingPrivate` |
| An answer lets only what was asked | `Agents.AnAnswerLetsWhatWasAskedAndNothingElse` |
| Started again, but not for ever | `Agents.OneThatDoesNotStayIsNotStartedForEver` |
| No import of `luban.run`, `subos`, `xfs`, `mvm`, `ohal`; no platform code | `tools/lint.py` |

## Limits

- An agent started past Luban is known only by the sessions its program wrote.
- Locks and the count of failed starts are in one process's memory: two processes over one root are not kept apart.
- A `now` event, and the reminder to keep a lesson after something new, are typed even with a person at the terminal.
- Windows records no right to execute: a skill's `run` is not marked there.
- Without a one-step swap of two names, `put_in_place` moves the old aside; `finish_replacing` repairs a break.
