// purr-cs: lowers a game's C# to Purr.
//   purr-cs <file.cs or folder>... [-o <out.purr>] [--expect <expected.purr>] [--purr <file.purr or folder> --purrc <purrc>]
//           [--assembly <name>] [--project <Unity project's folder>]
// The C# compiles as Unity compiles it (C# 9) against Purr's API (and stand-ins for UnityEngine and Unity.Mathematics).
// C#'s own errors come first; then the lowering's. With --expect, the Purr written is compared with a file and the
// difference shown. With --purr, what Purr files declare (a package's folder, a .purr file) is C# the game's C# sees,
// as Unity's dev.purrnet.cheetah.generated has it (`purrc --csharp-data`), and purrc compiles them with the lowered file.
// A .tprefab given to --purr is the prefabs a prefab's field can name, as Unity's bake writes them: it declares
// nothing for the C# and is compiled with the lowered file. --packages <folder> is purrc's: where the packages that come
// with purr are, for those the lowered file names and --purr doesn't.
// With -o, what Unity's side needs of the simulated identities is written beside the Purr, as
// `<out>.identities.json`; --expect-identities compares it with a file. With --twin <folder> (and --purrc), the same
// game written in static methods is lowered too, and the two must give the same schedule (`purrc --schedule`), the
// names of the identities' methods aside: an identity is only a spelling. With --expect-threads <file> (and --purrc),
// what purrc says of each system's threads is compared with a file: `across threads`, or the one-thread line with its
// reason, a system a line. With --assembly and --project, the C# is one assembly of a Unity project's, lowered as
// Unity's compile of it lowers it (PurrAnalyzer): the facts name the assembly, and each class's file by its path from
// the project's folder (`Assets/Scripts/Enemy.cs`). With --messages json, what it says is one JSON object a line, as
// purr's own `--messages json` (Said.cs).
//   purr-cs --tests <folder> [--purrc <purrc> [--analyzer <the package's analyzer DLL>]] [--shard <i>/<n>] [--update]
//       [--apply-forms]                               every test folder in it (below), and the analyzer as an IDE
//                                                     runs it, handed the last build's schedule (AnalyzerTest.cs);
//                                                     with --shard, the i-th of n parts of them (below); with
//                                                     --apply-forms, each folder's marked Unity messages written in
//                                                     their forms and its expected files written (FormsSweep.cs)
//   purr-cs --math-stand-in <UnityEngine.CoreModule.dll> <UnityEngine.Math.cs> <Lowerer.Unity.Colors.cs>
//                                                     writes the stand-in for Unity's math types and its named colors
//                                                     from a Unity's own assembly, read as a file (MathStandIn.cs)
//   purr-cs --math-members [<UnityEngine.CoreModule.dll>]   the members the coverage goes through, a line each
//   purr-cs --math-coverage <folder> [--purrc <purrc>] [--update]   Unity's math, member by member (MathCoverage.cs)
//   purr-cs --physics-stand-in [--check] <UnityEngine.Physics.cs> <UnityEngine.PhysicsModule.dll>...
//                                                     writes (or, with --check, compares) the stand-in for Unity's
//                                                     physics types from Unitys' own assemblies (PhysicsStandIn.cs)
//   purr-cs --physics-members                         the members the physics coverage goes through, a line each
//   purr-cs --physics-coverage <folder> [--purrc <purrc>] [--update]   Unity's physics, member by member (PhysicsCoverage.cs)
//   purr-cs --physics2d-stand-in [--check] <UnityEngine.Physics2D.cs> <UnityEngine.Physics2DModule.dll>...
//                                                     the same of Unity's 2D physics (PhysicsStandIn.cs)
//   purr-cs --physics2d-members                       the members the 2D physics coverage goes through, a line each
//   purr-cs --physics2d-coverage <folder> [--purrc <purrc>] [--update]   Unity's 2D physics, member by member (Physics2DCoverage.cs)
//   purr-cs --reference-coverage <folder> [--host godot] [--purrc <purrc>] [--update]
//                                                     every component's members, set through a reference (ReferenceCoverage.cs)
//   purr-cs --effects-coverage <folder> [--host godot] [--purrc <purrc>] [--update]
//                                                     a call that does something wherever an engine's member takes a value (EffectsCoverage.cs)
//   purr-cs --collections-coverage <folder> [--purrc <purrc>] [--update]   .NET's collections, member by member (CollectionsCoverage.cs)
//   purr-cs --note-examples <folder> [--update]       a page's examples as the folder's files (NoteExamples.cs)
//   purr-cs --port <folder> [--purrc <purrc>] [--update] [<case>...]
//                                                     the porter's cases, each a folder of scripts (PortTest.cs)
//   purr-cs --lowering-times <file.rsp> ...            where a big assembly's lowering spends its time (LoweringTimes.cs)
//   purr-cs --unity-names <folder> <Unity editor's Data folder>... [--check]
//                                                     writes the list of UnityEngine's public types the API's names
//                                                     are held to (UnityNames.cs)

using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using System.Text;
using System.Text.Json;
using Microsoft.CodeAnalysis;
using Microsoft.CodeAnalysis.CSharp;
using PurrNet.Cheetah.CSharp;

static partial class Program
{
    static int Main(string[] args)
    {
        if (InJson(args) is int ended)
            return ended;
        // purr-cs --tests <folder> [--purrc <purrc>]: each folder in it is a test. One with a `<name>.purr.expected`
        // lowers to exactly that (and compiles with purrc, when given), with the hints its `// expect: <ID>` comments
        // name and no other; any other expects the errors its `// expect: <ID>` comments name. A
        // `<name>.identities.expected` is what it writes for Unity's side, a `twin.txt` names the folder of the
        // same game in static methods, whose schedule its own must be, and a `threads.expected` is what purrc says
        // of each system's threads. One with a `purrc.expected` lowers, and purrc refuses what it lowers to with the
        // errors that file names, each at the C# line it is for. One with an `examples.md` holds a page's examples, a
        // class a file, which are compared with the page (NoteExamples.cs). `unity-math-coverage` goes through
        // every member of Unity's math types (MathCoverage.cs), `fixes` through the quick fixes (FixesTest.cs),
        // `port` through the porter's cases (PortTest.cs), and `unity-names` holds the API's names to UnityEngine's
        // (UnityNames.cs).
        // A folder's files are read in the order of their paths from it, whatever order they are found in.
        if (args.Length >= 2 && args[0] == "--fixes")
        {
            int at = Array.IndexOf(args, "--purrc");
            return FixesTest.Run(args[1], References(), UntestedBy(at > 0 && at + 1 < args.Length ? args[at + 1] : null), update: args.Contains("--update"));
        }
        if (args.Length >= 2 && args[0] == "--port")
        {
            string portPurrc = null;
            var cases = new List<string>();
            for (int i = 2; i < args.Length; i++)
            {
                if (args[i] == "--purrc" && i + 1 < args.Length)
                    portPurrc = args[++i];
                else if (args[i] != "--update")
                    cases.Add(args[i]);
            }
            return PortTests(args[1], portPurrc, args.Contains("--update"), cases, Console.Out);
        }
        if (args.Length == 4 && args[0] == "--math-stand-in")
            return MathStandIn(args[1], args[2], args[3]);
        if (args.Length >= 1 && args[0] == "--math-members")
            return MathMembers(args.Length >= 2 ? args[1] : null);
        if (args.Length >= 2 && args[0] == "--math-coverage")
            return MathCoverage(args[1], args.Length >= 4 && args[2] == "--purrc" ? args[3] : null, args.Contains("--update"));
        if (args.Length >= 3 && args[0] == "--physics-stand-in")
        {
            bool check = args[1] == "--check";
            return PhysicsStandIn(args[check ? 2 : 1], args.Skip(check ? 3 : 2).ToList(), check);
        }
        if (args.Length >= 1 && args[0] == "--physics-members")
            return PhysicsMembers();
        if (args.Length >= 2 && args[0] == "--physics-coverage")
            return PhysicsCoverage(args[1], args.Length >= 4 && args[2] == "--purrc" ? args[3] : null, args.Contains("--update"));
        if (args.Length >= 3 && args[0] == "--physics2d-stand-in")
        {
            bool check = args[1] == "--check";
            return Physics2DStandIn(args[check ? 2 : 1], args.Skip(check ? 3 : 2).ToList(), check);
        }
        if (args.Length >= 1 && args[0] == "--physics2d-members")
            return Physics2DMembers();
        if (args.Length >= 2 && args[0] == "--physics2d-coverage")
            return Physics2DCoverage(args[1], args.Length >= 4 && args[2] == "--purrc" ? args[3] : null, args.Contains("--update"));
        if (args.Length >= 2 && args[0] == "--reference-coverage")
        {
            int purrcAt = Array.IndexOf(args, "--purrc"), hostAt = Array.IndexOf(args, "--host");
            godotHost = hostAt > 0 && hostAt + 1 < args.Length && args[hostAt + 1] == "godot";
            return ReferenceCoverage(args[1], purrcAt > 0 && purrcAt + 1 < args.Length ? args[purrcAt + 1] : null, args.Contains("--update"));
        }
        if (args.Length >= 2 && args[0] == "--effects-coverage")
        {
            int purrcAt = Array.IndexOf(args, "--purrc"), hostAt = Array.IndexOf(args, "--host");
            godotHost = hostAt > 0 && hostAt + 1 < args.Length && args[hostAt + 1] == "godot";
            plainParents = args.Contains("--on-plain") ? new HashSet<string>(StringComparer.Ordinal) { "Uses" } : null;
            return EffectsCoverage(args[1], purrcAt > 0 && purrcAt + 1 < args.Length ? args[purrcAt + 1] : null, args.Contains("--update"));
        }
        if (args.Length >= 2 && args[0] == "--collections-coverage")
            return CollectionsCoverage(args[1], args.Length >= 4 && args[2] == "--purrc" ? args[3] : null, args.Contains("--update"));
        if (args.Length >= 2 && args[0] == "--note-examples")
            return NoteExamples(args[1], args.Contains("--update"));
        if (args.Length >= 3 && args[0] == "--unity-names")
            return UnityNames.Write(args[1], args.Skip(2).Where(a => a != "--check"), args.Contains("--check"));
        if (args.Length == 3 && args[0] == "--unity-code")
            return UnityCode(args[1], args[2]);
        if (args.Length >= 2 && args[0] == "--lowering-times")
            return LoweringTimes(args.Skip(1).ToArray());
        if (args.Length == 1 && args[0] == "--godot-bridge")
        {
            var bridge = GodotBridgeTest.Problems();
            foreach (var problem in bridge) Console.Error.WriteLine("  " + problem);
            Console.WriteLine((bridge.Count == 0 ? "ok     " : "FAILED ") + "godot-bridge");
            return bridge.Count == 0 ? 0 : 1;
        }
        if (args.Length >= 1 && args[0] == "--godot-builtins")
            return GodotBuiltins(args.Length >= 3 && args[1] == "--purrc" ? args[2] : null) ? 0 : 1;
        if (args.Length == 2 && args[0] == "--api")
            return ApiTest.Print(args[1]);
        if (args.Length >= 2 && args[0] == "--godot-tests")
            return GodotTests(args);
        if (args.Length >= 2 && args[0] == "--tests")
        {
            string compiler = args.Length >= 4 && args[2] == "--purrc" ? args[3] : null;
            string analyzer = args.Length >= 6 && args[4] == "--analyzer" ? args[5] : null;
            // --shard <i>/<n>: the i-th of n parts, run at once as tests apart (purr_csharp_<i>,
            // compiler/tests/CMakeLists.txt). A part has every n-th folder by its place in the sorted list, from the
            // i-th, so a folder added lands in one with nothing to say where; the checks before the folders are the
            // first part's.
            int shard = 1, shards = 1, shardAt = Array.IndexOf(args, "--shard");
            if (shardAt >= 0)
            {
                var parts = shardAt + 1 < args.Length ? args[shardAt + 1].Split('/') : new string[0];
                if (parts.Length != 2 || !int.TryParse(parts[0], out shard) || !int.TryParse(parts[1], out shards) || shards < 1 || shard < 1 || shard > shards)
                {
                    Console.Error.WriteLine("purr-cs: --shard takes <i>/<n>, the i-th of n parts (1/8 to 8/8)");
                    return 2;
                }
            }
            // (With --update on a copy of the folder: what each is where lists and objects are shared)
            if (args.Contains("--say-copies"))
                Lowerer.SharesObjects = true;
            bool first = shard == 1;
            testing = true;
            int failed = 0, run = 0;
            // A chain of methods longer than .NET's stack, and many learned late (SettlingTest.cs)
            if (first)
            {
                var settled = SettlingProblems(References());
                run++;
                Console.WriteLine((settled.Count == 0 ? "ok     " : "FAILED ") + "settling");
                foreach (var problem in settled)
                    Console.Error.WriteLine("  " + problem);
                if (settled.Count > 0)
                    failed++;
            }
            // Unity's Transform, member by member: each is mapped to Purr's or refused with its reason
            if (first)
            {
                var coverage = Lowerer.TransformCoverage(CSharpCompilation.Create("Coverage", new SyntaxTree[0], References()));
                run++;
                Console.WriteLine((coverage.Count == 0 ? "ok     " : "FAILED ") + "transform-coverage");
                foreach (var problem in coverage)
                    Console.Error.WriteLine("  " + problem);
                if (coverage.Count > 0)
                    failed++;
            }
            // PurrAnimator's members and the infos it gives, member by member: each is lowered or refused with its
            // reason (Lowerer.Unity.Animator.cs)
            if (first)
            {
                var coverage = Lowerer.AnimatorCoverage(CSharpCompilation.Create("Coverage", new SyntaxTree[0], References()));
                run++;
                Console.WriteLine((coverage.Count == 0 ? "ok     " : "FAILED ") + "animator-coverage");
                foreach (var problem in coverage)
                    Console.Error.WriteLine("  " + problem);
                if (coverage.Count > 0)
                    failed++;
            }
            // The order a project's files are read in: by path, the same on every machine (OrderTest.cs)
            if (first)
            {
                var order = OrderTest.Problems(References());
                run++;
                Console.WriteLine((order.Count == 0 ? "ok     " : "FAILED ") + "file-order");
                foreach (var problem in order)
                    Console.Error.WriteLine("  " + problem);
                if (order.Count > 0)
                    failed++;
            }
            // The angles a camera's rotation is sent as (AnglesTest.cs)
            if (first)
            {
                var angles = AnglesTest.Problems();
                run++;
                Console.WriteLine((angles.Count == 0 ? "ok     " : "FAILED ") + "camera-angles");
                foreach (var problem in angles)
                    Console.Error.WriteLine("  " + problem);
                if (angles.Count > 0)
                    failed++;
            }
            // What plain C# finds at each member of Unity's API: an answer, or where the line belongs (PlainMembers.cs)
            if (first)
            {
                var plain = ApiTest.Plain(godot: false);
                run++;
                Console.WriteLine((plain.Count == 0 ? "ok     " : "FAILED ") + "plain-members");
                foreach (var problem in plain)
                    Console.Error.WriteLine("  " + problem);
                if (plain.Count > 0)
                    failed++;
            }
            // Which assemblies hold game code: `[assembly: Settings]` alone does (GameCodeTest.cs)
            if (first)
            {
                var code = GameCodeProblems();
                run++;
                Console.WriteLine((code.Count == 0 ? "ok     " : "FAILED ") + "game-code");
                foreach (var problem in code)
                    Console.Error.WriteLine("  " + problem);
                if (code.Count > 0)
                    failed++;
            }
            // Typing `IOn` lists the events (EventFacesTest.cs)
            if (first)
            {
                var faces = EventFacesProblems();
                run++;
                Console.WriteLine((faces.Count == 0 ? "ok     " : "FAILED ") + "event-faces");
                foreach (var problem in faces)
                    Console.Error.WriteLine("  " + problem);
                if (faces.Count > 0)
                    failed++;
            }
            if (first)
            {
                run++;
                if (!BehaviorTreeViews(References())) failed++;
            }
            // Work off Unity's thread, run by the package's own PurrTask (WorkersTest.cs)
            if (first)
            {
                var workers = WorkersProblems();
                run++;
                Console.WriteLine((workers.Count == 0 ? "ok     " : "FAILED ") + "workers");
                foreach (var problem in workers)
                    Console.Error.WriteLine("  " + problem);
                if (workers.Count > 0)
                    failed++;
            }
            // Packets between players' machines (PacketsTest.cs)
            if (first)
            {
                var packets = PacketsTest.Problems();
                run++;
                Console.WriteLine((packets.Count == 0 ? "ok     " : "FAILED ") + "packets");
                foreach (var problem in packets)
                    Console.Error.WriteLine("  " + problem);
                if (packets.Count > 0)
                    failed++;
            }
            // The analyzer the package ships, handed the last build's schedule as an IDE's project hands it
            // (AnalyzerTest.cs)
            if (first && analyzer != null)
            {
                var handed = AnalyzerHints(analyzer, Path.Combine(args[1], "identity-places-asked"), compiler);
                handed.AddRange(AnalyzerStarts(analyzer, Path.Combine(args[1], "identity-coroutine-reach"), compiler));
                handed.AddRange(AnalyzerUnused(analyzer, Path.Combine(args[1], "identity-places-asked")));
                handed.AddRange(AnalyzerCSharpErrors(analyzer, Path.Combine(args[1], "identity-places-asked")));
                handed.AddRange(AnalyzerReferencedProject(analyzer, Path.Combine(args[1], "identity-places-asked")));
                handed.AddRange(AnalyzerLanguageVersion(analyzer, Path.Combine(args[1], "identity-places-asked")));
                handed.AddRange(AnalyzerFiles(analyzer, Path.Combine(args[1], "identity-actions")));
                handed.AddRange(Keeping(kept => AnalyzerBegun(analyzer, Path.Combine(args[1], "read-as-plain"))));
                handed.AddRange(Keeping(kept => AnalyzerKept(analyzer, Path.Combine(args[1], "read-as-plain"), kept)));
                handed.AddRange(AnalyzerCrossAssemblyInherit(analyzer));
                handed.AddRange(AnalyzerUnityTime(analyzer));
                handed.AddRange(AnalyzerDevElsewhere(analyzer));
                run++;
                Console.WriteLine((handed.Count == 0 ? "ok     " : "FAILED ") + "analyzer-hints");
                foreach (var problem in handed)
                    Console.Error.WriteLine("  " + problem);
                if (handed.Count > 0)
                    failed++;
            }
            // `examples` holds a test per docs example; `pending` holds C# waiting on gaps, which isn't run.
            var dirs = Directory.GetDirectories(args[1]).OrderBy(d => d, StringComparer.Ordinal)
                .Where(d => Path.GetFileName(d) != "pending")
                .SelectMany(d => Path.GetFileName(d) == "examples" ? Directory.GetDirectories(d).OrderBy(e => e, StringComparer.Ordinal).ToArray() : new[] { d })
                .Where((d, at) => at % shards == shard - 1);
            foreach (var dir in dirs)
            {
                // examples/ and pending/ hold tests of their own, run apart (pending/'s are known gaps).
                if (Path.GetFileName(dir) == "examples" || Path.GetFileName(dir) == "pending")
                    continue;
                // Unity's math, member by member: each lowers or is refused with its reason (MathCoverage.cs)
                if (Path.GetFileName(dir) == "unity-math-coverage")
                {
                    run++;
                    int math = MathCoverage(dir, compiler, false);
                    Console.WriteLine((math == 0 ? "ok     " : "FAILED ") + "unity-math-coverage");
                    if (math != 0)
                        failed++;
                    continue;
                }
                // No public type of PurrNet.Cheetah has a name UnityEngine has (UnityNames.cs)
                if (Path.GetFileName(dir) == "unity-names")
                {
                    run++;
                    var names = UnityNames.Problems(dir, References());
                    Console.WriteLine((names.Count == 0 ? "ok     " : "FAILED ") + "unity-names");
                    foreach (var problem in names)
                        Console.Error.WriteLine("  " + problem);
                    if (names.Count > 0)
                        failed++;
                    continue;
                }
                // Unity's physics, member by member, the same way (PhysicsCoverage.cs)
                if (Path.GetFileName(dir) == "unity-physics-coverage")
                {
                    run++;
                    int physics = PhysicsCoverage(dir, compiler, false);
                    Console.WriteLine((physics == 0 ? "ok     " : "FAILED ") + "unity-physics-coverage");
                    if (physics != 0)
                        failed++;
                    continue;
                }
                // Unity's 2D physics, member by member, the same way (Physics2DCoverage.cs)
                if (Path.GetFileName(dir) == "unity-physics2d-coverage")
                {
                    run++;
                    int physics2d = Physics2DCoverage(dir, compiler, false);
                    Console.WriteLine((physics2d == 0 ? "ok     " : "FAILED ") + "unity-physics2d-coverage");
                    if (physics2d != 0)
                        failed++;
                    continue;
                }
                // Every component's members, set through a reference (ReferenceCoverage.cs)
                if (Path.GetFileName(dir) == "reference-coverage")
                {
                    run++;
                    int referred = ReferenceCoverage(dir, compiler, false);
                    Console.WriteLine((referred == 0 ? "ok     " : "FAILED ") + "reference-coverage");
                    if (referred != 0)
                        failed++;
                    continue;
                }
                // A call that does something wherever a member of Unity's takes a value (EffectsCoverage.cs)
                if (Path.GetFileName(dir) == "effects-coverage")
                {
                    run++;
                    int effects = EffectsCoverage(dir, compiler, false);
                    Console.WriteLine((effects == 0 ? "ok     " : "FAILED ") + "effects-coverage");
                    if (effects != 0)
                        failed++;
                    continue;
                }
                // .NET's collections, member by member, the same way (CollectionsCoverage.cs)
                if (Path.GetFileName(dir) == "collections-coverage")
                {
                    run++;
                    int collections = CollectionsCoverage(dir, compiler, false);
                    Console.WriteLine((collections == 0 ? "ok     " : "FAILED ") + "collections-coverage");
                    if (collections != 0)
                        failed++;
                    continue;
                }
                if (Path.GetFileName(dir) == "port")
                {
                    run++;
                    var said = Console.Out;
                    Console.SetOut(TextWriter.Null);
                    int ported = PortTests(dir, compiler, false, new List<string>(), TextWriter.Null);
                    Console.SetOut(said);
                    Console.WriteLine((ported == 0 ? "ok     " : "FAILED ") + "port");
                    if (ported != 0)
                        failed++;
                    continue;
                }
                if (Path.GetFileName(dir) == "fixes")
                {
                    run++;
                    var said = Console.Out;
                    Console.SetOut(TextWriter.Null);
                    int fixes = FixesTest.Run(dir, References(), UntestedBy(compiler));
                    Console.SetOut(said);
                    Console.WriteLine((fixes == 0 ? "ok     " : "FAILED ") + "fixes");
                    if (fixes != 0)
                        failed++;
                    continue;
                }
                var expected = Directory.GetFiles(dir, "*.purr.expected").FirstOrDefault();
                // The test's files are read in the order of their paths from its folder (Lowerer.Order), as a
                // project's are: a twin whose identities each have a file keeps its twin's order by its folders
                var testArgs = new List<string> { dir };
                // uses.txt: another assembly of the game's, `<Assembly>=<folder>` a line, the folder from this one
                // (one whose name ends in `~`, which Unity doesn't read and neither does this, is beside the test's
                // own files)
                var usesFile = Path.Combine(dir, "uses.txt");
                if (File.Exists(usesFile))
                    foreach (var line in File.ReadAllLines(usesFile).Select(l => l.Trim()).Where(l => l.Length > 0))
                        testArgs.AddRange(new[] { "--reference", line.Substring(0, line.IndexOf('=') + 1) + Path.Combine(dir, line.Substring(line.IndexOf('=') + 1)) });
                if (args.Contains("--apply-forms"))
                    testArgs.AddRange(new[] { "--apply-forms", "--update" });
                // project.txt: lowered as an assembly of a Unity project is, whose build declares what every assembly
                // shares and bakes the scenes: the test's purr.txt names a file of what it would
                if (File.Exists(Path.Combine(dir, "project.txt")))
                    testArgs.AddRange(new[] { "--project", dir });
                if (expected != null)
                {
                    testArgs.AddRange(new[] { "--expect", expected });
                    if (args.Contains("--update"))
                        testArgs.Add("--update");
                    if (compiler != null)
                        testArgs.AddRange(new[] { "--purrc", compiler });
                    // root.txt: where the test's assets are, as a path from its folder
                    var rootFile = Path.Combine(dir, "root.txt");
                    if (File.Exists(rootFile))
                        testArgs.AddRange(new[] { "--root", Path.Combine(dir, File.ReadAllText(rootFile).Trim()) });
                    var forUnity = Directory.GetFiles(dir, "*.identities.expected").FirstOrDefault();
                    if (forUnity != null)
                        testArgs.AddRange(new[] { "--expect-identities", forUnity });
                    // <name>.shown.expected: the parts the generator writes for the test's shown lines;
                    // <name>.harness.expected: what those parts do, run as Unity's runner will run them (ShownHarness.cs)
                    var shownFile = Directory.GetFiles(dir, "*.shown.expected").FirstOrDefault();
                    if (shownFile != null)
                        testArgs.AddRange(new[] { "--expect-shown", shownFile });
                    // <name>.screen.expected: the sampler the generator writes for what the code asks of the camera and the screen
                    var screenFile = Directory.GetFiles(dir, "*.screen.expected").FirstOrDefault();
                    if (screenFile != null)
                        testArgs.AddRange(new[] { "--expect-screen", screenFile });
                    var harnessFile = Directory.GetFiles(dir, "*.harness.expected").FirstOrDefault();
                    if (harnessFile != null)
                        testArgs.AddRange(new[] { "--expect-harness", harnessFile });
                    // <name>.csharp.expected: what the test's classes do when C# itself runs them (PlainRun.cs)
                    var csharpFile = Directory.GetFiles(dir, "*.csharp.expected").FirstOrDefault();
                    if (csharpFile != null)
                        testArgs.AddRange(new[] { "--expect-csharp", csharpFile });
                    // <name>.without-shown.expected: the Purr of the same C# with every shown line deleted, which
                    // the suites build beside <name>.purr.expected and run tick for tick against it
                    var withoutFile = Directory.GetFiles(dir, "*.without-shown.expected").FirstOrDefault();
                    if (withoutFile != null)
                        testArgs.AddRange(new[] { "--expect-without-shown", withoutFile });
                    // twin.txt: the same game in static methods, as a path from its folder
                    var twinFile = Path.Combine(dir, "twin.txt");
                    if (File.Exists(twinFile))
                    {
                        if (compiler == null)
                        {
                            Console.WriteLine("FAILED " + Path.GetFileName(dir) + " (its twin.txt needs --purrc)");
                            failed++;
                            run++;
                            continue;
                        }
                        testArgs.AddRange(new[] { "--twin", Path.Combine(dir, File.ReadAllText(twinFile).Trim()) });
                    }
                    // spelling.txt: the same game with its simulated classes' code spelled the other way (an event
                    // heard under a name of its own, an interface), as a path from its folder
                    var spellingFile = Path.Combine(dir, "spelling.txt");
                    if (File.Exists(spellingFile))
                    {
                        if (compiler == null)
                        {
                            Console.WriteLine("FAILED " + Path.GetFileName(dir) + " (its spelling.txt needs --purrc)");
                            failed++;
                            run++;
                            continue;
                        }
                        testArgs.AddRange(new[] { "--spelling", Path.Combine(dir, File.ReadAllText(spellingFile).Trim()) });
                    }
                    // threads.expected: which systems purrc runs on threads, and why not the others
                    var threadsFile = Path.Combine(dir, "threads.expected");
                    if (File.Exists(threadsFile))
                    {
                        if (compiler == null)
                        {
                            Console.WriteLine("FAILED " + Path.GetFileName(dir) + " (its threads.expected needs --purrc)");
                            failed++;
                            run++;
                            continue;
                        }
                        testArgs.AddRange(new[] { "--expect-threads", threadsFile });
                    }
                    // hints.expected: what is written of the hints that a method is kept on one thread, for what
                    // has the schedule (`<assembly>.purr.hints`)
                    var hintsFile = Path.Combine(dir, "hints.expected");
                    if (File.Exists(hintsFile))
                        testArgs.AddRange(new[] { "--expect-hints", hintsFile });
                }
                // purrc.expected: the C# lowers, and purrc refuses what it lowers to with these errors
                var refusedFile = Path.Combine(dir, "purrc.expected");
                if (File.Exists(refusedFile))
                {
                    if (compiler == null || expected != null)
                    {
                        Console.WriteLine("FAILED " + Path.GetFileName(dir) + (compiler == null ? " (its purrc.expected needs --purrc)" : " (purrc.expected is for a test with no Purr expected)"));
                        failed++;
                        run++;
                        continue;
                    }
                    testArgs.AddRange(new[] { "--purrc", compiler, "--expect-purrc", refusedFile });
                }
                // purr.txt: the Purr files its C# uses (a package's folder a line), as paths from its folder
                var purrFile = Path.Combine(dir, "purr.txt");
                if (File.Exists(purrFile))
                {
                    if (compiler == null)
                    {
                        Console.WriteLine("FAILED " + Path.GetFileName(dir) + " (its purr.txt needs --purrc)");
                        failed++;
                        run++;
                        continue;
                    }
                    foreach (var line in File.ReadAllLines(purrFile).Select(l => l.Trim()).Where(l => l.Length > 0))
                        testArgs.AddRange(new[] { "--purr", Path.Combine(dir, line) });
                    if (expected == null)
                        testArgs.AddRange(new[] { "--purrc", compiler });
                    // ...and with a says.expected and no Purr expected, a folder of refusals that needs a package's
                    // types (`PurrNet.Cheetah.Game.Box3D`) to compile: its `// expect:` lines are held
                    if (expected == null && !File.Exists(refusedFile) && File.Exists(Path.Combine(dir, "says.expected")))
                        testArgs.Add("--expect-errors");
                }
                else if (expected == null && !File.Exists(refusedFile))
                {
                    testArgs.Add("--expect-errors");
                }
                var saved = Console.Out;
                Console.SetOut(TextWriter.Null);
                int code = Main(testArgs.ToArray());
                Console.SetOut(saved);
                // examples.md: the folder's files are its examples, and their comments what is pinned (NoteExamples.cs)
                if (File.Exists(Path.Combine(dir, "examples.md")) && NoteExamples(dir, false) != 0)
                    code = 1;
                // read-again.expected: the files the read passes write again before they are lowered (BegunTest.cs)
                if (File.Exists(Path.Combine(dir, "read-again.expected")) && !ReadAgain(dir))
                    code = 1;
                run++;
                Console.WriteLine((code == 0 ? "ok     " : "FAILED ") + Path.GetFileName(dir));
                if (code != 0)
                    failed++;
            }
            Console.WriteLine($"{run - failed} of {run} passed" + (shards > 1 ? $" (part {shard} of {shards})" : "") + $", {begunCompared} games also as Unity's compile lowers them");
            return failed == 0 ? 0 : 1;
        }

        var sources = new List<string>();
        var purrSources = new List<string>();
        string packages = null, output = null, expect = null, purrc = null, assetRoot = null, expectIdentities = null, twin = null, spelling = null, expectThreads = null, expectPurrc = null;
        string expectHints = null;
        string expectShown = null, expectHarness = null, shownOut = null, expectWithout = null, expectCSharp = null, expectScreen = null, expectManifest = null;
        string godotManifestOut = null, lineMapOut = null;
        string assembly = "Game", project = null, home = null;
        bool expectErrors = false, update = false, applyForms = false;
        godotHost = false;
        godotSharpPath = null;
        plainParents = null;
        godotApiPath = null;
        godotAngles = null;
        referenced = new List<(string Assembly, string Folder)>();
        for (int i = 0; i < args.Length; i++)
        {
            if (args[i] == "--host" && i + 1 < args.Length)
            {
                string h = args[++i];
                if (string.Equals(h, "godot", StringComparison.OrdinalIgnoreCase))
                    godotHost = true;
                else if (string.Equals(h, "unity", StringComparison.OrdinalIgnoreCase))
                    godotHost = false;
                else
                {
                    Say($"unknown --host `{h}` (expected `unity` or `godot`)");
                    return 2;
                }
                continue;
            }
            if (args[i] == "--godot-manifest" && i + 1 < args.Length)
            {
                godotManifestOut = args[++i];
                continue;
            }
            // The classes of a Godot game that have nodes under plain ones, as its last bake found them (Lowerer.Godot.Plain): "*,Gun,Arena.Door"
            if (args[i] == "--plain-parents" && i + 1 < args.Length)
            {
                plainParents = new HashSet<string>(args[++i].Split(','), StringComparer.Ordinal);
                continue;
            }
            if (args[i] == "--godot-angles" && i + 1 < args.Length)
            {
                // Whose angles the match keeps, as the manifest's `"angles"` had the addon find them (Lowerer.Godot.Angles.cs)
                godotAngles = args[++i].Split(',', StringSplitOptions.RemoveEmptyEntries);
                continue;
            }
            if (args[i] == "--godot-sharp" && i + 1 < args.Length)
            {
                godotSharpPath = args[++i];
                continue;
            }
            if (args[i] == "--godot-api" && i + 1 < args.Length)
            {
                godotApiPath = args[++i];
                continue;
            }
            if (args[i] == "--line-map" && i + 1 < args.Length)
            {
                lineMapOut = args[++i];
                continue;
            }
            if (args[i] == "--expect-purrc" && i + 1 < args.Length)
            {
                expectPurrc = args[++i];
                continue;
            }
            // For measuring (Lowerer.Sharing.cs): the copies the C# makes are written, and what is refused is written too
            if (args[i] == "--say-copies")
            {
                Lowerer.SharesObjects = true;
                continue;
            }
            if (args[i] == "-o" && i + 1 < args.Length)
                output = args[++i];
            else if (args[i] == "--expect" && i + 1 < args.Length)
                expect = args[++i];
            else if (args[i] == "--expect-errors")
                expectErrors = true;
            else if (args[i] == "--expect-identities" && i + 1 < args.Length)
                expectIdentities = args[++i];
            else if (args[i] == "--twin" && i + 1 < args.Length)
                twin = args[++i];
            else if (args[i] == "--spelling" && i + 1 < args.Length)
                spelling = args[++i];
            else if (args[i] == "--expect-screen" && i + 1 < args.Length)
                expectScreen = args[++i];
            else if (args[i] == "--expect-manifest" && i + 1 < args.Length)
                expectManifest = args[++i];
            else if (args[i] == "--expect-shown" && i + 1 < args.Length)
                expectShown = args[++i];
            else if (args[i] == "--expect-harness" && i + 1 < args.Length)
                expectHarness = args[++i];
            else if (args[i] == "--expect-csharp" && i + 1 < args.Length)
                expectCSharp = args[++i];
            else if (args[i] == "--shown" && i + 1 < args.Length)
                shownOut = args[++i];
            else if (args[i] == "--expect-without-shown" && i + 1 < args.Length)
                expectWithout = args[++i];
            else if (args[i] == "--expect-threads" && i + 1 < args.Length)
                expectThreads = args[++i];
            else if (args[i] == "--expect-hints" && i + 1 < args.Length)
                expectHints = args[++i];
            else if (args[i] == "--update")
                update = true;
            else if (args[i] == "--apply-forms")
                applyForms = true;
            else if (args[i] == "--purrc" && i + 1 < args.Length)
                purrc = args[++i];
            else if (args[i] == "--root" && i + 1 < args.Length)
                assetRoot = args[++i];
            else if (args[i] == "--purr" && i + 1 < args.Length)
                purrSources.Add(args[++i]);
            else if (args[i] == "--packages" && i + 1 < args.Length)
                packages = args[++i];
            else if (args[i] == "--reference" && i + 1 < args.Length)
            {
                string named = args[++i];
                int cut = named.IndexOf('=');
                if (cut <= 0 || !Directory.Exists(named.Substring(cut + 1)))
                {
                    Say($"--reference `{named}` isn't `<Assembly>=<folder of its C#>`");
                    return 2;
                }
                referenced.Add((named.Substring(0, cut), named.Substring(cut + 1)));
            }
            else if (args[i] == "--assembly" && i + 1 < args.Length)
                assembly = args[++i];
            else if (args[i] == "--project" && i + 1 < args.Length)
                project = Path.GetFullPath(args[++i]).Replace('\\', '/').TrimEnd('/') + "/";
            else if (Directory.Exists(args[i]))
            {
                // The folder the files' paths are from: the first one named, or the first file's
                home = home ?? Path.GetFullPath(args[i]);
                sources.AddRange(Directory.GetFiles(args[i], "*.cs", SearchOption.AllDirectories)
                    .Where(f => !godotHost || !IsGodotIgnoredSource(args[i], f))
                    .Where(f => !InHiddenFolder(args[i], f))
                    .OrderBy(f => f, StringComparer.Ordinal));
            }
            else if (File.Exists(args[i]))
            {
                home = home ?? Path.GetDirectoryName(Path.GetFullPath(args[i]));
                sources.Add(args[i]);
            }
            else
            {
                Say($"no file or folder `{args[i]}`");
                return 2;
            }
        }
        if (sources.Count == 0)
        {
            Console.Error.WriteLine("usage: purr-cs <file.cs or folder>... [-o <out.purr>] [--shown <folder>] [--expect <expected.purr> [--update]] [--purrc <purrc>] [--expect-errors]");
            return 2;
        }

        // The files are read in the order of their paths from the project's folder, whatever order they were named in
        inProject = project != null;
        var result = Lower(sources, purrSources, purrc, assembly, project ?? home, out var trees, out var purrArgs);
        if (result == null)
            return 1;
        // --apply-forms: each marked Unity message said PCS0584 of written in its form, in its file, and the game
        // lowered again, until none is said (FormsSweep.cs)
        for (int round = 0; applyForms && FormsSweep.Apply(result.Diagnostics) > 0; round++)
        {
            if (round == 32)
            {
                Console.Error.WriteLine("purr-cs: --apply-forms: the forms are still said after 32 rounds");
                return 1;
            }
            result = Lower(sources, purrSources, purrc, assembly, project ?? home, out trees, out purrArgs);
            if (result == null)
                return 1;
        }
        var game = lowered;
        if (packages != null)
            (purrArgs ??= new List<string>()).AddRange(new[] { "--packages", Path.GetFullPath(packages) });
        if (expectErrors)
            return CheckErrors(trees, result.Diagnostics, home);
        foreach (var diagnostic in result.Diagnostics.Where(d => !d.IsHint))
            Say(diagnostic);
        if (result.Failed && !(Lowerer.SharesObjects && output != null))
            return 1;
        // A hint says what the code costs and lowers it as it is: a test names the ones it expects. One that says a
        // method is kept on one thread is held to purrc's schedule where there is one (HeldToSchedule)
        var hints = HeldToSchedule(trees, result, expectPurrc == null ? purrc : null, assetRoot, purrArgs, expect != null, out bool contradicted);
        if (expect == null && expectPurrc == null)
            foreach (var hint in hints)
                Say(hint);
        else if (CheckErrors(trees, result.Diagnostics.Where(d => !d.IsHint).Concat(hints).ToList(), home) != 0 || contradicted)
            return 1;

        // Every line is in the match, or says why it's not (Lowerer.Lost.cs): what purrc makes PUR0001 of
        if ((expect != null || expectPurrc != null) && Lowerer.LostLines(result).ToList() is var lost && lost.Count > 0)
        {
            foreach (var at in lost)
                Console.Error.WriteLine($"purr-cs: {Path.GetFileName(at?.GetLineSpan().Path)}({at?.GetLineSpan().StartLinePosition.Line + 1}): this line gave no Purr, no error and no reason: {at?.SourceTree?.GetText().Lines[at.GetLineSpan().StartLinePosition.Line].ToString().Trim()}");
            return 1;
        }
        // ...and with no line map, purrc couldn't say where in the C# it is
        if (expect == null && expectPurrc == null && lineMapOut == null && Lowerer.LostLines(result).ToList() is var unsaid && unsaid.Count > 0)
        {
            foreach (var at in unsaid)
            {
                var place = at.GetLineSpan();
                Say($"{place.Path}({place.StartLinePosition.Line + 1},{place.StartLinePosition.Character + 1}): error PUR0001: Unexpected line. Write it another way, and please report it.");
            }
            return 1;
        }

        // The map leaves out nothing the C# declared: purrc would say such a one is of the C# above it
        if (expect != null && LineMap.Unplaced(result).ToList() is var unplaced && unplaced.Count > 0)
        {
            Console.Error.WriteLine($"purr-cs: no C# is recorded for what the Purr declares at {string.Join("; ", unplaced)}: write it by Line, after a From, or by WriteOver (Lowerer.cs)");
            return 1;
        }

        // What Unity's side needs of each identity, with the C# files' paths as from the folder first named (or the
        // first file's); or, for a Unity project's assembly, from the project's folder, a file outside it by its whole
        // path (PurrAnalyzer's)
        string shownPath(string path)
        {
            string full = Path.GetFullPath(path).Replace('\\', '/');
            if (project == null)
                return Path.GetRelativePath(home, full).Replace('\\', '/');
            return full.StartsWith(project, StringComparison.OrdinalIgnoreCase) ? full.Substring(project.Length) : full;
        }
        string identities = result.Identities(shownPath);
        if (output != null)
        {
            Directory.CreateDirectory(Path.GetDirectoryName(Path.GetFullPath(output)));
            File.WriteAllText(output, result.Purr);
            if (result.Failed)
                return 1;
            // An assembly with no identity has no facts, as Unity's compile leaves none
            if (identities != null)
                File.WriteAllText(Path.ChangeExtension(output, ".identities.json"), identities);
        }
        else if (expect == null && expectPurrc == null)
            Console.Out.Write(result.Purr);

        string manifest = null;
        if (godotManifestOut != null || expectManifest != null)
        {
            string phys = result.GodotUsesPhysics ? (result.GodotIs2D ? "2d" : "3d") : "none";
            manifest = "{\n  \"host\": \"godot-csharp\",\n  \"physics\": \"" + phys + "\",\n  " + (result.GodotPrefabs(shownPath) ?? "\"prefabFields\": [],\n  \"loaded\": [],\n  \"loadedAs\": []")
                + (identities != null ? ",\n  \"identities\": " + identities : "")
                + (result.GodotPlaces ?? "")
                + (result.GodotScreen != null ? ",\n  \"screen\": " + result.GodotScreen : "")
                + (result.GodotActions != null ? ",\n  \"actions\": " + result.GodotActions : "") + "\n}\n";
        }
        if (godotManifestOut != null)
        {
            Directory.CreateDirectory(Path.GetDirectoryName(Path.GetFullPath(godotManifestOut)));
            File.WriteAllText(godotManifestOut, manifest);
        }
        if (lineMapOut != null)
        {
            Directory.CreateDirectory(Path.GetDirectoryName(Path.GetFullPath(lineMapOut)));
            File.WriteAllText(lineMapOut, LineMap.Of(result, HostId, path => path.Replace('\\', '/')));
            File.WriteAllText(Path.ChangeExtension(lineMapOut, ".hints"), result.ThreadHints()); // ...and the hints purrc holds to its schedule
        }

        // --expect-purrc: what lowers and purrc refuses (a loop that `.Parallel()` demands on threads and can't be),
        // each error at the C# line it is for
        if (expectPurrc != null)
        {
            if (purrc == null)
            {
                Console.Error.WriteLine("purr-cs: --expect-purrc needs --purrc, whose errors it names");
                return 1;
            }
            var errors = new List<string>();
            if (Compile(purrc, result, assetRoot, purrArgs, errors))
            {
                Console.Error.WriteLine($"purr-cs: purrc took the Purr written, and {expectPurrc} says what it refuses");
                return 1;
            }
            string refused = string.Join("\n", errors) + "\n";
            if (update)
                File.WriteAllText(expectPurrc, refused);
            else if (!SameText(File.ReadAllText(expectPurrc), refused, "what purrc refuses", expectPurrc))
                return 1;
            return 0;
        }
        if (purrc != null && !Compile(purrc, result, assetRoot, purrArgs))
            return 1;
        if (twin != null && !SameSchedule(purrc, result, assetRoot, purrArgs, twin))
            return 1;
        if (spelling != null && !SameSchedule(purrc, result, assetRoot, purrArgs, spelling, spelled: true))
            return 1;
        if (expectThreads != null)
        {
            if (purrc == null)
            {
                Console.Error.WriteLine("purr-cs: --expect-threads needs --purrc, which says each system's threads");
                return 1;
            }
            var schedule = ScheduleFile(purrc, result, assetRoot, purrArgs);
            if (schedule == null)
                return 1;
            string threads = Threads(schedule);
            if (update)
                File.WriteAllText(expectThreads, threads);
            else if (!SameText(File.ReadAllText(expectThreads), threads, "what purrc says of each system's threads", expectThreads))
                return 1;
        }
        // What the analyzer writes of the thread hints (`<assembly>.purr.hints`), a C# file by its path from the
        // folder first named, as in the identities' file
        string threadHints = result.ThreadHints(path => Path.GetRelativePath(home, Path.GetFullPath(path)).Replace('\\', '/'));
        if (output != null)
            File.WriteAllText(output + ".hints", threadHints);
        if (expectHints != null && update)
            File.WriteAllText(expectHints, threadHints);
        else if (expectHints != null && !SameText(File.ReadAllText(expectHints), threadHints, "what is written of the thread hints", expectHints))
            return 1;
        // --shown: the parts the generator wrote for the shown lines, each a file of the folder, as Unity's compile has them
        if (shownOut != null)
        {
            Directory.CreateDirectory(shownOut);
            foreach (var part in ShownTrees(game))
                File.WriteAllText(Path.Combine(shownOut, Path.GetFileName(part.FilePath)), part.ToString());
        }
        if (expectShown != null)
        {
            string parts = ShownText(game, home);
            if (update)
                File.WriteAllText(expectShown, parts);
            else if (!SameText(File.ReadAllText(expectShown), parts, "the plain C# written for the shown lines", expectShown))
                return 1;
        }
        if (expectScreen != null)
        {
            string sampler = string.Concat(game.SyntaxTrees.Where(t => t.FilePath.EndsWith("Simulation.PurrScreen.g.cs", StringComparison.Ordinal)).Select(t => t.ToString()));
            if (update)
                File.WriteAllText(expectScreen, sampler);
            else if (!SameText(File.ReadAllText(expectScreen), sampler, "the C# written for what the code asks of the camera and the screen", expectScreen))
                return 1;
        }
        if (expectManifest != null)
        {
            if (update)
                File.WriteAllText(expectManifest, manifest);
            else if (!SameText(File.ReadAllText(expectManifest), manifest, "what the Godot addon is told of the game", expectManifest))
                return 1;
        }
        if (expectHarness != null)
        {
            string did = ShownHarness.Run(game, identities, home);
            if (did == null)
                return 1;
            if (update)
                File.WriteAllText(expectHarness, did);
            else if (!SameText(File.ReadAllText(expectHarness), did, "what the shown lines do", expectHarness))
                return 1;
        }
        if (expectCSharp != null)
        {
            string ran = PlainRun.Run(game, expectCSharp);
            if (ran == null)
                return 1;
            if (update)
                File.WriteAllText(expectCSharp, ran);
            else if (!SameText(File.ReadAllText(expectCSharp), ran, "what C# itself gives", expectCSharp))
                return 1;
        }
        if (expectWithout != null)
        {
            string without = WithoutShown(sources, purrSources, purrc, assembly, home);
            if (without == null)
                return 1;
            if (update)
                File.WriteAllText(expectWithout, without);
            else if (!SameText(File.ReadAllText(expectWithout), without, "the Purr written with every shown line deleted", expectWithout))
                return 1;
        }
        if (expectIdentities != null && update)
            File.WriteAllText(expectIdentities, identities);
        else if (expectIdentities != null && !SameText(File.ReadAllText(expectIdentities), identities, "what is written for Unity's side", expectIdentities))
            return 1;

        if (expect != null && update)
            File.WriteAllText(expect, result.Purr);
        else if (expect != null && !SameText(File.ReadAllText(expect), result.Purr, "the Purr written", expect))
            return 1;
        return 0;
    }

    // The hints to say. One that says a method is kept on one thread names the methods it is about
    // (LoweringDiagnostic.OneThread), and purrc holds it to its schedule of the whole game (compiler/src/schedule_text.c,
    // hold_hints): what it doesn't hold is not said, and one the C# alone was to decide that it contradicts is a mistake
    // of the lowering's (`contradicted`, which fails a test). With no purrc to ask, a hint only the whole game decides
    // is not said at all, as in Unity's compile.
    static List<LoweringDiagnostic> HeldToSchedule(IEnumerable<SyntaxTree> trees, LoweringResult result, string purrc, string assetRoot, List<string> purrArgs, bool test, out bool contradicted)
    {
        contradicted = false;
        var hints = result.Diagnostics.Where(d => d.IsHint).ToList();
        var schedule = purrc != null ? ScheduleFile(purrc, result, assetRoot, purrArgs, quiet: hints.All(d => d.OneThread == null)) : null;
        if (schedule == null)
            return hints.Where(d => !d.AsksSchedule).ToList();
        // What purrc found, of the whole game: the uses of a reference nothing tested, as an IDE says them of a last build
        hints.AddRange(UntestedUses.Read(UntestedLines(schedule)).In(trees));
        string of(LoweringDiagnostic d)
        {
            var span = d.Location.GetLineSpan();
            return $"{d.Id} {span.Path?.Replace('\\', '/')}:{span.StartLinePosition.Line + 1}:{span.StartLinePosition.Character + 1}";
        }
        string at(JsonElement hint) => $"{hint.GetProperty("id").GetString()} {hint.GetProperty("file").GetString()}:{hint.GetProperty("line").GetInt32()}:{hint.GetProperty("column").GetInt32()}";
        var said = new HashSet<string>(schedule.RootElement.GetProperty("hints").EnumerateArray().Select(at), StringComparer.Ordinal);
        foreach (var mistake in schedule.RootElement.GetProperty("mistakes").EnumerateArray())
        {
            if (!test)
                break;
            string method = mistake.GetProperty("purr")[0].GetString();
            Console.Error.WriteLine($"purr-cs: {at(mistake)}: the hint says `{method}` is kept on one thread, and purrc says `{method} {mistake.GetProperty("schedule").GetString()}`");
            contradicted = true;
        }
        return hints.Where(d => d.OneThread == null || said.Contains(of(d))).ToList();
    }

    // The lines purrc writes of them for the file an IDE's analysis is handed
    static IEnumerable<string> UntestedLines(JsonDocument schedule) =>
        schedule.RootElement.GetProperty("untested").EnumerateArray().Where(u => u.TryGetProperty("ide", out _)).Select(u => u.GetProperty("ide").GetString());

    // What `purrc` finds nothing tested in a script lowered alone, for the fixes' test
    static Func<LoweringResult, UntestedUses> UntestedBy(string purrc) => result =>
        (purrc != null ? ScheduleFile(purrc, result, null, null) : null) is JsonDocument schedule ? UntestedUses.Read(UntestedLines(schedule)) : null;

    // Whether what was written is the file's text, saying the first line that differs where it isn't.
    static bool SameText(string expected, string written, string what, string file)
    {
        expected = expected.Replace("\r\n", "\n");
        if (expected == written)
            return true;
        Console.Error.WriteLine($"purr-cs: {what} differs from {file}:");
        var a = expected.Split('\n');
        var b = written.Split('\n');
        for (int line = 0; line < Math.Max(a.Length, b.Length); line++)
        {
            var was = line < a.Length ? a[line] : "<end>";
            var now = line < b.Length ? b[line] : "<end>";
            if (was != now)
            {
                Console.Error.WriteLine($"  line {line + 1}: expected `{was}`");
                Console.Error.WriteLine($"  line {line + 1}: wrote    `{now}`");
                break;
            }
        }
        return false;
    }

    // The game's C# as it was last lowered: with what the generator wrote into it
    static Compilation lowered;

    // The Purr of the game's C# with every shown line deleted: a statement of a list is taken out, one that stands
    // alone under an `if` or a loop leaves `{ }`, and so does the one expression of a method written with `=>`.
    // Null after saying what's wrong. What is left has no shown line, so nothing of it is taken out again.
    // The files are written where they were from the folder the game's paths are from (`home`), so they are read
    // in the game's own order (Lowerer.Order).
    static string WithoutShown(List<string> sources, List<string> purrSources, string purrc, string assembly, string home)
    {
        var shown = Lowerer.ShownLines(lowered);
        if (shown.Count == 0)
        {
            Console.Error.WriteLine("purr-cs: the code has no shown line to delete");
            return null;
        }
        var folder = Path.Combine(Path.GetTempPath(), "purr-cs-without-shown-" + Guid.NewGuid().ToString("N"));
        try
        {
            var left = new List<string>();
            // The same files under the same names, so the order they are read in is the same
            foreach (var source in sources)
            {
                string text = File.ReadAllText(source);
                var cuts = new List<(int start, int end, string put)>();
                foreach (var node in shown.Where(n => Path.GetFullPath(n.SyntaxTree.FilePath) == Path.GetFullPath(source)))
                {
                    if (node.Parent is Microsoft.CodeAnalysis.CSharp.Syntax.ArrowExpressionClauseSyntax arrow)
                    {
                        // `=> shown;` to the end of its `;`
                        int end = arrow.Parent.Span.End;
                        cuts.Add((arrow.SpanStart, end, "{ }"));
                    }
                    else if (node.Parent is Microsoft.CodeAnalysis.CSharp.Syntax.BlockSyntax || node.Parent is Microsoft.CodeAnalysis.CSharp.Syntax.SwitchSectionSyntax)
                        cuts.Add((node.SpanStart, node.Span.End, ""));
                    else
                        cuts.Add((node.SpanStart, node.Span.End, "{ }"));
                }
                foreach (var cut in cuts.OrderByDescending(c => c.start))
                    text = text.Substring(0, cut.start) + cut.put + text.Substring(cut.end);
                // What a deleted line was expected to say goes with it
                text = System.Text.RegularExpressions.Regex.Replace(text, @"// expect: PCS09(20|21|22|23)[ \t]*(?=\r?$)", "", System.Text.RegularExpressions.RegexOptions.Multiline);
                string to = Path.Combine(folder, Path.GetRelativePath(home, Path.GetFullPath(source)));
                Directory.CreateDirectory(Path.GetDirectoryName(to));
                File.WriteAllText(to, text);
                left.Add(to);
            }
            var was = lowered;
            var result = Lower(left, purrSources, purrc, assembly, folder, out var trees, out _);
            var again = lowered;
            lowered = was;
            if (result == null)
                return null;
            foreach (var diagnostic in result.Diagnostics.Where(d => !d.IsHint))
                Console.Error.WriteLine(diagnostic.ToString());
            if (result.Failed)
            {
                Console.Error.WriteLine("purr-cs: the code doesn't lower with its shown lines deleted");
                return null;
            }
            // One hint is the deleting's own: a field of the game's own asset or script that only shown lines used is
            // used by nothing now, which PCS0910 says of a field (Lowerer.Identity.cs)
            var said = result.Diagnostics.Where(d => d.Id != "PCS0910").ToList();
            if (Lowerer.ShownLines(again).Count > 0 || CheckErrors(trees, said, folder) != 0)
            {
                Console.Error.WriteLine("purr-cs: the code with its shown lines deleted still has one, or says something the code with them doesn't");
                return null;
            }
            return result.Purr;
        }
        finally
        {
            if (Directory.Exists(folder))
                Directory.Delete(folder, recursive: true);
        }
    }

    // The parts the generator wrote for the game's shown lines (Generator.Shown.cs), by their names
    static IEnumerable<SyntaxTree> ShownTrees(Compilation compilation) =>
        compilation.SyntaxTrees.Where(t => t.FilePath.EndsWith(".PurrShown.g.cs", StringComparison.Ordinal)).OrderBy(t => Path.GetFileName(t.FilePath), StringComparer.Ordinal);

    // ...as one text a test pins: each under its name, the game's files named in `#line` as from the test's folder
    static string ShownText(Compilation compilation, string home)
    {
        var text = new StringBuilder();
        foreach (var part in ShownTrees(compilation))
        {
            text.Append("// ==== ").Append(Path.GetFileName(part.FilePath)).Append(" ====\n");
            foreach (var line in part.ToString().Replace("\r\n", "\n").TrimEnd('\n').Split('\n'))
            {
                int quote = line.StartsWith("#line ", StringComparison.Ordinal) ? line.IndexOf('"') : -1;
                if (quote < 0)
                    text.Append(line).Append('\n');
                else
                    text.Append(line, 0, quote + 1).Append(Path.GetRelativePath(home, Path.GetFullPath(line.Substring(quote + 1).TrimEnd('"'))).Replace('\\', '/')).Append("\"\n");
            }
        }
        return text.ToString();
    }

    // The game's C#, compiled as Unity compiles it and lowered. Null after saying what's wrong: C#'s own errors, or
    // the Purr files'.
    static LoweringResult Lower(List<string> sources, List<string> purrSources, string purrc, string assembly, string root, out List<SyntaxTree> trees, out List<string> purrArgs)
    {
        purrArgs = null;
        var parse = new CSharpParseOptions(Version(sources), preprocessorSymbols: godotHost ? new[] { "GODOT" } : null);
        // Each file by its whole path, which its place in the project is worked out from
        trees = sources.Select(path => CSharpSyntaxTree.ParseText(File.ReadAllText(path), parse, path)).ToList();
        if (godotHost && PurrCar(trees, root, parse) is SyntaxTree car)
            trees.Add(car);
        // What the Purr files declare, as C#: dev.purrnet.cheetah.generated's data structs and enums, and their functions, compiled
        // into an assembly of their own, as Unity has dev.purrnet.cheetah.generated (the lowering takes types with no source as Purr's)
        var references = (godotHost ? GodotReferences() : References()).ToList();
        if (purrSources.Count > 0)
        {
            if (purrc == null)
            {
                Say("--purr needs --purrc, which writes what the Purr files declare as C#");
                return null;
            }
            purrArgs = PurrArguments(purrSources);
            if (purrArgs == null)
                return null;
        }
        if (!godotHost && !PurrDeclared(purrSources, purrc, parse, references))
            return null;
        if (!Referenced(parse, references, purrc != null))
            return null;
        Compilation compilation = CSharpCompilation.Create(assembly, trees, references,
            new CSharpCompilationOptions(OutputKind.DynamicallyLinkedLibrary, nullableContextOptions: NullableContextOptions.Disable));
        if (godotHost)
            compilation = GodotNames.Beside(compilation);

        // Commands' calls, as Unity's compile writes them with the same generator.
        var written = compilation;
        CSharpGeneratorDriver.Create(new Generator().AsSourceGenerator()).WithUpdatedParseOptions(parse)
            .RunGeneratorsAndUpdateCompilation(compilation, out compilation, out _);

        var errors = compilation.GetDiagnostics().Where(d => d.Severity == DiagnosticSeverity.Error).ToList();
        if (errors.Count > 0)
        {
            foreach (var error in errors)
                Say(error);
            return null;
        }
        lowered = compilation;
        if (testing && !godotHost && BegunLikeWhole(written, compilation, parse, root) is string otherwise)
        {
            Console.Error.WriteLine("purr-cs: " + otherwise);
            return null;
        }
        // A folder's Input Manager, whose names the C# reads (Lowerer.Identity.Axes); a Unity project's is the build's
        // ...and a Godot project's Input Map, whose actions it reads
        string inputManager = !inProject && root != null ? Path.Combine(root, "ProjectSettings", "InputManager.asset") : null;
        LoweringResult lower(Compilation game) => godotHost
            ? Lowerer.Lower(game, root, inProject, GodotProjectFile.Text(sources), plainParents: plainParents, keptAngles: godotAngles)
            : Lowerer.Lower(game, root, inProject, inputManager != null && File.Exists(inputManager) ? File.ReadAllText(inputManager) : null);
        var result = lower(compilation);
        if (testing && SettledLikeWhole(result, () => lower(lowered)) is string other)
        {
            Console.Error.WriteLine("purr-cs: " + other);
            return null;
        }
        return result;
    }

    // The addon's own PurrCar, a simulated class like the game's, for a game whose C# names it or whose scenes have one:
    // the project's file, and purr-cs's own copy where the C# is in no project (a test, a page's example)
    static SyntaxTree PurrCar(List<SyntaxTree> trees, string root, CSharpParseOptions parse)
    {
        if (!trees.Any(tree => tree.GetRoot().DescendantTokens().Any(token => token.IsKind(SyntaxKind.IdentifierToken) && token.ValueText == "PurrCar"))
            && (root == null || !SceneHas(root, "res://addons/purr/csharp/PurrCar.cs", true)))
            return null;
        string path = Path.Combine(root ?? "", "addons", "purr", "csharp", "PurrCar.cs");
        if (File.Exists(path))
            return CSharpSyntaxTree.ParseText(File.ReadAllText(path), parse, path);
        using var its = new StreamReader(typeof(Program).Assembly.GetManifestResourceStream("PurrCar.cs"));
        return CSharpSyntaxTree.ParseText(its.ReadToEnd(), parse, path);
    }

    // Whether a scene of a Godot project (its .tscn files, by the folders PurrBuild._scene_files reads) has a node of
    // the script at `path`
    static bool SceneHas(string folder, string path, bool top)
    {
        var at = new DirectoryInfo(folder);
        return at.EnumerateFiles("*.tscn").Any(scene => File.ReadAllText(scene.FullName).Contains("path=\"" + path + "\"", StringComparison.Ordinal))
            || at.EnumerateDirectories().Any(sub => !sub.Name.StartsWith(".", StringComparison.Ordinal) && !(top && sub.Name == "addons")
                && (sub.Attributes & FileAttributes.ReparsePoint) == 0 && SceneHas(sub.FullName, path, false));
    }

    // What the Purr files declare, as C#, added to the references: dev.purrnet.cheetah.generated's assembly. A
    // .tprefab declares nothing C# sees, and names components the C# declares: it is compiled with the Purr written, as
    // the prefabs Unity's bake writes are. False, said, where purrc can't read them or their C# doesn't compile
    static bool PurrDeclared(List<string> purrSources, string purrc, CSharpParseOptions parse, List<MetadataReference> references)
    {
        var declaring = purrSources.Where(path => !path.EndsWith(".tprefab", StringComparison.OrdinalIgnoreCase)).ToList();
        if (declaring.Count == 0)
            return true;
        var declared = Run(purrc, new[] { "--csharp-data" }.Concat(PurrArguments(declaring)), out var said);
        if (declared == null)
        {
            Say("purrc couldn't read the Purr files:\n" + said.TrimEnd());
            return false;
        }
        var game = CSharpCompilation.Create("PurrNet.Cheetah.Game", new[] { CSharpSyntaxTree.ParseText(declared, parse, "PurrGameData.g.cs") },
            references, new CSharpCompilationOptions(OutputKind.DynamicallyLinkedLibrary, nullableContextOptions: NullableContextOptions.Disable));
        using var image = new MemoryStream();
        var emitted = game.Emit(image);
        if (!emitted.Success)
        {
            Say("the C# of what the Purr files declare doesn't compile:");
            foreach (var error in emitted.Diagnostics.Where(d => d.Severity == DiagnosticSeverity.Error))
                Say(error);
            return false;
        }
        references.Add(MetadataReference.CreateFromImage(image.ToArray()));
        return true;
    }

    // The C# is one assembly of a Unity project (--project): what every assembly's text shares is the build's to write
    static bool inProject;
    static bool godotHost;
    static string HostId => godotHost ? "godot-csharp" : "unity"; // In frontends/registry.json

    // --reference <Assembly>=<folder>: the game's other assemblies this one's C# names, each compiled from its folder
    // as Unity compiles an .asmdef's (the generator's parts with it) and added to the references, in the order named,
    // so one may name those before it. Its classes reach the lowering with no source, as another assembly's do in
    // Unity's compile. With --purrc each is lowered too, and its Purr compiled with the game's (Compile), as a project's
    // build compiles every assembly's together. False, said, where one doesn't compile or doesn't lower
    static List<(string Assembly, string Folder)> referenced = new List<(string Assembly, string Folder)>();
    static List<(string Assembly, string Purr)> referencedPurr = new List<(string Assembly, string Purr)>();

    static bool Referenced(CSharpParseOptions parse, List<MetadataReference> references, bool compiled)
    {
        referencedPurr = new List<(string Assembly, string Purr)>();
        foreach (var (name, folder) in referenced)
        {
            var files = Directory.GetFiles(folder, "*.cs", SearchOption.AllDirectories).Where(f => !InHiddenFolder(folder, f)).OrderBy(f => f, StringComparer.Ordinal);
            Compilation other = CSharpCompilation.Create(name, files.Select(path => CSharpSyntaxTree.ParseText(File.ReadAllText(path), parse, path)), references,
                new CSharpCompilationOptions(OutputKind.DynamicallyLinkedLibrary, nullableContextOptions: NullableContextOptions.Disable));
            CSharpGeneratorDriver.Create(new Generator().AsSourceGenerator()).WithUpdatedParseOptions(parse)
                .RunGeneratorsAndUpdateCompilation(other, out other, out _);
            using var image = new MemoryStream();
            var emitted = other.Emit(image);
            if (!emitted.Success)
            {
                Say($"the assembly `{name}` ({folder}) doesn't compile:");
                foreach (var error in emitted.Diagnostics.Where(d => d.Severity == DiagnosticSeverity.Error))
                    Say(error);
                return false;
            }
            references.Add(MetadataReference.CreateFromImage(image.ToArray()));
            if (!compiled || !GameCode.MayHold(other)) // What purr writes of the .purr files (PurrNet.Cheetah.Game) holds no game code
                continue;
            var its = Lowerer.Lower(other, Path.GetFullPath(folder));
            if (its.Failed)
            {
                Say($"the assembly `{name}` ({folder}) doesn't lower:");
                foreach (var diagnostic in its.Diagnostics.Where(d => !d.IsHint))
                    Say(diagnostic);
                return false;
            }
            referencedPurr.Add((name, its.Purr));
        }
        return true;
    }

    // A file under a folder whose name ends in `~`, which Unity leaves out of a project and this leaves out of a
    // folder's C#: where a test keeps another assembly's (uses.txt)
    static bool InHiddenFolder(string from, string file) =>
        Path.GetRelativePath(from, Path.GetDirectoryName(Path.GetFullPath(file))).Split('/', '\\').Any(part => part.EndsWith("~", StringComparison.Ordinal));
    static string godotSharpPath;
    static HashSet<string> plainParents;
    static string godotApiPath;
    static string[] godotAngles;

    static bool IsGodotIgnoredSource(string root, string file)
    {
        var rel = Path.GetRelativePath(root, file).Replace('\\', '/');
        var parts = rel.Split('/');
        for (int i = 0; i < parts.Length - 1; i++)
        {
            var part = parts[i];
            if (part == "obj" || part == "bin" || part == "addons" || part.StartsWith(".", StringComparison.Ordinal))
                return true;
        }
        return false;
    }

    static int GodotTests(string[] args)
    {
        string folder = args[1];
        string compiler = null;
        bool update = args.Contains("--update");
        for (int i = 2; i < args.Length; i++)
            if (args[i] == "--purrc" && i + 1 < args.Length)
                compiler = args[++i];
        if (args.Contains("--say-copies")) // (As --tests has it)
            Lowerer.SharesObjects = true;
        testing = true;
        int failed = 0, run = 0;
        foreach (var dir in Directory.GetDirectories(folder).OrderBy(d => d, StringComparer.Ordinal))
        {
            // Every node's members, set through a reference, as Unity's components' are (ReferenceCoverage.cs)
            if (Path.GetFileName(dir) == "reference-coverage")
            {
                bool unitys = godotHost;
                godotHost = true;
                int referred = ReferenceCoverage(dir, compiler, update);
                godotHost = unitys;
                run++;
                Console.WriteLine((referred == 0 ? "ok     " : "FAILED ") + "reference-coverage");
                if (referred != 0)
                    failed++;
                continue;
            }
            // ...and a call that does something wherever one takes a value (EffectsCoverage.cs)
            if (Path.GetFileName(dir) == "effects-coverage")
            {
                bool unitys = godotHost;
                godotHost = true;
                int effects = EffectsCoverage(dir, compiler, update);
                plainParents = new HashSet<string>(StringComparer.Ordinal) { "Uses" };
                effects += EffectsCoverage(dir, compiler, false);
                plainParents = null;
                godotHost = unitys;
                run++;
                Console.WriteLine((effects == 0 ? "ok     " : "FAILED ") + "effects-coverage");
                if (effects != 0)
                    failed++;
                continue;
            }
            var expected = Directory.GetFiles(dir, "*.purr.expected").FirstOrDefault();
            var testArgs = new List<string> { "--host", "godot", dir, "--packages", Path.Combine(folder, "..", "..", "..", "packages") };
            if (update) testArgs.Add("--update");
            // plain-parents.txt: the classes that have nodes under plain ones, as --plain-parents has them
            if (File.Exists(Path.Combine(dir, "plain-parents.txt")))
                testArgs.AddRange(new[] { "--plain-parents", File.ReadAllText(Path.Combine(dir, "plain-parents.txt")).Trim() });
            if (expected != null)
            {
                testArgs.AddRange(new[] { "--expect", expected });
                if (compiler != null)
                    testArgs.AddRange(new[] { "--purrc", compiler });
                // <name>.manifest.expected: what the addon's half of the build is told of the game, as --godot-manifest writes it
                var manifestFile = Directory.GetFiles(dir, "*.manifest.expected").FirstOrDefault();
                if (manifestFile != null)
                    testArgs.AddRange(new[] { "--expect-manifest", manifestFile });
            }
            // angles.txt: whose angles the match keeps, as the addon names them
            if (File.Exists(Path.Combine(dir, "angles.txt")))
                testArgs.AddRange(new[] { "--godot-angles", File.ReadAllText(Path.Combine(dir, "angles.txt")).Trim() });
            var purrFile = Path.Combine(dir, "purr.txt");
            if (File.Exists(purrFile))
            {
                foreach (var line in File.ReadAllLines(purrFile).Select(l => l.Trim()).Where(l => l.Length > 0))
                    testArgs.AddRange(new[] { "--purr", Path.Combine(dir, line) });
                if (expected == null && compiler != null)
                    testArgs.AddRange(new[] { "--purrc", compiler });
            }
            if (expected == null)
                testArgs.Add("--expect-errors");
            var saved = Console.Out;
            Console.SetOut(TextWriter.Null);
            int code = Main(testArgs.ToArray());
            Console.SetOut(saved);
            run++;
            Console.WriteLine((code == 0 ? "ok     " : "FAILED ") + Path.GetFileName(dir));
            if (code != 0) failed++;
        }
        run++;
        if (!BehaviorTreeViews(GodotReferences())) failed++;
        run++;
        string kept = GodotKeptLines(GodotReferences());
        Console.WriteLine((kept == null ? "ok     " : "FAILED ") + "godot-kept-lines");
        if (kept != null)
        {
            Console.Error.WriteLine("  " + kept);
            failed++;
        }
        run++;
        string body = GodotBodyEdit();
        Console.WriteLine((body == null ? "ok     " : "FAILED ") + "godot-body-edit");
        if (body != null)
        {
            Console.Error.WriteLine(body);
            failed++;
        }
        run++;
        string written = GodotGenerated();
        Console.WriteLine((written == null ? "ok     " : "FAILED ") + "godot-generated");
        if (written != null)
        {
            Console.Error.WriteLine("  " + written);
            failed++;
        }
        var plain = ApiTest.Plain(godot: true);
        run++;
        Console.WriteLine((plain.Count == 0 ? "ok     " : "FAILED ") + "plain-members");
        foreach (var problem in plain)
            Console.Error.WriteLine("  " + problem);
        if (plain.Count > 0) failed++;
        var differs = ApiTest.Unsaid(Path.Combine(folder, "api-differs.txt"));
        run++;
        Console.WriteLine((differs.Count == 0 ? "ok     " : "FAILED ") + "api-differs");
        foreach (var problem in differs)
            Console.Error.WriteLine("  " + problem);
        if (differs.Count > 0) failed++;
        run++;
        if (!GodotBuiltins(compiler)) failed++;
        var bridgeProblems = GodotBridgeTest.Problems();
        run++;
        Console.WriteLine((bridgeProblems.Count == 0 ? "ok     " : "FAILED ") + "godot-bridge");
        foreach (var problem in bridgeProblems)
            Console.Error.WriteLine("  " + problem);
        if (bridgeProblems.Count > 0) failed++;
        string sent = GodotCommandsSent();
        run++;
        Console.WriteLine((sent == null ? "ok     " : "FAILED ") + "godot-commands");
        if (sent != null)
        {
            Console.Error.WriteLine("  " + sent);
            failed++;
        }
        var workerProblems = GodotWorkersTest.Problems(GodotReferences());
        run++;
        Console.WriteLine((workerProblems.Count == 0 ? "ok     " : "FAILED ") + "godot-workers");
        foreach (var problem in workerProblems)
            Console.Error.WriteLine("  " + problem);
        if (workerProblems.Count > 0) failed++;
        string messages = SaidInJson(Path.Combine(folder, "refusals"));
        run++;
        Console.WriteLine((messages == null ? "ok     " : "FAILED ") + "godot-messages");
        if (messages != null)
        {
            Console.Error.WriteLine("  " + messages);
            failed++;
        }
        Console.WriteLine($"{run - failed} of {run} passed (godot-csharp)");
        Console.WriteLine($"PURR_CONFORMANCE {{\"scenario\":\"C06_refusals_sourcemap\",\"frontend\":\"godot-csharp\",\"pass\":{(failed == 0 ? "true" : "false")},\"metrics\":{{\"suites\":{run},\"failed\":{failed}}}}}");
        return failed == 0 ? 0 : 1;
    }

    // purr-cs --godot-builtins [--purrc <purrc>]: each of Purr's built-ins that Godot's API has, called once (GodotBuiltinsTest.cs)
    static bool GodotBuiltins(string compiler)
    {
        var problems = GodotBuiltinsTest.Problems(folder =>
        {
            var testArgs = new List<string> { "--host", "godot", folder };
            if (compiler != null) testArgs.AddRange(new[] { "--purrc", compiler });
            var (saved, savedError) = (Console.Out, Console.Error);
            var said = new StringWriter();
            Console.SetOut(TextWriter.Null);
            Console.SetError(said);
            int code;
            try { code = Main(testArgs.ToArray()); }
            finally { Console.SetOut(saved); Console.SetError(savedError); }
            return code == 0 ? null : said.ToString();
        });
        Console.WriteLine((problems.Count == 0 ? "ok     " : "FAILED ") + "godot-builtins");
        foreach (var problem in problems)
            Console.Error.WriteLine("  " + problem);
        return problems.Count == 0;
    }

    // Play the actual line numbers the simulation sends. A successful C# compile alone cannot
    // detect a missing generated part when every View is in an unmarked method.
    static bool BehaviorTreeViews(IEnumerable<MetadataReference> references)
    {
        const string source = @"using PurrNet.Cheetah;
public partial class DispatchUnit : SimulatedIdentity
{
    [Local] public int Flashes;
    static readonly BehaviorTree<DispatchUnit> Brain = BehaviorTree<DispatchUnit>.Selector(u => u.Act());
    [Simulate] void Think() { StartTurn(); Brain.Run(this); }
    void StartTurn() => View(() => Flashes += 1);
    BehaviorStatus Act()
    {
        View(() => Flashes += 10);
        CompleteService();
        return BehaviorStatus.Success;
    }
    void CompleteService() => View(() => Flashes += 100);
}";
        bool fail(string reason)
        {
            Console.Error.WriteLine("FAILED behavior-tree-views: " + reason);
            return false;
        }
        Compilation game = CSharpCompilation.Create("Dispatch", new[] { CSharpSyntaxTree.ParseText(source, path: "DispatchUnit.cs") },
            references, new CSharpCompilationOptions(OutputKind.DynamicallyLinkedLibrary));
        CSharpGeneratorDriver.Create(new Generator().AsSourceGenerator()).RunGeneratorsAndUpdateCompilation(game, out game, out _);
        using var bytes = new MemoryStream();
        var emitted = game.Emit(bytes);
        if (!emitted.Success) return fail(string.Join("\n", emitted.Diagnostics));
        var result = Lowerer.Lower(game);
        if (result.Failed) return fail(string.Join("\n", result.Diagnostics.Select(d => d.Message)));
        var lines = System.Text.RegularExpressions.Regex.Matches(result.Purr, @"Send\(PurrShown_\w+ \{ [^}]*?line = (\d+)");
        if (lines.Count != 3) return fail(result.Purr);
        var type = System.Reflection.Assembly.Load(bytes.ToArray()).GetType("DispatchUnit");
        var unit = Activator.CreateInstance(type);
        var play = type.GetInterface("PurrNet.Cheetah.IShownOnce")?.GetMethod("PurrPlay");
        foreach (System.Text.RegularExpressions.Match line in lines)
        {
            int id = int.Parse(line.Groups[1].Value, System.Globalization.CultureInfo.InvariantCulture);
            if (!true.Equals(play?.Invoke(unit, new object[] { id, null })))
                return fail($"missing callback for line {id}");
        }
        if ((int)type.GetField("Flashes").GetValue(unit) != 111) return fail("expected each callback once");
        Console.WriteLine("ok     behavior-tree-views");
        return true;
    }

    // An event only plain C# hears, raised with a field outside an `if` (a health bar's): its line follows the field, and
    // the part that has it is compiled with Godot's API and asked as Godot's runner asks (PurrGodotBridge.ShowKept)
    static string GodotKeptLines(IEnumerable<MetadataReference> references)
    {
        const string source = @"using System;
using PurrNet.Cheetah;
public partial class Fighter : SimulatedIdentity
{
    public event Action<int> HpChanged;
    public int Hp = 3;
    [Simulate] void Heal() { Hp++; HpChanged?.Invoke(Hp); }
}
public class Bar
{
    public int Shown, Times;
    public Bar(Fighter fighter) => fighter.HpChanged += hp => { Shown = hp; Times++; };
}";
        Compilation game = CSharpCompilation.Create("Kept", new[] { CSharpSyntaxTree.ParseText(source, path: "Fighter.cs") },
            references, new CSharpCompilationOptions(OutputKind.DynamicallyLinkedLibrary));
        CSharpGeneratorDriver.Create(new Generator().AsSourceGenerator()).RunGeneratorsAndUpdateCompilation(game, out game, out _);
        using var bytes = new MemoryStream();
        var emitted = game.Emit(bytes);
        if (!emitted.Success) return string.Join("\n", emitted.Diagnostics);
        var result = Lowerer.Lower(game);
        if (result.Failed) return string.Join("\n", result.Diagnostics.Select(d => d.Message));
        var assembly = System.Reflection.Assembly.Load(bytes.ToArray());
        var type = assembly.GetType("Fighter");
        var fighter = Activator.CreateInstance(type);
        var bar = Activator.CreateInstance(assembly.GetType("Bar"), fighter);
        var show = type.GetInterface("PurrNet.Cheetah.IShownKept")?.GetMethod("PurrShow");
        if (show == null) return "Fighter has no lines that follow its fields";
        int read(string field) => (int)assembly.GetType("Bar").GetField(field).GetValue(bar);
        void frame(bool first) => show.Invoke(fighter, new object[] { first });
        frame(true);
        if (read("Times") != 1 || read("Shown") != 3) return "The first frame didn't show Hp";
        frame(false);
        if (read("Times") != 1) return "A frame that changed nothing raised the event";
        type.GetField("Hp").SetValue(fighter, 5);
        frame(false);
        return read("Times") == 2 && read("Shown") == 5 ? null : "A changed Hp didn't raise the event";
    }

    // A FindAll row has Ball, and the call is for its entity: the function is given the body alone, whose Edit is purrc's
    static string GodotBodyEdit()
    {
        const string source = @"using Godot;
using PurrNet.Cheetah;
public partial class Ball : SimulatedRigidBody3D
{
    public int Score;
    public void Stop() { LinearVelocity = Vector3.Zero; AngularVelocity = Vector3.Zero; }
    [On<Events.PlayerJoined>]
    static void ResetAll(Events.PlayerJoined e)
    {
        foreach (var ball in FindAll<Ball>()) ball.Stop();
    }
}";
        var game = CSharpCompilation.Create("Game", new[] { CSharpSyntaxTree.ParseText(source, path: "Ball.cs") },
            GodotReferences(), new CSharpCompilationOptions(OutputKind.DynamicallyLinkedLibrary));
        var result = Lowerer.Lower(game);
        return !result.Failed && result.Purr.Contains("void Ball_Stop() given (mut Box3D.Body body)") && result.Purr.Contains("Ball_Stop() at ball.entity;") ? null
            : "Expected ball.Stop() for the row's entity, given its body alone: " + string.Join("; ", result.Diagnostics.Select(d => d.Message)) + result.Purr;
    }

    // The editor's compile has what Godot's generators write of a script beside it, which sets each of its fields: the game is
    // read the same with that as without it, as purr-cs has it. Null where that holds
    static string GodotGenerated()
    {
        const string source = @"using Godot;
using PurrNet.Cheetah;
public struct Main : IScene { }
public partial class Dog : SimulatedIdentity
{
    PurrNavigationAgent3D agent;
    public override void _Ready() => agent = GetNode<PurrNavigationAgent3D>(""PurrNavigationAgent3D"");
    [Simulate] void Walk() { Position = agent.GetNextPathPosition(); }
}";
        const string written = "partial class Dog { bool Set(object value) { this.agent = (PurrNet.Cheetah.PurrNavigationAgent3D)value; return true; } }";
        LoweringResult lowered(params SyntaxTree[] beside) => Lowerer.Lower(CSharpCompilation.Create("Game", new[] { CSharpSyntaxTree.ParseText(source, path: "Dog.cs") }.Concat(beside),
            GodotReferences(), new CSharpCompilationOptions(OutputKind.DynamicallyLinkedLibrary)));
        var alone = lowered();
        var edited = lowered(CSharpSyntaxTree.ParseText(written, path: "Godot.SourceGenerators/Godot.SourceGenerators.ScriptPropertiesGenerator/Dog_ScriptProperties.generated.cs"));
        // ...and Purr's generator, which is shown nothing of theirs, reads a script that names what they write
        const string signaled = @"using Godot;
using PurrNet.Cheetah;
public partial class Dog : SimulatedIdentity
{
    [Signal] public delegate void BarkedEventHandler(int times);
    [Simulate] void Bark() { View(() => EmitSignal(SignalName.Barked, 1)); }
}";
        CSharpGeneratorDriver.Create(new Generator().AsSourceGenerator()).RunGeneratorsAndUpdateCompilation(CSharpCompilation.Create("Game", new[] { CSharpSyntaxTree.ParseText(signaled, path: "Dog.cs") },
            GodotReferences(), new CSharpCompilationOptions(OutputKind.DynamicallyLinkedLibrary)), out var shown, out _);
        if (!shown.SyntaxTrees.Any(tree => tree.ToString().Contains("EmitSignal(SignalName.Barked, 1)") && tree.ToString().Contains("Purr__Once0")))
            return "The generator writes no part for a View that names a signal of the script's: " + string.Join("\n", shown.SyntaxTrees);
        return !alone.Failed && alone.Purr.Contains("Navigation.NextPlace(agent, this)") && alone.Purr == edited.Purr ? null
            : "A script is read another way with what Godot's generators write of it: " + string.Join("; ", alone.Diagnostics.Concat(edited.Diagnostics).Select(d => d.Message)) + "\n" + alone.Purr + edited.Purr;
    }

    // A command ordinary code calls is sent by an interceptor (Generator.GodotCommands.cs). This program's compiler is
    // one from before interceptable locations, as a .NET SDK before 8.0.400 has, and takes no call through `?.`: an
    // error on that line, never a call that runs on this machine alone. Null where that holds.
    static string GodotCommandsSent()
    {
        const string Game = "using Godot;\nusing PurrNet.Cheetah;\npublic partial class Arena : SimulatedIdentity\n{\n"
            + "    [Command] public void Restart([Sender] PlayerID sender = default) { }\n}\npublic partial class Menu : Node\n{\n"
            + "    public Arena arena;\n    public void Plain() { arena.Restart(); }\n    public void Asked()\n    {\n        arena?.Restart();\n    }\n"
            + "    public void Send(Part part) { arena.Dispatch(part); }\n}\n"
            + "public partial class Part : SimulatedIdentity { }\n"
            + "public partial class Arena { [Command] public void Dispatch(Part part, [Sender] PlayerID sender = default) { } }\n";
        var parse = new CSharpParseOptions(LanguageVersion.Preview, preprocessorSymbols: new[] { "GODOT" })
            .WithFeatures(new[] { new KeyValuePair<string, string>("InterceptorsPreviewNamespaces", "PurrNet.Cheetah.Generated") });
        Compilation game = CSharpCompilation.Create("Game", new[] { CSharpSyntaxTree.ParseText(Game, parse, "Menu.cs") }, GodotReferences(),
            new CSharpCompilationOptions(OutputKind.DynamicallyLinkedLibrary));
        CSharpGeneratorDriver.Create(new Generator().AsSourceGenerator()).WithUpdatedParseOptions(parse)
            .RunGeneratorsAndUpdateCompilation(game, out game, out _);
        string sent = string.Join("\n", game.SyntaxTrees.Select(t => t.ToString()).Where(t => t.Contains("PurrGodotCommandInterceptors")));
        if (!sent.Contains("InterceptsLocation(\"Menu.cs\", 10, 33)"))
            return "`arena.Restart()` isn't sent: " + sent;
        if (!sent.Contains("new object[] { part }"))
            return "`arena.Dispatch(part)` must send the node alone: " + sent;
        var errors = game.GetDiagnostics().Where(d => d.Severity == DiagnosticSeverity.Error).ToList();
        return errors.Count == 1 && errors[0].GetMessage().Contains("`Restart` through `?.`") && errors[0].Location.GetMappedLineSpan().StartLinePosition.Line == 12
            ? null
            : "`arena?.Restart()` should be the one error, on its line: " + (errors.Count == 0 ? "none" : string.Join("; ", errors));
    }

    // --twin: the same game written in static methods is lowered too, and purrc's schedule of the two must be the
    // same text, the names of the identities' methods aside (`Ball_Bounce` for the twin's `Bounce`): the same systems
    // in the same stages, reading and writing the same things, on the same threads. (Where this one's references say
    // their class, the same outline, or the twin's made narrower: see below.) The twin's folder has its own purr.txt
    // and root.txt where it needs them.
    // --spelling (spelled): the twin is the same game with its simulated classes spelled the other way, and has
    // identities of its own, whose methods are this one's under other names.
    static bool SameSchedule(string purrc, LoweringResult result, string assetRoot, List<string> purrArgs, string twin, bool spelled = false)
    {
        if (purrc == null)
        {
            Console.Error.WriteLine("purr-cs: --twin needs --purrc, which says the schedule of each");
            return false;
        }
        if (!Directory.Exists(twin))
        {
            Console.Error.WriteLine($"purr-cs: no twin folder `{twin}`");
            return false;
        }
        var twinSources = Directory.GetFiles(twin, "*.cs", SearchOption.AllDirectories).OrderBy(f => f, StringComparer.Ordinal).ToList();
        var twinPurr = new List<string>();
        var purrFile = Path.Combine(twin, "purr.txt");
        if (File.Exists(purrFile))
            twinPurr.AddRange(File.ReadAllLines(purrFile).Select(l => l.Trim()).Where(l => l.Length > 0).Select(l => Path.Combine(twin, l)));
        var rootFile = Path.Combine(twin, "root.txt");
        string twinRoot = File.Exists(rootFile) ? Path.Combine(twin, File.ReadAllText(rootFile).Trim()) : null;
        var other = Lower(twinSources, twinPurr, purrc, "Game", Path.GetFullPath(twin), out _, out var twinArgs);
        if (other == null || other.Failed)
        {
            Console.Error.WriteLine($"purr-cs: the twin `{twin}` doesn't lower");
            return false;
        }
        if (other.IdentityNames.Count > 0 && !spelled)
        {
            Console.Error.WriteLine($"purr-cs: the twin `{twin}` has simulated identities of its own ({string.Join(", ", other.IdentityNames.Take(3))}): a twin is the game in static methods");
            return false;
        }
        string mine = WithoutClasses(Schedule(purrc, result, assetRoot, purrArgs), result), theirs = WithoutClasses(Schedule(purrc, other, twinRoot, twinArgs), other);
        if (mine == null || theirs == null)
            return false;

        var a = mine.Replace("\r\n", "\n").TrimEnd().Split('\n');
        var b = FunctionLoopsInOrder(a, theirs.Replace("\r\n", "\n").TrimEnd().Split('\n'), result);
        // A class's [View] and [On<T>, Local] are plain C# on its object, which the twin's static ones are not:
        // where this one has any, what runs on this machine alone is no part of the tick, and
        // the two are compared without it, the views and the local handlers of each
        if (!spelled && (result.Identities() ?? "").Contains("\"views\": ["))
        {
            a = WithoutLocal(a);
            b = WithoutLocal(b);
        }
        if (SameLines(a, b, result, out _, out _))
            return true;
        // A reference that says its class (`Entity<Mark>`, which the static spelling has no way to write) narrows what
        // a system reaches through the World: purrc then names whose it is (`writes Transform of entities with
        // Mark`) where the twin's reach is every entity's, and the reasons it gives for a wait name them too. The
        // two are then the same where their outlines are: the same systems in the same stages, with the same
        // components of their own, on one thread or across them, waiting for the same systems and alongside the same
        // (Also where purrc tells the twin what a reference of a class would spare it, `: through an 'Entity<Aura>'
        // it would read none this writes`, which this one's say: a call through them reads what it passes whole.)
        bool narrowed = a.Any(l => l.Contains(" entities with ")) || b.Any(l => l.Contains(": through an 'Entity<"));
        var x = narrowed ? a.Select(Outline).Where(l => l != null).ToArray() : a;
        var y = narrowed ? b.Select(Outline).Where(l => l != null).ToArray() : b;
        if (narrowed && SameLines(x, y, result, out _, out _))
            return true;
        // ...and it narrows the schedule itself where what is reached is another entity's place: through an
        // `Entity<Mark>` that is a read of the Marks' Transform and of the ones that can be above them, not of every
        // entity's, so a method
        // that changes its own Transform beside it keeps its threads and waits for fewer systems, in other stages.
        // The two are then the same game where this one's schedule is the twin's or narrower (Narrower)
        string wider = null;
        if (narrowed && Narrower(x, y, out wider))
            return true;
        SameLines(x, y, result, out int line, out var names);
        Console.Error.WriteLine($"purr-cs: the schedule differs from the twin's (`{twin}`), {(spelled ? "the same game spelled the other way" : "the same game in static methods")}{(narrowed ? " (as outlines: this one's references say their class, which narrows what purrc says each reaches)" : "")}:");
        Console.Error.WriteLine($"  line {line + 1}: the twin's `{(line < y.Length ? y[line] : "<end>").Trim()}`");
        Console.Error.WriteLine($"  line {line + 1}: this one's `{(line < x.Length ? x[line] : "<end>").Trim()}`");
        if (names.Count > 0)
            Console.Error.WriteLine("  taking " + string.Join(", ", names.Select(n => n.Key + " as " + n.Value)));
        if (wider != null)
            Console.Error.WriteLine("  and it is not the twin's made narrower: " + wider);
        return false;
    }

    // A schedule with each static class's method by its own name alone (`Rules_Setup` as `Setup`): the two spellings
    // have them in classes of other names, and what the lowering writes for an identity (`FirstOfTaggedEnemy`) the
    // twin has in a class
    static string WithoutClasses(string schedule, LoweringResult result) => schedule == null ? null
        : System.Text.RegularExpressions.Regex.Replace(schedule, @"\w+", word => result.ClassNames.TryGetValue(word.Value, out var name) ? name : word.Value);

    // A schedule without its views and its local handlers: the section that begins `Views, every frame` and the one
    // that begins `Local handlers of the match's events`, each to the blank line that ends it
    static string[] WithoutLocal(string[] lines)
    {
        var kept = new List<string>();
        bool skipping = false;
        foreach (var line in lines)
        {
            if (line.StartsWith("Views, every frame", StringComparison.Ordinal) || line.StartsWith("Local handlers of the match's events", StringComparison.Ordinal))
                skipping = true;
            else if (skipping && line.Trim().Length == 0)
            {
                skipping = false;
                continue;
            }
            if (!skipping)
                kept.Add(line);
        }
        while (kept.Count > 0 && kept[kept.Count - 1].Trim().Length == 0)
            kept.RemoveAt(kept.Count - 1);
        return kept.ToArray();
    }

    // The schedule's list of the loops in functions handed their query names the functions in the order the text has
    // them, which is each spelling's own: the static one writes a function where it is first reached, and this one
    // the functions it makes itself by name (`CountOfCreep` before `CountOfGhost`, whichever is called first). The
    // twin's lines of that list are taken in this one's order, each the first left that says the same; one that
    // says what none of this one's does stays, and the two then differ at it.
    static string[] FunctionLoopsInOrder(string[] mine, string[] twin, LoweringResult result)
    {
        static int List(string[] lines, out int end)
        {
            int start = Array.FindIndex(lines, l => l.StartsWith("Plain loops over a query's rows, in functions handed the query", StringComparison.Ordinal)) + 1;
            for (end = start; start > 0 && end < lines.Length && lines[end].StartsWith(" ", StringComparison.Ordinal);)
                end++;
            return start;
        }
        int here = List(mine, out int hereEnd), there = List(twin, out int thereEnd);
        if (here == 0 || there == 0)
            return twin;
        var left = twin.Skip(there).Take(thereEnd - there).ToList();
        var ordered = new List<string>();
        for (int i = here; i < hereEnd; i++)
        {
            int same = left.FindIndex(l => SameLines(new[] { mine[i] }, new[] { l }, result, out _, out _));
            if (same < 0)
                continue;
            ordered.Add(left[same]);
            left.RemoveAt(same);
        }
        ordered.AddRange(left);
        var taken = (string[])twin.Clone();
        ordered.CopyTo(taken, there);
        return taken;
    }

    sealed class Scheduled
    {
        public string Kind;
        public bool OneThread;
        public readonly List<string> Own = new List<string>();
        public readonly HashSet<string> After = new HashSet<string>(StringComparer.Ordinal);
    }

    // A schedule's outline as its systems by name, each with what it takes of its own (every line of it that is
    // neither its threads, a wait nor who it runs alongside), whether it is kept on one thread and the systems it
    // waits for; `rest` is every other line, the first without its counts of stages and of systems alongside.
    static Dictionary<string, Scheduled> Systems(string[] outline, List<string> rest)
    {
        var systems = new Dictionary<string, Scheduled>(StringComparer.Ordinal);
        Scheduled system = null;
        foreach (var raw in outline)
        {
            var stage = System.Text.RegularExpressions.Regex.Match(raw, @"^stage\s+\d+\s+(\S+)\s+(\(.*\))\s*$");
            if (stage.Success)
            {
                system = new Scheduled { Kind = stage.Groups[2].Value };
                systems[stage.Groups[1].Value] = system;
                continue;
            }
            string line = raw.Trim();
            if (line.Length == 0)
                continue;
            if (!raw.StartsWith(" ", StringComparison.Ordinal))
                system = null;
            if (system == null)
                rest.Add(System.Text.RegularExpressions.Regex.Replace(line, @", \d+ stages? deep; \d+ can run alongside others\.$", ""));
            else if (line.StartsWith("on one thread", StringComparison.Ordinal))
                system.OneThread = true;
            else if (line.StartsWith("after ", StringComparison.Ordinal))
                system.After.Add(line.Substring("after ".Length));
            else if (!line.StartsWith("alongside ", StringComparison.Ordinal))
                system.Own.Add(line);
        }
        return systems;
    }

    // Whether a schedule is its twin's or narrower, both as outlines: the same systems by name, each of the same
    // kind and taking the same things of its own; none on one thread that the twin's runs across threads; none
    // waiting for a system the twin's doesn't wait for; and the same said of everything else (the handlers, the
    // tasks). Which stage each is in follows from the waits. `why`: the first thing that isn't so.
    static bool Narrower(string[] mine, string[] twin, out string why)
    {
        var restMine = new List<string>();
        var restTwin = new List<string>();
        var a = Systems(mine, restMine);
        var b = Systems(twin, restTwin);
        why = null;
        if (a.Count != b.Count || a.Keys.Any(name => !b.ContainsKey(name)))
            why = "the two don't have the same systems by name";
        else if (!restMine.SequenceEqual(restTwin))
            why = "what is said outside the systems differs";
        foreach (var pair in a)
        {
            if (why != null)
                break;
            var here = pair.Value;
            var there = b[pair.Key];
            if (here.Kind != there.Kind || !here.Own.SequenceEqual(there.Own))
                why = $"`{pair.Key}` takes other things than the twin's";
            else if (here.OneThread && !there.OneThread)
                why = $"`{pair.Key}` is kept on one thread, and the twin's runs across threads";
            else if (here.After.FirstOrDefault(name => !there.After.Contains(name)) is string more)
                why = $"`{pair.Key}` waits for `{more}`, and the twin's doesn't";
        }
        return why == null;
    }

    // Whether two schedules are the same text, the names of the identities' methods aside; `line` is the first that differs.
    static bool SameLines(string[] a, string[] b, LoweringResult result, out int line, out Dictionary<string, string> names)
    {
        names = new Dictionary<string, string>(StringComparer.Ordinal);
        var taken = new Dictionary<string, string>(StringComparer.Ordinal);
        for (line = 0; line < Math.Max(a.Length, b.Length); line++)
        {
            string here = line < a.Length ? a[line] : "<end>", there = line < b.Length ? b[line] : "<end>";
            var x = Words(here);
            var y = Words(there);
            bool same = x.Count == y.Count;
            for (int i = 0; same && i < x.Count; i++)
            {
                if (x[i] == y[i] && !result.IdentityNames.Contains(x[i]))
                    continue;
                // An identity's method is the twin's method of another name, the same one wherever it is named
                same = result.IdentityNames.Contains(x[i]) && (names.TryGetValue(x[i], out var known) ? known == y[i] : !taken.ContainsKey(y[i]));
                if (same)
                {
                    names[x[i]] = y[i];
                    taken[y[i]] = x[i];
                }
            }
            if (!same)
                return false;
        }
        return true;
    }

    // A schedule's line without what a typed reference changes the wording of: what a system reaches through the
    // World is left out (null), a system kept on one thread is said to be with no reason, and a wait names the
    // system waited for with no reason.
    static string Outline(string line)
    {
        string said = line.TrimStart();
        string indent = line.Substring(0, line.Length - said.Length);
        if ((said.StartsWith("reads ", StringComparison.Ordinal) || said.StartsWith("writes ", StringComparison.Ordinal)) && said.EndsWith(", through World", StringComparison.Ordinal))
            return null;
        if (said.StartsWith("on one thread:", StringComparison.Ordinal))
            return indent + "on one thread";
        if (said.StartsWith("after ", StringComparison.Ordinal) && said.IndexOf(':') is int colon && colon > 0)
            return indent + said.Substring(0, colon);
        return line;
    }

    // What a schedule says of each system's threads, a system a line, by name: `Tower_Fire (per entity): across
    // threads: ...`, `Tower_Read (per entity): on one thread: <why>`, and `Count (once)` for one that runs once a
    // tick. A per-entity system the schedule says nothing more of has its entities across threads.
    static string Threads(JsonDocument schedule)
    {
        var lines = new List<string>();
        foreach (var (purr, kind, threads) in Systems(schedule))
            lines.Add(purr + " " + kind + (threads.Length > 0 ? ": " + threads : kind.EndsWith("(per entity)", StringComparison.Ordinal) ? ": across threads" : ""));
        lines.Sort(StringComparer.Ordinal);
        return string.Join("\n", lines) + "\n";
    }

    static IEnumerable<(string Purr, string Kind, string Threads)> Systems(JsonDocument schedule) =>
        schedule.RootElement.GetProperty("systems").EnumerateArray().Where(s => s.GetProperty("kind").GetString() != "(a view)")
            .Select(s => (s.GetProperty("purr").GetString(), s.GetProperty("kind").GetString(), s.GetProperty("threads").GetString()));

    // A line of a schedule as its words: names (a namespace's parts apart), numbers and every other mark.
    static List<string> Words(string line)
    {
        // Where in the lowered text a thing is said (`(game.purr:131)`) is each spelling's own
        // (and a line of it: `Arena.Aim, line 111: not indexed`)
        line = System.Text.RegularExpressions.Regex.Replace(line, @"\([^()\s]*\.purr:\d+(:\d+)?\)", "");
        line = System.Text.RegularExpressions.Regex.Replace(line, @"\bline \d+\b", "line");
        var words = new List<string>();
        for (int i = 0; i < line.Length;)
        {
            if (char.IsWhiteSpace(line[i]))
            {
                i++;
                continue;
            }
            int start = i;
            if (char.IsLetterOrDigit(line[i]) || line[i] == '_')
                while (i < line.Length && (char.IsLetterOrDigit(line[i]) || line[i] == '_'))
                    i++;
            else
                i++;
            words.Add(line.Substring(start, i - start));
        }
        // What a system reads and writes is listed in the order its parameters are written, which says nothing of
        // when it runs: the two lists are compared as sets
        if (words.Count > 1 && (words[0] == "reads" || words[0] == "writes"))
            words = new[] { words[0] }.Concat(words.Skip(1).Where(w => w != ",").OrderBy(w => w, StringComparer.Ordinal)).ToList();
        return words;
    }

    // What purrc says of the Purr's schedule (`--schedule`), or null after saying why it gave none.
    static string Schedule(string purrc, LoweringResult result, string assetRoot, List<string> purr) => Asked(purrc, result, assetRoot, purr, "--schedule", false);

    // ...and as the file an editor reads (`--schedule-json`), with the lowering's map and hints beside the Purr
    static JsonDocument ScheduleFile(string purrc, LoweringResult result, string assetRoot, List<string> purr, bool quiet = false)
    {
        var json = Asked(purrc, result, assetRoot, purr, "--schedule-json", true, quiet);
        return json == null ? null : JsonDocument.Parse(json);
    }

    static string Asked(string purrc, LoweringResult result, string assetRoot, List<string> purr, string option, bool mapped, bool quiet = false)
    {
        var dir = Path.Combine(Path.GetTempPath(), "purr-cs-" + Guid.NewGuid().ToString("N"));
        Directory.CreateDirectory(dir);
        string source = assetRoot != null ? Path.Combine(Path.GetFullPath(assetRoot), ".purr-cs-" + Guid.NewGuid().ToString("N") + ".purr") : Path.Combine(dir, "game.purr");
        try
        {
            File.WriteAllText(source, result.Purr);
            if (mapped)
            {
                string named(string path) => path.Replace('\\', '/');
                File.WriteAllText(source + ".map", LineMap.Of(result, HostId, named));
                File.WriteAllText(source + ".hints", result.ThreadHints(named));
                if (result.Identities(named) is string identities)
                    File.WriteAllText(Path.ChangeExtension(source, ".identities.json"), identities);
            }
            var arguments = new[] { source }.Concat(purr ?? new List<string>()).Concat(new[] { option, "--name", "game" })
                .ToArray();
            for (int i = 0; i < arguments.Length; i++) // (A name is no path, whatever folder is beside it)
                if ((i == 0 || arguments[i - 1] is not ("--package" or "--name")) && (Directory.Exists(arguments[i]) || File.Exists(arguments[i])))
                    arguments[i] = Path.GetFullPath(arguments[i]);
            var schedule = Run(purrc, arguments, out var said);
            if (schedule == null && !quiet) // (what stops the Purr is said where it is compiled)
            {
                Console.Error.WriteLine("purr-cs: purrc gave no schedule:");
                Console.Error.WriteLine(said.TrimEnd());
            }
            return schedule;
        }
        finally
        {
            Directory.Delete(dir, true);
            foreach (var file in new[] { source, source + ".map", source + ".hints", Path.ChangeExtension(source, ".identities.json") })
                if (assetRoot != null && File.Exists(file))
                    File.Delete(file);
        }
    }

    // C# preview (C# 11+ for generic attributes `[On<T>]`, `[Before<T>]`, `[After<T>]`), unless a csc.rsp beside the
    // sources says another `-langversion:<v>`.
    static LanguageVersion Version(IEnumerable<string> sources)
    {
        foreach (var dir in sources.Select(Path.GetDirectoryName).Distinct())
        {
            var rsp = Path.Combine(dir, "csc.rsp");
            if (!File.Exists(rsp))
                continue;
            foreach (var word in File.ReadAllText(rsp).Split(new[] { ' ', '\n', '\r', '\t' }, StringSplitOptions.RemoveEmptyEntries))
                if (word.StartsWith("-langversion:", StringComparison.OrdinalIgnoreCase)
                    && LanguageVersionFacts.TryParse(word.Substring("-langversion:".Length), out var version))
                    return version;
        }
        return LanguageVersion.Preview;
    }

    // purrc's arguments for --purr's files: a game's .purr files, then each package's (a folder whose purr.packages
    // says `package <Name>`, or a file in one) after `--package <Name>`, as a game names them. A folder's own .purr
    // files, not its subfolders'. Null after saying what's wrong.
    static List<string> PurrArguments(IEnumerable<string> paths)
    {
        var plain = new List<string>();
        var packages = new SortedDictionary<string, List<string>>(StringComparer.Ordinal);
        foreach (var path in paths)
        {
            string folder;
            IEnumerable<string> files;
            if (Directory.Exists(path))
            {
                folder = path;
                files = Directory.GetFiles(path, "*.purr").OrderBy(f => f, StringComparer.Ordinal);
            }
            else if (File.Exists(path))
            {
                folder = Path.GetDirectoryName(Path.GetFullPath(path));
                files = new[] { path };
            }
            else
            {
                Console.Error.WriteLine($"purr-cs: no Purr file or folder `{path}`");
                return null;
            }
            files = files.Select(Path.GetFullPath); // Here, where a file is known from a package's name (`Godot`, a folder beside)
            string package = null;
            var list = Path.Combine(folder, "purr.packages");
            if (File.Exists(list))
                foreach (var line in File.ReadAllLines(list))
                {
                    var words = line.Trim().Split(new[] { ' ', '\t' }, StringSplitOptions.RemoveEmptyEntries);
                    if (words.Length == 2 && words[0] == "package")
                        package = words[1];
                }
            if (package == null)
                plain.AddRange(files);
            else
            {
                if (!packages.TryGetValue(package, out var of))
                    packages[package] = of = new List<string>();
                of.AddRange(files);
            }
        }
        var result = new List<string>(plain);
        foreach (var package in packages)
        {
            result.Add("--package");
            result.Add(package.Key);
            result.AddRange(package.Value);
        }
        return result;
    }

    // Runs a program and gives what it printed, or null where it failed (with what it said in `said`).
    static string Run(string program, IEnumerable<string> arguments, out string said)
    {
        var start = new System.Diagnostics.ProcessStartInfo(Path.GetFullPath(program))
        {
            RedirectStandardOutput = true,
            RedirectStandardError = true,
            UseShellExecute = false,
        };
        foreach (var a in arguments)
            start.ArgumentList.Add(a);
        using var process = System.Diagnostics.Process.Start(start);
        var error = process.StandardError.ReadToEndAsync();
        var output = process.StandardOutput.ReadToEnd();
        process.WaitForExit();
        said = error.Result;
        return process.ExitCode == 0 ? output : null;
    }

    // --purrc: the Purr written must compile, with no warning either (purr_add_game refuses unexpected ones).
    // With `--root <folder>`, the Purr is compiled from that folder, where its assets' paths start; `purr`, --purr's
    // files, are compiled with it.
    // With `refused`, purrc's errors are gathered instead of said, each as `<File.cs>(<line>): <message>`: the C#
    // line that wrote the Purr line, and what purrc says of it.
    static bool Compile(string purrc, LoweringResult result, string assetRoot, List<string> purr, List<string> refused = null, bool warned = false)
    {
        var dir = Path.Combine(Path.GetTempPath(), "purr-cs-" + Guid.NewGuid().ToString("N"));
        Directory.CreateDirectory(dir);
        string placed = null;
        try
        {
            var source = Path.Combine(dir, "game.purr");
            if (assetRoot != null)
                source = placed = Path.Combine(Path.GetFullPath(assetRoot), ".purr-cs-" + Guid.NewGuid().ToString("N") + ".purr");
            File.WriteAllText(source, result.Purr);
            // (whose Purr it is, and no line of it: what is wrong is said at the Purr's, and again at the C#'s below)
            if (godotHost && assetRoot == null)
                File.WriteAllText(source + ".map", "host\t" + HostId + "\n");
            // The game's other assemblies (--reference), each one's Purr a file beside this one's
            var others = new List<string>();
            foreach (var (name, text) in referencedPurr)
            {
                others.Add(Path.Combine(dir, name + ".purr"));
                File.WriteAllText(others[others.Count - 1], text);
            }
            var start = new System.Diagnostics.ProcessStartInfo(Path.GetFullPath(purrc))
            {
                RedirectStandardOutput = true,
                RedirectStandardError = true,
                UseShellExecute = false,
            };
            foreach (var a in new[] { source }.Concat(others).Concat(purr ?? new List<string>()).Concat(new[] { "-o", dir, "--name", "game", "--no-line" }))
                start.ArgumentList.Add(a);
            using var process = System.Diagnostics.Process.Start(start);
            // Both read at once: purrc writing more errors than a pipe holds would wait for this to read them, while
            // this waited for its output to end
            var errors = process.StandardError.ReadToEndAsync();
            var said = process.StandardOutput.ReadToEnd();
            process.WaitForExit();
            said += errors.Result;
            // What is [Dev] is left out of that build: a game that has any is compiled as a development build too
            // (`warned`: what it only warns of is fine)
            if (process.ExitCode == 0 && (warned || said.Trim().Length == 0))
                return refused != null || (purr != null && purr.Contains("--dev"))
                    || !System.Text.RegularExpressions.Regex.IsMatch(result.Purr, @"^\s*(\[.*\] )?dev ", System.Text.RegularExpressions.RegexOptions.Multiline)
                    || Compile(purrc, result, assetRoot, (purr ?? new List<string>()).Append("--dev").ToList());
            if (refused == null)
                Console.Error.WriteLine("purr-cs: purrc didn't take the Purr written (" + source + "):");
            foreach (var line in said.TrimEnd().Split('\n'))
            {
                if (refused == null)
                    Console.Error.WriteLine(line.TrimEnd('\r'));
                // `<file>.purr:161:40: error: ...` is said again at the C# that wrote line 161.
                var at = line.IndexOf(".purr:", StringComparison.Ordinal);
                if (at < 0)
                    continue;
                var parts = line.Substring(at + 6).Split(':');
                if (parts.Length > 1 && int.TryParse(parts[0], out var purrLine) && result.SourceOf(purrLine) is Location from)
                {
                    var span = from.GetLineSpan();
                    if (refused == null)
                        Console.Error.WriteLine($"  from {span.Path}({span.StartLinePosition.Line + 1},{span.StartLinePosition.Character + 1})");
                    else if (parts.Length > 3 && parts[2].Trim() == "error")
                        refused.Add($"{Path.GetFileName(span.Path)}({span.StartLinePosition.Line + 1}): {string.Join(":", parts.Skip(3)).Trim()}");
                }
            }
            return false;
        }
        finally
        {
            if (Environment.GetEnvironmentVariable("PURR_CS_KEEP") == null)
            {
                Directory.Delete(dir, true);
                if (placed != null && File.Exists(placed))
                    File.Delete(placed);
            }
        }
    }

    // --expect-errors: every line ending in `// expect: <ID>` must get exactly that diagnostic, and no other line any.
    // A line that gets two says both, `// expect: <ID> <ID>`. The messages are printed, as they're what's being
    // reviewed. Two things of the messages are held too. No message speaks Purr to someone writing C# in Unity: not its
    // name, and not its words for what C# names by an attribute (PurrWords). And where the folder has a `says.expected`,
    // each of its lines, `<ID> <text>`, is a diagnostic of that id whose message has that text: what a message advises,
    // where the advice is the point.
    static readonly System.Text.RegularExpressions.Regex PurrWords = new System.Text.RegularExpressions.Regex(
        @"(?<![A-Za-z.])Purr(?![A-Za-z])|\.purr\b|\blower(s|ed|ing)\b|\bmatch code\b|\bhandlers?\b|\bsystems?\b");

    // What a message says in its own words. PCS0038 quotes the names it refuses, which are the language's words
    // (`system`): what is between backticks there is the developer's own name, and no word of the message's.
    static string Prose(LoweringDiagnostic d)
    {
        string text = d.Summary == d.Message ? d.Message : d.Summary + " " + d.Message;
        return d.Id == "PCS0038" ? System.Text.RegularExpressions.Regex.Replace(text, "`[^`]*`", "``") : text;
    }

    static int CheckErrors(IEnumerable<SyntaxTree> trees, IReadOnlyList<LoweringDiagnostic> diagnostics, string home)
    {
        var expected = new HashSet<string>();
        foreach (var tree in trees)
        {
            var lines = tree.GetText().Lines;
            foreach (var line in lines)
            {
                var text = line.ToString();
                int at = text.IndexOf("// expect: ", StringComparison.Ordinal);
                if (at >= 0)
                    foreach (var id in text.Substring(at + 11).Split(new[] { ' ' }, StringSplitOptions.RemoveEmptyEntries))
                        expected.Add($"{tree.FilePath}:{line.LineNumber + 1}:{id}");
            }
        }
        var got = new HashSet<string>();
        var saying = new Dictionary<string, string>();
        foreach (var d in diagnostics)
        {
            var span = d.Location.GetLineSpan();
            string at = $"{span.Path}:{span.StartLinePosition.Line + 1}:{d.Id}";
            got.Add(at);
            saying[at] = d.Summary;
            Console.Out.WriteLine(d.ToString());
        }
        bool ok = true;
        foreach (var missing in expected.Except(got).OrderBy(s => s, StringComparer.Ordinal))
        {
            Console.Error.WriteLine($"purr-cs: expected and not reported: {missing}");
            ok = false;
        }
        foreach (var extra in got.Except(expected).OrderBy(s => s, StringComparer.Ordinal))
        {
            Console.Error.WriteLine($"purr-cs: reported and not expected: {extra} {saying[extra]}");
            ok = false;
        }
        foreach (var d in diagnostics.Where(d => d.Id == "PCS0017" && d.Summary.Length > 160))
        {
            Console.Error.WriteLine($"purr-cs: keep the parameter error focused on the fix: {d}");
            ok = false;
        }
        // One refusal is said once: the same words at the same place twice is the lowering going through a node twice
        foreach (var twice in diagnostics.GroupBy(d => d.ToString(), StringComparer.Ordinal).Where(g => g.Count() > 1))
        {
            Console.Error.WriteLine($"purr-cs: said {twice.Count()} times: {twice.Key}");
            ok = false;
        }
        foreach (var d in diagnostics.Where(d => PurrWords.IsMatch(Prose(d))))
        {
            Console.Error.WriteLine($"purr-cs: {d.Id} speaks Purr (`{PurrWords.Match(Prose(d)).Value}`) to someone writing C#: {d.Message}");
            ok = false;
        }
        var says = home == null ? null : Path.Combine(home, "says.expected");
        if (says != null && File.Exists(says))
            foreach (var line in File.ReadAllLines(says).Select(l => l.Trim()).Where(l => l.Length > 0 && !l.StartsWith("#", StringComparison.Ordinal)))
            {
                int space = line.IndexOf(' ');
                string id = space < 0 ? line : line.Substring(0, space), text = space < 0 ? "" : line.Substring(space + 1);
                // `a >> b`: parts of one message, in their order (whose message it is, then what it advises)
                var parts = text.Split(new[] { " >> " }, StringSplitOptions.None);
                bool Says(string message)
                {
                    int from = 0;
                    foreach (var part in parts)
                    {
                        int at = message.IndexOf(part, from, StringComparison.Ordinal);
                        if (at < 0)
                            return false;
                        from = at + part.Length;
                    }
                    return true;
                }
                if (!diagnostics.Any(d => d.Id == id && Says(d.Message)))
                {
                    Console.Error.WriteLine($"purr-cs: says.expected: no {id} says `{text}`");
                    ok = false;
                }
            }
        return ok ? 0 : 1;
    }

    static readonly HashSet<string> HostAssemblies = new HashSet<string>(StringComparer.OrdinalIgnoreCase)
    {
        "PurrNet.Cheetah.Api.dll", "UnityEngine.CoreModule.dll", "Unity.Mathematics.dll",
        "PurrNet.Cheetah.Godot.Api.dll", "GodotSharp.dll", "PurrNet.Runtime.dll", "PurrNet.Cheetah.Runtime.dll",
    };

    // The runtime's own assemblies, and Purr's API and the UnityEngine, Unity.Mathematics, PurrNet and runner stand-ins
    // beside this program.
    static IEnumerable<MetadataReference> References()
    {
        var platform = ((string)AppContext.GetData("TRUSTED_PLATFORM_ASSEMBLIES")).Split(Path.PathSeparator);
        foreach (var path in platform)
            if (!HostAssemblies.Contains(Path.GetFileName(path)))
                yield return MetadataReference.CreateFromFile(path);
        var here = AppContext.BaseDirectory;
        yield return MetadataReference.CreateFromFile(Path.Combine(here, "PurrNet.Cheetah.Api.dll"));
        yield return MetadataReference.CreateFromFile(Path.Combine(here, "UnityEngine.CoreModule.dll"));
        yield return MetadataReference.CreateFromFile(Path.Combine(here, "Unity.Mathematics.dll"));
        yield return MetadataReference.CreateFromFile(Path.Combine(here, "PurrNet.Runtime.dll"));
        // The package's runner, which plain C# names (a menu, a test): RuntimeStubs
        yield return MetadataReference.CreateFromFile(Path.Combine(here, "PurrNet.Cheetah.Runtime.dll"));
    }

    // Godot's API supplies PlayerID. Unity's PurrNet.Runtime would introduce a second one.
    static IEnumerable<MetadataReference> GodotReferences()
    {
        var platform = ((string)AppContext.GetData("TRUSTED_PLATFORM_ASSEMBLIES")).Split(Path.PathSeparator);
        foreach (var path in platform)
            if (!HostAssemblies.Contains(Path.GetFileName(path)))
                yield return MetadataReference.CreateFromFile(path);
        var here = AppContext.BaseDirectory;
        string api = !string.IsNullOrEmpty(godotApiPath) && File.Exists(godotApiPath)
            ? godotApiPath
            : Path.Combine(here, "PurrNet.Cheetah.Godot.Api.dll");
        string sharp = !string.IsNullOrEmpty(godotSharpPath) && File.Exists(godotSharpPath)
            ? godotSharpPath
            : Path.Combine(here, "GodotSharp.dll");
        yield return MetadataReference.CreateFromFile(api);
        yield return MetadataReference.CreateFromFile(sharp);
    }
}
