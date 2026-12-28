# The self of an agent, as it is kept and carried

A *self* is what stays the same agent while its program, model, machine or name changes. What one is, its history line by
line, the name it signs by, and when one copy takes the place of another, is [openself](https://github.com/openlifa/openself)
0.2, §2 and §7; `luban.oself` reads it. This document says what `luban.agentsys.self` adds: which lines there are, what goes
with a self, and how one takes the place of another without being lost.

A self that was made by openself 0.1 has no name to sign by. It gets one when it is first asked for on a system that keeps
keys: its key line is written beside `self.json`, and a line `named` is added. Nothing that was written changes.

## Entries

| `what` | `kind` | `with` |
|---|---|---|
| `made` | fact | `name`; in a fork also `from`, the parent's name |
| `named` | fact | `name`, the subject it is (openself 7.6) |
| `rekeyed` | fact | `key`, the one from now on; `by` |
| `renamed` | fact | `name`, `was`, `by` |
| `forked` | fact | `name` and `number` of the new self |
| `brought` | fact | `by`; numbers of runs in earlier entries are another system's |
| `began` | fact | `run`, `program`, `at` |
| `woke` | fact | `run`, which had slept |
| `ended` | fact | `run`, `at`, and `status` or `how` |
| `learnt`, `forgot` | meaning; fact where the owner or the bound of the memory did it | `lesson`, its number |
| `skill` | meaning where it was made or removed; fact where its standing changed | `name`, `standing` |

`standing` is `draft`, `tried`, `trusted`, `reflex` or `gone`. Other words may be used. The name of a self is the
`name` of its last `made` or `renamed` entry. An entry says that something changed, by number or name, and not what
was said or done. How often a lesson or a skill was used is not recorded. Every string of an entry passes the secret
filter of the system before it is written.

## Going on

Openself 7.7 holds: a copy replaces what is here only where it goes on from it, in its history and in its keys; one that is a
beginning of what is here brings nothing, its memory and skills neither, and the answer says so; any other is refused. This
holds however many lines were added since, those of the system that received it (`renamed`, `brought`) among them. A system
holds a number under one name of its own.

A fork takes the lessons and skills that are chosen (none unless said), never a private lesson, no relation, no key and no
right.

## A self as a directory

| file | content |
|---|---|
| `self.json`, `history` | byte for byte, without an unfinished last line |
| `keys` | its key line, where it has a name |
| `tip` | how far the history has come, signed (openself 7.4), where it can sign |
| `relations.json` | whom it knows, and how far it goes with them, if any |
| `memory.json` | the memory, if any |
| `skills/<name>/` | the files of each skill |
| `left-out.json` | `{"skills": [<name>, …]}`: the skills that were left out, if any |
| `agent.toml` | the definition of the agent, if any |

`memory.json`, `relations.json` and `agent.toml` are texts: they pass the secret filter when they are written. A skill is a program,
which a mark in place of a secret would break: it is given as it is or not at all. One in which anything looks like a
secret is left out, whoever asked is told the skill, the file and the line, and `left-out.json` names it. All else of a
self is given, private lessons included.
`self.json` is written last: a directory without it is no self.

A receiver reads all of it and checks the whole history before it changes anything, and follows no link in it. What
somebody is asked about is what was read, by its digest. A number it does not hold is put under the name of the self, or
another; a name that another self holds is refused. A number it holds is replaced by the rule of going on, part by part
and the self last: one that is ended between two parts holds the self it had, and brings the rest when it is brought
again. A part that what is brought does not have is replaced by an empty one. Where two names cannot be exchanged in one
step, the old part is moved aside before the new one is moved in; a receiver that was ended between the two moves the new
one in, or the old one back where the new one is not whole, before it does anything else with that agent.

A skill that is there and does not come was removed, and is there no more, unless `left-out.json` names it: then it
stays. Whoever brings a self is told which skills it came without. The names of those that the receiver has not are kept
with the self, and are named again when it is given from there.

A definition that is already there stays, and so do the files of the body. Of one that is brought the receiver takes
what the agent is for, its program, and how often it looks around. Where it runs, what it is given there, that it is
always there, and what wakes it, are said on the system it comes to. The self of an agent that looks after a system looks after another only
where that is said, and with the program that is chosen there.

## What does not belong to a self

Secret keys, which the system keeps and which are carried apart; rights; the model, the agent program and its sessions; the home and working directories of the body;
shared memory and skills; and how a skill stands in a system, which each system tells from what it has seen of it.
