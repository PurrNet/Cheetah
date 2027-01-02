// Game C# in, Purr out. The C# has compiled already (its errors are C#'s); this walks its syntax with the semantic
// model and writes the same game in Purr, or says, at the C# line, what can't be lowered and what to write instead.
// Split by what it lowers:
// Declarations (data), Code (systems, handlers, views, commands, functions), Statements, Expressions,
// Library (.NET's and Purr's own calls), Unity (UnityEngine and Unity.Mathematics) and Types. A simulated identity (a
// class that is a component and the code of the entities that have it) is Identity (the class, its methods, what is
// written for Unity's side), Identity.Facts (what each method needs of its entity) and Identity.Code (its expressions).

using System;
using System.Collections.Generic;
using System.Linq;
using System.Text;
using Microsoft.CodeAnalysis;
using Microsoft.CodeAnalysis.CSharp;
using Microsoft.CodeAnalysis.CSharp.Syntax;

namespace PurrNet.Cheetah.CSharp
{
    public sealed class LoweringDiagnostic
    {
        public LoweringDiagnostic(Location location, string id, string message, string summary = null)
        {
            Location = location;
            Id = id;
            Message = message;
            Summary = summary ?? message;
        }

        public Location Location { get; }
        public string Id { get; }
        // The complete explanation also drives the porter's and IDE's fixes.
        public string Message { get; }
        // The text shown at the source location. A short error needs only one string.
        public string Summary { get; }

        // For a hint that says code is kept on one thread: the methods it is about, by their names in the schedule
        // (a method the simulation runs, or every one that reaches a method it calls). Null for any other
        // diagnostic. Whoever has the schedule holds the hint to it (Lowerer.Identity.Threads.cs).
        public IReadOnlyList<string> OneThread { get; internal set; }

        // ...and, where only the whole game decides it, the words the schedule's reason for one of those methods
        // begins with where the hint is true (`on one thread: it changes Transform ...`): it is said only where the
        // schedule says them. Null for a hint the C# alone decides.
        public string Asks { get; internal set; }
        public bool AsksSchedule => Asks != null;

        // A hint (PCS0900 to PCS0998, and the warnings below) says what the code costs and what to write instead; the code lowers as it is.
        public bool IsHint => IsHintId(Id);

        public static bool IsHintId(string id) => IsWarningId(id) ||
            id != null && id.Length == 7 && id.StartsWith("PCS09", StringComparison.Ordinal) && id != "PCS0999";

        // ...and one that is a warning: the code lowers as it is, and won't do what it reads as (a simulated object turned
        // off, moved or made on this machine only: Identity.Active.Plain, Identity.Moved.Plain; a value of the match's that plain C# never gets: Identity.Unshown;
        // text of a value whose own `ToString` the match can't run: Text.Own; a callback Godot never calls here: Godot)
        public bool IsWarning => IsWarningId(Id);

        public static bool IsWarningId(string id) => id is "PCS0944" or "PCS0946" or "PCS0947" or "PCS0948" or Lowerer.UnshownId;

        public override string ToString()
        {
            var span = Location.GetLineSpan();
            return $"{span.Path}({span.StartLinePosition.Line + 1},{span.StartLinePosition.Character + 1}): {(IsWarning ? "warning" : IsHint ? "hint" : "error")} {Id}: {Summary}";
        }
    }

    public sealed class LoweringResult
    {
        public LoweringResult(string purr, IReadOnlyList<LoweringDiagnostic> diagnostics, IReadOnlyDictionary<int, Location> sources,
            IReadOnlyCollection<string> identityNames = null, Func<Func<string, string>, string> identities = null, bool hasCSharpError = false,
            IReadOnlyDictionary<string, string> classNames = null, IReadOnlyDictionary<string, string> saidNames = null,
            bool godotUsesPhysics = false, bool godotIs2D = false, Func<Func<string, string>, string> godotPrefabs = null, string godotScreen = null, string godotActions = null, string godotPlaces = null,
            IReadOnlyList<KeyValuePair<Location, string>> nothing = null)
        {
            GodotPlaces = godotPlaces;
            Nothing = nothing ?? Array.Empty<KeyValuePair<Location, string>>();
            GodotScreen = godotScreen;
            GodotActions = godotActions;
            Purr = purr;
            Diagnostics = diagnostics;
            Sources = sources;
            IdentityNames = identityNames ?? new string[0];
            ClassNames = classNames ?? new Dictionary<string, string>();
            SaidNames = saidNames ?? new Dictionary<string, string>();
            this.identities = identities;
            HasCSharpError = hasCSharpError;
            GodotUsesPhysics = godotUsesPhysics;
            GodotIs2D = godotIs2D;
            this.godotPrefabs = godotPrefabs;
        }

        public bool GodotUsesPhysics { get; }
        public bool GodotIs2D { get; }
        readonly Func<Func<string, string>, string> godotPrefabs;

        // What godot.json says of the scenes the match instantiates, as JSON keys (Lowerer.Godot.Prefabs, GodotPrefabsFile); null
        // where the lowering failed. `path`: a C# file's, as the file says it
        public string GodotPrefabs(Func<string, string> path) => godotPrefabs?.Invoke(path);

        // godot.json's "screen", as JSON: what the runner works out of the player's camera and pointer each frame for
        // the simulated code that reads them (Lowerer.Identity.Screen.Godot); null where it reads none
        public string GodotScreen { get; }

        // ...and its "actions": what the runner asks Godot's Input each frame for the code that reads the Input Map's
        // (Lowerer.Godot.InputMap); null where it reads none
        public string GodotActions { get; }

        // The classes whose nodes' places on what they're under the match's code asks for, as JSON keys of the manifest
        // (Lowerer.Godot.Plain)
        public string GodotPlaces { get; }

        readonly Func<Func<string, string>, string> identities;

        public string Purr { get; }
        public IReadOnlyList<LoweringDiagnostic> Diagnostics { get; }
        public bool HasCSharpError { get; }

        // What stops the code from lowering: every diagnostic that is no hint, or a C# error in a reached declaration.
        public bool Failed => HasCSharpError || Diagnostics.Any(d => !d.IsHint);

        // The Purr names written for simulated identities' methods (`Ball_Bounce`), which a static method's twin
        // has under a name of its own: what a comparison of the two leaves aside.
        public IReadOnlyCollection<string> IdentityNames { get; }

        // ...and those of every other class's and struct's static methods (`Rules_Setup`), each with its C# name (`Setup`)
        public IReadOnlyDictionary<string, string> ClassNames { get; }

        // The lowering's own functions and fields that stand for C# the developer wrote (`UnityRigidbodyOn`), each with
        // that C# (`GetComponent<Rigidbody>()`)
        public IReadOnlyDictionary<string, string> SaidNames { get; }

        // What Unity's side needs of each simulated identity: the text of `<assembly>.identities.json`,
        // or null where the code doesn't lower. `path` gives a C#
        // file's path as the file names it.
        public string Identities(Func<string, string> path = null) => identities == null ? null : identities(path ?? (p => p.Replace('\\', '/')));

        // The text of `<assembly>.purr.hints`: each hint that says a method is kept on one thread, a line:
        // `says or asks<TAB>ID<TAB>C# path<TAB>line<TAB>column<TAB>the methods it is about, by their names in the
        // schedule, a comma between<TAB>the reason's first words<TAB>the message`. "says" was reported to the
        // compile, and its reason is empty; "asks" was not, being true only where the schedule's line for one of its
        // methods has `on one thread: ` and then those words. Empty where there is none. `path` gives a C# file's
        // path as the file names it.
        public string ThreadHints(Func<string, string> path = null)
        {
            path = path ?? (p => p.Replace('\\', '/'));
            var text = new System.Text.StringBuilder();
            foreach (var d in Diagnostics.Where(d => d.OneThread != null))
            {
                var span = d.Location.GetLineSpan();
                text.Append(d.AsksSchedule ? "asks" : "says").Append('\t').Append(d.Id).Append('\t').Append(span.Path == null ? "" : path(span.Path)).Append('\t')
                    .Append(span.StartLinePosition.Line + 1).Append('\t').Append(span.StartLinePosition.Character + 1).Append('\t')
                    .Append(string.Join(",", d.OneThread)).Append('\t').Append(d.Asks ?? "").Append('\t')
                    .Append(d.Message.Replace('\t', ' ').Replace('\n', ' ')).Append('\n');
            }
            return text.ToString();
        }

        // The C# each line of the Purr came from, by the Purr's line number (1-based): so what purrc says of a line
        // is said of the C# that wrote it. Null at the first line after the game's own code: what follows (the
        // functions written once for every call, the declarations) no line of C# wrote.
        public IReadOnlyDictionary<int, Location> Sources { get; }

        // Each statement of the simulated code that gave no Purr, and why it is right to (Lowerer.Lost.cs)
        public IReadOnlyList<KeyValuePair<Location, string>> Nothing { get; }

        // The C# a Purr line came from: its own, or the nearest line before it that has one; null where none did.
        public Location SourceOf(int purrLine)
        {
            for (int line = purrLine; line > 0; line--)
                if (Sources.TryGetValue(line, out var location))
                    return location;
            return null;
        }
    }

    public sealed partial class Lowerer
    {
        readonly Compilation compilation;
        readonly List<LoweringDiagnostic> diagnostics = new List<LoweringDiagnostic>(); // (added to by Say and taken from by Unsay alone)

        // How many of them are errors: a hint, which there may be of the same line, is none
        int Refusals;

        // ...and the hints, by where they are
        readonly Dictionary<(string Id, SyntaxTree Tree, int At), List<LoweringDiagnostic>> hintsAt = new Dictionary<(string, SyntaxTree, int), List<LoweringDiagnostic>>();

        static (string, SyntaxTree, int) HintAt(string id, Location location) => (id, location.SourceTree, location.SourceSpan.Start);

        void Say(LoweringDiagnostic said)
        {
            diagnostics.Add(said);
            if (!said.IsHint)
                Refusals++;
            else if (said.Location != null)
            {
                if (!hintsAt.TryGetValue(HintAt(said.Id, said.Location), out var list))
                    hintsAt[HintAt(said.Id, said.Location)] = list = new List<LoweringDiagnostic>();
                list.Add(said);
            }
        }

        // Those said since there were `count` are not
        void Unsay(int count)
        {
            for (int i = count; i < diagnostics.Count; i++)
                if (!diagnostics[i].IsHint)
                    Refusals--;
                else if (diagnostics[i].Location != null)
                    hintsAt[HintAt(diagnostics[i].Id, diagnostics[i].Location)].Remove(diagnostics[i]);
            diagnostics.RemoveRange(count, diagnostics.Count - count);
        }

        // What's written, by Purr namespace ("" is the global one), in the order namespaces were first written to.
        readonly Dictionary<string, StringBuilder> spaces = new Dictionary<string, StringBuilder>();
        readonly List<string> spaceOrder = new List<string>();
        StringBuilder output;
        string space = "";

        // Unity's behavior kept where it differs from Purr's built-ins: written once, after everything else.
        readonly SortedDictionary<string, string> helpers = new SortedDictionary<string, string>(StringComparer.Ordinal);

        // Declarations lowered because lowered code reaches them: functions, plain structs, enums and constants.
        readonly Queue<ISymbol> pending = new Queue<ISymbol>();
        readonly HashSet<ISymbol> queued = new HashSet<ISymbol>(SymbolEqualityComparer.Default);

        // Each lowered name, by namespace, so two C# classes' members that land on one Purr name are reported.
        readonly Dictionary<string, ISymbol> names = new Dictionary<string, ISymbol>();

        CachedModel model;

        // The C# is one assembly of a Unity project: what every assembly's text shares (the tags' declarations,
        // Identity.Tags) is the build's to write, once
        readonly bool inProject;
        readonly string inputManager; // A folder's ProjectSettings/InputManager.asset, its text, or null (Identity.Axes); a Godot project's project.godot (Godot.InputMap)
        // When set (by PurrAnalyzer, which checked parse/declaration diagnostics globally and body diagnostics only on
        // simulated trees), any reached member in another tree has its span checked for C# errors before lowering.
        readonly HashSet<string> checkedTreePaths;
        // ...each asked beside the lowering, which writes on: what it made of code with an error is dropped
        readonly List<System.Threading.Tasks.Task<bool>> reachedErrors = new List<System.Threading.Tasks.Task<bool>>();
        bool ReachedErrors() => reachedErrors.Any(asked => asked.GetAwaiter().GetResult());

        Lowerer(Compilation compilation, string root, bool inProject, string inputManager = null, HashSet<string> checkedTreePaths = null,
            Dictionary<SyntaxTree, CachedModel> models = null)
        {
            this.compilation = compilation;
            this.host = DetectHost(compilation);
            this.inProject = inProject;
            this.inputManager = inputManager;
            this.checkedTreePaths = checkedTreePaths;
            this.models = models ?? new Dictionary<SyntaxTree, CachedModel>();
            SayCopies = HasObjects(compilation);
            trees = InOrder(compilation.SyntaxTrees, root);
        }

        // `root` is the project's folder, which the files' order is taken from (Lowerer.Order): with none, the files
        // are ordered by the paths they have. `inputManager` is the text of a folder's ProjectSettings/InputManager.asset,
        // whose names the C# reads (Identity.Axes): with none, Unity's defaults. A Godot project's is its project.godot's
        // (Godot.InputMap). `plainParents`: a Godot game's classes that have nodes under plain ones (Lowerer.Godot.Plain).
        // `keptAngles`: whose angles its match keeps (Godot.Angles).
        public static LoweringResult Lower(Compilation compilation, string root = null, bool inProject = false, string inputManager = null,
            HashSet<string> checkedTreePaths = null, Dictionary<SyntaxTree, SemanticModel> models = null, HashSet<string> plainParents = null, IEnumerable<string> keptAngles = null) =>
            Lower(compilation, root, inProject, inputManager, checkedTreePaths, models, null, default, plainParents: plainParents, keptAngles: keptAngles);

        // `studied` is handed the lowerer once the study is done, and before what is written of it
        internal static LoweringResult Lower(Compilation compilation, string root, bool inProject, string inputManager, HashSet<string> checkedTreePaths,
            Dictionary<SyntaxTree, SemanticModel> models, Action<Lowerer> studied, System.Threading.CancellationToken cancel, bool porting = false,
            HashSet<string> plainParents = null, IEnumerable<string> keptAngles = null)
        {
            // The game's messages the simulation calls directly, read as the calls they make (Identity.Sent), every
            // place said again where the game's text has it
            var reading = new Reading(compilation, root, inProject, cancel, models, checkedTreePaths == null ? null : new HashSet<SyntaxTree>(compilation.SyntaxTrees.Where(tree => checkedTreePaths.Contains(tree.FilePath ?? ""))), ahead: true);
            var sent = Read(reading);
            var unsaid = new Dictionary<ISymbol, LoweringDiagnostic>(SymbolEqualityComparer.Default);
            Lowerer lowerer = null;
            Lowerer make() => lowerer = new Lowerer(reading.Compilation, root, inProject, inputManager, checkedTreePaths, reading.Models)
            {
                sentMessages = sent, cancel = cancel, porting = porting, plainParents = plainParents,
                keptAngles = new HashSet<string>(keptAngles ?? Array.Empty<string>(), StringComparer.Ordinal),
                unsaid = unsaid
            };
            do
            {
                try
                {
                    Studying(make, l => l.Begin());
                    lowerer.Run(studied);
                }
                catch (Exception e) when (!(e is OperationCanceledException) && lowerer.ReachedErrors())
                {
                }
                if (lowerer.ReachedErrors())
                    return new LoweringResult("", Array.Empty<LoweringDiagnostic>(), new Dictionary<int, Location>(), hasCSharpError: true);
                studied = null;
            }
            while (lowerer.AnyUnsaid()); // Once more without a `ToString` that turned out to use what the simulation hasn't (Lowerer.Text.Own.cs)
            lowerer.NameThreadHints();
            var text = lowerer.Text();
            GC.KeepAlive(reading); // (the files' lists of nodes)
            bool failed = lowerer.diagnostics.Any(d => !d.IsHint);
            // (once, where the lowering read a line twice: a case another goes to)
            var diagnostics = sent == null ? lowerer.diagnostics : lowerer.diagnostics.Select(sent.Back).GroupBy(d => (d.Location, d.Id, d.Message)).Select(same => same.First()).ToList();
            var sources = sent == null ? lowerer.sources : lowerer.sources.ToDictionary(s => s.Key, s => sent.Back(s.Value));
            return new LoweringResult(text, diagnostics, sources, lowerer.identityNames,
                failed ? (Func<Func<string, string>, string>)null : lowerer.IdentitiesFile,
                classNames: lowerer.lowered.OfType<IMethodSymbol>().Where(m => !IsIdentity(m.ContainingType) && BesideItsClass(m)).GroupBy(PurrName).ToDictionary(g => g.Key, g => g.First().Name, StringComparer.Ordinal),
                saidNames: lowerer.saidNames,
                godotUsesPhysics: lowerer.godotHas3D || lowerer.godotHas2D || lowerer.usesPurrMeshCollider,
                godotIs2D: lowerer.godotHas2D,
                godotPrefabs: failed ? (Func<Func<string, string>, string>)null : lowerer.GodotPrefabsFile,
                godotScreen: lowerer.IsGodotHost && !failed ? lowerer.GodotScreenSampler() : null,
                godotActions: lowerer.IsGodotHost && !failed ? lowerer.GodotActionReads() : null,
                godotPlaces: lowerer.IsGodotHost && !failed ? lowerer.GodotPlacesAsked() : null,
                nothing: lowerer.nothing.Select(n => sent == null ? n : new KeyValuePair<Location, string>(sent.Back(n.Key), n.Value)).Distinct().ToList());
        }

        // Told of each step as it ends: where the time goes (purr-cs --lowering-times)
        internal static Action<string> Did = null;

        // What the code is, before anything is written of it
        void Begin()
        {
            Into("");
            Settings();
            GodotPrescan();
            Prefabs(); Did?.Invoke("Prefabs");
            Objects(); Did?.Invoke("Objects");
            Actives(); Did?.Invoke("Actives"); // Whether the code turns objects off (Identity.Active)
            DataFields(); Did?.Invoke("DataFields");
            TileFields();
            FamilyFieldsFilled(); Did?.Invoke("FamilyFieldsFilled"); // A family's value the Inspector or an asset fills, which the bake writes no class of yet (Lowerer.Values.Hierarchy.cs)
            Statics(); Did?.Invoke("Statics");
            MatchResults(); Did?.Invoke("MatchResults"); // The static that says what a match came to (Identity.MatchResult)
            Events(); Did?.Invoke("Events"); // The C# events the simulation's code subscribes to (Identity.Events)
            TagScan(); Did?.Invoke("TagScan"); // The fields read as tags, kept as numbers, and the tags a search by one goes through (Identity.TagSearch)
            Study(); Did?.Invoke("Study");
        }

        void Run(Action<Lowerer> studied)
        {
            studied?.Invoke(this);
            WokenWithValues(); Did?.Invoke("studied");
            foreach (var tree in GameTrees())
            {
                model = ModelOf(tree);
                foreach (var node in tree.AllOf<StructDeclarationSyntax, ClassDeclarationSyntax, MethodDeclarationSyntax, LocalFunctionStatementSyntax, InterfaceDeclarationSyntax>())
                {
                    switch (node)
                    {
                        case StructDeclarationSyntax structure:
                            // Godot includes the shared bindings as source. As in Reach, Purr already
                            // owns these declarations, even those marked as inputs or singletons.
                            if (model.GetDeclaredSymbol(structure) is INamedTypeSymbol data && IsMarked(data) && !IsRow(data)
                                && !(IsGodotHost && IsGenerated(data) && System.IO.Path.GetFileName(tree.FilePath) == "PurrShared.g.cs")
                                && queued.Add(data))
                                Data(structure, data);
                            break;
                        case ClassDeclarationSyntax type:
                            if (model.GetDeclaredSymbol(type) is INamedTypeSymbol declared)
                            {
                                AnimatorNotBuilt(type, declared); // StateMachineBehaviour, OnAnimatorIK (Unity.Animator)
                                if (IsIdentity(declared))
                                    Identity(type, declared);
                                else
                                    Code(type, declared);
                            }
                            break;
                        case MethodDeclarationSyntax method:
                            MarkedOutsideClass(method);
                            break;
                        case LocalFunctionStatementSyntax local:
                            if (local.AttributeLists.Count > 0 && model.GetDeclaredSymbol(local) is IMethodSymbol inner && MethodMarks.FirstOrDefault(k => Has(inner, k)) is string on)
                                Report(local.Identifier, "PCS0039", $"`{inner.Name}` is marked [{on}] inside another method, where nothing runs it. Make it a method of the class.");
                            break;
                        case InterfaceDeclarationSyntax interfaceDeclaration:
                            if (model.GetDeclaredSymbol(interfaceDeclaration) is INamedTypeSymbol i && i.AllInterfaces.Any(IsMarker))
                                Report(interfaceDeclaration.Identifier, "PCS0001", $"`{i.Name}` can't be an interface. Make game data a struct, and put game code in static methods of a class.");
                            break;
                    }
                }
            }
            Did?.Invoke("Declarations");
            Workers(); Did?.Invoke("Workers"); // Each [Worker] is written, whatever calls it (Identity.Workers)
            WriteReached(); Did?.Invoke("WriteReached");
            CheckGodotNativeCalls();
            LaterCalls(); Did?.Invoke("LaterCalls");
            // The singletons of the classes' statics, once every method that names one is written; what their
            // fields reach (an enum, a struct) is written after them
            StaticsDeclarations(); Did?.Invoke("StaticsDeclarations");
            ReachedDeclaration(); // (Godot.Found)
            WokenKeeps(); Did?.Invoke("WokenKeeps"); // What an `Awake` of Unity's keeps across scene loads (Identity.Woken)
            MatchResultUnset();
            WriteReached(); Did?.Invoke("WriteReached");
            GodotEmitSupport();
            EmitBehaviorTrees();
            Plain(); Did?.Invoke("Plain");
            ScanSubscriptions(); Did?.Invoke("ScanSubscriptions");
            ViewCallRules(); Did?.Invoke("ViewCallRules"); // What a [ViewCall] can't be or take (Identity.ViewCall)
            DevRules(); Did?.Invoke("DevRules");
            UnsaidText();
            Unview(); Did?.Invoke("Unview"); // The facts as studied, for what is written of them after (Identity.Inherit)
        }

        // Writes the declarations lowered code reached, and the ones those reach, and what a class under another has
        // compiled again for its view (Identity.Inherit)
        void WriteReached()
        {
            while (pending.Count > 0 || LowerViews())
            {
                if (pending.Count == 0)
                    continue;
                var symbol = pending.Dequeue();
                foreach (var reference in symbol.DeclaringSyntaxReferences)
                {
                    model = ModelOf(reference.SyntaxTree);
                    var syntax = reference.GetSyntax();
                    if (checkedTreePaths != null && !checkedTreePaths.Contains(reference.SyntaxTree.FilePath ?? ""))
                    {
                        var (of, span) = (model, syntax.Span);
                        reachedErrors.Add(System.Threading.Tasks.Task.Run(() => of.GetDiagnostics(span, cancel).Any(d => d.Severity == DiagnosticSeverity.Error), cancel));
                    }
                    switch (symbol)
                    {
                        // A closed hierarchy of the game's data, one struct for all its classes (Lowerer.Values.Hierarchy.cs)
                        case INamedTypeSymbol type when KeptFamily(type) is Family family:
                            FamilyData(family);
                            break;
                        // What a value of the game's says of itself, a method of its type (Lowerer.Text.Own.cs)
                        case IMethodSymbol says when syntax is MethodDeclarationSyntax s && IsOwnToString(s) && Same(OwnToString(says.ContainingType), says):
                            Late(s, says);
                            break;
                        // ...and what a struct in parts does (Lowerer.Parts.cs)
                        case ISymbol member when syntax is MemberDeclarationSyntax m && IsOnDemand(member):
                            Late(m, member);
                            if (member is IMethodSymbol does && PairOf(does) is IMethodSymbol pair)
                                Reach(pair);
                            break;
                        case IMethodSymbol method when syntax is MethodDeclarationSyntax m && !method.IsStatic && IsAssetClass(method.ContainingType):
                            AssetMethod(m, method);
                            break;
                        case IMethodSymbol method when syntax is MethodDeclarationSyntax m:
                            Function(m, method);
                            break;
                        // A struct's constructor that a `new` reaches is a function that makes the value (Lowerer.Small.cs)
                        case IMethodSymbol constructor when syntax is ConstructorDeclarationSyntax c:
                            Maker(c, constructor);
                            break;
                        // A property's `get` that is a function (Identity.Properties)
                        case IMethodSymbol getter when getter.MethodKind == MethodKind.PropertyGet:
                            Getter(syntax, getter);
                            break;
                        case INamedTypeSymbol type when type.TypeKind == TypeKind.Enum && syntax is EnumDeclarationSyntax e:
                            Enum(e, type);
                            break;
                        case INamedTypeSymbol type when syntax is StructDeclarationSyntax s:
                            Data(s, type);
                            break;
                        // A ScriptableObject of the game's, once for all its parts, and its properties (Lowerer.ScriptableObjects.cs)
                        case INamedTypeSymbol type when syntax is ClassDeclarationSyntax c && IsAssetClass(type):
                            if (syntax == symbol.DeclaringSyntaxReferences[0].GetSyntax())
                                AssetShape(c, type);
                            break;
                        case IPropertySymbol property when syntax is PropertyDeclarationSyntax p && IsAssetClass(property.ContainingType):
                            AssetProperty(p, property);
                            break;
                        // A class of the game's own data is written as a struct is (Lowerer.Data.cs)
                        case INamedTypeSymbol type when syntax is ClassDeclarationSyntax c && IsDataClass(type):
                            Data(c, type);
                            break;
                        case IFieldSymbol field when syntax is VariableDeclaratorSyntax v:
                            Constant(v, field);
                            break;
                        // A local function the code reached (Lowerer.Forms.Functions.cs)
                        case IMethodSymbol local when syntax is LocalFunctionStatementSyntax lf:
                            LocalFunction(lf, local);
                            break;
                        // A lambda subscribed to an event (Identity.Events.Lambdas)
                        case IMethodSymbol lambda when lambda.MethodKind == MethodKind.AnonymousFunction:
                            HeardLambdaFunction(lambda, syntax);
                            break;
                    }
                }
            }
        }

        string Text()
        {
            EffectsLost();
            var text = new StringBuilder();
            // Physics2D's statics come first, above the game's own systems, as the build's Unity.purr is above the
            // game's lowered C# in a Unity project: their systems are inside Box2D's stage, and one written below the
            // game's would order every system of the game's that it conflicts with (one that asks the physics) before
            // itself, between Box2D's Enter and the step, where Leave writes over the speeds that system sets
            // (packages/box2d's "No game system inside the stage"). No line of C# wrote them
            if (!inProject)
                text.Append(Physics2DStaticsDeclarations().TrimStart('\n'));
            foreach (var name in spaceOrder)
            {
                var body = spaces[name].ToString();
                if (body.Length == 0)
                    continue;
                if (text.Length > 0)
                    text.Append('\n');
                int first = LinesIn(text) + 1 + (name.Length == 0 ? 0 : 2);
                if (lineSources.TryGetValue(name, out var list))
                    foreach (var entry in list)
                        sources[first + entry.Key] = entry.Value;
                if (name.Length == 0)
                {
                    text.Append(body);
                    continue;
                }
                text.Append("namespace ").Append(name).Append("\n{\n");
                foreach (var line in body.TrimEnd('\n').Split('\n'))
                    text.Append(line.Length == 0 ? "" : "    " + line).Append('\n');
                text.Append("}\n");
            }
            // What follows (the functions written once for every call, the declarations) no line of C# wrote: the
            // first line after the game's own says so (a null source), so a line there is said in the Purr and not at
            // the last line of C# before it (SourceOf, and the map: LineMap.cs)
            int own = LinesIn(text);
            foreach (var helper in helpers)
                if (!OfValues(helper.Key, helper.Value))
                    text.Append('\n').Append(helper.Value);
            text.Append(PlainCode()); // (Lowerer.Sharing.cs)
            foreach (var helper in helpers)
                if (OfValues(helper.Key, helper.Value))
                    text.Append('\n').Append(helper.Value);
            TagFieldsStudy(); // A tag a field read as a tag can be is a tag the code names (Identity.TagFields)
            if (!inProject)
                text.Append(TagDeclarations()).Append(LayerDeclarations()).Append(NavMeshNamesDeclarations()).Append(ActiveDeclarations()).Append(NameDeclarations());
            text.Append(TagFieldDeclarations());
            if (!inProject)
                text.Append(TagNumberDeclarations()); // The tags as numbers, where the C# is a folder's (Identity.TagSearch)
            if (!inProject)
                text.Append(EitherDeclarations()); // The mark of a field the Inspector decides, where the C# is a folder's (Identity.Effects)
            text.Append(KeyDeclarations()); // Studied either way, written where the C# is a folder's (Identity.Keys)
            text.Append(AxisDeclarations()); // The Input Manager's names the code reads, where the C# is a folder's (Identity.Axes)
            text.Append(ActionLimitDeclarations()); // ...and how far the actions it reads go (Identity.ActionLimits)
            if (keptAngles.Count > 0)
                text.Append(AnglesNamed(text.ToString())); // The component a node's angles are kept in, where no other line names it (Godot.Angles)
            if (LinesIn(text) > own)
                sources[own + 1] = null;
            text.Append(PlainValues()); // (Lowerer.Sharing.cs)
            return Unmarked(text.ToString()).Replace("\r\n", "\n");
        }

        // ---- Where things are written ----

        // `of`: what is declared there next, which begins with `dev` where it is [Dev] (Lowerer.Dev.cs)
        void Into(string name, ISymbol of = null)
        {
            devWord = of != null && IsDev(of) ? "dev " : "";
            space = name;
            if (!spaces.TryGetValue(name, out output))
            {
                output = new StringBuilder();
                spaces[name] = output;
                spaceOrder.Add(name);
            }
        }

        // The namespace a declaration of the game's is lowered into: its C# namespace, classes left out.
        static string SpaceOf(ISymbol symbol)
        {
            // The scene a program starts in is the one named Main, which the engine and purr's own code (Unity's start)
            // name without a namespace: a game's C# declares it wherever its other types are
            if (symbol is INamedTypeSymbol scene && scene.Name == "Main" && Implements(scene, "IScene"))
                return "";
            var ns = symbol.ContainingNamespace;
            if (ns == null || ns.IsGlobalNamespace)
                return "";
            var name = ns.ToDisplayString().Replace("@", "");
            if (name == "PurrNet.Cheetah.Game")
                return "";
            if (name.StartsWith("PurrNet.Cheetah.Game.", StringComparison.Ordinal))
                return name.Substring("PurrNet.Cheetah.Game.".Length);
            return name;
        }

        // A declaration's name where code in `space` names it.
        string Reference(ISymbol symbol)
        {
            // A touch in Unity's words is a physics package's event (Lowerer.Touches.cs)
            if (TouchHeard(symbol as ITypeSymbol) is string heard)
                return heard;
            if (IsCarDrive(symbol)) // (Unity.Physics.Cars)
                return CarDriveEnum;
            if (IsPurrApi(symbol))
                return symbol.Name;
            if (NodeOf(symbol) is string component) // (Lowerer.Godot.Components.cs)
                return component;
            symbol = Import(symbol is INamedTypeSymbol asset ? AssetRoot(asset) : symbol); // (one type with the classes it extends)
            var of = SpaceOf(symbol);
            return of.Length == 0 || of == space ? PurrName(symbol) : of + "." + PurrName(symbol);
        }

        // Starts a declaration in its namespace, and says when its name is taken there already.
        void Declare(ISymbol symbol, SyntaxNode at, SyntaxToken name)
        {
            From(at);
            var targetSpace = SpaceOf(symbol);
            if (targetSpace.Length != 0 && !spaces.ContainsKey(targetSpace))
                CheckNamespace(symbol.ContainingNamespace, targetSpace, name);
            Into(targetSpace, symbol);
            if (space.Length == 0 && symbol is INamedTypeSymbol && PurrWords.Engine.Contains(symbol.Name))
                Report(name, "PCS0038", $"`{symbol.Name}` is already a simulation type. Rename it, or put it in your own namespace.");
            else
                Named(name, BesideItsClass(symbol) && HasNonAscii(symbol.Name) ? symbol.Name : DeclaredName(symbol), NamedWhat(symbol), declares: true);
            var key = space + "/" + DeclaredName(symbol);
            names.TryGetValue(key, out var other);
            // An identity's method has its class in its Purr name, which a static method may be named by chance
            bool renamed = other != null && (PurrName(symbol) != symbol.Name || PurrName(other) != other.Name) && !Same(symbol.ContainingType, other.ContainingType);
            if (other != null && !Same(other, symbol) && (renamed || !(symbol is IMethodSymbol && other is IMethodSymbol)))
                Report(name, "PCS0019", renamed
                    ? $"`{PurrName(symbol)}` is already declared in {Where(other)}. Class members are named `Class_Member` in the simulation, so rename one."
                    : $"`{symbol.Name}` is already declared in {Where(other)}. A type has its own name alone in the simulation, whatever class it's in, so rename one.");
            else
                names[key] = symbol;
            if (output.Length > 0)
                output.Append('\n');
        }

        static string Where(ISymbol symbol)
        {
            var span = symbol.Locations.FirstOrDefault()?.GetLineSpan();
            return span == null ? symbol.ToDisplayString() : $"{System.IO.Path.GetFileName(span.Value.Path)} line {span.Value.StartLinePosition.Line + 1}";
        }

        // Asks for a declaration lowered code reaches.
        void Reach(ISymbol symbol)
        {
            symbol = symbol.OriginalDefinition;
            if (symbol.DeclaringSyntaxReferences.Length == 0 || IsGenerated(symbol))
                return;
            // An identity is lowered where its class is, whatever reaches it
            if (symbol is INamedTypeSymbol reached && IsIdentity(reached))
                return;
            symbol = Import(symbol is INamedTypeSymbol asset ? AssetRoot(asset) : symbol);
            if (!queued.Add(symbol))
                return;
            if (symbol is IMethodSymbol method && IsHalf(method))
                HalfRefused(method);
            else
                pending.Enqueue(symbol);
        }

        // A C function two classes each import is one declaration in Purr, which has one a C function: the first
        // reached, for another of its types. Any other symbol is itself.
        ISymbol Import(ISymbol symbol)
        {
            if (!(symbol is IMethodSymbol { IsExtern: true } method))
                return symbol;
            string key = NativeName(method) + "(" + string.Join(", ", method.Parameters.Select(p => p.RefKind + " " + p.Type.ToDisplayString())) + ") " + method.ReturnType.ToDisplayString();
            if (!imports.TryGetValue(key, out var first))
                imports[key] = first = method;
            return first;
        }

        readonly Dictionary<string, IMethodSymbol> imports = new Dictionary<string, IMethodSymbol>(StringComparer.Ordinal);

        // The C function an `extern` method is: its [DllImport]'s entry point, or its own name
        static string NativeName(IMethodSymbol method) =>
            method.GetAttributes().FirstOrDefault(a => a.AttributeClass?.Name == "DllImportAttribute")?.NamedArguments.FirstOrDefault(n => n.Key == "EntryPoint").Value.Value as string ?? method.Name;

        // Types `purr unity` generated from `.purr` files: Purr declares them already.
        static bool IsGenerated(ISymbol symbol) =>
            NamespaceUnder(symbol.ContainingNamespace, "PurrNet.Cheetah.Game") || NodeOf(symbol as INamedTypeSymbol ?? symbol.ContainingType) != null;

        // Where each line came from: the C# being lowered when it was written, by namespace and line in it.
        Location here;
        readonly Dictionary<string, List<KeyValuePair<int, Location>>> lineSources = new Dictionary<string, List<KeyValuePair<int, Location>>>();
        readonly Dictionary<int, Location> sources = new Dictionary<int, Location>();

        void From(SyntaxNode node) => here = node?.GetLocation() ?? here;

        readonly Dictionary<StringBuilder, (int Scanned, int Lines)> lineCounts = new Dictionary<StringBuilder, (int, int)>();

        int LinesIn(StringBuilder builder)
        {
            lineCounts.TryGetValue(builder, out var state);
            int len = builder.Length;
            if (len < state.Scanned)
                state = (0, 0);
            if (len > state.Scanned)
            {
                int n = len - state.Scanned;
                int count = state.Lines;
                if (n <= 256)
                {
                    for (int i = state.Scanned; i < len; i++)
                        if (builder[i] == '\n')
                            count++;
                }
                else
                {
                    var chunk = new char[n];
                    builder.CopyTo(state.Scanned, chunk, 0, n);
                    for (int i = 0; i < n; i++)
                        if (chunk[i] == '\n')
                            count++;
                }
                state = (len, count);
                lineCounts[builder] = state;
            }
            return state.Lines;
        }

        void Line(int depth, string text)
        {
            text = Unmarked(text); // (Lowerer.Lost.Effects.cs)
            if (depth == 0 && devWord.Length > 0)
                text = DevLine(text);
            if (!string.IsNullOrWhiteSpace(text) && text != ";")
            {
                wrote++; // (Lowerer.Lost.cs)
                (own ??= new List<string>()).Add(text);
            }
            // An Edit's block is written after what it reads through the World (Identity.References)
            if (capture != null)
            {
                capture.Add(new Captured { Depth = depth, Text = text, Here = here });
                return;
            }
            // (a line with a value of several of its own, ValueOf, is one until here: a block that is one call is told by it)
            foreach (var part in text.Split('\n'))
            {
                if (here != null)
                {
                    if (!lineSources.TryGetValue(space, out var list))
                        lineSources[space] = list = new List<KeyValuePair<int, Location>>();
                    list.Add(new KeyValuePair<int, Location>(LinesIn(output), here));
                }
                output.Append(' ', depth * 4).Append(part).Append('\n');
            }
        }

        // Text already written, written otherwise: the lines after it move with the C# each came from
        void WriteOver(int at, int length, string with)
        {
            int lines(string text) => text.Count(c => c == '\n');
            int total = LinesIn(output), had = lines(output.ToString(at, length)), added = lines(with) - had;
            int after = total - lines(output.ToString(at + length, output.Length - at - length));
            output.Remove(at, length).Insert(at, with);
            lineCounts[output] = (output.Length, total + added);
            if (added != 0 && lineSources.TryGetValue(space, out var list))
                for (int i = list.Count - 1; i >= 0 && list[i].Key >= after; i--)
                    list[i] = new KeyValuePair<int, Location>(list[i].Key + added, list[i].Value);
            foreach (var member in rooms.Where(room => room.Value.In == output && room.Value.At >= at + length).Select(room => room.Key).ToList())
                rooms[member] = (output, rooms[member].At + with.Length - length);
        }

        // What was written last, from `from` on, put further up instead, with the C# each of its lines came from
        void MoveUp(int from, int to)
        {
            string text = output.ToString(from, output.Length - from);
            int total = LinesIn(output), first = total - text.Count(c => c == '\n'), at = output.ToString(0, to).Count(c => c == '\n');
            var moved = new List<KeyValuePair<int, Location>>();
            if (lineSources.TryGetValue(space, out var list))
            {
                int its = list.FindIndex(line => line.Key >= first);
                if (its >= 0)
                {
                    moved = list.GetRange(its, list.Count - its);
                    list.RemoveRange(its, list.Count - its);
                }
            }
            output.Length = from;
            lineCounts[output] = (from, first);
            WriteOver(to, 0, text);
            if (moved.Count == 0)
                return;
            int below = list.FindIndex(line => line.Key >= at);
            list.InsertRange(below < 0 ? list.Count : below, moved.Select(line => new KeyValuePair<int, Location>(line.Key - first + at, line.Value)));
        }

        // ---- What things are ----

        static bool InNamespaces(INamedTypeSymbol type, params string[] roots)
        {
            var ns = type?.ContainingNamespace;
            if (ns == null || ns.IsGlobalNamespace) return false;
            for (int i = 0; i < roots.Length; i++)
                if (NamespaceUnder(ns, roots[i])) return true;
            return false;
        }

        // What a message says of a method or a member the game didn't write and the simulation hasn't: whose it is
        // (Unity's, .NET's, another assembly's), and what to do then.
        string NotTheGames(INamedTypeSymbol owner)
        {
            if (InNamespaces(owner, "UnityEngine", "UnityEditor", "Unity", "TMPro"))
                return "is a Unity API and isn't available in simulated code. "
                    + (code != null ? PlainInstead : "Call it from a regular MonoBehaviour.");
            if (InNamespaces(owner, "System", "Microsoft"))
                return "is a .NET API and isn't available in simulated code. Use `math`, `Mathf` or another `PurrNet.Cheetah` API.";
            return $"is in another assembly ({owner?.ContainingAssembly?.Name ?? "compiled separately"}). Move it into this assembly, or call it from plain C#.";
        }

        static bool IsSceneManager(INamedTypeSymbol type) =>
            type?.Name == "SceneManager" && NamespaceEquals(type.ContainingNamespace, "UnityEngine.SceneManagement");

        // What the simulation's code is told of Unity's navigation (UnityEngine.AI), `said` being what is refused as the
        // message names it: the match's agent is a PurrNavMeshAgent, and the NavMesh baked in the editor is asked by
        // Navigation's own calls. No View is the fix, as each machine would move its own copy. The bake's hint on an
        // agent (compiler/cli/unity_hints.inc) says the same. `member`, of NavMesh's own, is one that sets how it all works.
        // Null for any other type
        static string NavigationWords(ITypeSymbol type, string said, string member = null)
        {
            if (type?.ContainingNamespace?.ToDisplayString() != "UnityEngine.AI" || IsUnitysOwn(type)) // (an obstacle and a link are the match's: Unity.Agents)
                return null;
            return $"{said} is Unity's own navigation, which every machine would work out differently. "
                + (type.Name == "NavMeshAgent" ? "Use a PurrNavMeshAgent, which has the same members: right-click the NavMeshAgent in the Inspector and pick Make Simulated (PurrNavMeshAgent), then write `PurrNavMeshAgent` here"
                    : type.Name == "OffMeshLinkData" ? "A PurrNavMeshAgent gives you a `Navigation.OffMeshLinkData`, which has the same members: write that, or `var`"
                    : member == "avoidancePredictionTime" ? "How far ahead the match's agents look for each other is always the same. Remove this line"
                    : member == "pathfindingIterationsPerFrame" ? "The match finds a whole path in the tick that asks for it. Remove this line"
                    : "In a [Simulate] method, ask the baked NavMesh with `Navigation.FindPath(transform.position, goal, corners);`, `Navigation.Nearest` or `Navigation.Raycast`, or send a PurrNavMeshAgent there");
        }

        // What the simulation's code is told of the Input System's actions, `lead` being what is refused as the message
        // names it, up to its verb ("`move.name` reads"): an action is each machine's own, a [Simulate] method reads
        // its value and hears its callbacks, and the rest of it is plain C#'s. A View is
        // no way to (each machine would read its own player's). In an input's `Sample`, the devices it is handed.
        static string InputActionWords(string lead, bool sampled = false, string advice = null) =>
            $"{lead} the Input System's actions, which live on each player's machine. "
            + (sampled ? "Read the action in a [Simulate] method instead, or use the devices given to `Sample`, like `devices.keyboard.space.pressed`." : advice ?? InputActionAdvice);

        const string InputActionAdvice = "Simulated code can read one with `ReadValue<Vector2>()`, `IsPressed()` or `WasPressedThisFrame()`, and subscribe to `performed`, `started` and `canceled`.";

        // ...where `type` is one of the actions' (IsInputAction), and null for any other type
        static string InputActionWords(ITypeSymbol type, string lead, bool sampled = false, string advice = null) =>
            IsInputAction(type) ? InputActionWords(lead, sampled, advice) : null;

        // ...where a part of `node` is one: of an action's type, or a member of one (`InputSystem.actions`, `.action`)
        string InputActionWords(SyntaxNode node, SemanticModel m, string lead, bool sampled = false) =>
            node.DescendantNodesAndSelf().OfType<ExpressionSyntax>().Any(part => IsInputAction(m.GetTypeInfo(part).Type) || IsInputAction(m.GetSymbolInfo(part).Symbol?.ContainingType))
                ? InputActionWords(lead, sampled, InputActionAdvised(node, m))
                : null;

        // What to do of a line that reaches an action: why a read of one can't be sent, where it is set up, and else what
        // can be read
        string InputActionAdvised(SyntaxNode node, SemanticModel m)
        {
            var own = ModelOf(node.SyntaxTree);
            foreach (var part in node.DescendantNodesAndSelf().OfType<ExpressionSyntax>())
                if (IsCallback(part, own) && CallbackRefused((AssignmentExpressionSyntax)part, own) is string callback)
                    return callback;
                else if (ActionReadOf(part, own) is ActionRead read && ActionRefused(read, own) is string why)
                    return why;
            var line = node is ExpressionStatementSyntax statement ? statement.Expression : node;
            if (line is AssignmentExpressionSyntax set && set.IsKind(SyntaxKind.SimpleAssignmentExpression) && IsInputAction(m.GetTypeInfo(set.Left).Type))
                return ActionSetUp(set.Left.ToString());
            return line is InvocationExpressionSyntax { Expression: MemberAccessExpressionSyntax { Name: { Identifier: { ValueText: "Enable" or "Disable" } } } } ? "Write this line in `void Awake()`." : null;
        }

        static string ActionSetUp(string name) => $"Set `{name}` in `void Awake()` and read it in a [Simulate] method.";

        static readonly HashSet<string> InputActionTypes = new HashSet<string>(StringComparer.Ordinal)
        {
            "InputAction", "InputActionAsset", "InputActionMap", "InputActionReference", "InputActionProperty", "InputValue",
            "PlayerInput", "PlayerInputManager", "IInputActionCollection", "IInputActionCollection2",
        };

        // The Input System's actions: an action and what holds or hands one (its asset, map, reference, the context a
        // callback is given, what a PlayerInput sends), and the class generated of an asset, which implements
        // IInputActionCollection
        static bool IsInputAction(ITypeSymbol type)
        {
            for (var t = type; t != null; t = t.ContainingType)
                if (InputActionTypes.Contains(t.Name) && t.ContainingNamespace?.ToDisplayString() == "UnityEngine.InputSystem"
                    || t.AllInterfaces.Any(i => i.Name == "IInputActionCollection" && i.ContainingNamespace?.ToDisplayString() == "UnityEngine.InputSystem"))
                    return true;
            return false;
        }

        static bool IsPurrApi(ISymbol symbol)
        {
            var type = symbol as INamedTypeSymbol ?? symbol?.ContainingType;
            while (type?.ContainingType != null)
                type = type.ContainingType;
            return type != null && (IsApiSpace(type.ContainingNamespace) && type.DeclaringSyntaxReferences.Length == 0 || IsPlayerID(type));
        }

        // Zero-allocation dotted namespace comparisons (avoids Roslyn ToDisplayString in hot symbol checks).
        internal static bool NamespaceEquals(INamespaceSymbol ns, string dotted)
        {
            if (ns == null || string.IsNullOrEmpty(dotted))
                return ns != null && ns.IsGlobalNamespace && string.IsNullOrEmpty(dotted);
            int end = dotted.Length;
            // (the global one is the one with no name, which costs less to ask than IsGlobalNamespace: this is asked of most types)
            while (ns != null)
            {
                var part = ns.Name;
                if (part.Length == 0)
                    return false;
                int start = end - part.Length;
                if (start < 0 || string.CompareOrdinal(dotted, start, part, 0, part.Length) != 0)
                    return false;
                if (start == 0)
                    return ns.ContainingNamespace is not INamespaceSymbol over || over.Name.Length == 0;
                if (dotted[start - 1] != '.')
                    return false;
                end = start - 1;
                ns = ns.ContainingNamespace;
            }
            return false;
        }

        internal static bool NamespaceUnder(INamespaceSymbol ns, string root)
        {
            for (var cur = ns; cur != null && cur.Name.Length > 0; cur = cur.ContainingNamespace)
                if (NamespaceEquals(cur, root))
                    return true;
            return false;
        }

        static bool IsAttributeNamed(INamedTypeSymbol attr, string name) =>
            attr != null && attr.Name.Length == name.Length + 9
            && attr.Name.StartsWith(name, StringComparison.Ordinal)
            && attr.Name.EndsWith("Attribute", StringComparison.Ordinal)
            && IsApiSpace(attr.ContainingNamespace);

        // A player of a match: PurrNet's own PlayerID, which the simulation has as its PlayerID (a player's place in
        // the match; what plain C# reads of one is the player PurrNet has)
        internal static bool IsPlayerID(ITypeSymbol type) =>
            type is INamedTypeSymbol n && n.Name == "PlayerID" && n.ContainingType == null && NamespaceEquals(n.ContainingNamespace, "PurrNet");

        // The API's namespaces: PurrNet.Cheetah, and PurrNet.Cheetah.Builtins for the names UnityEngine has too
        // (Time, Transform, Random...), so a script with both usings means Unity's by them
        internal static bool IsApiSpace(INamespaceSymbol space) =>
            NamespaceEquals(space, "PurrNet.Cheetah") || NamespaceEquals(space, "PurrNet.Cheetah.Builtins");

        static bool InNamespace(ISymbol symbol, string name)
        {
            var type = symbol as INamedTypeSymbol ?? symbol?.ContainingType;
            return type != null && NamespaceEquals(type.ContainingNamespace, name);
        }

        static bool IsMarker(INamedTypeSymbol i) =>
            NamespaceEquals(i.ContainingNamespace, "PurrNet.Cheetah") &&
            (i.Name == "IComponent" || i.Name == "ISingleton" || i.Name == "IEvent" || i.Name == "IInput" || i.Name == "IScene" || i.Name == "IRow");

        static bool Implements(ITypeSymbol type, string marker)
        {
            if (type == null) return false;
            var ifaces = type.AllInterfaces;
            for (int k = 0; k < ifaces.Length; k++)
            {
                var i = ifaces[k];
                if (i.Name == marker && NamespaceEquals(i.ContainingNamespace, "PurrNet.Cheetah"))
                    return true;
            }
            return false;
        }

        static bool IsMarked(ITypeSymbol type) => type != null && type.AllInterfaces.Any(IsMarker);
        static bool IsRow(ITypeSymbol type) => Implements(type, "IRow");
        static bool IsComponent(ITypeSymbol type) => Implements(type, "IComponent");
        static bool IsEvent(ITypeSymbol type) => Implements(type, "IEvent");

        static string Kind(ITypeSymbol type) =>
            IsComponent(type) ? "component" :
            Implements(type, "ISingleton") ? "singleton" :
            IsEvent(type) ? "event" :
            Implements(type, "IInput") ? "input" :
            Implements(type, "IScene") ? "scene" : "struct";

        static bool IsPurr(ITypeSymbol type, string name) =>
            type is INamedTypeSymbol n && n.Name == name && (IsApiSpace(n.ContainingNamespace) || name == "PlayerID" && IsPlayerID(n));

        static AttributeData Attribute(ISymbol symbol, string name)
        {
            var attrs = symbol.GetAttributes();
            for (int i = 0; i < attrs.Length; i++)
                if (IsAttributeNamed(attrs[i].AttributeClass, name))
                    return attrs[i];
            return InheritedMark(symbol, name);
        }

        static IEnumerable<AttributeData> Attributes(ISymbol symbol, string name) =>
            WithOrder(symbol).Where(a => IsAttributeNamed(a.AttributeClass, name));

        // A symbol's own attributes, and an override's that orders nothing itself with the order of the method it
        // replaces: it runs where that one would
        static IEnumerable<AttributeData> WithOrder(ISymbol symbol)
        {
            static bool order(AttributeData a) => IsAttributeNamed(a.AttributeClass, "Before") || IsAttributeNamed(a.AttributeClass, "After");
            var own = symbol.GetAttributes();
            for (var m = symbol as IMethodSymbol; m != null; m = m.OverriddenMethod)
            {
                var said = m.GetAttributes().Where(order).ToList();
                if (said.Count > 0)
                    return Same(m, symbol) ? own : own.Concat(said);
            }
            return own;
        }

        static bool Has(ISymbol symbol, string name) => Attribute(symbol, name) != null;

        // The event type `T` of `[On<T>]` on `method` (or on a base method it overrides), or null.
        static INamedTypeSymbol OnEventType(IMethodSymbol method) =>
            method != null && Attribute(method, "On")?.AttributeClass is INamedTypeSymbol a && a.TypeArguments.Length == 1
                ? a.TypeArguments[0] as INamedTypeSymbol
                : null;

        // How C# spells an event type in messages and fixes: `Events.Spawned` for a built-in, `Damage` for the game's.
        static string EventDisplay(ITypeSymbol type) =>
            type is INamedTypeSymbol n && n.ContainingType?.Name == "Events" && IsPurrApi(n.ContainingType)
                ? "Events." + n.Name
                : type?.Name ?? "";

        // Whether a field is this machine's: [Local] on it, or `[field: Local]` on an auto-property, which is the
        // only way to write it there (C# puts the attribute on the field it makes for the property, and [Local] is
        // no attribute of a property).
        static bool IsLocalMember(ISymbol member) =>
            Has(member, "Local") || member is IPropertySymbol property
                && property.ContainingType.GetMembers().OfType<IFieldSymbol>().Any(f => Same(f.AssociatedSymbol, property) && Has(f, "Local"));

        static bool Same(ISymbol a, ISymbol b) => SymbolEqualityComparer.Default.Equals(a, b);

        void Report(SyntaxNode node, string id, string message, string summary = null) => Report(node.GetLocation(), id, message, summary);

        void Report(SyntaxToken token, string id, string message, string summary = null) => Report(token.GetLocation(), id, message, summary);

        // An identity's code is looked at where it is studied and again where it is written: what both say of one
        // place is said once
        readonly HashSet<string> reported = new HashSet<string>(StringComparer.Ordinal);

        // A refusal writes `default` where the code was, and what the rest of its line then says of that (a `null` it
        // was compared with) is no second mistake: the line's other errors wait until it is fixed
        readonly HashSet<string> refusedLines = new HashSet<string>(StringComparer.Ordinal);
        bool refusing;

        void Report(Location location, string id, string message, string summary = null)
        {
            if (heldBack != null) // (a helper's, said where it counts: Identity.Helpers)
            {
                heldBack.Add(new LoweringDiagnostic(location, id, message, summary));
                return;
            }
            if (location.IsInSource && id != "PCS0621" && id != "PCS0622" && NotHere(location)) // (Identity.ShouldPredict)
                return;
            if (code != null && code.Predicts)
                message = SaidWhereAsked(id, message);
            if (location.IsInSource && (IsIdentityId(id) || naming > 0)
                && !reported.Add(id + "@" + location.SourceTree.FilePath + ":" + location.SourceSpan.Start + ":" + location.SourceSpan.Length))
                return;
            if (location.IsInSource && !LoweringDiagnostic.IsHintId(id))
            {
                string line = location.SourceTree.FilePath + ":" + location.GetLineSpan().StartLinePosition.Line;
                if (refusing)
                    refusedLines.Add(line);
                else if (refusedLines.Contains(line))
                    return;
            }
            Say(new LoweringDiagnostic(location, id, message, summary));
        }

        // The ids the identity spelling added: PCS05xx, PGCxxxx (Godot C#), and the hints
        static bool IsIdentityId(string id) => id.StartsWith("PCS05", StringComparison.Ordinal) || id.StartsWith("PGC", StringComparison.Ordinal) || LoweringDiagnostic.IsHintId(id);
    }
}
