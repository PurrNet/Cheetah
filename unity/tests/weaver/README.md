# The post-processor, tested outside Unity

The package's post-processor (`unity/dev.purrnet.cheetah/Editor/CodeGen`) rewrites a game's assemblies as Unity
compiles them. Its core (`IdentityFacts.cs`, `IdentityWeaver.cs`) knows nothing of Unity's compilation pipeline: it
takes an assembly Mono.Cecil has read and what the lowering wrote of it (`<assembly>.identities.json`). So it is
tested here with `dotnet` alone: a fixture game is compiled, woven, its IL inspected, and then loaded and run against
a host that stands for the runner. What Unity itself does with the result (the attributes acted on, the registration
called as the assembly loads, a match's values in the fields) is tested in real editors by `unity/tests/run.mjs`.

    cmake --preset sanitize && ctest --preset sanitize -R purr_unity_weaver

or, by hand, `dotnet build unity/tests/weaver/Tests -o <out>/bin -p:PurrIntermediate=<out>/obj` and
`dotnet <out>/bin/PurrNet.Cheetah.Weaver.Tests.dll`, which prints each check that fails and ends with 1, or
`the post-processor: N checks passed`. The CMake test is there where `dotnet` is found, in native builds only.
Nothing is written beside the sources.

## The projects

- `Stubs` and `Mathematics`: the front end's stand-ins for Unity's assemblies (`compiler/csharp/UnityStubs`),
  under the names Unity's own have, with the few attributes the weaver stamps (`UnityEngine.Attributes.cs`).
  They have Unity's fields and signatures and none of its code (the math types are written from Unity's own
  assembly, signatures alone): a `Vector3`'s constructor stores nothing and its `==` says false. A test that
  runs woven code makes and compares such a value by its fields.
- `Scripting`: `UnityEngine.ScriptingModule`, where Unity 7000 keeps the attribute for code run as an assembly
  loads. `Stubs` forwards it there, as Unity 7000's core module does, so the weaver's lookup of Unity's types is
  tested on both shapes: declared in the core module (the component attributes) and forwarded from it.
- `Api`: the package's API as Unity compiles it (`Runtime/Api`), with warnings as errors.
- `Weaver`: the post-processor's core, compiled from the package's files against Mono.Cecil 0.11.5, the version
  Unity's `com.unity.nuget.mono-cecil` 1.11.6 has (the package's dependency).
- `Game`: the fixture, `Weaver.Game`. Simulated classes with fields of every kind plain C# is shown (numbers,
  vectors, an entity, an enum, text, a property, a reference to another entity by its class, lists of each of
  those but text, structs of the game's own inside one another, a list of them, the API's `Builtins.Random` and
  `Navigation.NavMesh`) and of the kinds it is not (a list and a struct holding a class of `System`'s), `[Local]`
  fields the lowered code reads, writes, both and neither (one behind a property, one a list), plain code that reads some, writes some and asks for classes, an `Entity`
  asked for a class and for a struct component, commands with and without values, static commands, a class under
  another name than its component's. Two classes with shown lines (`Shown.cs`: `Lamp`, a line shown once and a
  line kept true from a field; `Bell`, two lines shown once that read nothing from the object), each with the
  part the package's generator would write of it, by hand. A ScriptableObject of the game's (`Rows.cs`:
  `Blueprint`, a data type's rows, and `Tower`, whose field, list, struct, `[Local]` field and command value are
  its assets). Beside it the facts the lowering would have written,
  `Weaver.Game.identities.json`, by hand: the tests must not depend on the lowering's build.
- `Other`: `Weaver.Other`, plain code in another assembly than the classes it reads and writes, with no facts
  of its own: it is woven once with what the game's facts say and once with nothing said.
- `Messages`: `Weaver.Messages`, a simulated class with each of Unity's messages the simulation runs under its
  own name (`[On] void Awake()`, `[Simulate] void Update()`), beside a plain one, a command, a plain `MonoBehaviour`
  and a static system; and one whose `Start` is a coroutine (`[On] IEnumerator Start()`), which starts another and
  keeps it in a `Coroutine` field. Woven with no facts file: what is renamed is read from the assembly alone.
- `Dev`: `Weaver.Dev`, what is `[Dev]`: methods of a class every build has, a whole simulated
  class and a plain one, woven as a release player and as a development one.
- `Statics` and `StaticsOther`: `Weaver.Statics`, a simulated class (`Bank`) with a static of every kind the
  simulation keeps and plain C# can be shown (a number, an auto-property, text, an enum, a vector, a reference to
  a simulated class, a struct of the game's own, a `static readonly` list, a list of references left null, a
  `[Local]` one), one read only through a static property with code, one no plain code of its assembly reads, one
  nobody reads, one of a kind plain C# isn't shown (a dictionary), one plain C# keeps for itself (`Instance = this;`
  in `Awake`) and one the simulation doesn't use; a class whose one kept static its own assembly never reads
  (`Mint`); and a plain script that reads them as a HUD does (`Teller`). Its facts are beside it,
  `Weaver.Statics.identities.json`, by hand, and are copied to a folder of their own (`kept-facts`), since the
  game's facts are read with every file beside them. `Weaver.StaticsOther` is a plain script of another assembly
  that reads `Bank`'s statics.
- `Workers`: `Weaver.Workers`: `[Worker]` methods (one with a priority, one that reaches
  what only the game has), a class's `[View]` and `[On, Local]` that wait for them, a static `[View]` that waits and
  one that waits for each entity, and async methods that return before they wait. Its facts are beside it, by hand
  (`facts-workers`). `Tests/Worked.cs` reads the IL and runs them against the test's host, which takes work as a
  game would and gives its results back when the test says.
- `Reach`: `Weaver.Reach`, methods the match calls without naming their class (through an interface, an abstract
  method, a type parameter, a state class), and some that plain C# calls the same way (`Tests/Reached.cs`).
- `Objects`: `Weaver.Objects`, a class whose fields hold objects of the game's own classes (a state of a family, an
  item, those a struct, a list, an array, a queue, a stack, a grid and a map have) and a handler handed two of them
  (`Tests/Objects.cs`; its facts in their own folder, `facts-objects`). Which method a field holds is what plain C#
  isn't shown.
- `Kin`: `Weaver.Kin`, classes under classes and an interface of simulated classes, woven apart from the game (its
  facts in their own folder, `facts-kin`): a `Harvester` under a `Unit`, an `Aura` under an abstract `Weapon`, a
  `Crate` and the `Unit` implementing `IDamageable`, `[Local]` fields on both levels and one of the interface's type,
  and a plain `Scout` that reads each through the class above and through the interface and asks for them.
- `Bodies`: `Weaver.Bodies`, a plain script (`Gauge`) that reads a `PurrRigidbody`'s every member the package
  answers from the match, the old names (`velocity`, `drag`) among them; and writes it by three overloads of
  `AddForce`, `AddTorque` by its numbers, setting `linearVelocity`, `isKinematic` and `mass`, `MovePosition` and
  `Sleep`. Beside it a simulated class (`Roller`) whose `[Simulate]` method reads and pushes its own, and one
  (`Spinner`) whose methods are its interfaces'. Woven with no facts. The API is compiled with `PURR_UNITY_PHYSICS`, as Unity defines it where the project has
  its physics module.
- `Views`: `Weaver.Views`, a simulated class's `[View]` and `[On, Local]` methods, woven apart
  from the game (its facts in their own folder, `facts-views`): a `Lamp` with a `[View]` that reads its own field, one
  handed a component of its entity's (`in`), a singleton, another class on its object (`Bell`) and the entity, an
  `[On, Local]` of the game's event and one that takes it `in` and waits for the server; and a `[Simulate]` beside them.
  `Convoy.cs` is a class whose fields name other objects' bodies and wheels, alone, in lists and in structs.
  What they were handed is kept in a plain static class (`Seen`) for the checks to read.
  And `[ViewCall]`s: a `Horn` whose `[Simulate]` calls its own `Sound` and the static
  class `Crier`'s `Cry`, with the parts the generator would write, written by hand.
- `Tests`: the checks.

## What is checked

- `Program.cs`: the facts file's reader, on good files and on each way one is wrong; and what purr's build says
  the rest of the game's code does with the `[Local]` fields (`Tests/local-uses.json`, as `purr unity` writes
  `Library/Purr/local-uses.json`), added to what the lowering said: a field a `.purr` file reads or writes is used
  so, the class's own lowered file is not counted and another assembly's is, a later file replaces an earlier, one
  that is no such JSON changes nothing, the file is found beside the lowering's folder, and the record a weave
  leaves of what it went by (`IdentityFacts.Record`).
- `Written.cs`, the IL: what the weaver says and at which file and line; `[RequireComponent]` for what a class's
  code takes and `[DisallowMultipleComponent]` on each concrete class and never on the base; which fields each fill
  stores, and that a class nothing reads has none; each `[Command]` body replaced by a typed submit, its value's
  fields at their places; each `GetComponent<T>`/`TryGetComponent<T>` of a simulated class rewritten and every other
  left; an `Entity`'s `GetComponent`, `TryGetComponent` and `HasComponent` rewritten, and one through a
  method's own type parameter left; each write of a `[Local]` field marked with its bit where the lowered code
  reads the field and not where it doesn't (`stfld`, a compound assignment, an address taken to write through,
  an authored property's setter, another assembly's write with and without the facts; and, woven with
  `local-uses.json`, a field only a `.purr` view reads marked where plain C# writes it and sent, one a `.purr`
  view writes stored from the simulation's value: `Written.Used`); the registration, in
  each assembly, with the class a read reference names; an assembly that only reads another's classes;
  references unchanged; weaving twice changes nothing; a facts file that disagrees with the assembly is an
  error, not a guess. The two halves of a class's shown lines (`Halves`): the record and the generated part
  that agree are accepted, and thirteen that don't are each refused with what differs and what to do, six made
  by changing the record and seven by changing the compiled class (a method gone, a value more, the line's
  constant gone or another number, an interface gone, a field's copy gone, a method the record has not).
- `Ran.cs`, the woven code run: registration; the fills against a schema laid out otherwise than C# (other offsets,
  enums of each width, text kept when unchanged); the exact fill and the any fill storing the same; a field the
  running game has otherwise refused alone and said once, the class's other fields still stored, with nothing read
  past a row; a `Builtins.Random` field stored whole; commands' bytes, targets and
  zero allocations; a new numbering of the game found again; `GetComponent` answered from the match. And what
  plain C# reads beyond numbers: a reference as the class on the object showing the entity (kept with nothing
  looked up while it is the same one, null for none, for one nothing shows and for one that lost the component),
  lists filled again where they are with no allocation, a struct's every value by its path, `[Local]` values
  from the local row and left alone where there is none; each of those refused where the running game has it
  otherwise. The writes: which objects are pending, each put's bytes at the game's places for the bits written
  and nothing else touched. An `Entity`'s questions answered through the host, with no game and for no entity.
  The game's ScriptableObject assets (`Assets`): a field, a list's elements and a struct's field each the asset
  the host says its row was baked from (none and a number past the rows null), asked for once a class until
  another build's rows; a `[Local]` asset and a command's written as its row's number in the game's width,
  null as none, an asset of no row as none and said once about it; a shown line's value; no game, no asset.
- `Kin.cs`, classes under classes: the facts' interfaces read; the abstract class and the ones under others found,
  stamped with no `[RequireComponent]` of a class above and the abstract one with nothing; each class's fill storing
  the fields it declares; a reference by an interface filled by `ReferThrough`, alone and in a list, and put as the
  entity of its object; `[Local]` fields numbered one class after another; plain code's `GetComponent` of the class
  above and of the interface rewritten; the registration of every class, of what is asked and of the property read
  through the interface. Run: each class's `Above`, `Asked` through a class above or an interface, `Below`; a
  Harvester among the Units stored the Unit's fields; the interface's references and `GetComponent` the class that
  implements it, none where it is lost; `HasComponent` of the interface; each class's put taking its own bits. Each
  check was seen failing with the part of the weaver or the API it checks undone.
- `Hidden.cs`, Unity's messages: every method marked `[Simulate]`, `[On]` or `[View]` on a class Unity sends
  messages to is under `<Purr>` and its name, renamed and otherwise as compiled (its body, its marks, its place);
  an unmarked message, a command, an unmarked method, a plain `MonoBehaviour`'s messages and a static class's
  systems keep their names; renaming twice renames nothing; and the woven assembly loaded, where a lookup of each
  message by its name, as Unity's is, finds the unmarked one alone, which runs as written.
- `Bodies.cs`, plain C#'s `PurrRigidbody` (`Runtime/Api/PurrRigidbody.cs`, `PurrKept`). The IL: a plain script's
  reads and writes are the class's own members', each instruction as compiled; a `[Simulate]` method and an
  interface's left as compiled; nothing of Unity's `Rigidbody` named; nothing said; a woven assembly weaves to
  nothing more. Run against the stand-in host's bodies: each read the host's body's own field (none of the
  component's own, none of another field), a body the host doesn't show read from its own fields; each member
  written said once a game about the PurrRigidbody, with what to write instead, the match's left as it was, not
  said again in the game, again in another; a write of a body the host doesn't show said nothing and set its field;
  with no host, the component's own, and no host asked.
- `Viewed.cs`, a simulated class's `[View]` and `[On, Local]` methods (`IdentityWeaver.Views.cs`), run last. The facts'
  `"views"` read. The IL: each keeps its name and a `[Simulate]` is renamed; the field a `[View]` reads stored each
  frame, the one nothing plain reads not; a static call of each written into the class, the assembly's, handed the
  object, loading what the method takes in its order (`IdentityWeave.TryRead`, `Single`, `Get`, the entity), a
  component `in` by its address and an event taken `in` by its argument's, not called where the entity has no such
  component or its object no such class; each said as the assembly loads after the classes, by its name, an
  `[On, Local]` with whether it waits for the server; the class of a `[View]` one the frame goes through. A record
  that isn't the class's (a method it hasn't, one taken otherwise, another event, another kind of thing) refused with
  what differs and what to do. Run: what is said, once however often the assembly loads; each call handed the
  entity's component, the singleton (zero where there is none), the other class (not called where it was lost), the
  entity and what was heard; an event the running game hasn't found as none.
  A `[ViewCall]`: the facts' `"viewCalls"` read; the method plain though a simulated method calls it, the field it
  reads stored each frame; a static one said as the assembly loads (`IdentityWeave.ViewCall`), once however often; a
  record that names a class, a method or a constant the assembly hasn't refused; both kinds run. A helper only a
  View's lambda calls (`Horn.Ring`, through the generated `Purr__Once1`) plain too, its field (`bell`) stored each
  frame; a made event's text read through `ShownValues.Text`.
- `Statics.cs`, a simulated class's statics the simulation keeps (run last: it says more classes to the runtime).
  The facts' `"statics"` read, with the ones marked plain C#'s own left out, for the class's assembly and for
  another's. The IL: the `<Purr>FillStatics` written into each class with a kept static plain C# can be shown,
  which statics it stores and in which order (the match's before this machine's, the read ones first), a struct's
  values through its address, each from its own place of `at`; nothing of a static of a kind that isn't shown, of
  plain C#'s own or of one the simulation doesn't keep; plain code that reads statics left as it was compiled;
  what each assembly says as it loads (`IdentityStatic.Class` with the fill, `IdentityStatic.Reads` for another
  assembly's); the warning for a static plain C# isn't shown, once an assembly, at its file and line; and no fill
  with no facts. Run: what is said as the assemblies load, twice over; the singleton found in a schema laid
  otherwise than C#, with a place for each static the class's assembly reads and for no other; every kind stored
  (a reference as the class on the object showing the entity, a list filled where it is, a null list made, text
  kept while it says the same, a property with code reading what was stored); a frame like the last making nothing
  and looking nothing up; a frame with no local fields, and one with no value; what another assembly reads given
  its place and stored; a game that has a static in other bytes, past the singleton's end, not at all, with no
  local fields, with no such singleton, or by that name as a component, each storing none and said once; and a
  class nobody reads a static of not looked for in the game until another assembly says it reads one.
