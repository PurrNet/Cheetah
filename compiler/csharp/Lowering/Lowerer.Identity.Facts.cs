// What a method's code needs of the entity it runs for, read from the C# as written, before anything is lowered:
// which components of that entity it reads or writes (its own class's fields, a parameter of another identity's
// type, GetComponent<T>()), which it only tests for (the tests at its top are its filters), whether it reaches the
// entity's Transform, the tick's clock, the World, or the entity itself, and which methods it calls. A method handed
// none of these in C# (an identity's method reads `velocity`, `transform` and `Time.deltaTime` with no parameter) is
// handed them in Purr, as parameters: a system's bindings, and a helper's parameters, which its callers pass on.

using System;
using System.Collections.Generic;
using System.Linq;
using Microsoft.CodeAnalysis;
using Microsoft.CodeAnalysis.CSharp;
using Microsoft.CodeAnalysis.CSharp.Syntax;

namespace PurrNet.Cheetah.CSharp
{
    public sealed partial class Lowerer
    {
        enum Access { None, Read, Write }

        // A component of the entity the code runs for, that the code is handed: a binding of a system, a parameter of a
        // helper.
        sealed class Bound
        {
            public INamedTypeSymbol Type;
            public string Name;
            public Access Use;
            // An entity made without it is an error where it is made: a parameter, or a GetComponent<T>() used with no
            // test for null
            public bool Needed;
            public SyntaxNode At;           // The C# that needs it
            public IMethodSymbol By;        // ...and the method that C# is in
            public IParameterSymbol Parameter;
            // A helper's parameter that is handed a component (HandedComponent): a method called on it runs for that
            // component's entity, which the helper is handed beside it, under this name (Identity.Entities, Handed)
            public bool EntityHanded;
            public string EntityName;
            public bool OfAbove; // ...and the helper names a member of a class above the component's, which is another component of that entity (Identity.Whole)
        }

        // A component the entity may lack, tested for where the code is past its top: read through the World.
        sealed class Lookup
        {
            public INamedTypeSymbol Type;
            public ILocalSymbol Variable;
            public VariableDeclaratorSyntax Declarator;     // `var body = GetComponent<Body>();`, or null for TryGetComponent's
            public InvocationExpressionSyntax Call;         // The GetComponent or TryGetComponent call
            public string Has;                              // The bool a declared local's test reads
            public bool Read, Written;
            // The code has it under its name: one it changes, or a copy, as a struct's local is in C#. A class's is asked of
            // the World where the code reads it, as it is there (LookedUp)
            public bool Named => Written || Read && Type.TypeKind == TypeKind.Struct;
            public IfStatementSyntax EditIf, EditRest;      // Where a written one is edited: an `if`'s block, or the rest of the method
            public SyntaxNode Refused;                      // A write no Edit can take
        }

        sealed class Candidate
        {
            public INamedTypeSymbol Type;
            public VariableDeclaratorSyntax Declarator;
            public InvocationExpressionSyntax Call;
            public bool Top, Leading, Tested, Written;
        }

        sealed class Filter
        {
            public bool With;
            public INamedTypeSymbol Type;
        }

        sealed class Presence
        {
            public INamedTypeSymbol Type;
            public bool Present;            // The test is true when the entity has the component
            public ILocalSymbol Variable;
            public InvocationExpressionSyntax Call;
        }

        sealed class Passed
        {
            public IParameterSymbol Parameter;
            public Bound Bound;             // A component of the code's own entity, or null
            public ExpressionSyntax Value;  // What is passed, as written
        }

        sealed class CallSite
        {
            public InvocationExpressionSyntax Node; // Null: a property is read, whose `get` is the callee
            public IMethodSymbol Callee;
            public Bound Receiver;
            public Lookup Looked;           // The call is made on a component looked up through the World
            public bool Base;               // ...or on `base`: the body it names runs
            public ExpressionSyntax Through; // ...or on one the code's entity doesn't have: a reference, a row's
            public List<Passed> Arguments = new List<Passed>();
        }

        sealed class Facts
        {
            public IMethodSymbol Method;
            public MethodDeclarationSyntax Syntax;
            // ...or, for a property's `get` that is a function (Identity.Properties), its accessor or its `=>`
            public SyntaxNode Accessor;
            public SyntaxNode Code => (SyntaxNode)Syntax ?? Accessor;
            public Dictionary<string, int> Names;   // Each name its code declares, and how many times (Name, asked at each settling)
            // Its name as its author wrote it: a `get`'s is its property's
            public string Said => NameSaid(Method);
            public CachedModel Model;
            public bool Entry;                  // Purr runs it: [Simulate], [On<T>], [View], [Command]
            public INamedTypeSymbol Identity;   // The identity whose instance method it is
            public Bound Self;                  // ...and its own component
            public readonly List<Bound> Components = new List<Bound>();
            // The bodies it runs on its own entity without being handed what they reach, itself or through what it calls: one a
            // command picks (PicksItsOwnAt), a property of a component it looked up (LooksItUp)
            public readonly HashSet<IMethodSymbol> Beside = new HashSet<IMethodSymbol>(SymbolEqualityComparer.Default);
            public readonly List<Filter> Filters = new List<Filter>();
            // ...what those that ask for the object's own body say beside them, and the ones no filter says
            // (Unity.Physics.OwnBody)
            public readonly List<string> BodyFilters = new List<string>();
            public readonly Dictionary<StatementSyntax, List<Presence>> BodyTests = new Dictionary<StatementSyntax, List<Presence>>();
            public Access Transform, World;
            public bool Time, UsesDelta, UsesTick, Entity;
            // The player's devices (Identity.Input): the code reads them itself (`Input.GetKey`, first at DevicesAt),
            // and it is handed them, to read or to pass on to what it calls
            public bool ReadsDevices, Devices;
            public SyntaxNode DevicesAt;
            public string DevicesName;
            public IParameterSymbol DevicesParameter;
            // ...and what it asks the player's camera and screen (Identity.Screen): read from the player's input, which it is handed
            public bool ReadsScreen, Screen;
            public bool ReadsActions;           // ...some of it an action of the engine's (Identity.Actions)
            public bool Sampled, SampledReads;  // An input's `Sample` or what it calls, and it reads an action of Godot's (Godot.InputMap)
            public SyntaxNode ScreenAt;
            public string ScreenName;
            public IParameterSymbol InputParameter; // The input it takes that has those: none of a game's several, which one of its own is made beside
            public bool TakesInput;
            // It reads what is above its own entity (Places: `transform.forward`), which it asks the World for
            public bool Above;
            // It does, or names its `transform.position`, or calls what does for its own entity: the entity as the tick
            // started has neither (Identity.Entities, ThroughCall)
            public bool Placed;
            // Each AddComponent of the code's, with the type it adds
            public readonly List<(InvocationExpressionSyntax Call, ITypeSymbol Type)> Adds = new List<(InvocationExpressionSyntax, ITypeSymbol)>();
            public bool Snaps, ShowsBody;       // It snaps an entity; its body's place is its Transform's too (Unity.Physics.Snap)
            public bool Match, Local;           // Reached by the simulation's code, and by this machine's (views, local handlers)
            public bool ForMember;              // A struct's method calls it, itself or through others: what it reaches, that one is passed (Passes)
            public string TransformName, TimeName, WorldName, EntityName;
            public IParameterSymbol TimeParameter, WorldParameter;
            public Access Physics; public string PhysicsName; public IParameterSymbol PhysicsParameter; // Box3D's world, Unity's Physics (Unity.Physics.Queries)
            public Access Physics2D; public string Physics2DName; public IParameterSymbol Physics2DParameter; // Box2D's world, Unity's Physics2D (Unity.Physics2D.Queries)
            public bool ViewTime; public string ViewTimeName; public IParameterSymbol ViewTimeParameter; // Owning player's engine-stamped ViewTime (PurrPhysics.Rewind)
            public bool Switches2D; // Turns its object's collider on or off, itself or through what it calls (Unity.Physics2D.Colliders)
            public bool Shapes2D; // Moves its object's collider or gives it a material, or reads its offset, the same way (.Materials)
            public bool Sizes3D, Sizes2D; // Reads or sets its object's collider's size, the same way (Unity.Physics.Sizes)
            public bool Platforms2D; // Turns its object's PlatformEffector2D or reads its offset, the same way (.Platform)
            public bool LayerReads2D; // Reads Physics 2D's Layer Collision Matrix: handed it where the code changes it (Unity.Physics2D.LayerMatrix)
            public string TouchName; // The Touched or Parted a marked OnCollisionEnter or OnTriggerExit hears (Unity.Physics.Messages), the JointBroke an OnJointBreak does (.Joints)
            public readonly HashSet<SyntaxNode> Consumed = new HashSet<SyntaxNode>();
            public readonly Dictionary<ISymbol, Bound> Aliases = new Dictionary<ISymbol, Bound>(SymbolEqualityComparer.Default);
            public readonly Dictionary<ISymbol, Candidate> Candidates = new Dictionary<ISymbol, Candidate>(SymbolEqualityComparer.Default);
            public readonly Dictionary<ISymbol, Lookup> Lookups = new Dictionary<ISymbol, Lookup>(SymbolEqualityComparer.Default);
            public readonly Dictionary<SyntaxNode, Lookup> LookupAt = new Dictionary<SyntaxNode, Lookup>();
            public readonly Dictionary<SyntaxNode, Bound> Inline = new Dictionary<SyntaxNode, Bound>();
            // The own entity's components asked of the World as another's are: ones the run may have added (Identity.AddedBefore)
            public readonly HashSet<SyntaxNode> Asked = new HashSet<SyntaxNode>();
            // A field a class keeps its own body in, each use of it Inline: the component's name is the field's (Unity.Physics.Kept)
            public readonly Dictionary<Bound, string> KeptNames = new Dictionary<Bound, string>();
            public readonly HashSet<SyntaxNode> KeptLines = new HashSet<SyntaxNode>();   // ...and each line that keeps it, which is Consumed
            public readonly HashSet<ISymbol> TransformAliases = new HashSet<ISymbol>(SymbolEqualityComparer.Default);
            public readonly List<CallSite> Calls = new List<CallSite>();
            // The methods the code asks to be called later (`Invoke(nameof(M), 2)`): its entity is sent an event,
            // and a handler written for the method calls it (Identity.Clock)
            public readonly List<IMethodSymbol> Later = new List<IMethodSymbol>();
            // The code starts a coroutine itself (`StartCoroutine(M())`)
            public bool Starts;
            // In a coroutine a name stops: the local that keeps its count of stops as it was when it started
            public string StopsLocal;
            public readonly HashSet<SyntaxNode> CopyWrites = new HashSet<SyntaxNode>();
            // The identities' fields the code reads and writes: what Unity's side is told of the fields that are this machine's
            public readonly HashSet<ISymbol> FieldReads = new HashSet<ISymbol>(SymbolEqualityComparer.Default);
            public readonly HashSet<ISymbol> FieldWrites = new HashSet<ISymbol>(SymbolEqualityComparer.Default);
            // References (Identity.References): what TryGetComponent on another entity names, the loops over
            // FindAll<T>() and their queries, the components changed through a reference, and the names in use
            public readonly Dictionary<ISymbol, ExpressionSyntax> Given = new Dictionary<ISymbol, ExpressionSyntax>(SymbolEqualityComparer.Default);
            public readonly Dictionary<ISymbol, FoundLoop> Found = new Dictionary<ISymbol, FoundLoop>(SymbolEqualityComparer.Default);
            public readonly List<FoundQuery> Queries = new List<FoundQuery>();
            public readonly HashSet<ISymbol> Edited = new HashSet<ISymbol>(SymbolEqualityComparer.Default);
            // ...by it or by what it calls (Identity.Facts.Handed)
            public readonly HashSet<ISymbol> Changes = new HashSet<ISymbol>(SymbolEqualityComparer.Default);
            // ...and whether it sets an object's layer, which its colliders' filters follow (Unity.Physics.Layers)
            public bool LayerSet, ColliderSwitched, ControllerSwitched;
            // It asks or sets what an entity has beside its class's fields: its tag, its layer, Godot's `Entity`. One it's handed
            // is enough for that, so a static helper's `Entity` stays false, but neither a query's test nor plain C# can call
            // it, as one that needs its own
            public bool Looks;
            // Godot host mode: body/character/layers/car bindings on the identity's own entity (Lowerer.Godot.Nodes.cs)
            public Access GodotBody3D, GodotBody2D, GodotChar3D, GodotChar2D, GodotLayers, GodotVehicle, GodotAngles;
            // Core packages: Chunks.Streaming
            public Access ChunksStreaming;
            public HashSet<string> Taken = new HashSet<string>(StringComparer.Ordinal);
            // The statics of simulated classes the code uses (Identity.Statics): each class's singleton, read or
            // written, and the name the method has it under
            public readonly Dictionary<INamedTypeSymbol, Access> Statics = new Dictionary<INamedTypeSymbol, Access>(SymbolEqualityComparer.Default);
            public readonly Dictionary<INamedTypeSymbol, string> StaticsNames = new Dictionary<INamedTypeSymbol, string>(SymbolEqualityComparer.Default);
            // What the lines after a Spawn set of the new entity (`e.health = 50;`): set where it is made, no change
            // through a reference
            public readonly HashSet<SyntaxNode> SetInSpawn = new HashSet<SyntaxNode>();
            // Shown lines (Identity.Shown): the statements the simulation doesn't run, each by its node; the runs they
            // make; what the simulation's half reads for them (the study sees those); the locals they declare
            public readonly List<ShownLine> Shown = new List<ShownLine>();
            public readonly Dictionary<SyntaxNode, ShownLine> Out = new Dictionary<SyntaxNode, ShownLine>();
            public readonly List<ShownRun> Runs = new List<ShownRun>();
            public readonly List<ExpressionSyntax> Handed = new List<ExpressionSyntax>();
            public readonly HashSet<ILocalSymbol> ShownLocals = new HashSet<ILocalSymbol>(SymbolEqualityComparer.Default);
            public bool ShownSettled;
            // Sorted to decide which fields are entities (Identity.Objects): a line is judged as a View would be, and
            // PCS0548 is not said, so a line its wrap would make a View's names Unity's object
            public bool Deciding;

            // An [On<T>] for an event sent to the match, not to an entity (a player joining): Purr runs it for each entity
            // that has the class (`[Each]`)
            public bool Each;
            // ...and this machine's of one, and a [View, Native]: its body is a function for one entity, which a handler
            // or a view calls for each that has the class (Identity.Heard)
            public bool Heard;
            public string HeardRows, HeardRow;

            // A method Purr calls has `this`; a helper is handed the entity, and so is a body Purr doesn't call itself
            public bool HasThis => Entry && !Heard;
            public string Own => HasThis ? "this" : EntityName;

            public Bound Find(ITypeSymbol type)
            {
                if (Self != null && SymbolEqualityComparer.Default.Equals(Self.Type, type))
                    return Self;
                return Components.FirstOrDefault(b => SymbolEqualityComparer.Default.Equals(b.Type, type));
            }

            public Bound Bind(INamedTypeSymbol type, bool needed, SyntaxNode at, IMethodSymbol by)
            {
                var bound = Find(type);
                if (bound == null)
                {
                    bound = new Bound { Type = type, At = at, By = by };
                    Components.Add(bound);
                }
                if (needed && !bound.Needed)
                {
                    bound.Needed = true;
                    bound.At = at;
                    bound.By = by;
                }
                return bound;
            }

            // The parameters a helper is handed beside its own: what its callers pass, in this order
            public bool Hidden => Transform != Access.None || Self != null && Self.Use != Access.None || Components.Any(b => b.Parameter == null && b.Use != Access.None)
                || Time && TimeParameter == null || Physics != Access.None && PhysicsParameter == null || Physics2D != Access.None && Physics2DParameter == null || ViewTime && ViewTimeParameter == null || World != Access.None && WorldParameter == null || Entity || Looks
                || Statics.Count > 0 || Queries.Count > 0 || Devices && DevicesParameter == null || Screen && InputParameter == null || SampledReads
                || GodotBody3D != Access.None || GodotBody2D != Access.None || GodotChar3D != Access.None || GodotChar2D != Access.None || GodotLayers != Access.None || GodotVehicle != Access.None || GodotAngles != Access.None
                || ChunksStreaming != Access.None;
        }

        internal sealed class CachedModel
        {
            readonly SemanticModel inner;
            readonly Dictionary<SyntaxNode, SymbolInfo> symbols = new Dictionary<SyntaxNode, SymbolInfo>();
            readonly Dictionary<SyntaxNode, TypeInfo> types = new Dictionary<SyntaxNode, TypeInfo>();
            readonly Dictionary<SyntaxNode, ISymbol> declared = new Dictionary<SyntaxNode, ISymbol>();
            readonly Dictionary<SyntaxNode, Optional<object>> constants = new Dictionary<SyntaxNode, Optional<object>>();
            public CachedModel(SemanticModel inner) => this.inner = inner;
            public static implicit operator CachedModel(SemanticModel inner) => inner == null ? null : new CachedModel(inner);
            public static implicit operator SemanticModel(CachedModel cached) => cached?.inner;

            public SyntaxTree SyntaxTree => inner.SyntaxTree;
            public Compilation Compilation => inner.Compilation;

            public Conversion GetConversion(ExpressionSyntax e) => inner.GetConversion(e);

            readonly HashSet<SyntaxNode> bound = new HashSet<SyntaxNode>();

            // Whether a member is yet to be bound whole: once for each
            public bool Binds(SyntaxNode member) => bound.Add(member);

            // What each expression of a member is, asked by one thread of many: the member's code is bound apart from the
            // others', and all it is is kept at once
            public void Bind(SyntaxNode member, System.Threading.CancellationToken cancel)
            {
                var asked = member.Under<ExpressionSyntax>().Select(e => (e, inner.GetSymbolInfo(e, cancel), inner.GetTypeInfo(e, cancel))).ToList();
                lock (symbols)
                    foreach (var (e, symbol, type) in asked)
                    {
                        symbols[e] = symbol;
                        types[e] = type;
                    }
            }

            // ...and of the names of a file spelled as one of `spelled`
            public void Bind(HashSet<string> spelled, System.Threading.CancellationToken cancel) => Bind(SyntaxTree.Named(spelled), cancel);

            public void Bind(SimpleNameSyntax[] names, System.Threading.CancellationToken cancel)
            {
                foreach (var name in names)
                    if (!symbols.ContainsKey(name))
                        symbols[name] = inner.GetSymbolInfo(name, cancel);
            }

            // Every name in the file spelled so, in its order
            public IReadOnlyList<SimpleNameSyntax> Named(string name) => SyntaxTree.Named(name);

            public SymbolInfo GetSymbolInfo(SyntaxNode node, System.Threading.CancellationToken cancel = default)
            {
                if (!symbols.TryGetValue(node, out var info))
                    symbols[node] = info = inner.GetSymbolInfo(node, cancel);
                return info;
            }

            public TypeInfo GetTypeInfo(SyntaxNode node, System.Threading.CancellationToken cancel = default)
            {
                if (!types.TryGetValue(node, out var info))
                    types[node] = info = inner.GetTypeInfo(node, cancel);
                return info;
            }

            public Optional<object> GetConstantValue(SyntaxNode node, System.Threading.CancellationToken cancel = default)
            {
                if (!constants.TryGetValue(node, out var info))
                    constants[node] = info = inner.GetConstantValue(node, cancel);
                return info;
            }

            public ISymbol GetDeclaredSymbol(SyntaxNode node, System.Threading.CancellationToken cancel = default)
            {
                if (!declared.TryGetValue(node, out var sym))
                    declared[node] = sym = inner.GetDeclaredSymbol(node, cancel);
                return sym;
            }

            public INamedTypeSymbol GetDeclaredSymbol(BaseTypeDeclarationSyntax node, System.Threading.CancellationToken cancel = default) => (INamedTypeSymbol)GetDeclaredSymbol((SyntaxNode)node, cancel);
            public IMethodSymbol GetDeclaredSymbol(BaseMethodDeclarationSyntax node, System.Threading.CancellationToken cancel = default) => (IMethodSymbol)GetDeclaredSymbol((SyntaxNode)node, cancel);
            public IMethodSymbol GetDeclaredSymbol(AccessorDeclarationSyntax node, System.Threading.CancellationToken cancel = default) => (IMethodSymbol)GetDeclaredSymbol((SyntaxNode)node, cancel);
            public IMethodSymbol GetDeclaredSymbol(LocalFunctionStatementSyntax node, System.Threading.CancellationToken cancel = default) => (IMethodSymbol)GetDeclaredSymbol((SyntaxNode)node, cancel);
            public IPropertySymbol GetDeclaredSymbol(BasePropertyDeclarationSyntax node, System.Threading.CancellationToken cancel = default) => (IPropertySymbol)GetDeclaredSymbol((SyntaxNode)node, cancel);
            public IParameterSymbol GetDeclaredSymbol(ParameterSyntax node, System.Threading.CancellationToken cancel = default) => (IParameterSymbol)GetDeclaredSymbol((SyntaxNode)node, cancel);
            public ILocalSymbol GetDeclaredSymbol(ForEachStatementSyntax node, System.Threading.CancellationToken cancel = default) => (ILocalSymbol)GetDeclaredSymbol((SyntaxNode)node, cancel);
            public IFieldSymbol GetDeclaredSymbol(EnumMemberDeclarationSyntax node, System.Threading.CancellationToken cancel = default) => (IFieldSymbol)GetDeclaredSymbol((SyntaxNode)node, cancel);
            public INamespaceSymbol GetDeclaredSymbol(BaseNamespaceDeclarationSyntax node, System.Threading.CancellationToken cancel = default) => (INamespaceSymbol)GetDeclaredSymbol((SyntaxNode)node, cancel);

            public IOperation GetOperation(SyntaxNode node, System.Threading.CancellationToken cancel = default) => inner.GetOperation(node, cancel);
            public System.Collections.Immutable.ImmutableArray<Diagnostic> GetDiagnostics(Microsoft.CodeAnalysis.Text.TextSpan? span = null, System.Threading.CancellationToken cancel = default) => inner.GetDiagnostics(span, cancel);
            public ISymbol GetEnclosingSymbol(int position, System.Threading.CancellationToken cancel = default) => inner.GetEnclosingSymbol(position, cancel);
            public ForEachStatementInfo GetForEachStatementInfo(CommonForEachStatementSyntax node) => inner.GetForEachStatementInfo(node);
            public System.Collections.Immutable.ImmutableArray<ISymbol> LookupNamespacesAndTypes(int position, INamespaceOrTypeSymbol container = null, string name = null) => inner.LookupNamespacesAndTypes(position, container, name);
            public System.Collections.Immutable.ImmutableArray<ISymbol> LookupSymbols(int position, INamespaceOrTypeSymbol container = null, string name = null, bool includeReducedExtensionMethods = false) => inner.LookupSymbols(position, container, name, includeReducedExtensionMethods);
        }

        readonly Dictionary<IMethodSymbol, Facts> facts = new Dictionary<IMethodSymbol, Facts>(SymbolEqualityComparer.Default);
        readonly Dictionary<SyntaxTree, CachedModel> models;

        // The facts of the code being lowered, or null where there are none (a property, an operator, a constant)
        Facts code;

        CachedModel ModelOf(SyntaxTree tree)
        {
            if (!models.TryGetValue(tree, out var found))
                models[tree] = found = new CachedModel(compilation.GetSemanticModel(tree));
            return found;
        }

        CachedModel ModelOf(SyntaxNode node) => ModelOf(node.SyntaxTree);

        // Every name spelled so, bound on all the machine's threads, a file each, before they are asked for one by one: a
        // name many plain classes have (`Instance`) is most of what a search for it costs
        void BindNames(HashSet<string> spelled)
        {
            var words = WordNumbers(spelled);
            var files = GameTrees().Where(tree => MayHaveAny(tree, words)).Select(tree => ModelOf(tree)).ToList();
            System.Threading.Tasks.Parallel.ForEach(files, new System.Threading.Tasks.ParallelOptions { CancellationToken = cancel }, m => m.Bind(spelled, cancel));
        }

        // ...and these names of each file
        void BindNames(Dictionary<SyntaxTree, SimpleNameSyntax[]> names)
        {
            var files = names.Where(file => file.Value.Length > 0).Select(file => (Model: ModelOf(file.Key), Names: file.Value)).ToList();
            System.Threading.Tasks.Parallel.ForEach(files, new System.Threading.Tasks.ParallelOptions { CancellationToken = cancel }, file => file.Model.Bind(file.Names, cancel));
        }

        // What each expression of these members is, bound so
        void BindAhead(IEnumerable<SyntaxNode> members)
        {
            var asked = members.Where(member => member != null).Select(member => (Member: member, Model: ModelOf(member.SyntaxTree))).Where(at => at.Model.Binds(at.Member)).ToList();
            System.Threading.Tasks.Parallel.ForEach(System.Collections.Concurrent.Partitioner.Create(asked, true), new System.Threading.Tasks.ParallelOptions { CancellationToken = cancel },
                at => at.Model.Bind(at.Member, cancel));
        }

        // ---- What things are ----

        // The match's clock (`Match.deltaTime`, `Match.time`, `Match.tick`, `Match.timeScale`, ...): Purr's `Time`
        // (and `Time.Scale` for the scale), which a method is handed with no parameter written.
        static readonly HashSet<string> MatchClockNames = new HashSet<string>(StringComparer.Ordinal)
        {
            "deltaTime", "fixedDeltaTime", "time", "fixedTime", "unscaledDeltaTime", "unscaledTime", "timeScale", "tick", "dt", "t",
            "DeltaTime", "FixedDeltaTime", "Time", "FixedTime", "UnscaledDeltaTime", "UnscaledTime", "TimeScale", "Tick", "Dt", "T",
            "timeSinceLevelLoad", "TimeSinceLevelLoad", // The match's time since the active scene was loaded alone (Identity.Scenes)
        };

        static bool IsMatchClock(ISymbol symbol) =>
            symbol is IPropertySymbol && symbol.IsStatic && IsPurr(symbol.ContainingType, "Match") && MatchClockNames.Contains(symbol.Name);

        static bool IsMatchFinish(IMethodSymbol method) =>
            method.Name == "Finish" && method.IsStatic && IsPurr(method.ContainingType, "Match") && IsPurrApi(method);

        // Unity's own frame clock (`UnityEngine.Time`) or Godot's (`Godot.Time`): refused in simulated code (PCS0588, saying `Match.<member>`);
        // in a `[View, Native]`, `Time.deltaTime` and `Time.unscaledDeltaTime` are the frame's (`Frame.dt`).
        static bool IsUnityTime(INamedTypeSymbol type) =>
            type != null && type.Name == "Time" && (IsUnity(type) || IsGodotTime(type));

        static bool IsIdentityBase(ITypeSymbol type) =>
            type is INamedTypeSymbol n && NamespaceEquals(n.ContainingNamespace, "PurrNet.Cheetah")
            && (n.Name == "SimulatedIdentity" || n.Name == "SimulatedPlayerIdentity" || IsGodotNodeBase(n));

        // A class that derives from SimulatedIdentity: a component, and the code that runs for the entities that have it.
        static bool IsIdentity(ITypeSymbol type)
        {
            if (type == null || type.TypeKind != TypeKind.Class || IsIdentityBase(type))
                return false;
            for (var b = type.BaseType; b != null; b = b.BaseType)
                if (IsIdentityBase(b))
                    return true;
            return false;
        }

        // Unity's own: a class or an interface of UnityEngine's (an object of the scene, a service), or a list of them.
        // Such a field of an identity is Unity's, no part of the component; the simulation's code reaches none.
        static bool IsUnityOwn(ITypeSymbol type)
        {
            if (IsGodotOwn(type))
                return true;
            if (type == null || type.SpecialType != SpecialType.None)
                return false;
            switch (type)
            {
                case IArrayTypeSymbol array:
                    return IsUnityOwn(array.ElementType);
                case INamedTypeSymbol named:
                    if (IsIdentity(named) || IsCoroutineHandle(named) || IsAssetClass(named) || IsCurveValue(named) || IsPhysicsMaterial2D(named) || IsTileAsset(named))
                        return false;
                    if ((named.TypeKind == TypeKind.Class || named.TypeKind == TypeKind.Interface || named.TypeKind == TypeKind.Delegate)
                        && (NamespaceUnder(named.ContainingNamespace, "UnityEngine")
                            || NamespaceEquals(named.ContainingNamespace, "UnityEditor")
                            || NamespaceEquals(named.ContainingNamespace, "TMPro")))
                        return true;
                    // An action the Inspector sets (InputActionProperty), a map of the class generated of the actions
                    if (named.TypeKind == TypeKind.Struct && (named.ContainingType != null || named.Name == "InputActionProperty") && IsInputAction(named))
                        return true;
                    for (var b = named.BaseType; b != null; b = b.BaseType)
                        if (b.Name == "Object" && NamespaceEquals(b.ContainingNamespace, "UnityEngine"))
                            return true;
                    var args = named.TypeArguments;
                    for (int i = 0; i < args.Length; i++)
                        if (IsUnityOwn(args[i])) return true;
                    return false;
            }
            return false;
        }

        // A component the simulation knows when the code is compiled: an identity's class or an IComponent struct, or
        // the package's PurrRigidbody, which is the Box3D package's Body (Lowerer.Unity.Physics.cs), its PurrRigidbody2D,
        // the Box2D package's (Lowerer.Unity.Physics2D.cs), its PurrWheelCollider, Box3D's Wheel (Lowerer.Unity.Physics.Wheels.cs), and
        // Unity's CharacterController, Box3D's (Lowerer.Unity.Controller.cs).
        static bool IsComponentType(ITypeSymbol type) =>
            type is INamedTypeSymbol n && (IsIdentity(n) || n.TypeKind == TypeKind.Struct && IsComponent(n) || IsKeptBody(n) || IsPurrMeshCollider(n) || IsPurrChunkViewer(n));

        // A wrapper parameter binds the current entity's component. In a static method this selects
        // matching entities. An instance method also makes its class require the component. Commands
        // take values from their caller, and plain views receive Unity objects through the weaver.
        bool IsOwnParameter(IParameterSymbol p) =>
            p != null && !IsIdentity(p.Type) && p.Type.TypeKind == TypeKind.Class && IsComponentType(p.Type)
            && p.ContainingSymbol is IMethodSymbol m && m.MethodKind == MethodKind.Ordinary
            && (m.IsStatic || IsIdentity(m.ContainingType)) && !Has(m, "Command") && !MovedToPlain(m)
            && (Has(m, "Simulate") || Has(m, "On") || Has(m, "OnChanged") || Has(m, "View"));

        enum Api { None, GetComponent, TryGetComponent, HasComponent, AddComponent, AddComponentValue, RemoveComponent, GiveOwnership, RemoveOwnership, Send, DestroyEntity, DestroyObject, Previous, FindAll }

        static Api ApiOf(IMethodSymbol method)
        {
            if (method == null)
                return Api.None;
            method = (method.ReducedFrom ?? method).OriginalDefinition;
            var owner = method.ContainingType;
            // On an `Entity`, and on a reference (Identities): what Unity's own are on a GameObject
            if (IsPurr(owner, "Identities"))
            {
                switch (method.Name)
                {
                    case "GetComponent": return Api.GetComponent;
                    case "TryGetComponent": return Api.TryGetComponent;
                    case "HasComponent": return Api.HasComponent;
                    case "Previous": return Api.Previous;
                }
            }
            if (method.Name == "FindAll" && (IsIdentityBase(owner) || IsPurr(owner, "Match")))
                return Api.FindAll;
            if (IsUnity(owner) && (owner.Name == "Component" || owner.Name == "GameObject"))
            {
                if (method.Name == "GetComponent" && method.TypeParameters.Length == 1 && method.Parameters.Length == 0)
                    return Api.GetComponent;
                if (method.Name == "TryGetComponent" && method.TypeParameters.Length == 1 && method.Parameters.Length == 1)
                    return Api.TryGetComponent;
                if (method.Name == "AddComponent" && method.TypeParameters.Length == 1 && method.Parameters.Length == 0)
                    return Api.AddComponent;
            }
            if (IsUnity(owner) && owner.Name == "Object" && method.Name == "Destroy")
                return Api.DestroyObject;
            if (IsIdentityBase(owner))
            {
                switch (method.Name)
                {
                    case "GetComponent": return method.TypeParameters.Length == 1 && method.Parameters.Length == 0 ? Api.GetComponent : Api.None;
                    case "TryGetComponent": return method.TypeParameters.Length == 1 && method.Parameters.Length == 1 ? Api.TryGetComponent : Api.None;
                    case "HasComponent": return Api.HasComponent;
                    case "AddComponent": return method.Parameters.Length == 0 ? Api.AddComponent : Api.AddComponentValue;
                    case "RemoveComponent": return Api.RemoveComponent;
                    case "GiveOwnership": return Api.GiveOwnership;
                    case "RemoveOwnership": return Api.RemoveOwnership;
                    case "Send": return Api.Send;
                    case "Destroy": return Api.DestroyEntity;
                }
            }
            return Api.None;
        }

        static ExpressionSyntax Strip(ExpressionSyntax e)
        {
            while (true)
            {
                switch (e)
                {
                    case ParenthesizedExpressionSyntax p: e = p.Expression; continue;
                    case PostfixUnaryExpressionSyntax u when u.IsKind(SyntaxKind.SuppressNullableWarningExpression): e = u.Operand; continue;
                    default: return e;
                }
            }
        }

        // What a member or a call is reached through: null where it's named alone (`transform`, `GetComponent<T>()`).
        static ExpressionSyntax ReceiverOf(ExpressionSyntax e)
        {
            e = Strip(e);
            if (e is InvocationExpressionSyntax call)
                e = call.Expression;
            return e is MemberBindingExpressionSyntax ? AskedOf(e) : (e as MemberAccessExpressionSyntax)?.Expression;
        }

        // What the `?.` asks of that a binding is reached through: `target` of `target?.health`, `targets` of `targets?[i]`
        static ExpressionSyntax AskedOf(ExpressionSyntax binding)
        {
            for (var at = binding.Parent; at != null; at = at.Parent)
                if (at is ConditionalAccessExpressionSyntax maybe && maybe.WhenNotNull.Span.Contains(binding.Span))
                    return maybe.Expression;
            return null;
        }

        // Whether `e` is the entity the code runs for, as C# reaches it: nothing (a member named alone), `this`,
        // `gameObject`, `transform`, or a component of it the code holds (a parameter, a local, GetComponent<T>()).
        // Every identity a method holds in this step is of its own entity: a field of another identity's type, a
        // reference to another entity, is refused where it is declared.
        bool SelfEntity(ExpressionSyntax e, Facts f)
        {
            if (e == null)
                return f.Identity != null;
            e = Strip(e);
            if (e is ThisExpressionSyntax || e is BaseExpressionSyntax)
                return f.Identity != null;
            // ...a field the class keeps its own body in (Unity.Physics.Kept), which the locals are read before (OwnBodies)
            if (!(e is InvocationExpressionSyntax) && f.Inline.ContainsKey(e))
                return true;
            var symbol = f.Model.GetSymbolInfo(e).Symbol;
            if (symbol is IFieldSymbol keeps && f.Identity != null && (e is IdentifierNameSyntax || e is MemberAccessExpressionSyntax { Expression: ThisExpressionSyntax or BaseExpressionSyntax }) && IsOwnBody(keeps))
                return true;
            if (symbol is ILocalSymbol || symbol is IParameterSymbol)
                return f.Aliases.ContainsKey(symbol) || f.Candidates.ContainsKey(symbol) || f.TransformAliases.Contains(symbol);
            if (symbol is IPropertySymbol p && (p.Name == "transform" || p.Name == "gameObject") && IsUnity(p.ContainingType))
                return SelfEntity(ReceiverOf(e), f);
            if (e is InvocationExpressionSyntax call && ApiOf(symbol as IMethodSymbol) == Api.GetComponent)
                return SelfEntity(ReceiverOf(call), f);
            return false;
        }

        bool IsSelfTransform(ExpressionSyntax e, Facts f)
        {
            if (e == null)
                return false;
            e = Strip(e);
            var symbol = f.Model.GetSymbolInfo(e).Symbol;
            if (symbol is ILocalSymbol local)
                return f.TransformAliases.Contains(local);
            return symbol is IPropertySymbol p && p.Name == "transform" && IsUnity(p.ContainingType) && SelfEntity(ReceiverOf(e), f);
        }

        bool IsSelfGameObject(ExpressionSyntax e, Facts f)
        {
            if (e == null)
                return false;
            e = Strip(e);
            return f.Model.GetSymbolInfo(e).Symbol is IPropertySymbol p && p.Name == "gameObject" && IsUnity(p.ContainingType) && SelfEntity(ReceiverOf(e), f);
        }

        // The component of the code's entity an expression is: `this`, a parameter or a local that is one, or a
        // GetComponent<T>() written where it's used.
        Bound BoundOf(ExpressionSyntax e, Facts f)
        {
            if (e == null)
                return null;
            e = Strip(e);
            if (e is ThisExpressionSyntax || e is BaseExpressionSyntax)
                return f.Self;
            if (e is InvocationExpressionSyntax call)
                return f.Inline.TryGetValue(call, out var inline) ? inline : null;
            // A field the class keeps its own body in (Unity.Physics.Kept)
            if (f.Inline.TryGetValue(e, out var kept))
                return kept;
            var symbol = f.Model.GetSymbolInfo(e).Symbol;
            return symbol != null && (symbol is ILocalSymbol || symbol is IParameterSymbol) && f.Aliases.TryGetValue(symbol, out var bound) ? bound : null;
        }

        // The parameter of `method` (as the call names it) an argument is for.
        static IParameterSymbol ParameterOf(ArgumentSyntax argument, IMethodSymbol method)
        {
            if (argument.NameColon != null)
                return method.Parameters.FirstOrDefault(p => p.Name == argument.NameColon.Name.Identifier.ValueText);
            int index = ((BaseArgumentListSyntax)argument.Parent).Arguments.IndexOf(argument);
            if (index < method.Parameters.Length)
                return method.Parameters[index];
            return method.Parameters.Length > 0 && method.Parameters[method.Parameters.Length - 1].IsParams ? method.Parameters[method.Parameters.Length - 1] : null;
        }

        static bool IsNull(ExpressionSyntax e) => Strip(e).IsKind(SyntaxKind.NullLiteralExpression);

        // ---- Tests of whether the entity has a component ----

        // A value that is null where the entity has none: GetComponent<T>() of the code's own entity, or a local that
        // is one.
        Presence ComponentValue(ExpressionSyntax e, Facts f)
        {
            e = Strip(e);
            if (e is InvocationExpressionSyntax call)
            {
                var method = f.Model.GetSymbolInfo(call).Symbol as IMethodSymbol;
                if (ApiOf(method) == Api.GetComponent && SelfEntity(ReceiverOf(call), f) && method.TypeArguments[0] is INamedTypeSymbol type && (IsIdentity(type) || IsKeptBody(type)))
                    return new Presence { Type = type, Call = call };
                return null;
            }
            if (e is IdentifierNameSyntax && f.Model.GetSymbolInfo(e).Symbol is ILocalSymbol local && f.Candidates.TryGetValue(local, out var candidate) && candidate.Declarator != null)
                return new Presence { Type = candidate.Type, Variable = local, Call = candidate.Call };
            return null;
        }

        // `e` as a test of whether the code's own entity has a component: HasComponent<T>(), TryGetComponent(out T x),
        // a GetComponent<T>() or a local that is one against null, or as a condition (Unity's objects are true while
        // they exist). Null where it is no such test.
        Presence PresenceOf(ExpressionSyntax e, Facts f)
        {
            e = Strip(e);
            switch (e)
            {
                case PrefixUnaryExpressionSyntax not when not.IsKind(SyntaxKind.LogicalNotExpression):
                {
                    var inner = PresenceOf(not.Operand, f);
                    if (inner != null)
                        inner.Present = !inner.Present;
                    return inner;
                }
                case BinaryExpressionSyntax b when b.IsKind(SyntaxKind.EqualsExpression) || b.IsKind(SyntaxKind.NotEqualsExpression):
                {
                    var side = NamesNone(b.Right) ? b.Left : NamesNone(b.Left) ? b.Right : null;
                    var value = side == null ? null : ComponentValue(side, f);
                    if (value != null)
                        value.Present = b.IsKind(SyntaxKind.NotEqualsExpression);
                    return value;
                }
                case IsPatternExpressionSyntax pattern:
                {
                    bool? present = AsksForOne(pattern.Pattern);
                    var value = present == null ? null : ComponentValue(pattern.Expression, f);
                    if (value != null)
                        value.Present = present.Value;
                    return value;
                }
                case InvocationExpressionSyntax call:
                {
                    var method = f.Model.GetSymbolInfo(call).Symbol as IMethodSymbol;
                    var api = ApiOf(method);
                    if (api == Api.HasComponent && SelfEntity(ReceiverOf(call), f) && method.TypeArguments[0] is INamedTypeSymbol has && IsComponentType(has))
                        return new Presence { Type = has, Present = true, Call = call };
                    // What it gives is named where it's taken (`out Body body`), or thrown away (`out _`)
                    if (api == Api.TryGetComponent && !f.Asked.Contains(call) && SelfEntity(ReceiverOf(call), f) && method.TypeArguments[0] is INamedTypeSymbol tried && IsComponentType(tried)
                        && call.ArgumentList.Arguments[0].Expression is DeclarationExpressionSyntax given)
                    {
                        var variable = given.Designation is SingleVariableDesignationSyntax single ? f.Model.GetDeclaredSymbol(single) as ILocalSymbol : null;
                        return new Presence { Type = tried, Present = true, Variable = variable, Call = call };
                    }
                    break;
                }
            }
            // A Unity object as a condition: `if (body)`, `if (GetComponent<Body>())`
            if (f.Model.GetTypeInfo(e) is var info && info.Type != null && (IsIdentity(info.Type) || IsKeptBody(info.Type)) && info.ConvertedType?.SpecialType == SpecialType.System_Boolean)
            {
                var value = ComponentValue(e, f);
                if (value != null)
                    value.Present = true;
                return value;
            }
            return null;
        }

        static IEnumerable<ExpressionSyntax> Disjuncts(ExpressionSyntax e)
        {
            e = Strip(e);
            if (e is BinaryExpressionSyntax b && b.IsKind(SyntaxKind.LogicalOrExpression))
                return Disjuncts(b.Left).Concat(Disjuncts(b.Right));
            return new[] { e };
        }

        static bool OnlyReturns(StatementSyntax s) =>
            s is ReturnStatementSyntax r && r.Expression == null
            || s is BlockSyntax block && block.Statements.Count == 1 && block.Statements[0] is ReturnStatementSyntax only && only.Expression == null;

        // ---- Learning a method ----

        // Every method Purr runs, and what each reaches, studied before anything is written.
        void Study()
        {
            // Run reaches leaves through the field initializer. Both the generator and full lowering
            // need those call edges before Learn visits a caller, including helpers below each leaf.
            DiscoverBehaviorTrees();
            helpersKnown = !porting; // (Identity.Helpers)
            var entries = new List<Facts>();
            foreach (var tree in GameTrees())
            {
                var m = ModelOf(tree);
                foreach (var syntax in tree.Declared<MethodDeclarationSyntax>())
                {
                    bool data = syntax.Parent is StructDeclarationSyntax;
                    if (syntax.AttributeLists.Count == 0 && !data)
                        continue;
                    if (!(m.GetDeclaredSymbol(syntax) is IMethodSymbol method))
                        continue;
                    // (a class's [View] and [On<T>, Local] are this machine's plain C#, checked as such: Identity.Views)
                    bool entry = Entries.Any(k => Has(method, k)) && !MovedToPlain(method);
                    if (!entry && !(data && IsMarked(method.ContainingType)))
                        continue;
                    var f = Learn(method);
                    if (f != null && entry)
                        entries.Add(f);
                }
            }
            foreach (var f in entries)
            {
                bool local = Has(f.Method, "View") || (Has(f.Method, "On") || Has(f.Method, "OnChanged")) && Has(f.Method, "Local");
                Mark(f, !local, local);
            }
            // Which shown lines are kept true and what the others are handed, now that every write is known
            SettleShown();
            studied = true;
            Settle();
        }

        // A method's facts, learned where the study didn't reach it (a function named as a value, a struct's method).
        Facts FactsOf(IMethodSymbol method)
        {
            if (method == null)
                return null;
            method = (method.ReducedFrom ?? method).OriginalDefinition;
            if (facts.TryGetValue(method, out var known))
                return known;
            var learned = Learn(method);
            if (learned != null)
            {
                Mark(learned, code == null || code.Match || !code.Local, code != null && code.Local);
                SettleShown();
                Settle();
            }
            return learned;
        }

        void Mark(Facts from, bool match, bool local)
        {
            var next = new Stack<Facts>();
            next.Push(from);
            while (next.Count > 0)
            {
                var f = next.Pop();
                if ((!match || f.Match) && (!local || f.Local))
                    continue;
                f.Match |= match;
                f.Local |= local;
                foreach (var run in Runs(f).Concat(f.Later))
                    if (facts.TryGetValue(run, out var callee))
                        next.Push(callee);
            }
        }

        // A method and all it calls, each after its caller. What's left to learn is kept here and not on .NET's stack, which a
        // chain of a thousand calls ends, and with it Unity's compiler
        Facts Learn(IMethodSymbol method)
        {
            var first = LearnAlone(method, out bool known);
            if (first == null || known)
                return first;
            var left = new Stack<IEnumerator<IMethodSymbol>>();
            left.Push(Learned(first).GetEnumerator());
            while (left.Count > 0)
            {
                if (!left.Peek().MoveNext())
                    left.Pop();
                else if (LearnAlone(left.Peek().Current, out known) is Facts f && !known)
                    left.Push(Learned(f).GetEnumerator());
            }
            return first;
        }

        // What is learned with a method: what it calls, what each open call may run and each raise may call, and what it calls later
        IEnumerable<IMethodSymbol> Learned(Facts f)
        {
            foreach (var site in f.Calls.ToList())
                yield return site.Callee;
            foreach (var target in TargetsOf(f))
                yield return target;
            foreach (var raised in RaisedToLearn(f))
                yield return raised;
            foreach (var later in f.Later.ToList())
                yield return later;
        }

        // Everything a method's code may run: what it calls, each body an open call picks between, and what its raises call
        IEnumerable<IMethodSymbol> Runs(Facts f)
        {
            foreach (var site in f.Calls)
            {
                if (site.Callee != null)
                    yield return site.Callee;
                if (openSites.Count > 0 && openSites.TryGetValue(site, out var targets))
                    foreach (var target in targets)
                        yield return target;
            }
            foreach (var raised in RaisedFrom(f))
                yield return raised;
        }

        Facts LearnAlone(IMethodSymbol method, out bool known)
        {
            method = (method.ReducedFrom ?? method).OriginalDefinition;
            known = facts.TryGetValue(method, out var before);
            if (known)
                return before;
            var syntax = method.DeclaringSyntaxReferences.Select(r => r.GetSyntax()).OfType<MethodDeclarationSyntax>()
                .FirstOrDefault(s => s.Body != null || s.ExpressionBody != null);
            // A property's `get` that reaches what a method reaches is learned as one
            SyntaxNode accessor = null;
            if (syntax == null && method.MethodKind == MethodKind.PropertyGet && method.AssociatedSymbol is IPropertySymbol property && IsFunctionProperty(property))
                accessor = GetterOf(property);
            // ...and so is a lambda subscribed to an event (Identity.Events.Lambdas)
            if (syntax == null && accessor == null)
                accessor = HeardLambdaCode(method);
            // ...and a slot of a closed hierarchy of the game's data, by its declaration (Lowerer.Values.Hierarchy.cs)
            if (syntax == null && accessor == null)
                accessor = FamilySlotDeclaration(method);
            // ...and a constructor that makes a value, which asks the match about what it is handed (Lowerer.Small.cs)
            if (syntax == null && accessor == null)
                accessor = MakerDeclaration(method);
            if (syntax == null && accessor == null || IsGenerated(method) && !TakesNode(method))
                return null;
            var f = new Facts { Method = method, Syntax = syntax, Accessor = accessor, Model = ModelOf((SyntaxNode)syntax ?? accessor), Entry = syntax != null && Entries.Any(k => Has(method, k)) };
            facts[method] = f;
            if (!IsStaticCase(method) && IsIdentity(method.ContainingType)) // (a lambda in a static method is static: Identity.Events)
            {
                f.Identity = method.ContainingType;
                f.Self = new Bound { Type = f.Identity };
                // A coroutine is its object's, as Unity's ends with the MonoBehaviour that started it: handed its
                // component, its task is the entity's wherever it starts, so it ends with it, and with the scene a load
                // unloads.
                // So is an `async PurrTask` method's task, Godot C#'s coroutine
                if (IsEnumerator(method.ReturnType) || method.IsAsync && IsPurr(method.ReturnType as INamedTypeSymbol, "PurrTask"))
                    f.Self.Use = Access.Read;
                bool each = HeardEvent(method) is INamedTypeSymbol sent && NotHeard(method, sent) == null;
                f.Heard = each && Has(method, "Local") || NativeEach(method);
                f.Each = each && !f.Heard;
            }
            var changed = Has(method, "OnChanged") ? ResolveOnChanged(syntax, method, report: false) : null;
            var onChangedValues = changed?.ValueParams;
            // Match events and static field changes have no target entity. Select matching rows for
            // any bound component, including plain structs, but never for the old and new values.
            if (method.IsStatic && (changed?.IsStatic == true || Has(method, "On") &&
                MatchEvent(OnEventType(method) ?? method.Parameters.FirstOrDefault(e => IsEvent(e.Type))?.Type)))
            {
                bool each = method.Parameters.Any(p => (onChangedValues == null || !onChangedValues.Any(v => Same(v, p)))
                    && (IsOwnParameter(p) || IsIdentity(p.Type) && !IsReferenceParameter(p)
                        || p.Type.IsValueType && IsComponent(p.Type) && !IsChunkStruct(p.Type)));
                f.Heard = each && Has(method, "Local");
                f.Each = each && !f.Heard;
            }
            // (...and the object's own body or controller a method Purr runs names as a parameter: IsOwnParameter)
            foreach (var p in method.Parameters.Where(p => IsIdentity(p.Type) || IsOwnParameter(p)))
            {
                if (onChangedValues != null && onChangedValues.Any(vp => Same(vp, p)))
                    continue;
                // One the code uses as an entity (tests, keeps, reaches other components of) is a reference
                if (IsReferenceParameter(p))
                    continue;
                var type = (INamedTypeSymbol)p.Type;
                // A method Purr runs is handed the component, which an entity made without it is an error for; a
                // helper is handed what its caller holds
                var bound = f.Entry ? f.Bind(type, true, p.DeclaringSyntaxReferences[0].GetSyntax(), method) : new Bound { Type = type };
                if (bound != f.Self)
                {
                    bound.Parameter = bound.Parameter ?? p;
                    bound.Name = bound.Name ?? p.Name;
                }
                // (`ref` of an object's own body says nothing of it: what the code does with it does)
                if (p.RefKind == RefKind.Ref && IsIdentity(p.Type) || NodeOf(type) != null && IsGenerated(method) && ChangesNode(p))
                    bound.Use = Access.Write;
                f.Aliases[p] = bound;
            }
            if (IsGenerated(method)) // A .purr file's function: its code is Purr's (Lowerer.Godot.Components.cs)
                return f;
            f.TimeParameter = method.Parameters.FirstOrDefault(p => IsPurr(p.Type, "Time"));
            f.WorldParameter = method.Parameters.FirstOrDefault(p => IsPurr(p.Type, "World"));
            f.PhysicsParameter = method.Parameters.FirstOrDefault(p => IsBox3DPhysics(p.Type));
            f.Physics2DParameter = method.Parameters.FirstOrDefault(p => IsBox2DPhysics(p.Type));
            f.ViewTimeParameter = method.Parameters.FirstOrDefault(p => IsPurr(p.Type, "ViewTime"));
            f.DevicesParameter = method.Parameters.FirstOrDefault(p => IsPurr(p.Type, "Devices"));
            var taken = method.Parameters.FirstOrDefault(p => Implements(p.Type, "IInput"));
            f.TakesInput = taken != null;
            f.InputParameter = taken != null && GameInputs().Count > 1 ? null : taken;

            // The statements the simulation doesn't run, first: nothing below reads them
            Sort(f);
            HeardFacts(f); // The C# events its code subscribes to and raises (Identity.Events)
            Locals(f);
            OwnBodies(f);
            VelocityFacts(f); // (Unity.Agents)
            OwnColliders(f);
            InterpolationSets2D(f);
            if (f.Entry)
                Leading(f);
            Classify(f);
            Makes(f);
            GodotLearnSpawns(f);
            Uses(f);
            LookupsRead(f);
            TouchFacts(f);
            StoppableLearned(f);
            FamilyBodies(f); // A slot calls each body it may run (Lowerer.Values.Hierarchy.cs)
            return f;
        }

        // The locals that are a component of the code's entity (`var body = GetComponent<Body>();`, TryGetComponent's
        // `out`) or its Transform (`var t = transform;`), in the order they're declared, and whether each is tested.
        void Locals(Facts f)
        {
            // (one given another component later names whichever it is then)
            void holds(ILocalSymbol local, Candidate candidate)
            {
                if (IsIdentity(candidate.Type) && Reassigned(local, f.Model))
                    AskedOfWorld(f, local, candidate);
                else
                    f.Candidates[local] = candidate;
            }
            foreach (var node in Seen(f))
            {
                if (node is VariableDeclaratorSyntax v && v.Initializer != null && f.Model.GetDeclaredSymbol(v) is ILocalSymbol local)
                {
                    var value = Strip(v.Initializer.Value);
                    if (value is InvocationExpressionSyntax made && f.Model.GetSymbolInfo(made).Symbol is IMethodSymbol get && ApiOf(get) == Api.GetComponent
                        && SelfEntity(ReceiverOf(made), f) && get.TypeArguments[0] is INamedTypeSymbol type && IsComponentType(type) && !PutBack(f, local))
                        holds(local, new Candidate { Type = type, Declarator = v, Call = made });
                    // (one set again, `var at = transform; at = points[0];`, is a local that names an entity)
                    else if (IsSelfTransform(value, f) && !Reassigned(local, f.Model))
                        f.TransformAliases.Add(local);
                }
                else if (node is InvocationExpressionSyntax call && f.Model.GetSymbolInfo(call).Symbol is IMethodSymbol tried && ApiOf(tried) == Api.TryGetComponent
                         && SelfEntity(ReceiverOf(call), f) && tried.TypeArguments[0] is INamedTypeSymbol given && IsComponentType(given)
                         && call.ArgumentList.Arguments[0].Expression is DeclarationExpressionSyntax declared && declared.Designation is SingleVariableDesignationSyntax single
                         && f.Model.GetDeclaredSymbol(single) is ILocalSymbol variable)
                {
                    holds(variable, new Candidate { Type = given, Call = call });
                }
                // `other.TryGetComponent(out Health health)`: a name for another entity's component, a reference
                else if (node is InvocationExpressionSyntax asked && f.Model.GetSymbolInfo(asked).Symbol is IMethodSymbol other && ApiOf(other) == Api.TryGetComponent
                         && !SelfEntity(ReceiverOf(asked), f) && other.TypeArguments[0] is INamedTypeSymbol named && (IsIdentity(named) || IsSimulatedInterface(named) || IsKeptAlone(named))
                         && asked.ArgumentList.Arguments.Last().Expression is DeclarationExpressionSyntax names && names.Designation is SingleVariableDesignationSyntax one
                         && f.Model.GetDeclaredSymbol(one) is ILocalSymbol reference)
                {
                    f.Given[reference] = ReceiverOf(asked);
                }
                // `TryGetComponent(out shield)`, a local or a field declared before: that is given a reference too
                else if (node is InvocationExpressionSyntax into && f.Model.GetSymbolInfo(into).Symbol is IMethodSymbol kept && ApiOf(kept) == Api.TryGetComponent
                         && SelfEntity(ReceiverOf(into), f) && kept.TypeArguments[0] is INamedTypeSymbol sought && IsIdentity(sought)
                         && !(into.ArgumentList.Arguments[0].Expression is DeclarationExpressionSyntax) && !(f.Model.GetSymbolInfo(into.ArgumentList.Arguments[0].Expression).Symbol is IDiscardSymbol))
                {
                    f.Asked.Add(into);
                }
                else if (node is ForEachStatementSyntax loop)
                {
                    ChildLoopFacts(f, loop); // Over a `transform`: its children (Identity.Children)
                    LearnLoop(f, loop);
                }
                else if (node is InvocationExpressionSyntax linq)
                {
                    LearnChain(f, linq);
                }
                else if (node is MemberAccessExpressionSyntax foundCount)
                {
                    LearnFoundCount(f, foundCount);
                }
                else if (node is ForStatementSyntax counted)
                {
                    LearnCounted(f, counted);
                }
                else if (IsGodotHost && node is IsPatternExpressionSyntax pat
                    && f.Model.GetTypeInfo(pat.Expression).Type is ITypeSymbol patExprType
                    && (IsGodotEntityNode(patExprType) || IsIdentity(patExprType)))
                {
                    if (pat.Pattern is DeclarationPatternSyntax dp
                        && f.Model.GetTypeInfo(dp.Type).Type is ITypeSymbol patTarget
                        && (IsIdentity(patTarget) || IsGodotEntityNode(patTarget)))
                    {
                        f.World = Max(f.World, Access.Read);
                        if (dp.Designation is SingleVariableDesignationSyntax sv
                            && f.Model.GetDeclaredSymbol(sv) is ILocalSymbol pv)
                            f.Given[pv] = pat.Expression;
                    }
                    else if (pat.Pattern is TypePatternSyntax tp
                        && f.Model.GetTypeInfo(tp.Type).Type is ITypeSymbol patTarget2
                        && (IsIdentity(patTarget2) || IsGodotEntityNode(patTarget2)))
                    {
                        f.World = Max(f.World, Access.Read);
                    }
                }
            }
            if (f.Candidates.Count == 0)
                return;
            foreach (var node in Seen(f).OfType<ExpressionSyntax>())
            {
                ILocalSymbol tested = null;
                switch (node)
                {
                    case BinaryExpressionSyntax b when (b.IsKind(SyntaxKind.EqualsExpression) || b.IsKind(SyntaxKind.NotEqualsExpression)) && (NamesNone(b.Left) || NamesNone(b.Right)):
                        tested = f.Model.GetSymbolInfo(Strip(NamesNone(b.Right) ? b.Left : b.Right)).Symbol as ILocalSymbol;
                        break;
                    case IsPatternExpressionSyntax pattern:
                        tested = f.Model.GetSymbolInfo(Strip(pattern.Expression)).Symbol as ILocalSymbol;
                        break;
                    case ConditionalAccessExpressionSyntax access:
                        tested = f.Model.GetSymbolInfo(Strip(access.Expression)).Symbol as ILocalSymbol;
                        break;
                    case IdentifierNameSyntax id when f.Model.GetTypeInfo(id).ConvertedType?.SpecialType == SpecialType.System_Boolean:
                        tested = f.Model.GetSymbolInfo(id).Symbol as ILocalSymbol;
                        break;
                }
                if (tested != null && f.Candidates.TryGetValue(tested, out var candidate))
                    candidate.Tested = true;
            }
        }

        // `var vis = GetComponent<Visibility>(); vis.Reset<Secret>(); AddComponent(vis);`: a struct taken out, changed and
        // given back is the copy C# makes, a local of its own the code changes, which AddComponent puts in the entity's place.
        bool PutBack(Facts f, ILocalSymbol local) =>
            local.Type.TypeKind == TypeKind.Struct
            && Seen(f).OfType<InvocationExpressionSyntax>().Any(call =>
                f.Model.GetSymbolInfo(call).Symbol is IMethodSymbol add && ApiOf(add) == Api.AddComponentValue
                && call.ArgumentList.Arguments.Any(a => Strip(a.Expression) is IdentifierNameSyntax given
                    && Same(f.Model.GetSymbolInfo(given).Symbol, local)));

        // The tests at the top of a method Purr runs, each returning: its filters. `if (HasComponent<P>()) return;` is
        // `without P`; `if (!TryGetComponent(out Body body)) return;` and a local from GetComponent<T>() tested for
        // null are the component as a parameter, which an entity may lack (the method doesn't run for it).
        void Leading(Facts f)
        {
            if (f.Syntax.Body == null)
                return;
            foreach (var statement in f.Syntax.Body.Statements)
            {
                if (statement is LocalDeclarationStatementSyntax d && d.Declaration.Variables.Count == 1
                    && f.Model.GetDeclaredSymbol(d.Declaration.Variables[0]) is ILocalSymbol local && f.Candidates.TryGetValue(local, out var declared))
                {
                    declared.Top = true;
                    continue;
                }
                if (!(statement is IfStatementSyntax test) || test.Else != null || !OnlyReturns(test.Statement))
                    break;
                var terms = Disjuncts(test.Condition).Select(t => PresenceOf(t, f)).ToList();
                // A variable the test gives is the component where the code goes on: the code goes on where each
                // term is false, so the term says the entity has none
                if (terms.Any(t => t == null || t.Variable != null && (t.Present || !f.Candidates.TryGetValue(t.Variable, out var c) || c.Declarator != null && !c.Top)))
                    break;
                foreach (var term in terms)
                {
                    bool filtered = !IsOwnBodyType(term.Type) || OwnBodyFilter(f, statement, term);
                    if (term.Variable != null)
                        f.Candidates[term.Variable].Leading = true;
                    else if (filtered)
                        f.Filters.Add(new Filter { With = !term.Present, Type = term.Type });
                }
                f.Consumed.Add(statement);
            }
        }

        void Classify(Facts f)
        {
            foreach (var entry in f.Candidates.ToList())
            {
                var local = (ILocalSymbol)entry.Key;
                var candidate = entry.Value;
                bool needed = candidate.Declarator != null && !candidate.Tested;
                // (a struct's `out` names the component itself, which the code changes by it)
                bool named = candidate.Declarator == null && candidate.Type.TypeKind == TypeKind.Struct;
                if (!candidate.Leading && !named && !IsSelfOf(f, candidate.Type) && (needed ? AddedBefore(candidate.Call, candidate.Type) : AddedAround(candidate.Call, candidate.Type)))
                {
                    AskedOfWorld(f, local, candidate);
                    continue;
                }
                if (candidate.Leading || needed)
                {
                    var bound = f.Bind(candidate.Type, !candidate.Leading, candidate.Call, f.Method);
                    bound.Name = bound.Name ?? local.Name;
                    f.Aliases[local] = bound;
                    continue;
                }
                var lookup = new Lookup { Type = candidate.Type, Variable = local, Declarator = candidate.Declarator, Call = candidate.Call };
                f.Lookups[local] = lookup;
                f.LookupAt[candidate.Call] = lookup;
            }
        }

        // A local that names the own entity's component as one of another entity's is named: a reference, asked of the World
        void AskedOfWorld(Facts f, ILocalSymbol local, Candidate candidate)
        {
            f.Candidates.Remove(local);
            f.Asked.Add(candidate.Call);
            if (candidate.Declarator == null && candidate.Type.TypeKind == TypeKind.Class)
                f.Given[local] = ReceiverOf(candidate.Call);
        }

        // Whether `type` is the class the code is of, or one above it: its own entity has that whatever the code adds
        static bool IsSelfOf(Facts f, INamedTypeSymbol type) => f.Identity != null && (Same(f.Identity, type) || IsUnder(f.Identity, type));

        // What the code reads and writes of the components it holds, the Transform, the clock and the entity, and the
        // methods it calls.
        void Uses(Facts f)
        {
            var m = f.Model;
            // What the code asks of its entity first: a GetComponent<T>() written where it's used is a component the
            // members and the calls around it name
            var calls = new List<KeyValuePair<InvocationExpressionSyntax, IMethodSymbol>>();
            foreach (var call in Seen(f).OfType<InvocationExpressionSyntax>())
                if (m.GetSymbolInfo(call).Symbol is IMethodSymbol method && !f.SetInSpawn.Contains(call.Expression)) // (a call a Spawn takes as its sets: Identity.Entities)
                    calls.Add(new KeyValuePair<InvocationExpressionSyntax, IMethodSymbol>(call, method));
            foreach (var call in calls)
                if (!OfAction(call.Key, m))
                    Asked(f, call.Key, call.Value);
            TagsUsed(f);
            PlayersUsed(f); // (Identity.Players)
            foreach (var call in calls)
                Call(f, call.Key, call.Value);
            foreach (var node in Seen(f))
            {
                if (node is ExpressionSyntax said && SaidBy(said, m) is IMethodSymbol says)
                    f.Calls.Add(new CallSite { Callee = says }); // (Lowerer.Text.Own.cs)
                switch (node)
                {
                    case IdentifierNameSyntax id when !(id.Parent is MemberAccessExpressionSyntax parent && parent.Name == id) && !(id.Parent is MemberBindingExpressionSyntax):
                        Member(f, id, m.GetSymbolInfo(id).Symbol, null, implicitly: true);
                        break;
                    case MemberAccessExpressionSyntax access:
                        Member(f, access, m.GetSymbolInfo(access).Symbol, access.Expression, implicitly: false);
                        break;
                    // `body?.speed`: a member of what the `?.` asks of
                    case MemberBindingExpressionSyntax binding when ReceiverOf(binding) is ExpressionSyntax asked:
                        Member(f, binding, m.GetSymbolInfo(binding).Symbol, asked, implicitly: false);
                        break;
                    // `new PhysicsMaterial2D()`, which the match counts (Unity.Physics2D.Materials)
                    case BaseObjectCreationExpressionSyntax made:
                        Material2DFacts(f, made);
                        MakerSite(f, made); // (Lowerer.Small.cs)
                        break;
                    case ConstructorInitializerSyntax chained:
                        MakerSite(f, chained);
                        break;
                    // The identity itself, handed on: the component is held. Compared, or kept in a place (`Instance =
                    // this`), it is the entity, and nothing of the component is read
                    case ThisExpressionSyntax self when f.Self != null && !(self.Parent is MemberAccessExpressionSyntax) && !(self.Parent is ArgumentSyntax)
                        && !(self.Parent is BinaryExpressionSyntax same && (same.IsKind(SyntaxKind.EqualsExpression) || same.IsKind(SyntaxKind.NotEqualsExpression)))
                        && !(self.Parent is AssignmentExpressionSyntax kept && kept.Right == self && (kept.IsKind(SyntaxKind.SimpleAssignmentExpression) || kept.IsKind(SyntaxKind.CoalesceAssignmentExpression))):
                        f.Self.Use = Max(f.Self.Use, Access.Read);
                        break;
                }
            }
            foreach (var target in Writes(f))
                Written(f, target);
            // A list a call changes, or a struct whose method writes its fields, is written where it is
            foreach (var call in calls)
                if (call.Key.Expression is MemberAccessExpressionSyntax access && Changes(call.Value, access.Expression, f.Model))
                    Written(f, access.Expression, changes: true);
            References(f);
        }

        // A call that asks about the code's own entity, or changes it.
        void Asked(Facts f, InvocationExpressionSyntax call, IMethodSymbol method)
        {
            var api = ApiOf(method);
            var receiver = ReceiverOf(call);
            bool self = SelfEntity(receiver, f);
            InvokeAsked(f, call, method);
            ActiveAsked(f, call, method); // `SetActive` (Identity.Active)
            // GetComponent<Collider2D>(), any object's: asked of the World (Unity.Physics2D.Colliders)
            if (Collider2DAsked(f, method) || PlatformAsked(f, call, method))
                return;
            // ...and a joint's, which AddComponent makes (Unity.Physics.Joints.Code)
            if (JointAsked(f, method) || Joint2DAsked(f, method))
                return;
            // ...and the body a collider is on, `other.GetComponentInParent<PurrRigidbody>()` (Unity.Physics.Kept)
            if (ColliderBodyAsked(f, call, method))
                return;
            // ...and a search of what is above an object or under it, whatever its result goes to (Identity.Children)
            if (SearchesAround(method))
            {
                if (IsPlatformEffector2D(method.TypeArguments[0]))
                    everyBody.Add("turnsEveryPlatform2D");
                if (self)
                    Asks(f, Access.Read);
                else
                    f.World = Max(f.World, Access.Read);
                return;
            }
            switch (api)
            {
                case Api.GetComponent when self && method.TypeArguments[0] is INamedTypeSymbol type && IsComponentType(type):
                    // A local's own value, a component being destroyed, and a test are no use of its data
                    if (f.Candidates.Values.Any(c => c.Call == call) || IsDestroyed(f, call) || InConsumed(f, call))
                        break;
                    if (!f.Asked.Contains(call) && !IsTested(f, call) && !IsSelfOf(f, type) && AddedBefore(call, type))
                        f.Asked.Add(call);
                    if (f.Asked.Contains(call) || IsTested(f, call))
                    {
                        Asks(f, Access.Read);
                        break;
                    }
                    var bound = f.Bind(type, true, call, f.Method);
                    f.Inline[call] = bound;
                    if (type.TypeKind == TypeKind.Struct)
                        bound.Use = Max(bound.Use, Access.Read);
                    break;
                case Api.HasComponent when self:
                    if (!InConsumed(f, call))
                        Asks(f, Access.Read);
                    break;
                case Api.TryGetComponent when self:
                    // One whose variable is a lookup is counted with it
                    if (!InConsumed(f, call) && !f.LookupAt.ContainsKey(call))
                        Asks(f, Access.Read);
                    break;
                case Api.AddComponent:
                case Api.AddComponentValue:
                case Api.RemoveComponent:
                    // On a reference it is that entity's
                    if (self)
                        f.Entity = true;
                    if (api == Api.AddComponent)
                        f.Adds.Add((call, method.TypeArguments[0]));
                    else if (api == Api.AddComponentValue && call.ArgumentList.Arguments.Count > 0)
                        f.Adds.Add((call, f.Model.GetTypeInfo(call.ArgumentList.Arguments[0].Expression).Type));
                    if (api == Api.AddComponent && method.TypeArguments[0].TypeKind == TypeKind.Struct && !(call.Parent is ExpressionStatementSyntax))
                        f.World = Max(f.World, Access.Read); // Its value is a copy of the one added
                    break;
                case Api.GiveOwnership:
                case Api.RemoveOwnership:
                case Api.Send:
                    if (self)
                        f.Entity = true;
                    break;
                case Api.DestroyObject:
                    // Destroy(gameObject), Destroy(this), Destroy(GetComponent<T>()); a reference's is that entity's
                    if (call.ArgumentList.Arguments.Count > 0 && DestroysOwn(f, call.ArgumentList.Arguments[0].Expression))
                        f.Entity = true;
                    break;
            }
        }

        // A call of a method of the game's: what it is handed, its caller holds.
        void Call(Facts f, InvocationExpressionSyntax call, IMethodSymbol method)
        {
            if (OfAction(call, f.Model)) // (Identity.Actions)
                return;
            var receiver = ReceiverOf(call);
            // A Transform's call that changes it: the code's own, or another entity's through the World, which a call
            // that reads another entity's place goes through too
            var original = (method.ReducedFrom ?? method).OriginalDefinition;
            f.Snaps |= IsEntitySnap(original);
            RigidbodyFacts(f, call, original);
            Rigidbody2DFacts(f, call, original);
            ControllerFacts(f, call, original);
            WheelFacts(f, call, original); // (Unity.Physics.Wheels)
            AnimatorCallFacts(f, call, original); // (Unity.Animator)
            AgentCallFacts(f, call, original); // (Unity.Agents)
            NavigationCallFacts(f, call, original);
            GodotLearnCall(f, call, original);
            ChunksNoteCall(f, call, original);
            BehaviorTreeNoteCall(f, call, original, f.Model);
            if (IsPurrMeshCollider(original.ContainingType) && (original.Name == "Set" || original.Name == "Clear"))
            {
                usesPurrMeshCollider = true;
                if (receiver != null)
                {
                    if (BoundOf(receiver, f) is Bound mcBound)
                        Raise(ref mcBound.Use, Access.Write);
                    else if (f.Model.GetSymbolInfo(Strip(receiver)).Symbol is ILocalSymbol mcLocal && f.Lookups.TryGetValue(mcLocal, out var mcLookup))
                        mcLookup.Written = true;
                    else if (HeldOf(receiver, f) is Held mcHeld && mcHeld.Kind == Hold.Reference)
                        f.World = Access.Write;
                }
            }
            if (IsUnity(original.ContainingType) && original.ContainingType.Name == "Transform")
            {
                // What is above an entity is asked of the World and set through the entity (Identity.Hierarchy)
                bool above = TransformAbove.Contains(original.Name);
                if (IsSelfTransform(receiver, f))
                {
                    if (TransformWrites.Contains(original.Name))
                        f.Transform = Access.Write;
                }
                else if (original.Name != "SetParent" && TransformOf(receiver, f) is Held other)
                {
                    f.World = Max(f.World, TransformWrites.Contains(original.Name) && !other.Previous ? Access.Write : Access.Read);
                }
                // The code's own `transform` handed to a call (`target.transform.LookAt(transform)`): its place is
                // read, and its rotation in the world where the call moves along its axes
                foreach (var argument in call.ArgumentList.Arguments)
                {
                    if (!IsSelfTransform(argument.Expression, f))
                        continue;
                    if (above)
                    {
                        f.Entity = true;
                        continue;
                    }
                    f.Transform = Max(f.Transform, Access.Read);
                    if (original.Name == "Translate")
                        f.Above = true;
                }
            }

            // Unity's SmoothDamp with no step given reads the tick's length, as `Time.deltaTime` written does
            if (IsUnity(original.ContainingType) && (original.Name == "SmoothDamp" || original.Name == "SmoothDampAngle") && original.Parameters.Length < 6)
                f.UsesDelta = true;

            // A [ViewCall]'s is a send, and its method this machine's: nothing of it is followed (Identity.ViewCall)
            if (CalledViewLearned(f, call, original, receiver))
                return;
            if (CommandOf(original) != null && SelfEntity(receiver, f))
                f.Entity = true; // (a .purr file's command, for this entity)
            if (!IsWritten(original) || original.MethodKind != MethodKind.Ordinary)
                return;
            // (`base.Tick()` of an entry runs its body as a function: Identity.Inherit)
            if (Entries.Any(k => Has(original, k)) && !IsBaseCall(call))
            {
                // A command of an identity, called for this entity (one called on a reference is that entity's)
                if (Has(original, "Command") && !original.IsStatic && SelfEntity(receiver, f))
                    f.Entity = true;
                return;
            }
            // A helper that is the engine's: said at the call as it is written, and nothing of it is followed (Identity.Helpers)
            if (EngineHelper(original) != null)
                return;
            var site = new CallSite { Node = call, Callee = original };
            // Through an interface classes of the simulation implement: open, to each class's body (Identity.Interfaces)
            bool through = InterfaceSite(site, receiver);
            if (!through && !original.IsStatic && IsIdentity(original.ContainingType))
            {
                site.Receiver = receiver == null || IsThisOrBase(receiver) ? OwnerBound(f, original.ContainingType, call) : OnOwner(f, BoundOf(receiver, f), original.ContainingType, call);
                if (site.Receiver == null && f.Model.GetSymbolInfo(Strip(receiver)).Symbol is ILocalSymbol local && f.Lookups.TryGetValue(local, out var looked))
                    site.Looked = looked; // (read where the callee is handed it: Reach)
                else if (site.Receiver == null)
                {
                    site.Through = receiver;
                }
            }
            foreach (var argument in call.ArgumentList.Arguments)
            {
                var parameter = ParameterOf(argument, method);
                if (parameter == null || !IsIdentity(parameter.Type))
                    continue;
                var original_parameter = original.Parameters.FirstOrDefault(p => p.Name == parameter.Name);
                // What's handed on is held (settled with the callee: a component, or the entity for a reference)
                // ...the component of the class asked where the code's own is of a class under it (Identity.Inherit)
                if (original_parameter != null)
                    site.Arguments.Add(new Passed { Parameter = original_parameter, Bound = OnOwner(f, BoundOf(argument.Expression, f), (INamedTypeSymbol)parameter.Type, argument), Value = argument.Expression });
            }
            if (!through)
                InheritedSite(f, site, receiver);
            FamilySite(site, receiver); // (Lowerer.Values.Hierarchy.cs)
            f.Calls.Add(site);
        }

        static Access Max(Access a, Access b) => a > b ? a : b;

        // The code asks the World about an entity: it is handed the World, and (a helper that runs for one) its own.
        static void Asks(Facts f, Access use)
        {
            f.World = Max(f.World, use);
            f.Looks = true;
            f.Entity |= HasOwn(f);
        }

        // Whether the code runs for an entity, as what Purr runs and an identity's methods do. A static helper and a struct's
        // method have the ones they are handed
        static bool HasOwn(Facts f) => f.Entry || f.Identity != null;

        bool InConsumed(Facts f, SyntaxNode node) => node.Ancestors().Any(f.Consumed.Contains);

        // GetComponent<T>() as what Destroy takes: the component is removed, not read
        bool IsDestroyed(Facts f, InvocationExpressionSyntax call) =>
            call.Parent is ArgumentSyntax argument && argument.Parent?.Parent is InvocationExpressionSyntax outer
            && ApiOf(f.Model.GetSymbolInfo(outer).Symbol as IMethodSymbol) == Api.DestroyObject;

        // GetComponent<T>() tested where it's written: against null, or as a condition
        bool IsTested(Facts f, InvocationExpressionSyntax call)
        {
            SyntaxNode at = call;
            while (at.Parent is ParenthesizedExpressionSyntax)
                at = at.Parent;
            if (at.Parent is BinaryExpressionSyntax b && (b.IsKind(SyntaxKind.EqualsExpression) || b.IsKind(SyntaxKind.NotEqualsExpression)) && (NamesNone(b.Left) || NamesNone(b.Right)))
                return true;
            if (at.Parent is IsPatternExpressionSyntax)
                return true;
            // `GetComponent<T>()?.x`, `GetComponent<T>() ?? other`: what follows says it may be missing
            if (at.Parent is ConditionalAccessExpressionSyntax maybe && maybe.Expression == at || at.Parent is BinaryExpressionSyntax either && either.IsKind(SyntaxKind.CoalesceExpression) && either.Left == at)
                return true;
            return f.Model.GetTypeInfo(call).ConvertedType?.SpecialType == SpecialType.System_Boolean;
        }

        void Member(Facts f, ExpressionSyntax node, ISymbol symbol, ExpressionSyntax receiver, bool implicitly)
        {
            // Unity's `Input`, a device of the Input System's: the player's devices, which the code is handed (Identity.Input)
            LearnDevices(f, node, symbol);
            // The player's camera, and what is asked of its Transform, is the input's: nothing of an entity's (Identity.Screen);
            // so is what names an action the code reads (Identity.Actions)
            if (OfPlayersCamera(node, receiver, f.Model) || node is ExpressionSyntax named && OfAction(named, f.Model))
                return;
            // ...and the match's scenes, read: SceneLoads.Scenes (Identity.Scenes)
            SceneReadFacts(f, node, symbol);
            // `activeSelf`, `activeInHierarchy` of an entity: whether it has a component (Identity.Active)
            if (ActiveFacts(f, node, symbol, receiver))
                return;
            // A static of a simulated class: its class's singleton, or the query a registry is (Identity.Statics)
            if (symbol != null && symbol.IsStatic && StaticUse(f, node, symbol, Access.Read))
                return;
            GodotLearnMember(f, node, symbol, receiver);
            ChunksNoteAccess(f, node, symbol, IsWritten(node));
            if (symbol == null || symbol.IsStatic && !IsUnity(symbol.ContainingType) && !IsGodot(symbol.ContainingType) && !IsMatchClock(symbol) && !IsPurrPhysics(symbol.ContainingType) && !IsPurrPhysics2D(symbol.ContainingType) && !IsChunksType(symbol.ContainingType))
                return;
            // A field the class keeps its own body in is the component, no field of the class's (Unity.Physics.Kept)
            if (KeptBodyUse(f, node))
                return;
            // A CharacterController's member: the controller, or its capsule (Unity.Controller)
            if (ControllerMemberFacts(f, node, symbol, receiver))
                return;
            // ...and a wheel's (Unity.Physics.Wheels)
            if (WheelMemberFacts(f, node, symbol, receiver))
                return;
            // ...and a car's (Unity.Physics.Cars)
            if (CarMemberFacts(f, node, symbol, receiver))
                return;
            // ...and a NavMesh agent's (Unity.Agents)
            if (AgentMemberFacts(f, node, symbol, receiver))
                return;
            // ...and a PurrAnimator's, and a bone's place (Unity.Animator)
            if (AnimatorMemberFacts(f, node, symbol, receiver))
                return;
            // ...and one it keeps its own collider in, the entity's shapes asked of the World (Unity.Physics2D.Colliders)
            if (KeptColliderUse(f, node, symbol))
                return;
            ColliderObjectFacts(f, symbol, receiver);
            LinkObjectFacts(f, symbol, receiver);
            if (PhysicsFacts(f, node, symbol))
                return;
            // A field named in `new Health { hp = 10 }` is the new component's, not this one's
            if (implicitly && IsInitialized(node))
                return;
            var owner = symbol.ContainingType;
            if (IsMatchClock(symbol))
            {
                ClockUse(f, node, symbol); // (Identity.TimeScale)
                return;
            }
            if (IsUnityTime(owner) && symbol.IsStatic)
            {
                if (f.Local && !f.Match && (symbol.Name == "deltaTime" || symbol.Name == "unscaledDeltaTime"))
                    f.UsesDelta = true;
                return;
            }
            if (IsUnity(owner) && owner.Name == "Transform" && !symbol.IsStatic && !implicitly && IsSelfTransform(receiver, f))
            {
                // What is above the entity: asked of the World for it, or set through it. Nothing of its Transform. So
                // is what is under it (Identity.Children)
                if (TransformAbove.Contains(symbol.Name) || TransformUnder.Contains(symbol.Name))
                {
                    if (symbol.Name == "SetParent" || node.Parent is AssignmentExpressionSyntax set && set.Left == node)
                        f.Entity = true;
                    else
                        Asks(f, Access.Read);
                    return;
                }
                f.Transform = Max(f.Transform, Access.Read);
                // What is in the world's space takes what is above the entity
                if (TakesParents(symbol, node, f.Model))
                    f.Above = true;
                // Its place in the world, which Purr's Transform keeps for one held with its entity (Identity.Entities)
                f.Placed |= symbol.Name == "position" || symbol.Name == "GetPositionAndRotation";
                return;
            }
            if (symbol is IPropertySymbol && symbol.Name == "entity" && IsIdentityBase(owner))
            {
                // A reference's `entity` is the reference itself
                if (implicitly || SelfEntity(receiver, f))
                    f.Entity = true;
                return;
            }
            if (symbol is IPropertySymbol && symbol.Name == "owner" && IsIdentityBase(owner))
            {
                if (implicitly || SelfEntity(receiver, f))
                    Asks(f, Access.Read);
                else
                    f.World = Max(f.World, Access.Read);
                return;
            }
            if (!(symbol is IFieldSymbol || symbol is IPropertySymbol) || symbol.IsStatic)
                return;
            // A PackedScene field that is no prefab's is no component's field: one only a view shows, or one a path names (Godot.Prefabs)
            if (IsGodotHost && PrefabOf(TypeHeld(symbol)) is ITypeSymbol scene && IsGodotPackedScene(scene) && !prefabs.Contains(Definition(symbol)))
                return;
            // A body's `Rewind` is its Body's (GodotLearnMember), no field of the class's component
            if (IsGodotHost && symbol.Name == "Rewind" && IsGodotNodeBase(owner))
                return;
            // A field of a component the code holds: its own (named alone, or through `this`), or another's
            Bound bound = null;
            // A property whose `get` is a function: a read of it is a call of it. And so it is where the `get` of another
            // class the entity may be is one (Identity.Inherit)
            if (symbol is IPropertySymbol got)
            {
                bool function = IsIdentity(owner) && IsFunctionProperty(got);
                if (function || FunctionUnder(got, implicitly ? null : receiver, f))
                    Got(f, node, got, implicitly ? null : receiver);
                if (function)
                    return;
            }
            if (IsIdentity(owner))
            {
                bound = OnOwner(f, implicitly || IsThisOrBase(receiver) ? f.Self : BoundOf(receiver, f), owner, node);
                // `flash = 1` writes the field and reads nothing of it
                if (!(node.Parent is AssignmentExpressionSyntax set && set.Left == node && set.IsKind(SyntaxKind.SimpleAssignmentExpression)))
                    f.FieldReads.Add(HandedField(symbol) ?? symbol); // (a property that hands on a field is the field, Identity.Properties)
            }
            else if (!implicitly && (owner.TypeKind == TypeKind.Struct && IsComponent(owner) || IsKeptBody(owner) || IsPurrChunkViewer(owner)))
                bound = BoundOf(receiver, f);
            if (bound != null)
                bound.Use = Max(bound.Use, Access.Read);
            if (!implicitly && f.Model.GetSymbolInfo(Strip(receiver)).Symbol is ILocalSymbol local && f.Lookups.TryGetValue(local, out var lookup))
                lookup.Read = true;
        }

        // A component looked up is read wherever its local is named but as what a method is called on, which is read
        // where the callee is handed it (Reach), and in a test of whether there is one (`shield != null`, written
        // `world.Has`): handed on (`Take(shield)`). As a value (kept in a field, compared) it is the entity (AsValue).
        void LookupsRead(Facts f)
        {
            if (f.Lookups.Count == 0)
                return;
            foreach (var id in Seen(f).OfType<IdentifierNameSyntax>())
            {
                if (!(f.Model.GetSymbolInfo(id).Symbol is ILocalSymbol local) || !f.Lookups.TryGetValue(local, out var lookup) || lookup.Read)
                    continue;
                if (id.Parent is MemberAccessExpressionSyntax on && on.Expression == id && on.Parent is InvocationExpressionSyntax called && called.Expression == on
                    && f.Model.GetSymbolInfo(called).Symbol is IMethodSymbol method && !method.IsStatic && IsIdentity(method.ContainingType))
                    continue;
                if (id.Parent is BinaryExpressionSyntax compared && (compared.IsKind(SyntaxKind.EqualsExpression) || compared.IsKind(SyntaxKind.NotEqualsExpression))
                    && (compared.Left == id ? compared.Right : compared.Left).IsKind(SyntaxKind.NullLiteralExpression)
                    || id.Parent is IsPatternExpressionSyntax pattern && pattern.Expression == id && IsNullPattern(pattern.Pattern)
                    || f.Model.GetTypeInfo(id).ConvertedType?.SpecialType == SpecialType.System_Boolean || AsValue(id, f)
                    || NamesBeside(id, f)) // (kept beside the body: what is read of the body with it, Weight2DFacts says)
                    continue;
                lookup.Read = true;
            }
        }

        static bool IsNullPattern(PatternSyntax p) =>
            p is ConstantPatternSyntax c && c.Expression.IsKind(SyntaxKind.NullLiteralExpression)
            || p is UnaryPatternSyntax not && not.IsKind(SyntaxKind.NotPattern) && IsNullPattern(not.Pattern);

        // A read of a property whose `get` is a function, as the call it is: on the code's own component, on one
        // looked up through the World, or through a reference.
        void Got(Facts f, SyntaxNode at, IPropertySymbol property, ExpressionSyntax receiver)
        {
            var site = new CallSite { Callee = ((IPropertySymbol)property.OriginalDefinition).GetMethod };
            var bound = receiver == null || IsThisOrBase(receiver) ? f.Self : BoundOf(receiver, f);
            site.Receiver = HandedComponent(f, bound) ? bound : OnOwner(f, bound, property.ContainingType, at);
            if (site.Receiver == null && f.Model.GetSymbolInfo(Strip(receiver)).Symbol is ILocalSymbol local && f.Lookups.TryGetValue(local, out var looked))
            {
                site.Looked = looked; // (read where the callee is handed it: Reach)
            }
            else if (site.Receiver == null)
            {
                site.Through = receiver;
            }
            if (!InterfaceSite(site, receiver))
                InheritedSite(f, site, receiver);
            f.Calls.Add(site);
        }

        // Whether a member of the code's own entity's Transform is worked out of what is above the entity (Places): the
        // method is then handed the World, and the entity to ask it about.
        static bool TakesParents(ISymbol member, ExpressionSyntax access, CachedModel m)
        {
            switch (member.Name)
            {
                case "rotation": case "eulerAngles": case "forward": case "up": case "right": case "lossyScale":
                case "localToWorldMatrix": case "worldToLocalMatrix":
                case "TransformPoint": case "InverseTransformPoint": case "TransformVector": case "InverseTransformVector":
                case "TransformDirection": case "InverseTransformDirection":
                case "LookAt": case "RotateAround": case "SetPositionAndRotation": case "GetPositionAndRotation":
                    return true;
                case "Translate":
                case "Rotate":
                {
                    // Translate goes along the entity's axes in the world unless it is told the world's own; Rotate
                    // turns the entity's own rotation unless it is told the world's axes, but about an axis it goes by
                    // whether what is above mirrors the entity
                    if (!(member is IMethodSymbol method) || method.Parameters.Length == 0 || !(access.Parent is InvocationExpressionSyntax call)
                        || call.ArgumentList.Arguments.Count != method.Parameters.Length)
                        return false;
                    var last = method.Parameters[method.Parameters.Length - 1].Type;
                    var said = call.ArgumentList.Arguments[call.ArgumentList.Arguments.Count - 1].Expression;
                    if (last.Name == "Transform")
                        return !IsNull(said);
                    if (member.Name == "Rotate" && method.Parameters.Length >= 2 && method.Parameters[1].Name == "angle")
                        return true;
                    string space = last.Name == "Space" ? (m.GetSymbolInfo(Strip(said)).Symbol as IFieldSymbol)?.Name : "Self";
                    return space == (member.Name == "Translate" ? "Self" : "World");
                }
            }
            return false;
        }

        static bool IsInitialized(SyntaxNode node) =>
            node.Parent is AssignmentExpressionSyntax set && set.Left == node && SetsMember(set);

        // A place the code writes: whose it is. `changes`: a call that changes what it's called on (`vis.Set<Secret>(...)`),
        // where `target` is that and not a name given another value.
        void Written(Facts f, ExpressionSyntax target, bool changes = false)
        {
            if (f.SetInSpawn.Contains(target))
                return;
            var e = Strip(target);
            // `transform.parent = ...` gives the entity a parent: nothing of a Transform is written
            if (IsAbove(f.Model.GetSymbolInfo(e).Symbol))
                return;
            // A Godot body's `Rewind` is its Body's, and nothing of the class's (GodotLearnMember)
            if (IsGodotHost && f.Model.GetSymbolInfo(e).Symbol is IFieldSymbol { Name: "Rewind" } rewind && IsGodotNodeBase(rewind.ContainingType))
                return;
            // A script's `enabled` turns it, and writes nothing of its data (Identity.Enabled)
            if (SwitchedScript(e, f.Model) != null)
                return;
            // The line that keeps the entity's own body in its field writes nothing (Unity.Physics.Kept)
            if (f.KeptLines.Count > 0 && e.Ancestors().Any(f.KeptLines.Contains))
                return;
            // A Rigidbody2D's mass or inertia set writes its Weight, and nothing of the body (Unity.Physics2D.Weight)
            if (Weight2DWritten(f, e))
                return;
            // ...and a Rigidbody's constraints set, its BodySettings (Unity.Physics.Constraints)
            if (ConstraintsWritten(f, e))
                return;
            // ...and a CharacterController's size set writes its capsule (Unity.Controller)
            if (ControllerWritten(f, e))
                return;
            int through = 0;
            while (e != null)
            {
                // ...and what is written through that field is the body's
                if (!(e is InvocationExpressionSyntax) && f.Inline.TryGetValue(e, out var keptBody))
                {
                    keptBody.Use = Access.Write;
                    return;
                }
                if (IsSelfTransform(e, f))
                {
                    f.Transform = Access.Write;
                    return;
                }
                // A static of a simulated class, or a value it keeps, written where it is (Identity.Statics)
                if ((e is IdentifierNameSyntax || e is MemberAccessExpressionSyntax) && f.Model.GetSymbolInfo(e).Symbol is ISymbol kept && kept.IsStatic && StaticUse(f, e, kept, Access.Write))
                    return;
                // A collider or a PlatformEffector2D set through (`door.enabled = false`, `doors[0].isTrigger = true`,
                // `effector.rotationalOffset = 180`), in a field, a list or a local: what changes is its entity's, through
                // the World, and nothing of the class's (Unity.Physics.Colliders)
                if (e != Strip(target) && IsColliderPart(f.Model.GetTypeInfo(e).Type) && (IsPhysicsAnswer(e, f.Model) || IsOwnPart(e, f.Model)))
                    return;
                switch (e)
                {
                    case IdentifierNameSyntax id:
                    {
                        var symbol = f.Model.GetSymbolInfo(id).Symbol;
                        // A local of the game's own data that names a place, or a loop's element: what is written
                        // through it is written where it is kept (Lowerer.Data.Changed.cs)
                        // (`best = drop;` names another element, and writes none)
                        if (symbol is ILocalSymbol named && (e != Strip(target) || changes || target.Parent is ArgumentSyntax) && DataWrittenThrough(named, f.Model) is ExpressionSyntax place && ++through < 16)
                        {
                            e = Strip(place);
                            continue;
                        }
                        if (symbol is ILocalSymbol || symbol is IParameterSymbol)
                        {
                            // The local itself assigned (`body = other;`) writes nothing of the component. A struct's is its value
                            if (e == Strip(target) && !changes && !(symbol is ILocalSymbol whole && whole.Type.TypeKind == TypeKind.Struct))
                                return;
                            if (f.Aliases.TryGetValue(symbol, out var bound))
                            {
                                // A struct taken out of the entity is a copy in C#: changing it changes nothing there. What
                                // TryGetComponent names is the entity's own, as where the test isn't at the top (Lookups)
                                bool tried = f.Candidates.TryGetValue(symbol, out var taken) && taken.Declarator == null;
                                if (bound.Type.TypeKind == TypeKind.Struct && !tried)
                                {
                                    f.CopyWrites.Add(target);
                                }
                                else
                                {
                                    bound.Use = Access.Write;
                                    if (tried)
                                        taken.Written = true;
                                }
                            }
                            else if (f.Lookups.TryGetValue(symbol, out var lookup))
                            {
                                lookup.Written = true;
                            }
                            else if (IsCopyOfAdded(f, id))
                            {
                                f.CopyWrites.Add(target);
                            }
                        }
                        else if ((symbol is IFieldSymbol || symbol is IPropertySymbol) && !symbol.IsStatic && f.Self != null && IsIdentity(symbol.ContainingType)
                            && !IsInitialized(id))
                        {
                            OwnerBound(f, symbol.ContainingType, id).Use = Access.Write;
                            f.FieldWrites.Add(HandedField(symbol) ?? symbol);
                        }
                        return;
                    }
                    case MemberAccessExpressionSyntax access:
                    {
                        var symbol = f.Model.GetSymbolInfo(access).Symbol;
                        if ((symbol is IFieldSymbol || symbol is IPropertySymbol) && !symbol.IsStatic && IsIdentity(symbol.ContainingType))
                            f.FieldWrites.Add(HandedField(symbol) ?? symbol);
                        // Another entity's component, or its Transform: changed through the World
                        if (Through(access, f) is Held other && other.Kind == Hold.Reference)
                        {
                            f.World = Access.Write;
                            if (!other.Transform)
                                f.Edited.Add(other.Type);
                            return;
                        }
                        if ((symbol is IFieldSymbol || symbol is IPropertySymbol) && !symbol.IsStatic && f.Self != null && IsIdentity(symbol.ContainingType)
                            && IsThisOrBase(access.Expression))
                        {
                            OwnerBound(f, symbol.ContainingType, access).Use = Access.Write;
                            return;
                        }
                        // GodotLearnMember records the write on our binding or through World on another
                        // node. Stop before the field holding that node's entity, which is only read.
                        if (IsGodotHost && symbol is IPropertySymbol && IsGodot(symbol.ContainingType)
                            && (SelfEntity(access.Expression, f) || IsGodotEntityNode(symbol.ContainingType)))
                            return;
                        if (OwnerWritten(f, access, symbol))
                            return;
                        e = Strip(access.Expression);
                        continue;
                    }
                    case ElementAccessExpressionSyntax element:
                        e = Strip(element.Expression);
                        continue;
                    case InvocationExpressionSyntax call:
                        if (f.Inline.TryGetValue(call, out var inline))
                        {
                            inline.Use = Access.Write;
                            if (inline.Type.TypeKind == TypeKind.Struct)
                                f.CopyWrites.Add(target);
                        }
                        else if (IsCopyOfAdded(f, call))
                        {
                            f.CopyWrites.Add(target);
                        }
                        return;
                    default:
                        return;
                }
            }
        }

        // Where a component looked up through the World is used. One the code only reads is read where its test is
        // (`world.TryGet`); one it changes is changed where it is, in the block its test guards (`world.Edit`): an
        // `if` with no `else` whose condition is the test alone, or what follows `if (...) return;` among the
        // method's own statements.
        bool Place(Facts f, Lookup lookup)
        {
            var world = f.World;
            bool entity = f.Entity;
            Asks(f, lookup.Written ? Access.Write : Access.Read);
            bool raised = f.World != world || f.Entity != entity;
            lookup.EditIf = lookup.EditRest = null;
            lookup.Refused = null;
            if (!lookup.Written)
                return raised;
            var uses = Seen(f).OfType<IdentifierNameSyntax>()
                .Where(id => id.Identifier.ValueText == lookup.Variable.Name && Same(f.Model.GetSymbolInfo(id).Symbol, lookup.Variable)).ToList();
            foreach (var test in Seen(f).OfType<IfStatementSyntax>())
            {
                var presence = PresenceOf(test.Condition, f);
                if (presence == null || !(lookup.Declarator != null ? Same(presence.Variable, lookup.Variable) : presence.Call == lookup.Call))
                    continue;
                // What the test's own condition names is no use to place
                var others = uses.Where(u => !test.Condition.Span.Contains(u.Span)).ToList();
                if (presence.Present && test.Else == null && others.All(u => test.Statement.Span.Contains(u.Span)))
                {
                    lookup.EditIf = test;
                    return raised;
                }
                if (!presence.Present && test.Else == null && OnlyReturns(test.Statement) && f.Syntax != null && test.Parent == f.Syntax.Body && f.Method.ReturnsVoid
                    && others.All(u => u.SpanStart > test.Span.End))
                {
                    lookup.EditRest = test;
                    return raised;
                }
            }
            // Said where it's written
            var written = Writes(f).FirstOrDefault(target => uses.Any(u => target.Span.Contains(u.Span)));
            lookup.Refused = written ?? uses.FirstOrDefault() ?? (SyntaxNode)lookup.Call;
            return raised;
        }

        // ---- Settling: what callers hold for the methods they call, then the names ----

        void Settle()
        {
            foreach (var f in facts.Values)
            {
                // The frame's own time for code only this machine's reaches; the tick's for the simulation's
                bool local = f.Local && !f.Match;
                f.Time = f.Time || f.UsesTick || f.UsesDelta && !local;
                // The devices, for what reads them where a method can be handed any (Identity.Input); the screen (Identity.Screen)
                SettleScreen(f);
                f.Devices = f.Devices || f.DevicesParameter != null || f.ReadsDevices && NoDevices(f) == null;
                // The layer matrix the code changes, which a method that reads it is handed (Unity.Physics2D.LayerMatrix)
                SettleLayerReads2D(f);
            }
            SettleSnapped(); // Whose writes of a body's place are its Transform's too (Unity.Physics.Snap)
            foreach (var f in facts.Values.Where(f => f.Above))
            {
                Raise(ref f.World, Access.Read);
                f.Placed = true;
            }
            Reach();
            SettleSampled(); // Who reads Godot's actions for an input's `Sample` (Godot.InputMap)
            foreach (var f in facts.Values)
                Name(f);
            // A query a method hands a function is bound as the function reads it: the rows' component where any
            // function down the calls reads their fields
            for (bool changed = true; changed;)
            {
                changed = false;
                foreach (var f in facts.Values)
                {
                    foreach (var site in f.Calls)
                    {
                        // (a function says its own, and purrc hands them on, but to one a struct's method calls: PassesForMember)
                        if (!facts.TryGetValue(site.Callee, out var callee) || callee.Entry || !IsMember(callee.Method) && !IsMember(f.Method) && !f.ForMember)
                            continue;
                        foreach (var query in callee.Queries.Where(q => q.Read))
                        {
                            var mine = f.Queries.FirstOrDefault(q => SameQuery(q, query));
                            if (mine == null || mine.Read)
                                continue;
                            mine.Read = changed = true;
                        }
                    }
                }
            }
        }

        void Reach()
        {
            for (bool changed = true; changed;)
            {
                changed = false;
                // Where a component looked up through the World is read or changed, which asks the World of its method
                foreach (var f in facts.Values)
                    foreach (var lookup in f.Lookups.Values)
                        changed |= Place(f, lookup);
                // An AddComponent that has to give its entity a Transform asks the World whether it has one
                foreach (var f in facts.Values)
                    foreach (var added in f.Adds)
                        if (GivesTransform(f, added.Call, added.Type) || IsLink(added.Type)) // (...and one of a link, whether it has one already)
                            changed |= Raise(ref f.World, Access.Read);
                foreach (var f in facts.Values.ToList())
                {
                    changed |= ReachRaised(f); // What the methods its raises call reach (Identity.Events)
                    foreach (var site in f.Calls)
                    {
                        // A component looked up is read where the call is handed it: `if (TryGetComponent(out Shield
                        // shield)) shield.Mark();` asks only whether there is one where `Mark` takes the World and the
                        // entity, not the Shield (Lowerer.Identity.Given.cs). Read wherever the callee isn't settled here.
                        if (site.Looked != null && !site.Looked.Read && (IsOpenSite(site) || !facts.TryGetValue(site.Callee, out var handed)
                            || handed.Entry || handed.Self != null && handed.Self.Use != Access.None))
                        {
                            site.Looked.Read = true;
                            changed = true;
                        }
                        // One whose body turns on the entity's class is settled with the bodies it may run (Identity.Inherit)
                        if (IsOpenSite(site))
                        {
                            changed |= ReachTargets(f, site);
                            continue;
                        }
                        if (!facts.TryGetValue(site.Callee, out var callee))
                            continue;
                        // A method that changes its component, called on one looked up, changes that one
                        if (callee.Self != null && site.Looked != null && callee.Self.Use == Access.Write && !site.Looked.Written)
                        {
                            site.Looked.Written = true;
                            changed = true;
                        }
                        // What a call reaches is purrc's to hand on (`given`), but what one of a struct's method is
                        // passed, its caller has (Identity.Given, `MemberArguments`)
                        changed |= IsMember(callee.Method) ? Passes(f, callee) : PassesForMember(f, callee);
                        if (callee.WorldParameter == null)
                            changed |= Raise(ref f.World, callee.World);
                        if (callee.Switches2D && !f.Switches2D)
                        {
                            f.Switches2D = true;
                            changed = true;
                        }
                        if (callee.Shapes2D && !f.Shapes2D)
                        {
                            f.Shapes2D = true;
                            changed = true;
                        }
                        if (callee.Sizes3D && !f.Sizes3D || callee.Sizes2D && !f.Sizes2D)
                        {
                            f.Sizes3D |= callee.Sizes3D;
                            f.Sizes2D |= callee.Sizes2D;
                            changed = true;
                        }
                        if (callee.Platforms2D && !f.Platforms2D)
                        {
                            f.Platforms2D = true;
                            changed = true;
                        }
                        // The devices a callee reads are its caller's to pass on, where the caller can be handed any
                        // and the call is for its own entity: another entity's are another player's (Identity.Input)
                        if (callee.Devices && !callee.Entry && callee.DevicesParameter == null && !f.Devices && NoDevices(f) == null && !ForAnother(site, f))
                        {
                            f.Devices = true;
                            changed = true;
                        }
                        if (callee.ViewTime && !callee.Entry && callee.ViewTimeParameter == null && !f.ViewTime && NoDevices(f) == null && !ForAnother(site, f))
                        {
                            f.ViewTime = true;
                            changed = true;
                        }
                        changed |= ReachScreen(f, callee, site);
                        // A method called for another entity is handed that entity and its component: the caller's
                        // own are no part of it, and a reference's component is read or changed through the World
                        var through = site.Through == null ? null : HeldOf(site.Through, f);
                        if (through != null && through.Kind != Hold.Own)
                        {
                            // ...and its components of the classes above its own (Identity.Inherit)
                            changed |= ReachLineage(f, through, callee);
                        }
                        else if (HandedComponent(f, site.Receiver))
                        {
                            // ...and one called on a component the code is handed runs for that component's entity
                            // (Identity.Entities, Handed), which needs what it runs beside that (NeedsOf)
                            changed |= HandedReach(site.Receiver, callee) | calledOnHanded.Add(callee.Method);
                        }
                        else if (PicksItsOwnAt(f, site) || LooksItUp(site, callee))
                        {
                            // The code isn't handed what this body reaches of the entity, which needs it all the same (NeedsOf)
                            changed |= pickedByClass.Add(callee.Method) | f.Beside.Add(callee.Method);
                            changed |= Raise(ref f.ChunksStreaming, callee.ChunksStreaming); // (that is no entity's)
                        }
                        else
                        {
                            changed |= Raise(ref f.Transform, callee.Transform);
                            changed |= Raise(ref f.GodotBody3D, callee.GodotBody3D);
                            changed |= Raise(ref f.GodotBody2D, callee.GodotBody2D);
                            changed |= Raise(ref f.GodotChar3D, callee.GodotChar3D);
                            changed |= Raise(ref f.GodotChar2D, callee.GodotChar2D);
                            changed |= Raise(ref f.GodotLayers, callee.GodotLayers);
                            changed |= Raise(ref f.GodotVehicle, callee.GodotVehicle);
                            changed |= Raise(ref f.GodotAngles, callee.GodotAngles);
                            changed |= Raise(ref f.ChunksStreaming, callee.ChunksStreaming);
                            int beside = f.Beside.Count;
                            f.Beside.UnionWith(callee.Beside);
                            changed |= f.Beside.Count != beside;
                            if (callee.Placed && !f.Placed)
                                f.Placed = changed = true;
                            if (callee.Entity && !f.Entity)
                            {
                                f.Entity = true;
                                changed = true;
                            }
                            if (callee.Looks && !f.Looks)
                                f.Looks = changed = true;
                            if (callee.Self != null && site.Receiver != null)
                                changed |= Raise(ref site.Receiver.Use, callee.Self.Use);
                            foreach (var need in callee.Components.Where(b => b.Parameter == null || callee.Entry))
                            {
                                var mine = f.Find(need.Type);
                                if (mine == null || need.Needed && !mine.Needed)
                                {
                                    mine = f.Bind(need.Type, need.Needed, need.At, need.By);
                                    changed = true;
                                }
                                changed |= Raise(ref mine.Use, need.Use);
                            }
                        }
                        foreach (var argument in site.Arguments)
                        {
                            // A parameter that is a reference takes the entity, which is no use of the component
                            if (!callee.Aliases.TryGetValue(argument.Parameter, out var parameter))
                                continue;
                            var use = Max(parameter.Use, Access.Read);
                            // A component looked up (`if (TryGetComponent(out Shield a)) Take(a);`) handed to a method
                            // that changes it is changed where its test is, as one the code changes itself (Place)
                            if (argument.Bound == null && use == Access.Write && Strip(argument.Value) is IdentifierNameSyntax named
                                && f.Model.GetSymbolInfo(named).Symbol is ILocalSymbol local && f.Lookups.TryGetValue(local, out var looked) && !looked.Written)
                            {
                                looked.Written = true;
                                changed = true;
                            }
                            if (argument.Bound != null)
                                changed |= Raise(ref argument.Bound.Use, use);
                            else if (HeldOf(argument.Value, f) is Held passed)
                                changed |= Reached(f, HandedAs(passed, argument.Parameter.Type, argument.Value, f), use);
                            // ...and the entity of a component it is handed, where it needs it (Identity.Entities, Handed)
                            if (parameter.EntityHanded)
                                changed |= EntityPassed(f, argument);
                        }
                    }
                    changed |= ReachHanded(f); // (Identity.Facts.Handed)
                    changed |= ReachCopies(f); // (Identity.Copies)
                }
            }
        }

        // A property of a component the code looked up, or that the entity may lack: what it reads of the entity is the
        // World's to give, where the read is (Identity.Properties)
        static bool LooksItUp(CallSite site, Facts callee) => site.Node == null && site.Receiver == null && callee.Self != null;

        // The clock, the physics, the statics and the queries a struct's method takes: whoever calls it has them to pass
        bool Passes(Facts f, Facts callee)
        {
            bool changed = false;
            if (callee.Time && callee.TimeParameter == null && !f.Time)
                f.Time = changed = true;
            if (callee.PhysicsParameter == null)
                changed |= Raise(ref f.Physics, callee.Physics);
            if (callee.Physics2DParameter == null)
                changed |= Raise(ref f.Physics2D, callee.Physics2D);
            foreach (var kept in callee.Statics)
                if (!f.Statics.TryGetValue(kept.Key, out var mine) || kept.Value > mine)
                {
                    f.Statics[kept.Key] = Max(mine, kept.Value);
                    changed = true;
                }
            foreach (var query in callee.Queries.Where(q => !f.Queries.Any(mine => SameQuery(mine, q))).ToList())
            {
                f.Queries.Add(new FoundQuery { Type = query.Type, Tag = query.Tag, Inactive = query.Inactive, Named = query.Named, Owned = query.Owned });
                changed = true;
            }
            return changed;
        }

        // ...and that method can't be given anything, so what the functions it calls reach, however far down, is its own
        // need too
        bool PassesForMember(Facts f, Facts callee)
        {
            if (!IsMember(f.Method) && !f.ForMember)
                return false;
            bool changed = !callee.ForMember;
            callee.ForMember = true;
            return Passes(f, callee) || changed;
        }

        static bool Raise(ref Access mine, Access theirs)
        {
            if (theirs <= mine)
                return false;
            mine = theirs;
            return true;
        }

        // The names a method's code declares: its parameters', its locals', its lambdas' parameters'
        Dictionary<string, int> DeclaredNames(Facts f)
        {
            var counts = new Dictionary<string, int>(StringComparer.Ordinal);
            void declare(string name) => counts[name] = counts.TryGetValue(name, out var n) ? n + 1 : 1;
            foreach (var p in f.Method.Parameters)
                declare(p.Name);
            // A ScriptableObject's method is handed its row as `self` (ScriptableObjects, RowParameter)
            if (RowParameter(f.Method) != null)
                declare("self");
            foreach (var node in f.Code.DescendantNodes())
            {
                switch (node)
                {
                    case VariableDeclaratorSyntax v: declare(v.Identifier.ValueText); break;
                    case SingleVariableDesignationSyntax s: declare(s.Identifier.ValueText); break;
                    case ForEachStatementSyntax fe: declare(fe.Identifier.ValueText); break;
                    case ParameterSyntax p when !(p.Parent?.Parent is MethodDeclarationSyntax): declare(p.Identifier.ValueText); break;
                }
            }
            return counts;
        }

        // The names of what a method is handed with no name in C#: the class's own in lower case for its component
        // (`health`), a local's where the code named one (`var body = GetComponent<Body>();`), `transform`, `time`,
        // `world`, and `self` for a helper's entity; each changed where the method has that name for something else.
        void Name(Facts f)
        {
            var counts = f.Names ??= DeclaredNames(f);
            var taken = new HashSet<string>(counts.Keys, StringComparer.Ordinal);
            // A struct's or a data class's method reads its fields by their names alone, so nothing it is handed has one
            // of them: `float time` in a state that adds `Match.deltaTime` to it. In a hierarchy, every class's (Family)
            if (IsMember(f.Method))
            {
                if (KeptFamily(f.Method.ContainingType) is Family family)
                {
                    taken.UnionWith(family.Fields.Select(field => field.Name));
                    taken.Add(family.Tag);
                }
                else
                    taken.UnionWith(f.Method.ContainingType.GetMembers()
                        .Where(m => !m.IsStatic && !m.IsImplicitlyDeclared && (m is IFieldSymbol || m is IPropertySymbol property && IsAutoProperty(property))).Select(m => m.Name));
            }
            string unique(string wanted, string otherwise)
            {
                string name = IsLanguages(wanted) || taken.Contains(wanted) ? otherwise : wanted;
                for (int n = 2; taken.Contains(name); n++)
                    name = otherwise + n;
                taken.Add(name);
                return name;
            }
            string camel(string type) => char.ToLowerInvariant(type[0]) + type.Substring(1);

            // Godot emits fixed names for its implicit physics parameters. A node parameter
            // can have the same C# name, so give its component a distinct name in Purr.
            if (IsGodotHost)
                foreach (var bound in f.Components)
                    if (bound.Parameter != null && (bound.Name switch
                    {
                        "body" => f.GodotBody3D != Access.None || f.GodotBody2D != Access.None,
                        "character" => f.GodotChar3D != Access.None || f.GodotChar2D != Access.None,
                        "layers" => f.GodotLayers != Access.None,
                        "vehicle" => f.GodotVehicle != Access.None,
                        "filter" => f.GodotLayers == Access.Write,
                        OwnAngles => f.GodotAngles != Access.None,
                        _ => false
                    }))
                        bound.Name = unique(bound.Name, "own" + Capitalize(bound.Name));

            // A component named by a local keeps the local's name while nothing else in the method has it
            foreach (var bound in f.Components.Concat(f.Self == null ? Enumerable.Empty<Bound>() : new[] { f.Self }))
            {
                if (bound.Parameter != null)
                    continue;
                var alias = f.Aliases.Where(a => a.Value == bound && a.Key is ILocalSymbol).Select(a => a.Key.Name).FirstOrDefault();
                bound.Name = alias != null && counts[alias] == 1 && !IsLanguages(alias) ? alias : null;
                // ...and one a field keeps (`rb = GetComponent<Rigidbody>();`), the field's, where no local has it
                if (bound.Name == null && f.KeptNames.TryGetValue(bound, out var kept) && !taken.Contains(kept) && !IsLanguages(kept))
                    bound.Name = kept;
                if (bound.Name != null)
                    taken.Add(bound.Name);
            }
            foreach (var bound in (f.Self == null ? Enumerable.Empty<Bound>() : new[] { f.Self }).Concat(f.Components))
                if (bound.Name == null)
                {
                    // One of the package's own physics components is named as Unity's of its name is (PhysicsName),
                    // so that the two write the same Purr
                    string type = PhysicsName(bound.Type);
                    bound.Name = unique(camel(type), "own" + type);
                }
            f.TransformName = unique("transform", "ownTransform");
            f.TimeName = f.TimeParameter?.Name ?? unique("time", "tickTime");
            f.WorldName = f.WorldParameter?.Name ?? unique("world", "theWorld");
            f.PhysicsName = f.PhysicsParameter?.Name ?? unique("physics", "ownPhysics");
            f.Physics2DName = f.Physics2DParameter?.Name ?? unique("physics2D", "ownPhysics2D");
            f.ViewTimeName = f.ViewTimeParameter?.Name ?? unique("viewTime", "ownViewTime");
            f.DevicesName = f.DevicesParameter?.Name ?? unique("devices", "theDevices");
            f.TouchName = (TouchNamed(f.Method) ?? JointNamed(f.Method)) is string touch ? unique(touch, "the" + Capitalize(touch)) : null;
            f.ScreenName = f.InputParameter?.Name ?? unique("playerInput", "ownInput");
            f.EntityName = unique("self", "ownEntity");
            // The entity of each component it is handed whose methods it calls need (Identity.Entities, Handed)
            foreach (var handed in f.Method.Parameters.Select(p => f.Aliases.TryGetValue(p, out var b) ? b : null).Where(b => b != null && b.EntityHanded && b.Parameter != null).Distinct())
                handed.EntityName = unique(handed.Parameter.Name + "Entity", "entityOf" + Capitalize(handed.Parameter.Name));
            foreach (var lookup in f.Lookups.Values.Where(l => l.Declarator != null))
                lookup.Has = unique("has" + Capitalize(lookup.Variable.Name), "has" + Capitalize(lookup.Variable.Name) + "Component");
            if (f.Heard)
            {
                f.HeardRows = f.Identity == null ? unique("matches", "matchingEntities") : unique("every" + f.Identity.Name, "all" + f.Identity.Name);
                f.HeardRow = unique("each", "eachEntity");
            }
            // The query a loop over FindAll<Enemy>() reads, and the name its rows have the component under
            foreach (var query in f.Queries)
            {
                // The component is a binding where a loop reads its rows as the query has them. A loop that also
                // changes its rows reads them through the World (they are references from the change on), and a
                // binding nothing reads is purrc's error: `with` then, which makes no other system wait either.
                query.Read = f.Found.Values.Any(loop => loop.Query == query && loop.Read && !loop.Written) || IsRigidbody(query.Type); // (...and a search for the Rigidbodies reads its rows' type: Unity.Physics.Kept, IsBodySearch)
                query.Changed = f.Found.Values.Any(loop => loop.Query == query && loop.Changed);
                query.Name = unique("every" + QueryLabel(query), "all" + QueryLabel(query));
                query.Binding = camel(QueryLabel(query));
            }
            // The singletons of the statics it uses, each named after its class
            f.StaticsNames.Clear();
            foreach (var owner in f.Statics.Keys.OrderBy(Qualified, StringComparer.Ordinal))
                f.StaticsNames[owner] = unique(camel(RecordOf(owner).Name), "the" + RecordOf(owner).Name);
            f.Taken = taken;
        }

        // ---- What a class needs: for where its entities are made, and for Unity's side ----

        sealed class Need
        {
            public INamedTypeSymbol Type;
            public IMethodSymbol By;
            public SyntaxNode At;
        }

        // What the methods the simulation calls on an identity need of its entity: the components an entity made
        // without is an error for, and whether any reaches the Transform.
        // Whether an AddComponent has to give its entity a Transform: the identity it adds has code that reaches
        // `transform`, and nothing says the entity has one already. It has where the code adding is handed its own
        // entity's Transform, or is a method of an identity that needs one itself, or adds to a reference of such an
        // identity's type (every entity with that identity was made with a Transform, or given one here).
        bool GivesTransform(Facts f, InvocationExpressionSyntax call, ITypeSymbol added)
        {
            if (!(added is INamedTypeSymbol identity) || !IsIdentity(identity) || !NeedsTransform(identity))
                return false;
            var receiver = ReceiverOf(call);
            if (receiver == null || SelfEntity(receiver, f))
                return f.Transform == Access.None && !(f.Identity != null && NeedsTransform(f.Identity));
            return !(f.Model.GetTypeInfo(receiver).Type is INamedTypeSymbol of && IsIdentity(of) && NeedsTransform(of));
        }

        // `with`: the classes an entity is made with. Null where that isn't known, as of a prefab: any may be beside it
        List<Need> NeedsOf(INamedTypeSymbol identity, out bool transform, IReadOnlyList<INamedTypeSymbol> with = null)
        {
            // The components of the classes above it first (Identity.Inherit)
            var needs = LineageNeeds(identity, with).ToList();
            transform = godotReferencedTransforms?.Contains(identity) == true;
            // ...and the methods an `Invoke` names, which the handler written for each is handed the same
            foreach (var f in facts.Values.Where(f => (f.Entry || invokedLater.Contains(f.Method)) && Same(f.Identity, identity)).OrderBy(f => f.Syntax.SpanStart))
            {
                transform |= f.Transform != Access.None;
                foreach (var bound in f.Components.Where(b => b.Needed && !needs.Any(n => Same(n.Type, b.Type))))
                    needs.Add(new Need { Type = bound.Type, By = bound.By ?? f.Method, At = bound.At });
            }
            // ...and the methods other code calls for one of its entities (Identity.Entities, Beyond): what they reach
            // of it beyond its fields, it needs
            foreach (var f in facts.Values.Where(f => !f.Entry && calledForAnother.Contains(f.Method) && Same(f.Identity, identity)).OrderBy(f => f.Code.SpanStart))
            {
                transform |= f.Transform != Access.None;
                foreach (var bound in f.Components.Where(b => b.Needed && b.Parameter == null && !needs.Any(n => Same(n.Type, b.Type))))
                    needs.Add(new Need { Type = bound.Type, By = bound.By ?? f.Method, At = bound.At });
            }
            // ...and what those run without being handed what it reaches, where the entity has the component it's of, or code may
            // add one: a lone `Weapon` needs nothing of what `if (TryGetComponent(out Weapon weapon)) hit = weapon.Damage;` asks
            // of a Player's
            var called = facts.Values.Where(f => IsUnder(identity, f.Identity)).OrderBy(f => f.Code.SpanStart).ToList();
            var running = called.Where(f => f.Entry || invokedLater.Contains(f.Method) || calledForAnother.Contains(f.Method)).ToList();
            var handed = called.Where(f => calledOnHanded.Contains(f.Method)).ToList();
            bool MayHave(INamedTypeSymbol type) => with == null || IsUnder(identity, type) || needs.Any(n => IsUnder(n.Type, type)) || with.Any(w => IsUnder(w, type))
                || GameAdds().Any(add => IsUnder(add.Type, type));
            for (int before = -1; before != needs.Count;)
            {
                before = needs.Count;
                // (beside a handed component's method, what's read there alone: calledOnHanded)
                foreach (var (body, named) in RunBeside(running, MayHave).Select(f => (f, true)).Concat(RunBeside(handed, MayHave).Select(f => (f, false))))
                    foreach (var bound in body.Components.Where(b => b.Needed && (named || b.Use != Access.None) && b.Parameter == null && !IsAbove(b.Type, body.Identity) && !IsUnder(identity, b.Type) && !needs.Any(n => Same(n.Type, b.Type))))
                        needs.Add(new Need { Type = bound.Type, By = bound.By ?? body.Method, At = bound.At });
            }
            // (each entity with a body's class is given a Transform the body reaches: one it doesn't use is no error, as a component
            // it lacks would be)
            transform |= facts.Values.Any(f => f.Transform != Access.None && pickedByClass.Contains(f.Method) && Same(f.Identity, identity));
            transform |= LineageTransform(identity);
            return needs;
        }

        // The bodies these methods run beside what they're handed (Facts.Beside), and those run in turn, on an entity that may
        // have each one's class
        IEnumerable<Facts> RunBeside(IEnumerable<Facts> running, Func<INamedTypeSymbol, bool> mayHave)
        {
            var seen = new HashSet<IMethodSymbol>(SymbolEqualityComparer.Default);
            var next = new Queue<Facts>(running);
            while (next.Count > 0)
                foreach (var method in next.Dequeue().Beside)
                    if (facts.TryGetValue(method, out var body) && mayHave(body.Identity) && seen.Add(method))
                    {
                        next.Enqueue(body);
                        yield return body;
                    }
        }
    }
}
