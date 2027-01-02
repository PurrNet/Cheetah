// The post-processor's core, tested outside Unity: the fixture's two assemblies (Weaver.Game with its simulated
// classes, Weaver.Other with plain scripts that read them) are woven as Unity's post-processor weaves a game's, the
// IL that was written is read back (Written.cs), and the woven assemblies are loaded and run against a stand-in for
// the running game (Ran.cs, Host.cs). What each check would catch is said where it is made.

using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using Mono.Cecil;
using PurrNet.Cheetah.CodeGen;

namespace WeaverTests
{
    static class Program
    {
        public static string Here, Facts;
        // What purr's build would write of the fixture's game as local-uses.json (Tests/local-uses.json): a `.purr`
        // file reads Body.counted and writes Body.who, the game's own lowered C# is named for what it does and for
        // a read of Body.drawn it no longer has, and it writes a field of another assembly's class
        public static string Uses;
        static int checks, failed;

        public static void Check(bool held, string what)
        {
            checks++;
            if (held) return;
            failed++;
            Console.WriteLine("FAILED: " + what);
        }

        public static void Same<T>(T got, T wanted, string what)
        {
            Check(EqualityComparer<T>.Default.Equals(got, wanted), $"{what}: got `{got}`, wanted `{wanted}`");
        }

        // The names in `got` against the ones `wanted` lists, in any order
        public static void Set(IEnumerable<string> got, string wanted, string what)
        {
            var have = string.Join(" ", got.OrderBy(n => n, StringComparer.Ordinal));
            var want = string.Join(" ", wanted.Split(' ', StringSplitOptions.RemoveEmptyEntries).OrderBy(n => n, StringComparer.Ordinal));
            Check(have == want, $"{what}: got `{have}`, wanted `{want}`");
        }

        // A part of the tests: what it throws is one failure, and the parts after it still run
        public static void Part(string name, Action part)
        {
            try
            {
                part();
            }
            catch (Exception e)
            {
                while (e is System.Reflection.TargetInvocationException && e.InnerException != null) e = e.InnerException;
                Check(false, $"{name} threw {e}");
            }
        }

        // Weaves the assembly `name` of the folder `from` (beside the tests, or a folder there) with `facts`, and
        // writes it into the folder `into` where it was changed. The assemblies it references are found in `into`
        // first: Unity hands a post-processor the ones it has compiled and post-processed so far.
        public static bool Weave(string name, IdentityFacts facts, string into, List<WeaveMessage> said, string from = null, IdentityFacts others = null, bool release = false, bool player = false, string project = null)
        {
            using var resolver = new DefaultAssemblyResolver();
            if (into != null) resolver.AddSearchDirectory(Path.Combine(Here, into));
            resolver.AddSearchDirectory(Here);
            var source = Path.Combine(from == null ? Here : Path.Combine(Here, from), name + ".dll");
            using var assembly = AssemblyDefinition.ReadAssembly(source, new ReaderParameters { AssemblyResolver = resolver, ReadSymbols = true, InMemory = true, ReadingMode = ReadingMode.Immediate });
            var changed = IdentityWeaver.Weave(assembly.MainModule, facts, said, others, release, player, project);
            if (changed && into != null) assembly.Write(Path.Combine(Here, into, name + ".dll"), new WriterParameters { WriteSymbols = true });
            return changed;
        }

        // Weaves the game's assembly as it was compiled, with `facts` and after `change` (what a test does to the
        // compiled classes to make another compile's of them): nothing is written
        public static void WeaveChanged(IdentityFacts facts, List<WeaveMessage> said, Action<ModuleDefinition> change)
        {
            using var resolver = new DefaultAssemblyResolver();
            resolver.AddSearchDirectory(Here);
            using var assembly = AssemblyDefinition.ReadAssembly(Path.Combine(Here, "Weaver.Game.dll"), new ReaderParameters { AssemblyResolver = resolver, ReadSymbols = true, InMemory = true, ReadingMode = ReadingMode.Immediate });
            change?.Invoke(assembly.MainModule);
            IdentityWeaver.Weave(assembly.MainModule, facts, said);
        }

        public static string Told(List<WeaveMessage> said) =>
            string.Join("", said.Select(m => $"\n    {(m.Error ? "error" : "warning")} {Path.GetFileName(m.File ?? "")}({m.Line},{m.Column}): {m.Text}"));

        static int Main()
        {
            Here = AppContext.BaseDirectory;
            Facts = Path.Combine(Here, "facts");
            Uses = Path.Combine(Here, "fixtures", "local-uses.json");
            foreach (var folder in new[] { "woven", "bare", "used", "uses", "kin", "views", "objects", "dev-editor", "dev-release" })
            {
                var path = Path.Combine(Here, folder);
                if (Directory.Exists(path)) Directory.Delete(path, true);
                Directory.CreateDirectory(path);
            }
            // The facts with purr's file beside their folder, as Library/Purr/csharp is to Library/Purr/local-uses.json
            Directory.CreateDirectory(Path.Combine(Here, "uses", "csharp"));
            foreach (var file in Directory.GetFiles(Facts)) File.Copy(file, Path.Combine(Here, "uses", "csharp", Path.GetFileName(file)));
            File.Copy(Uses, Path.Combine(Here, "uses", IdentityFacts.UsesFile));

            Part("the facts", Reading.Run);

            var saidOfGame = new List<WeaveMessage>();
            var saidOfOther = new List<WeaveMessage>();
            var saidBare = new List<WeaveMessage>();
            Part("weaving", () =>
            {
                Check(Weave("Weaver.Game", IdentityFacts.Read(Facts, "Weaver.Game"), "woven", saidOfGame), "the fixture's game is woven");
                // An assembly of plain scripts has no facts of its own, and is woven with what the others' say, as
                // Unity's post-processor hands it
                Check(Weave("Weaver.Other", IdentityFacts.Read(Facts, "Weaver.Other"), "woven", saidOfOther, null, IdentityFacts.Others(Facts, "Weaver.Other")), "the fixture's other assembly is woven");
                Check(Weave("Weaver.Game", null, "bare", saidBare), "the fixture's game is woven with no facts");
                Check(Weave("Weaver.Other", null, "bare", saidBare), "...and its other assembly with none of any assembly's");
            });
            Part("what was written", () => Written.Run(saidOfGame, saidOfOther, saidBare));
            // ...and with what purr's build says the rest of the game's code does with the [Local] fields, as
            // Unity's post-processor is handed it by IdentityFacts.Read
            Part("weaving with what the game's .purr files use", () =>
            {
                var saidUsed = new List<WeaveMessage>();
                var beside = Path.Combine(Here, "uses", "csharp");
                Check(Weave("Weaver.Game", IdentityFacts.Read(beside, "Weaver.Game"), "used", saidUsed), "the fixture's game is woven by them");
                Check(Weave("Weaver.Other", null, "used", saidUsed, null, IdentityFacts.Others(beside, "Weaver.Other")), "...and its other assembly");
                Written.Used();
            });
            Part("weaving again", Written.Again);
            Part("the two halves of a class's shown lines", Written.Halves);
            Part("what was woven, run", Ran.Run);
            Part("Unity's messages under their own names", Hidden.Run);
            Part("classes under classes", Kin.Run);
            Part("methods only the match calls", Reached.Run);
            Part("objects of the game's own classes", Objects.Run);
            Part("plain C#'s PurrRigidbody of a simulated object", Bodies.Run);
            Part("a simulated class's statics", Statics.Run); // After the others: it says more classes to the runtime
            Part("a simulated class's [View] and [On, Local] methods", Viewed.Run);
            Part("[Worker] methods and the views that wait for them", Worked.Run);
            Part("what is [Dev]", Developed.Run);
            Part("standalone PurrLay project key and migration place encoding", ProjectKeyAndPlace.Run);
            Part("dedicated server build helpers", ServerBuild.Run);
            Part("plain-C# event subscriptions", Subscriptions.Run);

            Console.WriteLine(failed == 0 ? $"the post-processor: {checks} checks passed" : $"the post-processor: {failed} of {checks} checks FAILED");
            return failed == 0 ? 0 : 1;
        }
    }

    // The lowering's facts, read
    static class Reading
    {
        public static void Run()
        {
            var facts = IdentityFacts.Read(Program.Facts, "Weaver.Game");
            Program.Check(facts != null, "the game's facts are read");
            if (facts == null) return;
            Program.Set(facts.ByClass.Keys, "Fixture.Body Fixture.Launcher Fixture.Tag Fixture.Puck Fixture.Quiet Fixture.Sourced Fixture.Lamp Fixture.Bell Fixture.Tower Fixture.Seat Fixture.Sign Fixture.Kit", "the classes of the assembly's own file");
            // A component's name is the facts' to say: nothing derives it from the class's
            Program.Same(facts.ByClass["Fixture.Quiet"].Name, "Fixture.Calm.Quiet", "a class's component");
            var body = facts.ByClass["Fixture.Body"];
            Program.Same(body.Fields.Count, 36, "Body's fields");
            Program.Same(body.Fields[13].Name + " " + body.Fields[13].Key + " " + body.Fields[13].Kind, "Score <Score>k__BackingField state", "a property's field");
            Program.Same(body.Fields[16].Name + " " + body.Fields[16].Kind, "partner state", "a reference to another entity by its class is the match's");
            Program.Same(body.Fields[25].Kind + " " + body.Fields[35].Kind, "local unity", "what is this machine's and what is Unity's");
            // A field read as a tag, which the match keeps as a number: the lowering says so
            Program.Same(body.Fields[24].Name + " " + body.Fields[24].Tag + " " + body.Fields[23].Tag, "aims True False", "a field the match keeps as a tag's number");
            // What the simulation's own code does with a [Local] field: which of plain C#'s writes are sent, and
            // which fields a frame stores
            Program.Same(facts.Lowered("Fixture.Body", "seen") + " " + facts.Lowered("Fixture.Body", "who") + " " + facts.Lowered("Fixture.Body", "counted") + " " + facts.Lowered("Fixture.Body", "drawn"),
                "both read none write", "how the simulation's code uses each [Local] field");
            Program.Check(facts.Lowered("Fixture.Body", "mass") == null && facts.Lowered("Fixture.Body", "nothing") == null && facts.Lowered("Fixture.Nothing", "seen") == null, "...which is said of [Local] fields alone");
            Program.Same(facts.Lowered("Fixture.Elsewhere.Gone", "lit"), "read", "...and of another assembly's class");
            // An assembly with no file of its own is still told what the others' say
            var others = IdentityFacts.Others(Program.Facts, "Weaver.Other");
            Program.Check(others.ByClass.Count == 0 && others.Lowered("Fixture.Body", "seen") == "both" && others.Lowered("Fixture.Elsewhere.Gone", "lit") == "read", "what the other assemblies' files say, for an assembly with none");
            Program.Check(IdentityFacts.Others(System.IO.Path.Combine(Program.Facts, "no-such-folder"), "Weaver.Other").Lowered("Fixture.Body", "seen") == null, "...and nothing where there is no folder");
            var launcher = facts.ByClass["Fixture.Launcher"];
            Program.Set(launcher.Requires, "Fixture.Body Fixture.Board Transform Fixture.Elsewhere.Gone Box3D.Body", "what a class needs");
            Program.Same(string.Join(" ", launcher.Commands.Select(c => c.Method + "=" + c.Purr + "/" + c.Payload)),
                "Fire=Fixture.Launcher_Fire/1 Paint=Fixture.Shots.Paint/7 Push=Fixture.Launcher_Push/1 Queue=Fixture.Launcher_Queue/1 QueueUnsupported=Fixture.Launcher_QueueUnsupported/1 OrderBatch=Fixture.Launcher_OrderBatch/3 Take=Fixture.Launcher_Take/2", "a class's commands");
            // Another assembly's file gives its classes' names alone: what RequireComponent of one is written from
            Program.Same(facts.ClassOfComponent.TryGetValue("Fixture.Elsewhere.Gone", out var gone) ? gone : null, "Fixture.Elsewhere.Gone", "another assembly's class, by its component");
            Program.Check(!facts.ByClass.ContainsKey("Fixture.Elsewhere.Gone"), "another assembly's class is none of this one's");
            Program.Check(IdentityFacts.Read(Program.Facts, "Weaver.Other") == null, "an assembly with no file has no facts");

            // A class's shown lines: each line shown once with the number the game's event carries and how many
            // values it is handed, each line kept true with the fields it follows, and the generated method of each
            Program.Same(body.Shown.Count, 0, "a class with no shown line has none");
            Program.Same(string.Join(" | ", facts.ByClass["Fixture.Lamp"].Shown.Select(l => (l.Once ? "once " + l.Id + " " + l.Values : "kept " + string.Join(",", l.Follows)) + " " + l.Method + ":" + l.Line + " " + l.Plays)),
                "once 1928826991 1 OnRaised:31 Purr__Once0 | kept level OnRaised:32 Purr__Kept0", "Lamp's shown lines");
            Program.Same(string.Join(" | ", facts.ByClass["Fixture.Bell"].Shown.Select(l => (l.Once ? "once " : "kept ") + l.Id + " " + l.Values + " " + l.Plays)),
                "once 300452059 0 Purr__Once0 | once 627183049 2 Purr__Once1", "Bell's shown lines");
            // A timing this package doesn't know is no line it can hold the class to: the file is refused, not half read
            foreach (var unknown in new[] { "\"timing\": \"verified\"", "\"method\": \"M\"" })
            {
                var refused = false;
                try
                {
                    IdentityFacts.Parse("{\"identities\":[{\"name\":\"A\",\"class\":\"A\",\"shown\":[{" + unknown + ",\"plays\":\"Purr__Once0\"}]}]}");
                }
                catch (FormatException)
                {
                    refused = true;
                }
                Program.Check(refused, $"a shown line said with `{unknown}` alone is refused");
            }

            // What the rest of the game's code does with a [Local] field, which purr's build says (local-uses.json),
            // is added to what the lowering said of the class's own C#
            var used = IdentityFacts.Read(Program.Facts, "Weaver.Game");
            used.Use(File.ReadAllText(Program.Uses));
            Program.Same(used.Lowered("Fixture.Body", "counted") + " " + used.Lowered("Fixture.Body", "who") + " " + used.Lowered("Fixture.Body", "seen"), "read both both",
                "a field a .purr file reads or writes is used so by the simulation, whatever the class's own C# does");
            Program.Same(used.Lowered("Fixture.Body", "drawn"), "write", "the class's own lowered file is not counted: the lowering says what that code does now");
            Program.Same(used.Lowered("Fixture.Elsewhere.Gone", "lit"), "both", "another assembly's lowered C# is counted for a class that is not its own, and that class's own is not");
            Program.Check(used.Lowered("Fixture.Body", "mass") == null && used.Lowered("Fixture.Nowhere", "seen") == null, "nothing is said of a field that is not [Local], nor of a component no class is");
            Program.Same(facts.Lowered("Fixture.Body", "counted") + " " + facts.Lowered("Fixture.Body", "who"), "none read", "...and facts read with no such file are as the lowering said");
            // What a weave by them went by: the field, its class's assembly, what the lowering said, what it was taken as
            var record = used.Record();
            Program.Check(record.Count > 0 && record.All(line => line.Split('\t').Length == 5), "a weave's record has five parts a line");
            Program.Set(record.Where(line => line.Contains("\tcounted\t") || line.Contains("\tdrawn\t") || line.Contains("\tlit\t") || line.Contains("\twho\t")),
                "Fixture.Body\tcounted\tWeaver.Game\tnone\tread Fixture.Body\tdrawn\tWeaver.Game\twrite\twrite Fixture.Body\twho\tWeaver.Game\tread\tboth Fixture.Elsewhere.Gone\tlit\tWeaver.Missing\tread\tboth",
                "...of each [Local] field the lowering said something of");
            Program.Check(!record.Any(line => line.Contains("\tmass\t")), "...and of no other");
            Program.Same(string.Join("\n", record), string.Join("\n", record.OrderBy(line => line, StringComparer.Ordinal)), "...in order, so the same weave writes the same record");
            // A later file is the whole of what is said: what it no longer says is no longer added
            used.Use("{\"localFields\": [{\"of\": \"Fixture.Body\", \"field\": \"who\", \"reads\": [], \"writes\": [\"Assets/Other.purr\"]}]}");
            Program.Same(used.Lowered("Fixture.Body", "counted") + " " + used.Lowered("Fixture.Body", "who"), "none both", "a file read after another replaces it");
            used.Use("{}");
            Program.Same(used.Lowered("Fixture.Body", "who"), "read", "a file that names no field adds nothing");
            // A file that is no such JSON changes nothing, and says so
            foreach (var broken in new[] { "", "[1]", "{\"localFields\": [{\"of\": \"Fixture.Body\", \"field\": \"counted\", \"reads\": [\"a.purr\"]" })
            {
                var refused = false;
                try
                {
                    used.Use(broken);
                }
                catch (FormatException)
                {
                    refused = true;
                }
                Program.Check(refused && used.Lowered("Fixture.Body", "counted") == "none", $"`{broken}` is refused as no local-uses.json, and changes nothing");
            }
            // The file is found beside the folder the lowering writes in, by an assembly with facts and by one with none
            var beside = Path.Combine(Program.Here, "uses", "csharp");
            Program.Same(IdentityFacts.Read(beside, "Weaver.Game").Lowered("Fixture.Body", "counted"), "read", "the file beside the lowering's folder is read with the facts");
            Program.Same(IdentityFacts.Others(beside, "Weaver.Other").Lowered("Fixture.Body", "counted"), "read", "...and for an assembly with no facts of its own");
            Program.Check(IdentityFacts.RecordPath(beside, "Weaver.Game").Replace('\\', '/').EndsWith("/uses/woven/Weaver.Game.uses", StringComparison.Ordinal), "where a weave's record goes: " + IdentityFacts.RecordPath(beside, "Weaver.Game"));
            // Facts kept elsewhere (KeptLowerings): this assembly's own and another's are read there, and not where they are
            // of another compile. An assembly kept with none has none
            var (stale, elsewhere) = (Path.Combine(Program.Here, "stale"), Path.Combine(Program.Here, "kept"));
            foreach (var folder in new[] { stale, elsewhere }) Directory.CreateDirectory(folder);
            const string File_ = "Weaver.Game.identities.json";
            File.Copy(Path.Combine(Program.Facts, File_), Path.Combine(elsewhere, File_), true);
            File.WriteAllText(Path.Combine(stale, File_), "{\"identities\": [], \"version\": 1}");
            var kept = new Dictionary<string, string> { ["Weaver.Game"] = elsewhere };
            Program.Check(IdentityFacts.Read(stale, "Weaver.Game").Lowered("Fixture.Body", "seen") == null, "another compile's facts say nothing of the class");
            Program.Check(IdentityFacts.Read(stale, "Weaver.Game", kept).Lowered("Fixture.Body", "seen") != null, "facts kept elsewhere are read for their own assembly");
            Program.Check(IdentityFacts.Others(stale, "Weaver.Other", kept).Lowered("Fixture.Body", "seen") != null, "...and for one that refers to it");
            Program.Check(IdentityFacts.Others(Program.Facts, "Weaver.Other", new Dictionary<string, string> { ["Weaver.Game"] = Path.Combine(elsewhere, "none") }).Lowered("Fixture.Body", "seen") == null,
                "an assembly kept with no facts has none, whatever another compile left");
            // A new project whose assemblies are all Unity's cache's: no compile has made the lowering's folder yet
            var none = Path.Combine(Program.Here, "no-folder");
            string Read(Func<IdentityFacts> from)
            {
                try { return from()?.Lowered("Fixture.Body", "seen") != null ? "read" : "none"; }
                catch (IOException e) { return e.GetType().Name; }
            }
            Program.Same(Read(() => IdentityFacts.Read(none, "Weaver.Game", kept)), "read", "kept facts are read where the lowering's folder isn't there yet");
            Program.Same(Read(() => IdentityFacts.Others(none, "Weaver.Other", kept)), "read", "...and for one that refers to it");
            Program.Same(Read(() => IdentityFacts.Read(none, "Weaver.Game")), "none", "...and with none kept there are none");
            // What the build's file costs each assembly's weave: the facts read with none beside them and with
            // it, turn about, and a file of a thousand fields (of classes that are none of these) taken in
            var bare = new List<double>();
            var given = new List<double>();
            for (var round = 0; round < 40; round++)
            {
                var clock = System.Diagnostics.Stopwatch.StartNew();
                IdentityFacts.Read(Program.Facts, "Weaver.Game");
                bare.Add(clock.Elapsed.TotalMilliseconds);
                clock.Restart();
                IdentityFacts.Read(beside, "Weaver.Game");
                given.Add(clock.Elapsed.TotalMilliseconds);
            }
            var thousand = "{\"localFields\": [\n" + string.Join(",\n", Enumerable.Range(0, 1000).Select(i =>
                $"  {{\"of\": \"Game.Part{i % 50}\", \"field\": \"f{i}\", \"reads\": [\"C:/Projects/Game/Assets/Game/Views{i % 7}.purr\"], \"writes\": []}}")) + "\n]}";
            var large = new List<double>();
            for (var round = 0; round < 15; round++)
            {
                var clock = System.Diagnostics.Stopwatch.StartNew();
                used.Use(thousand);
                large.Add(clock.Elapsed.TotalMilliseconds);
            }
            Program.Same(used.Lowered("Fixture.Body", "who"), "read", "a file of other classes' fields adds nothing to these");
            string spread(List<double> times) => $"{times.Min():0.000} to {times.Max():0.000} ms, middle {times.OrderBy(t => t).ElementAt(times.Count / 2):0.000}";
            Console.WriteLine($"[measured] an assembly's facts read for its weave, 40 times each: with no local-uses.json {spread(bare)}; with the fixture's beside them ({new FileInfo(Program.Uses).Length} bytes) {spread(given)}");
            Console.WriteLine($"[measured] a local-uses.json of 1,000 fields ({thousand.Length / 1024} KiB) taken in, 15 times: {spread(large)}");
            // One half written (a build writing it as Unity compiles) leaves the fields as the lowering said
            var half = Path.Combine(Program.Here, "uses", "half", "csharp");
            Directory.CreateDirectory(half);
            foreach (var file in Directory.GetFiles(Program.Facts)) File.Copy(file, Path.Combine(half, Path.GetFileName(file)));
            File.WriteAllText(Path.Combine(Program.Here, "uses", "half", IdentityFacts.UsesFile), "{\"localFields\": [{\"of\": \"Fixture.Body\", \"field\": \"counted\", \"reads\": [\"a.purr\"]");
            Program.Same(IdentityFacts.Read(half, "Weaver.Game").Lowered("Fixture.Body", "counted"), "none", "a file half written leaves the fields as the lowering said");

            // JSON as it may be written: escapes, numbers, what the reader has no use for
            var parsed = IdentityFacts.Parse("{\"identities\":[{\"name\":\"A\\u0042\\n\\\"q\\\"\",\"class\":\"N.C+D\",\"fields\":[{\"name\":\"f\",\"key\":\"f\",\"kind\":\"state\",\"shape\":-1.5e2}],"
                                             + "\"requires\":[\"X\",7,null,true],\"commands\":[{\"purr\":\"p\",\"method\":\"m\",\"payload\":[]}],\"more\":{\"deep\":[[],{}]}}],\"version\":1}");
            Program.Same(parsed.ByClass["N.C+D"].Name, "AB\n\"q\"", "a name with escapes");
            Program.Set(parsed.ByClass["N.C+D"].Requires, "X", "what is no name is no requirement");
            Program.Same(parsed.ByClass["N.C+D"].Commands[0].Payload, 0, "a command that sends nothing");
            // A file half written (Unity compiles assemblies at once) is refused whole, never half read
            foreach (var broken in new[] { "", "[1, 2]", "{ \"identities\": [", "{ \"identities\": [{ \"name\": \"A\" \"class\": \"B\" }] }", "{ \"identities\": nope }", "{ \"identities\": [{ \"name\": \"A" })
            {
                var refused = false;
                try
                {
                    IdentityFacts.Parse(broken);
                }
                catch (FormatException)
                {
                    refused = true;
                }
                Program.Check(refused, $"`{broken}` is refused as no facts");
            }
        }
    }
}
