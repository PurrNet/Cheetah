// The schedule the editor's window shows: purr's own text of it, with what was lowered from C# named as the C# has
// it, and each name the game declares at the line that writes it. What the window draws was never looked at by a
// test (no test opens a window): these hold what it draws from.

using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.IO;
using System.Linq;
using System.Text.RegularExpressions;
using System.Threading;
using NUnit.Framework;
using PurrNet.Cheetah.Editor;
using UnityEditor;
using UnityEngine;
using UnityEngine.TestTools;
using Debug = UnityEngine.Debug;

namespace Identities.EditorTests
{
    public class ScheduleTests
    {
        static string Project => PurrSettings.ProjectFolder;

        // What the lowering calls each of the game's methods and types that the C# calls something else, by the maps it
        // leaves beside its Purr
        static string[] LoweringsNames => Directory.GetFiles(Path.Combine(Project, "Library/Purr/csharp"), "*.purr.map")
            .SelectMany(File.ReadLines).Select(line => line.Split('\t'))
            .Where(entry => entry[0] == "name" && entry[1] != entry[2]).Select(entry => entry[1]).ToArray();

        // The classes with a handler of `Spawned` (`OnSpawned`), and the Timer's methods that `Invoke` and `InvokeRepeating` name with
        // the event the lowering makes for each
        static readonly string[] Started = { "Spinner", "Ember", "Timer", "Candle", "Lantern", "Fading" };
        static readonly (string method, string heard)[] Invoked = { ("Ring", "Ring_Invoked"), ("Chime", "Chime_Repeated") };

        // The handlers of an object or a script turned on or off
        static readonly string[] Turned =
        {
            "UnityEngine.Enabling: Identities.Candle.OnSpawned, Identities.Doorman.Settle, Identities.Ember.OnSpawned, Identities.Fading.OnSpawned, Identities.Lantern.OnSpawned, Identities.Precinct.OnSpawned, Identities.Ringer.OnEarlySpawned, Identities.Route.OnEarlySpawned, Identities.Spinner.OnEarlySpawned, Identities.Spinner.OnEnabled, Identities.Spinner.OnSpawned, Identities.Steward.Settle, Identities.Timer.OnEarlySpawned, Identities.Timer.OnSpawned, Shown.Spark.Awake",
            "UnityEngine.Disabling: Identities.Fuse, Identities.Lantern, Identities.Napper.OnDisabled, Identities.Timer, Shown.Health",
            "Identities.Candle_Enabling: Identities.Candle.OnSpawned",
        };

        [OneTimeSetUp]
        public void TheGameIsBuiltAndItsScheduleAskedFor()
        {
            Assert.IsTrue(PurrBuild.Now(), "the game builds: " + string.Join("\n", PurrBuild.Messages.Select(m => m.text)));
            Assert.IsTrue(PurrSchedule.Now(), "purr gives the schedule:\n" + PurrSchedule.Text);
            Assert.IsFalse(PurrSchedule.Failed);
            Assert.IsFalse(PurrSchedule.Outdated, "asked for after the build, it is that build's");
            Assert.IsTrue(PurrSchedule.FromBuild, "the build left its text, and nothing was started to have it");
        }

        // The line of a file of the project that has `text`, from 1
        static int LineOf(string file, string text)
        {
            var at = Array.FindIndex(File.ReadAllLines(Path.Combine(Project, file)), line => line.Contains(text));
            Assert.GreaterOrEqual(at, 0, $"{file} has {text}");
            return at + 1;
        }

        static IEnumerable<PurrSpan> Spans => PurrSchedule.Lines.SelectMany(line => line);

        static PurrSpan Named(string text)
        {
            var found = Spans.Where(span => span.text == text).ToArray();
            Assert.Greater(found.Length, 0, $"the schedule names {text} on its own:\n{PurrSchedule.Text}");
            Assert.IsTrue(found.All(span => span.place.Known && span.place.file == found[0].place.file && span.place.line == found[0].place.line),
                $"{text} is a link wherever it is named, to one place");
            return found[0];
        }

        // What purr itself says, asked as the package asks it
        static string Asked()
        {
            var start = new ProcessStartInfo
            {
                FileName = PurrSettings.Find(out _),
                Arguments = "schedule Assets --assets Assets --dev",
                WorkingDirectory = Project,
                UseShellExecute = false,
                CreateNoWindow = true,
                RedirectStandardOutput = true,
            };
            using (var purr = Process.Start(start))
            {
                var said = purr.StandardOutput.ReadToEnd();
                Assert.IsTrue(purr.WaitForExit(120000), "purr answers");
                Assert.AreEqual(0, purr.ExitCode);
                return said.Replace("\r\n", "\n").TrimEnd('\n');
            }
        }

        [Test]
        public void TheScheduleIsPurrsOwnTextWithTheNamesTheCSharpHas()
        {
            var text = PurrSchedule.Text;
            StringAssert.Contains("stage 1  Identities.Ball.Fly  (per entity)", text);
            StringAssert.Contains("stage 2  Identities.Mover.Move  (per entity)", text);
            StringAssert.Contains("after Identities.Ball.Fly: ", text, "why a system waits is said, of the method by its C# name");
            StringAssert.Contains("Identities.Launched: Launch", text, "a handler written in Purr has its own name");
            StringAssert.Contains("Identities.Launcher.Fire: Identities.Launcher.Fire", text, "a [Command] method is its command and its handler");
            var words = new HashSet<string>(Regex.Matches(text, @"[\w.]*\w").Cast<Match>().Select(word => word.Value));
            Assert.Greater(LoweringsNames.Length, 100);
            CollectionAssert.IsEmpty(LoweringsNames.Where(words.Contains), "nothing the C# has a name for is called what the lowering calls it");
            // A handler of `Spawned` hears it once every `EarlySpawned` of the entities made together has run
            var spawned = text.Split('\n').Select(line => line.Trim()).FirstOrDefault(line => line.StartsWith("Spawned: ", StringComparison.Ordinal));
            Assert.IsNotNull(spawned, "Spawned has handlers:\n" + text);
            StringAssert.Contains("Identities.Spinner.OnSpawned", spawned, "an OnSpawned is among what hears Spawned");
            // ...and not among what hears `EarlySpawned` (a turn's copy of it hears `UnityEngine.Enabling`, below)
            var early = text.Split('\n').Select(line => line.Trim()).FirstOrDefault(line => line.StartsWith("EarlySpawned: ", StringComparison.Ordinal));
            Assert.IsNotNull(early, "EarlySpawned has handlers:\n" + text);
            StringAssert.Contains("Identities.Spinner.OnEnabled", early, "an OnEnabled, written as OnEnable is, is among what hears EarlySpawned");
            StringAssert.DoesNotContain("Identities.Spinner.OnSpawned", early, "...and an OnSpawned is not");
            // An object turned on hears its handlers of EarlySpawned, Enabled and Spawned again where it never had them
            // (Awake, OnEnable and Start's moments), and one turned off its OnDisabled, each a copy of the method under the
            // event of the turn; a script turned on (the Candle's) hears its OnSpawned so too. Each copy is the method here, as the window says it, and the lowering's own
            // handler that stops a class's coroutines is the class (NapsTests.cs)
            foreach (var drawn in Turned) StringAssert.Contains(drawn, text, "a copy of a message is named as the method it copies");
            // ...and an object a turn starts hears it again, from the event the turn sends: a copy, the method here too
            foreach (var of in Started)
            {
                StringAssert.Contains($"Identities.{of}_Started: Identities.{of}.OnSpawned", text, "...and runs when its own event is handled");
                StringAssert.DoesNotContain($"Identities.{of}_Starts", text);
            }
            // An OnSpawned that is a coroutine is a handler that waits, and a method `Invoke` names is the handler the
            // lowering writes for it, under the event made for the method
            StringAssert.Contains("Identities.Timer_Started: Identities.Timer.OnSpawned (async)", text);
            foreach (var (method, heard) in Invoked)
            {
                StringAssert.Contains($"Identities.Timer_{heard}: Identities.Timer.{method} (async)", text, $"the handler written for {method}'s Invoke is the method");
            }
            // A place in what the C# was lowered to is said as the C# line that wrote it. The Hatchery's Instantiate is a
            // Spawn there:
            var lowered = File.ReadAllLines(Path.Combine(Project, "Library/Purr/csharp/Identities.Game.purr"));
            var shown = $"Spawn(Chick) (Hatchery.cs:{LineOf("Assets/Game/Hatchery.cs", "Instantiate(chickPrefab")})";
            StringAssert.Contains(shown, text, "a place in lowered Purr is said as the C# line that wrote it");
            // ...and so is the Market's, which is handed a prefab out of an array or out of a row of a data class:
            // the schedule has a line for each prefab that can be, and both are that one line of C#
            foreach (var prefab in new[] { "Cart", "Stall" })
            {
                var stall = $"Spawn({prefab}) (Market.cs:{LineOf("Assets/Game/Market.cs", "Instantiate(prefab")})";
                StringAssert.Contains(stall, text, "each prefab an array's element can be is a Spawn of its own, at the C# line");
            }
            // ...and the Workshop's, handed the prefab a blueprint asset names. The asset's field is a GameObject, a
            // prefab with no component said, which can be any of the game's: the schedule has a line for each, the
            // rows' Gun and Cannon among them, all said at the one line of C#
            var buying = $"(Builder.cs:{LineOf("Assets/Game/Builder.cs", "Instantiate(turretToBuild.prefab")})";
            foreach (var prefab in new[] { "Cannon", "Gun" })
                StringAssert.Contains($"Spawn({prefab}) {buying}", text, "each prefab a row's field can name is a Spawn of its own, at the C# line");
            // ...and the start that keeps Fuse.Tend on one thread is a call of the task, which the window names as
            // the C# does, the coroutine by its class and its own name
            var start = LineOf("Assets/Game/Fuse.cs", "StartCoroutine(Burn())");
            StringAssert.Contains($"which run in the order they start (Fuse.cs:{start})", text, "why a start keeps its method on one thread is said at the C# line that starts");
            StringAssert.Contains("         starts Identities.Fuse.Burn: it reaches nothing through its World until it has waited", text, "what a method starts is said under it, by the coroutine's C# name");
            StringAssert.Contains("         Identities.Fuse.Burn: reads any entity's Identities.Health; nothing before its first wait", text, "a task that takes the World is listed with its reach");
            // The Timer's OnTick starts coroutines too (the scene has a Timer), and the one whose handle it keeps is
            // where purr says the starts are: the StartCoroutine's own line, an assignment of the task's call. The
            // coroutine it starts later loops over what `FindObjectsOfType<Health>()` finds and waits inside, so it
            // takes the World, and what it reads before its first wait is the Update's own reach
            var count = LineOf("Assets/Game/Timer.cs", "counting = StartCoroutine(Count());");
            StringAssert.Contains($"starts tasks, which run in the order they start (Timer.cs:{count})", text, "the line that keeps Timer.OnTick on one thread is the StartCoroutine's own");
            StringAssert.Contains("         starts Identities.Timer.Sweep: what it reaches through its World before its first wait is this system's (reads any entity's Identities.Health)", text, "a task that loops over what is found before it waits reads it as the method that starts it");
            StringAssert.Contains("         Identities.Timer.Sweep: reads any entity's Identities.Health; before its first wait too", text);
            // The Stops scene's: the Lantern's start by a name keeps its Tick on one thread, and the Snuffer's stop of
            // the lantern's coroutine by its name, which ends its tasks, keeps its own; each said at its C# line
            var lit = LineOf("Assets/Game/Lantern.cs", "StartCoroutine(nameof(Flicker));");
            StringAssert.Contains($"starts tasks, which run in the order they start (Lantern.cs:{lit})", text, "the line that keeps Lantern.Tick on one thread is the start's own");
            var snuffed = LineOf("Assets/Game/Snuffer.cs", "lantern.StopCoroutine(\"Flicker\");");
            StringAssert.Contains($"it counts or ends an entity's tasks, which the match keeps in the order they start (Snuffer.cs:{snuffed})", text, "the line that keeps Snuffer.Tick on one thread is the stop's own");
            // The Bells scene's: the Bell's raise of `Rang` keeps its Count on one thread (the Ringer's Heard, subscribed
            // to it, changes its object through the World inside the raise), said at the raise's C# line
            var rang = LineOf("Assets/Game/Bell.cs", "Rang?.Invoke(rung);");
            StringAssert.Contains($"(Bell.cs:{rang})", text, "the line that keeps Bell.Count on one thread is the raise's own");
            // The Sirens scene's: the Siren's raise of `onSounded` keeps its Count on one thread (the Warden's Heard,
            // which the Inspector wires to it and the build compiled, changes its object through the World inside the
            // raise), said at the raise's C# line
            var sounded = LineOf("Assets/Game/Siren.cs", "onSounded.Invoke(sounded);");
            StringAssert.Contains($"(Siren.cs:{sounded})", text, "the line that keeps Siren.Count on one thread is the raise's own");
            // The Strays scene's: the Stray reads a Fading through one reference and changes one through another, so
            // its Pull keeps its entities in order, said at the read's C# line
            var pulled = LineOf("Assets/Game/Stray.cs", "read = target.hits;");
            StringAssert.Contains($"(Stray.cs:{pulled})", text, "the line that keeps Stray.Pull in order is the read's own");
            // The method Update calls that loops over what `FindObjectsByType<Health>` finds is a plain loop over a
            // query's rows in a function, which purr lists by the function and the line of the loop, and says who hands
            // it the rows: both methods as the C# has them, and the line, both times, the C# line of the loop
            var loop = LineOf("Assets/Game/Timer.cs", "foreach (var health in FindObjectsByType<Health>(");
            const string why = "in order: is in a function that no system that runs once a tick passes its query to";
            StringAssert.Contains($"Identities.Timer.Found, Timer.cs:{loop}: {why} ('Identities.Timer.OnTick' does, a system that runs for each entity) (Timer.cs:{loop})", text, "a loop the schedule lists is at the C# line of the loop, its method and the one that hands it the rows named as the C# has them");
            // The Route's finds by a name (RouteTests.cs) are loops in functions the lowering writes itself, which no
            // C# wrote: each is named by the call it is of, its line is the Purr's, as text, and the method that hands it the
            // rows is named as the C# has it
            foreach (var (helper, call) in new[] { ("UnityFindNamedFar", "GameObject.Find(\"Far\")"), ("UnityFindNamed_002fLoose", "GameObject.Find(\"/Loose\")") })
            {
                var written = Array.FindIndex(lowered, line => line.StartsWith($"Entity {helper}(", StringComparison.Ordinal)) + 1;
                Assert.Greater(written, 0, $"the lowering wrote {helper} for the Route's find by a name");
                var loops = Array.FindIndex(lowered, written, line => line.Contains("foreach (var row in rows)")) + 1;
                StringAssert.Contains($"{call}, line {loops}: {why} ('Identities.Route.Look' does, a system that runs for each entity) (line {loops})", text, "a loop in a function the lowering wrote itself is at its line of the Purr");
            }
            // The Barracks' Sergeant steps its rookie forward (BarracksTests.cs), a method of the Soldier that moves the
            // Soldier's own transform, called for it: an Edit of another entity's Transform, which keeps Shoot on one
            // thread, said at the C# line of the call. (It then hits what it marks through an interface, a call that
            // picks the entity's class and changes it through the World, which would keep it there too)
            StringAssert.Contains($"(Sergeant.cs:{LineOf("Assets/Game/Sergeant.cs", "rookie.Step(0.5f);")})", text, "the line that keeps Sergeant.Shoot on one thread is the call's own");
            // ...and a shot that hits a Barrel moves the Barrel's own transform: the body that runs for the entity's
            // class, which the lowering writes once for `IHittable.Hit` and the window says at the interface's method,
            // edits the Transform of the entity as a Barrel. The Sergeant's mark names the Barracks' Barrel, which so keeps
            // its Transform in each place the Barracks are made, and its patient the Medic, which that body never runs for
            var hit = LineOf("Assets/Game/IHittable.cs", "void Hit(int by);");
            const string barrel = "Barracks.Barrel: world.Edit<Transform> reaches what Sergeant.mark names";
            StringAssert.Contains($"{barrel} (IHittable.cs:{hit})", text, "the Edit in the body written for an interface's method is said at the method");
            StringAssert.DoesNotContain("Barracks.Medic: ", text, "the Medic isn't a Barrel, and nothing else reaches its Transform");
            // The Route's read of its goal's place (RouteTests.cs) keeps the Transform of the one object its field is set to,
            // an empty one that is an entity for that, under the plain Yard, one too for the place to be found under it
            const string reached = "Route.Yard.Goal: world.LocalToWorld reaches what Route.goal names";
            var reading = $"{reached} (Route.cs:{LineOf("Assets/Game/Route.cs", "goal.position.x")})";
            StringAssert.Contains(reading, text, "the read of the goal's place is said at the C# line");
            // The Either scene's Muzzle (EitherTests.cs): its line the Inspector decides is a Spawn of its field on the
            // spawn's path, a GameObject's, which can be a prefab of any of the game's classes, so a line for each, the
            // Slug's among them, all said at the one line of C#
            var firing = $"(Muzzle.cs:{LineOf("Assets/Game/Either/Muzzle.cs", "Instantiate(shot")})";
            StringAssert.Contains($"Spawn(Slug) {firing}", text, "the spawn of a prefab the Inspector decides is said at the C# line");
            // ...and the package's PlayerSpawner's, which could be any prefab too, makes none: no scene, prefab or code
            // here has one, so nothing holds the field it spawns from
            var joined = File.ReadAllLines(Path.Combine(Project, "Library/Purr/csharp/PurrNet.Cheetah.Components.purr"));
            Assert.IsTrue(joined.Any(line => line.Contains("Spawn(playerSpawner.playerPrefab")), "the lowering wrote the PlayerSpawner's Instantiate as a Spawn of its field");
            StringAssert.DoesNotContain("(PlayerSpawner.cs:", text, "a spawn nothing can hold the value of makes no prefab");
            // ...and what it reads of its points keeps nothing
            StringAssert.DoesNotContain("every one of the match's is kept", text);
            // The Crowd's Fill (CrowdTests.cs): its Instantiate of its Member prefab, said at the C# line
            var filling = $"Spawn(Member) (Crowd.cs:{LineOf("Assets/Game/Crowd.cs", "Instantiate(memberPrefab")})";
            StringAssert.Contains(filling, text, "the Crowd's spawn is said at the C# line");
            // ...and the Gathering's three beside it (SceneRecord.cs)
            foreach (var (guest, prefab) in new[] { ("Onlooker", "onlookerPrefab"), ("Caller", "callerPrefab"), ("Guest", "guestPrefab") })
            {
                var gathers = $"Spawn({guest}) (Gathering.cs:{LineOf("Assets/Game/Gathering/Gathering.cs", $"Instantiate({prefab}")})";
                StringAssert.Contains(gathers, text, "the Gathering's spawn is said at the C# line");
            }
            // ...and the Crowd's Drop, which finds its member by its number: a loop the build indexes, listed at the C# line
            // of the loop
            var drop = LineOf("Assets/Game/Crowd.cs", "public void Drop(") + 2;
            const string indexed = "indexed by member.member.number as one exact key";
            StringAssert.Contains($"Identities.Crowd.Drop, Crowd.cs:{drop}: {indexed}", text, "the Drop's loop is said at the C# line of the loop");
            // ...and its Weigh, whose loop the build doesn't index
            var weigh = LineOf("Assets/Game/Crowd.cs", "public void Weigh(") + 2;
            StringAssert.Contains($"Identities.Crowd.Weigh, Crowd.cs:{weigh}: not indexed: ", text, "the Weigh's loop is said at the C# line of the loop");
            // The Crate's native view RelayPlan is a view over a query's rows the lowering writes, whose parallel loop purr says
            // by the lowered Purr's line and the window by the C# method's
            var relay = LineOf("Assets/Game/Views/Crate.cs", "void RelayPlan()");
            StringAssert.Contains($"Views.Crate.RelayPlan, Crate.cs:{relay}: ", text, "RelayPlan's loop is said at the C# method's line");
            Assert.AreEqual(Asked(), text);
            Assert.AreEqual(text.Split('\n').Length, PurrSchedule.Lines.Count, "a line of the text is a line of the window");
        }

        [Test]
        public void EachNameTheGameDeclaresIsALinkToTheLineThatWritesIt()
        {
            // A [Simulate] method: its own line in its class
            var fly = Named("Identities.Ball.Fly");
            Assert.AreEqual("Assets/Game/Ball.cs", fly.place.file);
            Assert.AreEqual(LineOf("Assets/Game/Ball.cs", "void Fly("), fly.place.line);
            Assert.AreEqual(File.ReadAllLines(Path.Combine(PurrSettings.ProjectFolder, "Assets/Game/Ball.cs"))[fly.place.line - 1].IndexOf("Fly(", StringComparison.Ordinal) + 1, fly.place.column, "its column is its name's");
            // A [Command] method: its own line too, and its name's column. The lowering's facts say a command's line
            // (the window finds the name on it); where they say none its map has the [Command] above it, from
            // where the window finds the method by its name
            foreach (var (command, file, method) in new[] { ("Identities.Launcher.Fire", "Assets/Game/Launcher.cs", "Fire("), ("Identities.Health.Poison", "Assets/Game/Health.cs", "Poison("), ("Identities.Health.Cure", "Assets/Game/Health.cs", "Cure(") })
            {
                var named = Named(command);
                Assert.AreEqual(file, named.place.file);
                var written = LineOf(file, "void " + method);
                Assert.AreNotEqual(LineOf(file, "[Command]"), written, "the sample writes [Command] on a line of its own");
                Assert.AreEqual(written, named.place.line, $"{command} is linked to its method's line, not to the [Command] above it");
                Assert.AreEqual(File.ReadAllLines(Path.Combine(PurrSettings.ProjectFolder, file))[written - 1].IndexOf(method, StringComparison.Ordinal) + 1, named.place.column, $"{command}'s column is its name's");
            }
            // A component is its class
            var mover = Named("Identities.Mover");
            Assert.AreEqual("Assets/Game/Mover.cs", mover.place.file);
            Assert.AreEqual(LineOf("Assets/Game/Mover.cs", "class Mover"), mover.place.line);
            // What the game writes as Purr: the .purr file's own line
            var launch = Named("Launch");
            Assert.AreEqual("Assets/Game/Spawning.purr", launch.place.file);
            Assert.AreEqual(LineOf("Assets/Game/Spawning.purr", " Launch()"), launch.place.line);
            // What the build wrote of the scene is in a file of its own, outside Assets
            Assert.IsTrue(Spans.Any(span => span.place.file == "Library/Purr/Unity.purr"), "the scene's own handlers are linked to what the build wrote:\n" + PurrSchedule.Text);
            // The engine's own are written nowhere in the project: plain text
            Assert.IsFalse(Spans.Any(span => span.place.Known && (span.text == "Transform" || span.text == "Time")));
            StringAssert.Contains("Transform", PurrSchedule.Text);
            // ...and so is a function the lowering writes itself, a helper of Unity's (the Route's find by a name):
            // no C# wrote it, and the C# the map has before it in the Purr is another's
            StringAssert.Contains("GameObject.Find(\"Far\"), line ", PurrSchedule.Text);
            Assert.IsFalse(Spans.Any(span => span.place.Known && span.text.StartsWith("GameObject.Find(", StringComparison.Ordinal)), "a helper the lowering wrote is text:\n" + PurrSchedule.Text);
            // Every link goes to a line that is there
            foreach (var span in Spans.Where(span => span.place.Known))
            {
                var file = PurrSchedule.FullPath(span.place);
                FileAssert.Exists(file, $"{span.text} is at {span.place}");
                Assert.That(span.place.line, Is.InRange(1, File.ReadAllLines(file).Length), $"{span.text} is at {span.place}");
                Assert.IsFalse(span.place.file.Contains("Library/Purr/csharp"), $"{span.text} is linked to the C# that wrote it, not to what it was lowered to: {span.place}");
            }
        }

        // A method of a simulated class that other code calls or starts (a coroutine, a method a [Simulate] method
        // calls) is a function in Purr. The lowering's facts list the methods the simulation runs and no other, so
        // the window finds such a one by the class its Purr name begins with, where the C# at its place says the
        // method: it is named as the C# has it, and is a link to the line that writes it.
        [Test]
        public void AMethodOtherCodeStartsIsNamedAsTheCSharpHasItAtItsLine()
        {
            var burn = Named("Identities.Fuse.Burn");
            var written = LineOf("Assets/Game/Fuse.cs", "IEnumerator Burn(");
            Assert.AreEqual("Assets/Game/Fuse.cs", burn.place.file);
            Assert.AreEqual(written, burn.place.line);
            Assert.AreEqual(File.ReadAllLines(Path.Combine(Project, "Assets/Game/Fuse.cs"))[written - 1].IndexOf("Burn(", StringComparison.Ordinal) + 1, burn.place.column, "its column is its name's");
            StringAssert.DoesNotContain("Fuse_Burn", PurrSchedule.Text);
        }

        // purr says a loop it lists by the code it is in and its line: a parallel loop, an indexed one, and a plain loop
        // over a query's rows, which is what a C# loop over what FindObjectsByType finds is lowered to. Each is a place, in
        // C# where the C# wrote it, and the method that hands such a loop what it goes through is a link as everywhere else
        [Test]
        public void ALoopsLineIsAPlaceInTheFileItsCodeIsWrittenIn()
        {
            var at = LineOf("Assets/Game/Timer.cs", "foreach (var health in FindObjectsByType<Health>(");
            var line = PurrSchedule.Lines.Single(spans => string.Concat(spans.Select(span => span.text)).StartsWith("         Identities.Timer.Found, ", StringComparison.Ordinal));
            var links = line.Where(span => span.place.Known).ToArray();
            CollectionAssert.AreEqual(new[] { "Identities.Timer.Found", $"Timer.cs:{at}", "Identities.Timer.OnTick", $"Timer.cs:{at}" }, links.Select(span => span.text).ToArray());
            foreach (var link in new[] { links[1], links[3] }) Assert.AreEqual(("Assets/Game/Timer.cs", at), (link.place.file, link.place.line));
            Assert.AreEqual(("Assets/Game/Timer.cs", LineOf("Assets/Game/Timer.cs", " OnTick(")), (links[2].place.file, links[2].place.line), "the method that hands it is linked to its own line");
        }

        [Test]
        public void TheWindowAsksAgainOnceTheGameIsBuiltAgain()
        {
            var window = ScriptableObject.CreateInstance<PurrScheduleWindow>();
            try
            {
                var before = PurrSchedule.Lines;
                window.Follow();
                Assert.IsFalse(PurrSchedule.Running, "nothing was built since: nothing is asked");
                Assert.IsTrue(PurrBuild.Now());
                Assert.IsTrue(PurrSchedule.Outdated);
                // As the editor calls it between its frames, at once and then a quarter of a second apart
                var limit = Stopwatch.StartNew();
                while ((PurrSchedule.Outdated || PurrSchedule.Running) && limit.Elapsed.TotalSeconds < 120)
                {
                    window.Follow();
                    Thread.Sleep(20);
                }
                Assert.IsFalse(PurrSchedule.Running || PurrSchedule.Outdated, "purr answered");
                Assert.IsFalse(PurrSchedule.Failed, PurrSchedule.Text);
                Assert.AreNotSame(before, PurrSchedule.Lines, "the lines are the new answer's");
                StringAssert.StartsWith("as of ", PurrSchedule.State);
                StringAssert.Contains("Identities.Ball.Fly", PurrSchedule.Text);
            }
            finally
            {
                UnityEngine.Object.DestroyImmediate(window);
            }
            // For the run's report: whether this editor has the fixed-width font the window lays the text out in
            LogAssert.ignoreFailingMessages = true;
            var font = EditorGUIUtility.Load("Fonts/RobotoMono/RobotoMono-Regular.ttf") as Font;
            LogAssert.ignoreFailingMessages = false;
            Debug.Log($"[measured] the schedule window's fixed-width font, Unity {Application.unityVersion}: " + (font != null ? "found" : "not found (the editor's own font is used, and the columns are ragged)"));
        }

        [Test]
        public void AGameWithAnErrorHasNoScheduleAndTheWindowSaysWhatPurrDid()
        {
            var path = Path.Combine(Project, "Assets/Game/Broken.purr");
            try
            {
                File.WriteAllText(path, "// A file with an error on its third line\n\nsingleton Broken { nope n; }\n");
                // Its build fails, and takes away the text the last one left: the window never shows another game's
                LogAssert.Expect(LogType.Error, new Regex(@"^purr: Assets/Game/Broken\.purr:3:\d+: error: .*nope"));
                Assert.IsFalse(PurrBuild.Now(), "a game with an error doesn't build");
                Assert.IsFalse(File.Exists(Path.Combine(Project, "Library/Purr/schedule.json")), "a build that failed leaves no schedule");
                Assert.IsFalse(PurrSchedule.Now(), "a game with an error has no schedule");
                Assert.IsFalse(PurrSchedule.FromBuild, "purr itself was asked, and says what is wrong");
                Assert.IsTrue(PurrSchedule.Failed);
                StringAssert.Contains("Broken.purr:3", PurrSchedule.Text);
                StringAssert.Contains("nope", PurrSchedule.Text);
                Assert.IsTrue(PurrSchedule.Lines.All(line => line.All(span => !span.place.Known)), "what purr said is shown as it is");
            }
            finally
            {
                File.Delete(path);
                File.Delete(path + ".meta");
            }
            Assert.IsTrue(PurrBuild.Now(), "fixed, it builds again: " + string.Join("\n", PurrBuild.Messages.Select(m => m.text)));
            Assert.IsTrue(PurrSchedule.Now(), "fixed, it has one again:\n" + PurrSchedule.Text);
            Assert.IsTrue(PurrSchedule.FromBuild, "...which its build left");
        }

        // The build leaves the schedule beside its outline (purr unity: Library/Purr/schedule.json), and the
        // window reads that: nothing is started. What it says is what purr says when asked itself.
        [Test]
        public void TheScheduleIsReadFromWhatTheBuildLeftAndIsWhatPurrSays()
        {
            var written = Path.Combine(Project, "Library/Purr/schedule.json");
            Assert.IsTrue(File.Exists(written), "the build writes the schedule");
            var watch = Stopwatch.StartNew();
            Assert.IsTrue(PurrSchedule.Start());
            var took = watch.Elapsed.TotalMilliseconds;
            Assert.IsFalse(PurrSchedule.Running, "the file is read at once: no purr is started");
            Assert.IsTrue(PurrSchedule.FromBuild);
            var fromBuild = PurrSchedule.Text;
            StringAssert.Contains("Identities.Ball.Fly", fromBuild);
            // Without the file (as a build by a purr from before it wrote one leaves the folder), purr is asked
            var aside = written + ".aside";
            File.Move(written, aside);
            try
            {
                watch.Restart();
                Assert.IsTrue(PurrSchedule.Now(), PurrSchedule.Text);
                var asked = watch.Elapsed.TotalMilliseconds;
                Assert.IsFalse(PurrSchedule.FromBuild);
                Assert.AreEqual(PurrSchedule.Text, fromBuild, "the build's text is what purr schedule says of the game");
                Debug.Log($"[measured] the schedule read from the build's file: {took:0.0} ms; asked of purr: {asked:0} ms (Unity {Application.unityVersion})");
            }
            finally
            {
                File.Move(aside, written); // As the build left it, by its time too: the next build finds nothing changed
            }
            Assert.IsTrue(PurrSchedule.Now());
            Assert.IsTrue(PurrSchedule.FromBuild);
        }

        // A simulated class's shown lines are run by no tick, so purr's schedule has none of them: the window lists
        // them under it, method by method in the order written, each a link to its line with whether it is shown
        // once or kept true and what it is handed or follows (Assets/Game/Shown/Health.cs, the plan's example)
        [Test]
        public void TheWindowListsEachMethodsShownLinesWithTheirTiming()
        {
            Assert.IsTrue(PurrSchedule.Now(), PurrSchedule.Text);
            var shown = PurrSchedule.ShownLines;
            var text = shown.Select(line => string.Concat(line.Select(span => span.text))).ToArray();
            var all = string.Join("\n", text);
            var source = File.ReadAllLines(Path.Combine(Project, "Assets/Game/Shown/Health.cs"));
            int LineOf(string code) => Array.FindIndex(source, line => line.Contains(code)) + 1;
            StringAssert.StartsWith("Views and raises: ", text[0]);
            var at = Array.IndexOf(text, "  Shown.Health.TakeDamage");
            Assert.GreaterOrEqual(at, 3, all);
            // The hit's View (one, of two lines in its lambda), the raise kept true and the death effect's View; the
            // bar is a [View], plain C# Unity's runner calls each frame, which no tick passes, so it is listed nowhere
            Assert.AreEqual($"    Health.cs:{LineOf("View(() =>")}  shown once", text[at + 1], all);
            Assert.AreEqual($"    Health.cs:{LineOf("OnHealthChanged?.Invoke(")}  kept true, follows health, maxHealth", text[at + 2], all);
            Assert.AreEqual($"    Health.cs:{LineOf("Instantiate(deathEffect")}  shown once, takes transform.position", text[at + 3], all);
            Assert.IsFalse(text[at + 4].StartsWith("    "), all);
            // Each is a link to the line that writes it
            var link = shown[at + 1][1];
            Assert.AreEqual("Assets/Game/Shown/Health.cs", link.place.file);
            Assert.AreEqual(LineOf("View(() =>"), link.place.line);
            Assert.IsTrue(File.Exists(PurrSchedule.FullPath(link.place)));
            // The other classes' are there too, each under its method
            StringAssert.Contains("\n  Shown.Gauge.Fill\n", all);
            StringAssert.Contains("\n  Shown.Flood.Pour\n", all);
            StringAssert.Contains("  shown once, takes count", all);
            // A line in a [Simulate] method that reads two fields the simulation writes is handed both
            StringAssert.Contains("\n  Shown.Flood.Pulse\n", all);
            StringAssert.Contains("  shown once, takes pulses, made", all);
            // A coroutine's lines are under the coroutine, the one before its wait and the one after it, each
            // handed the coroutine's own local, the fields it reads and the tick's time
            var burn = Array.IndexOf(text, "  Shown.Health.Burn");
            Assert.GreaterOrEqual(burn, 0, all);
            Assert.AreEqual($"    Health.cs:{LineOf("Dial.Fuse(fuse, 0, health")}  shown once, takes fuse, health, Match.time", text[burn + 1], all);
            Assert.AreEqual($"    Health.cs:{LineOf("Dial.Fuse(fuse, burnt, health")}  shown once, takes fuse, burnt, health, Match.time", text[burn + 2], all);
            // The window draws the schedule, an empty line and these; the schedule's own text stays purr's alone
            Assert.AreEqual(PurrSchedule.Lines.Count + 1 + shown.Count, PurrSchedule.All.Count);
            Assert.AreEqual(0, PurrSchedule.All[PurrSchedule.Lines.Count].Length);
            StringAssert.DoesNotContain("Views and raises: ", PurrSchedule.Text);
            StringAssert.EndsWith(text[text.Length - 1], PurrSchedule.AllText);
        }
    }
}
