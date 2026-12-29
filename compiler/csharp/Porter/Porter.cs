// The porter: a MonoBehaviour a developer chose made a simulated class, the way the lowering's own advice says, shown
// before anything is written. It takes the scripts (and the others of their assembly, which it compiles beside them
// and doesn't change) and gives back each file's new bytes, what was changed and why, and what is left, in the
// lowering's words. It writes nothing itself: `purr port` and Unity's window show it and write it on the developer's
// word (compiler/csharp/Porter/Tool, unity/dev.purrnet.cheetah/Editor/PurrPort.cs).
//
// It knows nothing the lowering doesn't. Which of Unity's messages are the simulation's, and under which mark, it asks
// (Lowerer.MarkFor, MarkSaid); what else to change it reads from the lowering's diagnostics, and changes it with the
// quick fixes that already exist (CodeFixes/FixOffers.cs). Its steps:
//   1. `MonoBehaviour` becomes `SimulatedIdentity` for the classes chosen and the classes under them, with
//      `using PurrNet.Cheetah;`; a name C# then finds in two namespaces keeps what it meant (the CS0104 fix).
//   2. Unity's messages the simulation runs are marked as they are named ([Simulate] Update, [On<Events.EarlySpawned>] Awake...). One the
//      lowering refuses marked (PCS0519) is left as written, and said. One of a class one object of which is the
//      match's, that changes the match only by calling the class's methods when a key or a button goes down, is left
//      plain C#, and those methods are made commands in step 4 (Porter.Plain.cs).
//   3. `partial` where PCS0540 asks for it.
//   4. With all that in, worked out again over the scripts together: a method that changes simulation state and that
//      nothing the simulation runs reaches (a button's, a UI script's) is made a [Command], where the lowering takes
//      it as written. This changes who runs the code, and is said apart.
//   5. The other fixes that keep what the script means (Keeps, below), and Unity's NavMeshAgent made the match's
//      (Porter.Agents.cs). Those that may not are offered, not applied.
//   6. From 2 again until nothing changes, a few times at most. A script left alone as presentation that the lowering
//      finds changing the match is made simulated, and the port planned again (Promote).

using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using Microsoft.CodeAnalysis;
using Microsoft.CodeAnalysis.CSharp;
using Microsoft.CodeAnalysis.CSharp.Syntax;
using Microsoft.CodeAnalysis.Text;
using PurrNet.Cheetah.CSharp.CodeFixes;

namespace PurrNet.Cheetah.CSharp.Porting
{
    // A file of the request: its path as the developer named it or as it was found, its bytes, and whether it was
    // chosen (ported) or is only the assembly's other code (compiled beside, never changed)
    public sealed class PortSource
    {
        public PortSource(string path, byte[] bytes, bool chosen, bool named)
        {
            Path = path;
            Bytes = bytes;
            Chosen = chosen;
            Named = named;
        }

        public string Path { get; }
        public byte[] Bytes { get; }
        public bool Chosen { get; }
        public bool Named { get; }  // Named by itself: ported even where it looks like presentation
    }

    public sealed class PortRequest
    {
        public List<PortSource> Sources = new List<PortSource>();
        public List<MetadataReference> References = new List<MetadataReference>();
        public CSharpParseOptions Parse = new CSharpParseOptions(LanguageVersion.Preview);
        public CSharpCompilationOptions Options = Porter.DefaultOptions;  // As the assembly is compiled (`-unsafe`)
        public string Assembly = "Assembly-CSharp";
        public string Root;            // The folder files are ordered from (Lowerer.Order), as the lowering's root
        public bool InProject;         // A Unity project's assembly, as Unity's compile lowers it
        public string InputManager;    // The project's Input Manager's text, which the lowering reads names from
    }

    // One thing the porter did: where (a line of the file as ported), the step, what, why, and whether it changes who
    // runs the code (a command)
    public sealed class PortChange
    {
        public int Line;
        public string Step;           // "simulated", "under", "using", "names", "mark", "partial", "command", "fix", "view"
        public string What;
        public string Why;
        public bool ChangesWhoRuns;
    }

    public sealed class PortFile
    {
        public string Path;
        public byte[] Before;
        public byte[] After;
        public string LeftAlone;     // Why nothing of it was ported, or null
        public string BroughtIn;     // Why a file nobody chose is ported too, or null
        public List<PortChange> Changes = new List<PortChange>();
        public bool Changed => !Before.SequenceEqual(After);
    }

    // What the lowering still refuses: a refusal with its advice, said once for the lines one cause refuses
    public sealed class PortLeft
    {
        public string Path;
        public List<int> Lines = new List<int>();
        public string Id;
        public string Message;
        public string Cause;          // The method one cause names (`Swap`), where several lines share it; else null
    }

    // A fix the lowering offers that the porter doesn't apply, and why
    public sealed class PortOffer
    {
        public string Path;
        public int Line;
        public string Id;
        public string Title;
        public string Why;
    }

    public sealed class PortResult
    {
        public List<PortFile> Files = new List<PortFile>();
        public List<PortLeft> Left = new List<PortLeft>();
        public List<PortOffer> Offered = new List<PortOffer>();
        public List<PortLeft> CSharpErrors = new List<PortLeft>();  // C#'s own errors the port couldn't mend: the lowering wasn't asked
        public string Stopped;       // Why the port stopped with fixes still asked (its rounds' bound), or null
        public int Lowerings;

        public bool Changed => Files.Any(f => f.Changed);
        public bool AnythingLeft => Left.Count > 0 || CSharpErrors.Count > 0 || Stopped != null;
    }

    public static partial class Porter
    {
        // How many times the steps may run again in a pass (step 6). A pass starts over each time it learns a mark or
        // a command the lowering refuses, and needs no bound of its own: each start learns one more of a script's
        // methods, which are so many
        const int Rounds = 8;

        public static PortResult Port(PortRequest request)
        {
            var files = request.Sources.Select(s => PortText.Read(s.Path, s.Bytes)).ToList();
            for (int i = 0; i < files.Count; i++)
            {
                files[i].Chosen = request.Sources[i].Chosen;
                files[i].Named = request.Sources[i].Named;
                files[i].Apart = PortText.InEditorFolder(files[i].Path);
            }
            var result = new PortResult();
            var promoted = new Dictionary<string, string>(StringComparer.Ordinal);   // A script that looks like presentation found changing the match: why
            var plainRefused = new Dictionary<string, string>(StringComparer.Ordinal);   // A message kept plain whose commands the lowering refused: why it is marked
            var plan = Plan(request, files, result, promoted, plainRefused);
            var refusedMarks = new Dictionary<string, string>();     // A method's key -> the lowering's words
            var refusedCommands = new Dictionary<string, string>();
            var asks = new HashSet<string>();
            var players = new HashSet<string>(StringComparer.Ordinal);
            Pass pass;
            for (bool again = true; again;)
            {
                foreach (var file in files)
                    file.Text = file.Original;
                int before = promoted.Count;
                pass = new Pass(request, files, plan, refusedMarks, refusedCommands, asks, promoted, players, result);
                again = pass.Run();
                // A pass that found a script that looks like presentation changing the match, or a command a message kept
                // plain asks for refused, is planned again: the script made simulated, the message marked as any
                foreach (var plain in plan.PlainMessages.Where(p => !plainRefused.ContainsKey(p.Key)))
                {
                    var refused = plain.Value.Calls.Where(c => refusedCommands.ContainsKey(plain.Key.Substring(0, plain.Key.LastIndexOf('.')) + "." + c)).ToList();
                    if (refused.Count > 0)
                        plainRefused[plain.Key] = $"it reads only the host's {plain.Value.Device}, because the object is shared by the match. It can't stay plain C#, because {string.Join(" and ", refused.Select(c => $"`{c}`"))} can't be a command (see below).";
                }
                if (promoted.Count > before || plan.PlainMessages.Keys.Any(plainRefused.ContainsKey))
                {
                    foreach (var file in files)
                        file.Text = file.Original;
                    plan = Plan(request, files, result, promoted, plainRefused);
                    again = true;
                }
                if (!again)
                    pass.Finish();
            }
            return result;
        }
    }
}
