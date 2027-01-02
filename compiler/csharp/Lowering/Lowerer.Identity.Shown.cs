// Shown lines: a statement of a simulated identity's code that only reaches Unity's objects, raises a C# event or
// calls plain C#, and gives nothing back to the simulation. The simulation cannot run one (it is Purr, the same on
// every machine, with no Unity objects), and need not: the line only shows. So the lowering takes it out of the
// simulation, and the generator (Generator.Shown.cs) writes it back as plain C# in a part of the class:
//
//  - shown ONCE: where the simulation passes the line, it sends a made event to the world, carrying the entity, the
//    line and the values the line reads there. Each machine that hears it runs the line as plain C#, predicted and
//    not taken back.
//  - KEPT TRUE: a set of a Unity object's member (or a raise) from the class's own fields alone, unconditional in
//    its method, where the simulation writes one of those fields. It lowers to nothing; each machine runs it when
//    those fields change and when the object first shows its entity.
//
// Both halves come from this one routine: `Sort` is part of the study, which the generator runs alone (ShownParts)
// and the lowering runs before it writes. A shown line never changes the simulation: what it is handed are reads.

using System;
using System.Collections.Generic;
using System.Globalization;
using System.Linq;
using System.Text;
using System.Threading;
using Microsoft.CodeAnalysis;
using Microsoft.CodeAnalysis.CSharp;
using Microsoft.CodeAnalysis.CSharp.Syntax;

namespace PurrNet.Cheetah.CSharp
{
    // A value of the simulation's that a shown line reads: one of the class's own fields, a local or a parameter of
    // the code around it, a member of the entity's own Transform, the tick's clock.
    internal sealed class ShownValue
    {
        public readonly List<ExpressionSyntax> At = new List<ExpressionSyntax>();   // Each place the line reads it
        public string Key;          // What it is: two reads of one value have one key
        public string Text;         // As the C# says it
        public ITypeSymbol Type;
        public ISymbol Field;       // The class's own field it is, where the frame's fill writes that field as it is
        public bool Handed;         // The made event carries it; a field the simulation never writes is read from the object
        public string Name;         // Its parameter in the plain half
        public string Purr;         // Its type in the made event
        public string Reader;       // How the plain half reads it from the event: `values.Int(0)`
        public string Cast;         // ...and what that is cast to: an enum's type
    }

    // A statement the simulation doesn't run (or the expression of a method's `=>`).
    internal sealed class ShownLine
    {
        public SyntaxNode Node;
        public Lowerer.CachedModel Model;   // Where it was sorted from a method's code
        public readonly List<ShownValue> Values = new List<ShownValue>();
        public readonly List<ILocalSymbol> Declares = new List<ILocalSymbol>();
        public bool MayKeep;        // A set or a raise from the class's own fields alone, unconditional in its method
        public bool EveryTick;      // Unconditional in a [Simulate] method
        public bool Kept;
        public List<string> Writes; // Where it may be kept: the fields it reads that the simulation's code writes (none: shown once)
        public bool Refused;
        public string RefusalId, Refusal, Summary;
        public SyntaxNode RefusalAt;
        public ShownRun Run;
        public string Name;         // The plain half's method for a kept line: Purr__Kept0
        public bool Explicit;       // `View(() => ...)`, said by the developer (Identity.View): never kept true, a run of its own
        public bool Verified;       // ...`View(verified: true, ...)`: played once the server confirmed the tick
        public List<SyntaxNode> Body; // ...the lambda's statements (or its expression), which the plain half runs
    }

    // What a message calls a line: a View its author wrote, or one the lowering still takes out of the simulation for
    // them (a raise of an event; a line the Inspector decides, Identity.Effects).
    internal static class ShownWords
    {
        public static string Of(ShownLine line) => line.Explicit ? "a View" : "a view line";
    }

    // Shown lines that follow one another in a block: the ones shown once are one made event.
    internal sealed class ShownRun
    {
        public INamedTypeSymbol Class;
        public IMethodSymbol Method;
        public MethodDeclarationSyntax Syntax;
        public readonly List<ShownLine> Lines = new List<ShownLine>();
        public readonly List<ShownLine> Once = new List<ShownLine>();
        public readonly List<ShownValue> Values = new List<ShownValue>();   // What its once lines read, each once
        public List<ShownValue> Handed = new List<ShownValue>();            // ...and the ones the event carries: a0, a1, ...
        public int Id;              // The event's `line`
        public string Event;
        public string Name;         // The plain half's method: Purr__Once0
        public IFieldSymbol Either; // A line the Inspector decides, written both ways: the field it is made from (Identity.Effects)
        public bool Explicit, Verified; // A `View(...)`'s (Identity.View)
        public CalledView Called;   // A [ViewCall] method's play, which every call of it sends for (Identity.ViewCall)
    }

    // A class's plain half, as the generator writes it.
    internal sealed class ShownPart
    {
        public INamedTypeSymbol Class;
        public readonly List<ShownRun> Once = new List<ShownRun>();
        public readonly List<ShownLine> Kept = new List<ShownLine>();
        public readonly List<ShownValue> Watched = new List<ShownValue>();  // The fields its kept lines follow, each once
        public readonly List<ShownQuiet> Quiet = new List<ShownQuiet>();    // The Inspector's listeners the match calls (IShownWired)
        public bool Godot;      // Godot plays it, not Unity
        public readonly List<ShownRun> Called = new List<ShownRun>();       // Its static [ViewCall]s, which no object plays (Identity.ViewCall)
        public bool OnceAbove;  // A class above it plays lines too: a line this one hasn't is that one's to play (`base.Purr__Play`)
        public bool KeptAbove;  // ...keeps lines true too: its are run before this one's (`base.Purr__Show`, `base.Purr__Stale`)
        public bool QuietAbove; // ...has Inspector's listeners switched off too (`base.Purr__Quiet`)
    }

    // A listener the Inspector wires to a UnityEvent of the class, which the build compiled into the simulation: Unity's
    // own call of it, on an object of `Target` exactly by `Method`'s name, is switched off (Identity.Events.Inspector)
    internal sealed class ShownQuiet
    {
        public IFieldSymbol Field;
        public INamedTypeSymbol Target;
        public string Method;
    }

    public sealed partial class Lowerer
    {
        // The generated parts' files: no code of the game's, so nothing here reads them
        internal const string ShownFileEnd = ".PurrShown.g.cs";

        static bool IsShownTree(SyntaxTree tree) => tree.FilePath != null && tree.FilePath.EndsWith(ShownFileEnd, StringComparison.Ordinal);

        // A member the generated part declares (a kept line's copy of a field, a line's method)
        static bool InShownPart(ISymbol symbol) =>
            symbol.DeclaringSyntaxReferences.Length > 0 && symbol.DeclaringSyntaxReferences.All(r => IsShownTree(r.SyntaxTree));

        // ...and what Godot's own generators write of each script, which reads and sets every field of it: the editor's
        // compile has them (the analyzer), and purr-cs, which lowers the game's files, has their names alone (GodotNames)
        static bool IsWrittenTree(SyntaxTree tree) => IsShownTree(tree) || tree.FilePath != null && tree.FilePath.IndexOf("Godot.SourceGenerators", StringComparison.Ordinal) >= 0;

        // The trees the game wrote, in the order its files are read in (Lowerer.Order)
        IReadOnlyList<SyntaxTree> GameTrees() => gameTrees ??= trees.Where(t => !IsWrittenTree(t)).ToList();
        List<SyntaxTree> gameTrees;

        // ...that may have one of the words: a search for a name asks no other file anything (Lowerer.Words.cs)
        IEnumerable<SyntaxTree> GameTrees(IEnumerable<string> named)
        {
            var words = WordNumbers(named);
            return GameTrees().Where(t => MayHaveAny(t, words));
        }

        IEnumerable<SyntaxTree> GameTrees(params string[] named) => GameTrees((IEnumerable<string>)named);

        // ...that may use a member: where it is private, its class's own files alone
        IEnumerable<SyntaxTree> GameTreesOf(ISymbol member)
        {
            if (member.DeclaredAccessibility != Accessibility.Private || member.ContainingType == null)
                return GameTrees(member.Name);
            var own = member.ContainingType.DeclaringSyntaxReferences.Select(r => r.SyntaxTree).Distinct().ToList();
            return own.Count > 1 ? GameTrees(member.Name).Where(own.Contains) : own.Where(t => !IsWrittenTree(t) && MayHave(t, member.Name));
        }

        // ...that may declare something of a type by that name: every file, where one says it another way for all of
        // them (`global using Tree = PurrNet.Cheetah.BehaviorTree<Bot>;`)
        IEnumerable<SyntaxTree> GameTreesOf(string type) =>
            trees.Any(t => MayHave(t, type) && MayHave(t, "global")) ? GameTrees() : GameTrees(type);

        // What declarations are found through: a file, a namespace and a type, and no body of a member, which declares none
        static bool InTypes(SyntaxNode n) => n is CompilationUnitSyntax || n is BaseNamespaceDeclarationSyntax || n is TypeDeclarationSyntax;

        // Every class's plain half, from the study alone: what the generator writes. Nothing is lowered.
        internal static IReadOnlyList<ShownPart> ShownParts(Compilation compilation, CancellationToken cancel) => ShownParts(new Reading(compilation, null, false, cancel), out _);

        // One shared study pass for the incremental generator when it needs both shown parts and screen fields.
        internal static (IReadOnlyList<ShownPart> shown, ScreenStudy screen) GeneratorStudy(
            Compilation compilation, bool needShown, bool needScreen, CancellationToken cancel)
        {
            if (!needShown && !needScreen)
                return (Array.Empty<ShownPart>(), new ScreenStudy());
            var reading = new Reading(compilation, null, false, cancel);
            var sent = Read(reading);
            return Studying(() => new Lowerer(reading.Compilation, null, false, models: reading.Models) { cancel = cancel, sentMessages = sent }, lowerer =>
            {
                lowerer.Prefabs();
                lowerer.Objects();
                lowerer.DataFields();
                lowerer.TileFields();
                if (needShown)
                    lowerer.Events();
                lowerer.Study();
            }).Studied(needShown, needScreen);
        }

        // ...and of the lowering that does both (BegunLowering)
        internal (IReadOnlyList<ShownPart> shown, ScreenStudy screen) Studied(bool needShown, bool needScreen) =>
            (needShown ? (IReadOnlyList<ShownPart>)shownParts : Array.Empty<ShownPart>(), needScreen ? ScreenStudied() : new ScreenStudy());

        // ...of the compilation the lowering reads (Identity.Sent): the nodes of a part are of it, on the game's lines
        static IReadOnlyList<ShownPart> ShownParts(Reading reading, out SentMessages sent)
        {
            sent = Read(reading);
            return Studying(() => new Lowerer(reading.Compilation, null, false, models: reading.Models) { cancel = reading.Cancel }, lowerer =>
            {
                lowerer.Prefabs();
                lowerer.Objects();
                lowerer.DataFields();
                lowerer.TileFields();
                // What the simulation's code subscribes to (Identity.Events): the lowering's study has it, and a test of a
                // list it keeps (`onDeath != null`) is no line of Unity's, so the runs are the same
                lowerer.Events();
                lowerer.Study();
            }).shownParts;
        }

        /// <summary>
        /// Where a compilation's shown lines are: each statement (or the one expression of a method written with
        /// `=>`) the lowering takes out of the simulation. For a tool that deletes them, to see that what is left
        /// lowers to the same simulation (the tests).
        /// </summary>
        public static IReadOnlyList<SyntaxNode> ShownLines(Compilation compilation, CancellationToken cancel = default)
        {
            var nodes = new List<SyntaxNode>();
            foreach (var part in ShownParts(new Reading(compilation, null, false, cancel), out var sent))
                foreach (var line in part.Once.Where(run => run.Either == null && run.Called == null).SelectMany(run => run.Lines).Concat(part.Kept)) // (a line written both ways is the simulation's too; a [ViewCall]'s play is a method, no line)
                {
                    var node = sent == null ? line.Node : sent.Back(line.Node); // (the game's own node)
                    if (!nodes.Contains(node))
                        nodes.Add(node);
                }
            return nodes;
        }

        CancellationToken cancel;
        bool studied;
        // The fields that are Unity's or plain C#'s own that a shown line reaches
        readonly HashSet<ISymbol> shownThrough = new HashSet<ISymbol>(SymbolEqualityComparer.Default);
        readonly List<ShownPart> shownParts = new List<ShownPart>();
        readonly Dictionary<INamedTypeSymbol, ShownPart> shownOf = new Dictionary<INamedTypeSymbol, ShownPart>(SymbolEqualityComparer.Default);

        // ---- What the simulation cannot run ----

        static bool InUnity(INamedTypeSymbol type) =>
            type != null && NamespaceUnder(type.ContainingNamespace, "UnityEngine");

        // Unity's classes whose statics the lowering reads its own way (the clock, the rolls, the Console, math) or
        // refuses with a message of their own (input, physics, scenes, objects found or made)
        static readonly HashSet<string> SimulatedStatics = new HashSet<string>(StringComparer.Ordinal)
        {
            "Object", "Component", "Behaviour", "MonoBehaviour", "GameObject", "Transform", "Time", "Random", "Debug", "Mathf", "Input",
            "Physics", "Physics2D", "SceneManager",
        };

        // Debug's own lines on this machine's screen (`Debug.DrawLine`): its log is the match's too
        static bool DrawsOnly(ISymbol of) => of.ContainingType.Name == "Debug" && !of.Name.StartsWith("Log", StringComparison.Ordinal) && !of.Name.StartsWith("Assert", StringComparison.Ordinal);

        // Unity's classes an identity is, whose members named on the entity itself are the lowering's (Identity.Code)
        static readonly HashSet<string> OwnBases = new HashSet<string>(StringComparer.Ordinal) { "Object", "Component", "Behaviour", "MonoBehaviour", "Transform", "GameObject" };

        // A plain object of the game's: an instance of a class or an interface it declares that is no part of the
        // simulation (no identity, no marker of Purr's, no data the simulation keeps as a value: Lowerer.Data.cs, no
        // interface of simulated classes: Identity.Interfaces), or a list of them. Plain C#'s own, as a Unity object
        // is Unity's.
        bool IsPlainOwn(ITypeSymbol type)
        {
            if (type == null || type.SpecialType != SpecialType.None)
                return false;
            switch (type)
            {
                case IArrayTypeSymbol array:
                    return IsPlainOwn(array.ElementType);
                case INamedTypeSymbol named:
                    if ((named.TypeKind == TypeKind.Class || named.TypeKind == TypeKind.Interface) && named.DeclaringSyntaxReferences.Length > 0
                        && !named.IsStatic && !IsIdentity(named) && !IsMarked(named) && !IsMarker(named) && !IsUnityOwn(named) && !IsGenerated(named)
                        && !IsDataClass(named) && !IsSimulatedInterface(named) && !IsAssetClass(named))
                        return true;
                    var args = named.TypeArguments;
                    for (int i = 0; i < args.Length; i++)
                        if (IsPlainOwn(args[i])) return true;
                    return false;
            }
            return false;
        }

        // The entity's own Transform or GameObject, as C# names it: `transform`, `gameObject`, `this.transform`,
        // `transform.gameObject`, a local that is one, and an identity's (`body.transform`, another entity's too:
        // the lowering reads those, or says why not).
        static bool IsSimulated(ExpressionSyntax e, CachedModel m)
        {
            if (e == null)
                return false;
            e = Strip(e);
            var symbol = m.GetSymbolInfo(e).Symbol;
            if (symbol is ILocalSymbol local)
                return local.DeclaringSyntaxReferences.FirstOrDefault()?.GetSyntax() is VariableDeclaratorSyntax v && v.Initializer != null && v.SyntaxTree == e.SyntaxTree
                    && v.Span.End <= e.SpanStart && IsSimulated(v.Initializer.Value, m); // (`Transform t = t;` is a line half typed)
            if (symbol is IPropertySymbol p && (p.Name == "transform" || p.Name == "gameObject") && IsUnity(p.ContainingType))
                return OnSelf(ReceiverOf(e), m);
            return false;
        }

        // What a member is reached on, where that is the entity itself: nothing, `this`, its Transform or GameObject,
        // or an identity.
        static bool OnSelf(ExpressionSyntax receiver, CachedModel m)
        {
            if (receiver == null)
                return true;
            receiver = Strip(receiver);
            if (receiver is ThisExpressionSyntax || receiver is BaseExpressionSyntax || IsSimulated(receiver, m))
                return true;
            return m.GetTypeInfo(receiver).Type is ITypeSymbol type && IsIdentity(type);
        }

        // GetComponent<T>() and its family, asked for what is no component of the simulation's: Unity's own answer
        static bool AsksForUnity(IMethodSymbol method) =>
            (method.Name.StartsWith("GetComponent", StringComparison.Ordinal) || method.Name == "TryGetComponent") && method.TypeArguments.Length == 1
            && !IsComponentType(method.TypeArguments[0]) && !IsColliderPart(method.TypeArguments[0]) && !IsIdentity(method.TypeArguments[0]) && !IsIdentityBase(method.TypeArguments[0])
            && !(method.TypeArguments[0] is ITypeParameterSymbol) && IsUnityOwn(method.TypeArguments[0]) && UnitysOwn(method.TypeArguments[0]) == null;

        // Unity's physics: the simulation has its own (the box2d and box3d packages), and a body moved from a shown
        // line would move on each machine by itself. A line that reaches one keeps the refusal that says so.
        static bool IsPhysics(ITypeSymbol type)
        {
            for (var t = type as INamedTypeSymbol; t != null; t = t.BaseType)
            {
                // The package's own bodies and joints, which stand for Unity's (Unity.Physics, TwinOf)
                if (PurrNamed(t, Twins) != null || PurrNamed(t, Twins2D) != null)
                    return true;
                if (!InUnity(t))
                    continue;
                string name = t.Name;
                if (name.StartsWith("Rigidbody", StringComparison.Ordinal) || name.Contains("Collider") || name.Contains("Joint") || name.StartsWith("Collision", StringComparison.Ordinal)
                    || name == "CharacterController" || name == "ArticulationBody" || name == "ConstantForce" || name == "ConstantForce2D" || name.StartsWith("NavMesh", StringComparison.Ordinal)
                    || name.StartsWith("PhysicsMaterial", StringComparison.Ordinal) || name.StartsWith("PhysicMaterial", StringComparison.Ordinal) || name.EndsWith("Effector2D", StringComparison.Ordinal))
                    return true;
            }
            return false;
        }

        static readonly HashSet<string> GodotSimulatedStatics = new HashSet<string>(StringComparer.Ordinal)
        {
            "GD", "Mathf", "Input", "Time", "Colors", "TileSetAtlasSource",
            "PhysicsRayQueryParameters3D", "PhysicsRayQueryParameters2D",
            "PhysicsShapeQueryParameters3D", "PhysicsShapeQueryParameters2D",
            "PhysicsPointQueryParameters3D", "PhysicsPointQueryParameters2D",
        };

        static readonly HashSet<string> GodotSimulatedMembers = new HashSet<string>(StringComparer.Ordinal)
        {
            "Position", "GlobalPosition", "Quaternion", "Rotation", "RotationDegrees", "Basis", "Scale", "GlobalRotation", "GlobalRotationDegrees", "GlobalBasis",
            "Reparent", "GetParent", "GetChildCount", "GetChild",
            "LinearVelocity", "AngularVelocity", "Velocity", "ConstantLinearVelocity", "ConstantAngularVelocity", "CollisionLayer", "CollisionMask", "Monitoring",
            "QueueFree", "ApplyCentralImpulse", "ApplyImpulse", "ApplyCentralForce", "ApplyForce",
            "ApplyTorque", "ApplyTorqueImpulse", "MoveAndSlide", "IsOnFloor", "IsOnWall", "IsOnCeiling",
            "IsOnFloorOnly", "IsOnWallOnly", "IsOnCeilingOnly", "GetFloorNormal", "GetWallNormal", "GetPlatformVelocity",
            "MoveAndCollide", "TestMove", "Translated", "GetSlideCollisionCount", "GetSlideCollision", "GetLastSlideCollision", "GetRealVelocity", "GetLastMotion",
            "SetCollisionLayerValue", "SetCollisionMaskValue", "GetCollisionLayerValue", "GetCollisionMaskValue",
            "GetWorld3D", "GetWorld2D", "DirectSpaceState", "IntersectRay", "IntersectShape", "IntersectPoint",
            "CastMotion", "AddSibling", "AddChild", "ToSignal", "GetTree", "CreateTimer",
            "SetMultiplayerAuthority", "Instantiate", "ProcessMode", "CanProcess",
            "AsVector3", "AsVector2", "AsGodotObject", "As", "ContainsKey", "Count",
            "Shape", "Transform", "Origin", "Radius", "Size", "Height", "Identity",
            "CollideWithAreas", "CollideWithBodies", "From", "To", "Motion",
        };

        static readonly HashSet<string> GodotSimulatedTypes = new HashSet<string>(StringComparer.Ordinal)
        {
            "World3D", "World2D", "PhysicsDirectSpaceState3D", "PhysicsDirectSpaceState2D",
            "PhysicsRayQueryParameters3D", "PhysicsRayQueryParameters2D",
            "PhysicsShapeQueryParameters3D", "PhysicsShapeQueryParameters2D",
            "PhysicsPointQueryParameters3D", "PhysicsPointQueryParameters2D",
            "Shape3D", "BoxShape3D", "SphereShape3D", "CapsuleShape3D", "CylinderShape3D",
            "Shape2D", "RectangleShape2D", "CircleShape2D", "CapsuleShape2D", "SegmentShape2D",
            "Transform3D", "Transform2D",
            "TileData", "TileSet", "TileMapPattern", "PackedScene", "SceneTree", "SceneTreeTimer", "Variant", "KinematicCollision3D", "KinematicCollision2D",
        };

        // Whether an expression is what the simulation cannot run: a Unity object or a plain one (but the entity's
        // own Transform and GameObject, and what Unity's classes give of the entity itself), a static of a Unity
        // class the lowering has no reading of, a C# event, a call of a static method of the game's that itself
        // reaches one of these.
        bool AsksUnity(ExpressionSyntax e, CachedModel m)
        {
            // From the study on the answer is the same whoever asks, and it is asked for more than once: to know which side
            // a helper is on (Identity.Helpers), and to sort its lines
            Wants wants;
            if (!helpersKnown || wideAsk)
                wants = WantsOf(e, m);
            else if (!wantsKnown.TryGetValue(e, out wants))
                wantsKnown[e] = wants = WantsOf(e, m);
            // A helper that is the engine's: the line that runs it is what is said (Identity.Helpers)
            return wants == Wants.Unity || wants == Wants.Others && othersCount > 0 || wants != Wants.Never && EngineNamed(e, m) != null;
        }

        // What an expression asks for: nothing whatever it names, nothing of its own, another object's own (`enemy.animator`,
        // which counts where `othersCount` says), or what the simulation cannot run
        enum Wants : byte { Never, Nothing, Others, Unity }

        readonly Dictionary<ExpressionSyntax, Wants> wantsKnown = new Dictionary<ExpressionSyntax, Wants>();

        Wants WantsOf(ExpressionSyntax e, CachedModel m)
        {
            // Literals, default, and parentheses never ask Unity by themselves (inner expressions are checked separately)
            if (e is LiteralExpressionSyntax || e is DefaultExpressionSyntax || e is ParenthesizedExpressionSyntax)
                return Wants.Never;
            // A member's name is judged with what it is reached through
            if (e is SimpleNameSyntax && (e.Parent is MemberAccessExpressionSyntax through && through.Name == e || e.Parent is MemberBindingExpressionSyntax))
                return Wants.Never;
            // `new Enemy { sparks = null }`: the member of what is made, which the lowering refuses in its own words
            if (IsInitialized(e))
                return Wants.Never;
            // A set is judged by what it sets and what it sets it to
            if (e is AssignmentExpressionSyntax)
                return Wants.Never;
            var symbol = m.GetSymbolInfo(e).Symbol;
            if (symbol is ITypeSymbol || symbol is INamespaceSymbol)
                return Wants.Never;
            // A number, a string, a bool: none of the engine's, whatever gives it. Most expressions are one, and what is asked
            // below costs more (an event has its own answer, and a static member its class's)
            if ((symbol == null || !symbol.IsStatic && !(symbol is IEventSymbol)) && (!(m.GetTypeInfo(e).Type is ITypeSymbol gives) || gives.SpecialType != SpecialType.None && gives.SpecialType != SpecialType.System_Object))
                return Wants.Nothing;
            // SceneManager's, whatever it gives (an AsyncOperation): the lowering's to refuse in words of its own, as a
            // View that loads a scene is no fix (SceneManagerWords)
            if (symbol != null && symbol.IsStatic && IsSceneManager(symbol.ContainingType))
                return Wants.Nothing;
            // ...and a Scene's, which is the match's (a scene's name, its index) or refused there (its objects)
            if (symbol != null && !symbol.IsStatic && IsSceneValue(symbol.ContainingType))
                return Wants.Nothing;
            // Godot's `GetTree().CurrentScene` and what is read of it: the match's scene (its path, its name) or refused
            // there in words of its own (its nodes, GodotSceneRead)
            if (IsGodotHost && (IsGodotCurrentScene(symbol)
                    || e is MemberAccessExpressionSyntax sceneRead && GodotTreeOf(sceneRead.Expression, m, out _) == GodotTree.Scene
                    || e is InvocationExpressionSyntax && e.Parent is MemberAccessExpressionSyntax sceneUp && sceneUp.Expression == e && IsGodotCurrentScene(m.GetSymbolInfo(sceneUp).Symbol)))
                return Wants.Nothing;
            // ...and so is the load an AsyncOperation is kept for (`var op = ...`), and what it is read or set for
            if (symbol is ILocalSymbol { Type: var held } && IsAsyncOperation(held) || symbol != null && IsAsyncOperation(symbol.ContainingType))
                return Wants.Nothing;
            // ...and a wait a coroutine keeps in a local, which is its seconds (Identity.Clock)
            if (symbol is ILocalSymbol { Type: var waited } && IsWaitForSeconds(waited) || e is BaseObjectCreationExpressionSyntax && IsWaitForSeconds(m.GetTypeInfo(e).Type))
                return Wants.Nothing;
            if (symbol is IEventSymbol)
                return KeptList(e, symbol) ? Wants.Nothing : Wants.Unity; // (an event the simulation's code subscribes to is its list: Identity.Events)
            // A call of a [ViewCall] method is the simulation's own send, whatever class declares it (Identity.ViewCall)
            if (symbol is IMethodSymbol viewed && IsCalledView(viewed))
                return Wants.Nothing;
            if (symbol is IFieldSymbol && KeptList(e, symbol)) // (...and so is a UnityEvent's)
                return Wants.Nothing;
            // Making, copying or loading an asset of the game's: the lowering's to refuse (ScriptableObjects)
            if (symbol is IMethodSymbol making && AsksForAsset(making))
                return Wants.Nothing;
            // ...and so is reading an asset's field that isn't Unity's own object, held or not
            if (ReadsAsset(symbol))
                return Wants.Nothing;
            // The Input System's devices and their controls are the player's devices, which the lowering reads (Identity.Input)
            if (IsDeviceRead(e, m))
                return Wants.Nothing;
            // One of the tree's own nodes, where a node is added to it (Godot.Tree), and `MethodName.AddChild` for a CallDeferred that adds
            if (IsGodotHost && (GodotTreeUsed(e, m) || GodotAroundLater(e) || symbol?.ContainingType is { Name: "MethodName" } && WithCasts(e).Parent is ArgumentSyntax { Parent: { Parent: InvocationExpressionSyntax late } }
                    && m.GetSymbolInfo(late).Symbol is IMethodSymbol { Name: "CallDeferred" } deferred && GodotAddsBy(late, deferred) != null))
                return Wants.Nothing;
            // SceneTree.Root is a Window. Only the keep operation consumes it in the match.
            if (IsGodotHost && GodotTreeOf(e, m, out _) == GodotTree.Root
                && e.FirstAncestorOrSelf<ArgumentSyntax>() is ArgumentSyntax arg && Uncast(arg.Expression) == Uncast(e)
                && arg.Parent?.Parent is InvocationExpressionSyntax keep && keep.ArgumentList.Arguments[0] == arg
                && KeepsAcrossScenes(keep, m))
                return Wants.Nothing;
            // `DontDestroyOnLoad(gameObject)` of the code's own object: nothing, with a hint (Identity.Statics)
            if (KeepsAcrossScenes(e, m))
                return Wants.Nothing;
            // The array a NonAlloc query fills, one of it and its `Length`: the method's own list (Unity.Physics.Buffers)
            if (NamesBuffer(e, m))
                return Wants.Nothing;
            // The match's animator, what it gives (a bone) and a name's hash: the lowering's (Unity.Animator)
            if (AnimatorReached(e, symbol, m))
                return Wants.Nothing;
            // ...and a search for the bodies, animators or agents there are, which it says is by class
            if (symbol is IMethodSymbol { TypeArguments: { Length: 1 } searched } search && ApiOf(search) == Api.FindAll && IsKeptBody(searched[0]))
                return Wants.Nothing;
            // `CollisionShape3D.PropertyName.Disabled`, which SetDeferred is given (Godot.Shapes), `Node.PropertyName.ProcessMode` and `Area3D.PropertyName.Monitoring`
            if (symbol?.ContainingType is { Name: "PropertyName" } names && (IsGodotShape(names.ContainingType) || (symbol.Name is "ProcessMode" or "Monitoring" || IsGodotBeltName(symbol.Name)) && IsGodot(names.ContainingType)))
                return Wants.Nothing;
            // ...and every scene of a class (`Match.Scenes<Item>()`)
            if (IsGodotHost && GodotLists(e.Parent is InvocationExpressionSyntax lists && lists.Expression == e ? lists : e, m, out _))
                return Wants.Nothing;
            // ...and a Resource of the game's by its path (Godot.Resources)
            if (IsGodotHost && GodotLoadsRow(WithCasts(e.Parent is InvocationExpressionSyntax row && row.Expression == e ? row : e), m, out _, out _))
                return Wants.Nothing;
            // A scene by its path is the prefab the build makes of it (Godot.Prefabs)
            if (IsGodotHost && (e.Parent is InvocationExpressionSyntax calls && calls.Expression == e ? calls : e) is var load && IsGodotLoad(load, m, out _) && IsGodotPackedScene(m.GetTypeInfo(WithCasts(load)).Type))
                return Wants.Nothing;
            if (symbol != null && symbol.IsStatic && (symbol is IMethodSymbol || symbol is IPropertySymbol || symbol is IFieldSymbol) && symbol.ContainingType is INamedTypeSymbol owner)
            {
                if (IsGodotHost && IsGodot(owner) && GodotSimulatedStatics.Contains(owner.Name))
                    return Wants.Nothing;
                // SimulatedIdentity is a MonoBehaviour, and its statics (Spawn, Send, FindAll, Destroy) are the simulation's
                if (IsUnityOwn(owner) && !IsIdentityBase(owner) && !IsPurrApi(owner) && !(InUnity(owner) && SimulatedStatics.Contains(owner.Name) && !DrawsOnly(symbol)))
                    return Wants.Unity;
                if (e is InvocationExpressionSyntax && symbol is IMethodSymbol called && (!helpersKnown || wideAsk) && PlainMethod(called))
                    return Wants.Unity;
            }
            if (IsGodotHost && symbol != null && !symbol.IsStatic && symbol.ContainingType is INamedTypeSymbol godotOwner
                && (IsGodot(godotOwner) || IsGodotCollections(godotOwner))
                && GodotSimulatedMembers.Contains(symbol.Name))
                return Wants.Nothing;
            // The entity's own body a class keeps (`rb`): the simulation's, the component it is (Unity.Physics.Kept)
            if (symbol is IFieldSymbol kept && IsOwnBody(kept))
                return Wants.Nothing;
            var type = m.GetTypeInfo(e).Type;
            if (type == null || !(IsUnityOwn(type) || IsPlainOwn(type)))
                return Wants.Nothing;
            if (IsPurrMeshCollider(type) || IsPurrChunkViewer(type))
                return Wants.Nothing;
            // A component asked for by an interface the match can't find one by: the lowering says why
            if (AskedInterfaceAdvice(e, m) != null)
                return Wants.Others;
            if (IsGodotHost && (HoldsEntityObject(type) || type is INamedTypeSymbol gtype && (IsGodot(gtype) && GodotSimulatedTypes.Contains(gtype.Name) || IsGodotCollections(gtype) && (gtype.Name == "Dictionary" || gtype.Name == "Array"))))
                return Wants.Nothing;
            if (IsSimulated(e, m))
                return Wants.Nothing;
            // `made.GetComponent<SimulatedIdentity>().GiveOwnership(player)`, or RemoveOwnership: whichever class it has, its owner is the
            // simulation's to set (Identity.Entities, takeOwner)
            if (IsIdentityBase(type) && Up(e) is MemberAccessExpressionSyntax owned && m.GetSymbolInfo(owned).Symbol is IMethodSymbol give && ApiOf(give) is Api.GiveOwnership or Api.RemoveOwnership)
                return Wants.Nothing;
            // A body (`who.GetComponent<Rigidbody2D>()`, a local that holds one): physics is the simulation's own, never
            // a shown line's (a body moved there would move on each machine by itself), so the lowering's to read or
            // refuse, in a static method of the game's as in an identity's
            if (IsKeptBody(type))
                return Wants.Nothing;
            // ...and Unity's own body or joint, which the lowering refuses in words of its own (Unity.Physics.Own)
            if (UnitysOwn(type) != null)
                return Wants.Nothing;
            // A comparer of the game's made where a sort is handed it: the lowering's (Linq.Compare)
            if (ComparerHanded(e, m))
                return Wants.Nothing;
            // A GameObject the simulation keeps as the entity it is of (Identity.Objects): the lowering's own
            if (IsEntityValue(e, m) || IsPhysicsAnswer(e, m))
                return Wants.Nothing;
            // ...and a new collection of them, `new Transform[n]`, `new List<GameObject>()`: entities, none yet (Identity.Children)
            if ((e is ArrayCreationExpressionSyntax || e is BaseObjectCreationExpressionSyntax || e is ArrayTypeSyntax && e.Parent is ArrayCreationExpressionSyntax) && HoldsEntityObject(type))
                return Wants.Nothing;
            if (e is BaseObjectCreationExpressionSyntax or ArrayCreationExpressionSyntax or ImplicitArrayCreationExpressionSyntax or ArrayTypeSyntax { Parent: ArrayCreationExpressionSyntax _ } && IsGodotPackedScene(PrefabOf(type)) || IsGodotHost && HoldsGodotTuple(type))
                return Wants.Nothing;
            // ...and one it keeps as the prefab it makes entities from, or a list of them (Identity.Prefabs)
            if (HasPrefabs && (IsPrefabValue(e, m) || HoldsPrefabs(e, m)))
                return Wants.Nothing;
            // Another object's Transform is that object's place in the world, which the simulation has: the lowering's
            // own to read or refuse (`target.position`, `spawnPoint.transform.position`)
            if (type is INamedTypeSymbol place && IsUnity(place) && (place.Name == "Transform"
                    || place.Name == "GameObject" && Up(e) is MemberAccessExpressionSyntax of && of.Name.Identifier.ValueText == "transform"))
                return Wants.Nothing;
            // Another entity's Unity object (`enemy.animator`): a shown line runs on the object that shows this entity
            // and is handed values, no other object. Left to the lowering, which says the field is Unity's (a helper that
            // uses it is the engine's all the same: Identity.Helpers)
            if (symbol != null && !symbol.IsStatic && (symbol is IFieldSymbol || symbol is IPropertySymbol) && IsIdentity(symbol.ContainingType)
                && ReceiverOf(e) is ExpressionSyntax other && !(Strip(other) is ThisExpressionSyntax) && !(Strip(other) is BaseExpressionSyntax))
                return Wants.Others;
            if (symbol != null && !symbol.IsStatic && symbol.ContainingType is INamedTypeSymbol unity && IsUnity(unity) && OwnBases.Contains(unity.Name) && OnSelf(ReceiverOf(e), m))
                return symbol is IMethodSymbol unitys && AsksForUnity(unitys) ? Wants.Unity : Wants.Nothing;
            return Wants.Unity;
        }

        bool AsksUnity(SyntaxNode node, CachedModel m)
        {
            if (node == null)
                return false;
            foreach (var part in node.DescendantNodesAndSelf())
                if (part is ExpressionSyntax e && AsksUnity(e, m))
                    return true;
            return false;
        }

        // A static method of the game's that reaches Unity itself is plain C#: nothing of it is lowered, and a call
        // of it is a shown line. One that calls such a method is one too.
        readonly Dictionary<IMethodSymbol, bool> plainMethods = new Dictionary<IMethodSymbol, bool>(SymbolEqualityComparer.Default);

        bool PlainMethod(IMethodSymbol method)
        {
            method = (method.ReducedFrom ?? method).OriginalDefinition;
            if (!method.IsStatic || method.MethodKind != MethodKind.Ordinary || IsGenerated(method) || InShownPart(method) || Entries.Any(k => Has(method, k)))
                return false;
            if (plainMethods.TryGetValue(method, out var known))
                return known;
            plainMethods[method] = false;
            var syntax = method.DeclaringSyntaxReferences.Select(r => r.GetSyntax()).OfType<MethodDeclarationSyntax>().FirstOrDefault(s => s.Body != null || s.ExpressionBody != null);
            if (syntax == null)
                return false;
            bool wide = wideAsk;
            wideAsk = true;
            bool plain = AsksUnity((SyntaxNode)syntax.Body ?? syntax.ExpressionBody, ModelOf(syntax));
            wideAsk = wide;
            plainMethods[method] = plain;
            return plain;
        }

        // A static method of the game's that calls the simulation (its API, a method it runs): no part of a shown line.
        readonly Dictionary<IMethodSymbol, bool> simulationMethods = new Dictionary<IMethodSymbol, bool>(SymbolEqualityComparer.Default);

        bool CallsSimulation(IMethodSymbol method)
        {
            method = (method.ReducedFrom ?? method).OriginalDefinition;
            if (simulationMethods.TryGetValue(method, out var known))
                return known;
            simulationMethods[method] = false;
            var syntax = method.DeclaringSyntaxReferences.Select(r => r.GetSyntax()).OfType<MethodDeclarationSyntax>().FirstOrDefault(s => s.Body != null || s.ExpressionBody != null);
            if (syntax == null)
                return false;
            var m = ModelOf(syntax);
            bool calls = false;
            foreach (var call in syntax.Under<InvocationExpressionSyntax>())
            {
                if (!(m.GetSymbolInfo(call).Symbol is IMethodSymbol callee))
                    continue;
                if ((SimulationCall(callee, out _) && !DestroysUnitysOwn(call, callee, m)) || callee.IsStatic && callee.DeclaringSyntaxReferences.Length > 0 && CallsSimulation(callee))
                {
                    calls = true;
                    break;
                }
            }
            simulationMethods[method] = calls;
            return calls;
        }

        // `Destroy(fx, 3f)` of an object that is no simulated one: a GameObject or a component of Unity's that no entity is
        // behind (made in the line, or a field only a View names)
        bool DestroysUnitysOwn(InvocationExpressionSyntax call, IMethodSymbol method, CachedModel m)
        {
            if (ApiOf((method.ReducedFrom ?? method).OriginalDefinition) != Api.DestroyObject || call.ArgumentList.Arguments.Count == 0)
                return false;
            var destroyed = Strip(call.ArgumentList.Arguments[0].Expression);
            var type = m.GetTypeInfo(destroyed).Type;
            return !IsIdentity(type) && !IsComponentType(type) && !SimulatedObject(destroyed, m);
        }

        // A call the simulation runs: its own API, a method Purr runs, an identity's own method.
        static bool SimulationCall(IMethodSymbol method, out string why)
        {
            why = null;
            var original = (method.ReducedFrom ?? method).OriginalDefinition;
            if (original.MethodKind == MethodKind.DelegateInvoke)
                return false;
            switch (ApiOf(original))
            {
                case Api.AddComponent:
                    if (original.TypeArguments.Length == 1 && !IsComponentType(method.TypeArguments[0]) && !IsIdentity(method.TypeArguments[0]))
                        return false;
                    why = "changes the entity";
                    return true;
                case Api.AddComponentValue:
                case Api.RemoveComponent:
                case Api.GiveOwnership:
                case Api.RemoveOwnership:
                case Api.DestroyEntity:
                case Api.DestroyObject:
                    why = "changes the entity";
                    return true;
                case Api.Send:
                    why = "sends a match event";
                    return true;
                case Api.Previous:
                case Api.FindAll:
                    why = "is part of the simulation";
                    return true;
                case Api.GetComponent:
                case Api.TryGetComponent:
                case Api.HasComponent:
                    if (method.TypeArguments.Length == 1 && (IsComponentType(method.TypeArguments[0]) || IsIdentity(method.TypeArguments[0])))
                    {
                        why = "reads the simulation";
                        return true;
                    }
                    return false;
            }
            if (IsPlainSubscriptionMethod(original))
                return false;
            // A [ViewCall] method is this machine's plain C#: called in a View, it is the call it reads as (Identity.ViewCall)
            if (IsCalledView(original))
                return false;
            if (IsPurrApi(original) || IsIdentityBase(original.ContainingType) || IsGenerated(original))
            {
                why = "is part of the simulation";
                return true;
            }
            if (Entries.Any(k => Has(original, k)))
            {
                if (Has(original, "View") && !Has(original, "Native"))
                    return false;
                if (Has(original, "On") && Has(original, "Local"))
                    return false;
                why = "runs in the simulation";
                return true;
            }
            if (!original.IsStatic && original.MethodKind == MethodKind.Ordinary && IsIdentity(original.ContainingType) && original.DeclaringSyntaxReferences.Length > 0)
            {
                why = "runs in the simulation";
                return true;
            }
            return false;
        }

        // What stays as the lowering has it today, whatever else its statement reaches: a subscription to a C# event
        // (refused, with its own message), Unity's Instantiate, Destroy and Find, Invoke and coroutines, `await`; Unity's
        // physics, but the entity's own body a class keeps (`rb`), which the line is handed values of (Value); and a
        // list or an array of bodies (`inside.Count`: Unity.Physics.Kept, HoldsKeptBodies).
        bool KeptAsItIs(SyntaxNode node, CachedModel m)
        {
            if (RunsEngineHelper(node, m)) // `StartCoroutine(Fade())` of a helper that is the engine's (Identity.Helpers)
                return false;
            foreach (var part in node.DescendantNodesAndSelf())
            {
                if ((part is IdentifierNameSyntax || part is MemberAccessExpressionSyntax || part is InvocationExpressionSyntax || part is MemberBindingExpressionSyntax)
                    && m.GetTypeInfo(part).Type is ITypeSymbol physics && (IsPhysics(physics) || HoldsKeptBodies(physics)) && !(m.GetSymbolInfo(part).Symbol is IFieldSymbol kept && IsOwnBody(kept)))
                    return true;
                switch (part)
                {
                    case AwaitExpressionSyntax _:
                    case YieldStatementSyntax _:
                    case LocalFunctionStatementSyntax _:
                        return true;
                    case AssignmentExpressionSyntax set when set.IsKind(SyntaxKind.AddAssignmentExpression) || set.IsKind(SyntaxKind.SubtractAssignmentExpression):
                        if (m.GetSymbolInfo(set.Left).Symbol is IEventSymbol)
                            return true;
                        break;
                    case InvocationExpressionSyntax call when m.GetSymbolInfo(call).Symbol is IMethodSymbol method:
                    {
                        var original = (method.ReducedFrom ?? method).OriginalDefinition;
                        var owner = original.ContainingType;
                        if (owner == null || IsEffectPart(call, m)) // (an effect is a shown line: Identity.Effects)
                            break;
                        if (IsUnity(owner) && owner.Name == "Object" && original.IsStatic)
                            return true;
                        if (IsUnity(owner) && owner.Name == "GameObject" && original.IsStatic)
                            return true;
                        if (IsUnity(owner) && owner.Name == "MonoBehaviour" && !original.IsStatic)
                            return true;
                        if (IsUnity(owner) && (original.Name == "SendMessage" || original.Name == "BroadcastMessage" || original.Name == "SendMessageUpwards"))
                            return true;
                        if (InUnity(owner) && owner.Name.StartsWith("UnityEvent", StringComparison.Ordinal) && original.Name != "Invoke")
                            return true;
                        break;
                    }
                }
            }
            return false;
        }

        // ---- What a made event can carry ----

        // The type a value has in the made event and how the plain half reads it, or null for one it can't carry
        // (text, a list, a struct of the game's whole, another entity's identity). An asset of a ScriptableObject of
        // the game's is carried as its row, and the plain half is handed the asset the build baked it from.
        string Carried(ITypeSymbol type, out string reader, out string cast)
        {
            reader = cast = null;
            switch (type?.SpecialType)
            {
                case SpecialType.System_Boolean: reader = "Bool"; return "bool";
                case SpecialType.System_Char: reader = "Char"; return "char";
                case SpecialType.System_Byte: reader = "Byte"; return "byte";
                case SpecialType.System_Int32: reader = "Int"; return "int";
                case SpecialType.System_Int64: reader = "Long"; return "long";
                case SpecialType.System_Single: reader = "Float"; return "float";
                case SpecialType.System_Double: reader = "Double"; return "double";
                // Text, as the line has it: the event's own copy, which the frame's packet carries with it
                case SpecialType.System_String: reader = "Text"; return "string";
            }
            if (!(type is INamedTypeSymbol named))
                return null;
            // Unity's own Tilemap, which shows the match's: its color and what else is only how it looks are a View's
            if (IsTiles(named))
            {
                reader = "Component<" + named.ToDisplayString(SymbolDisplayFormat.FullyQualifiedFormat) + ">";
                return "Entity";
            }
            if (named.TypeKind == TypeKind.Enum && named.DeclaringSyntaxReferences.Length > 0 && !IsGenerated(named))
            {
                var stored = named.EnumUnderlyingType?.SpecialType;
                if (stored != SpecialType.System_Int32 && stored != SpecialType.System_Byte && stored != SpecialType.System_UInt16)
                    return null;
                reader = "Whole";
                cast = "(" + named.ToDisplayString(SymbolDisplayFormat.FullyQualifiedFormat) + ")";
                return Qualified(named);
            }
            if (IsUnity(named))
            {
                switch (named.Name)
                {
                    case "Vector2": reader = "Vector2"; return "float2";
                    case "Vector3": reader = "Vector3"; return "float3";
                    case "Vector4": reader = "Vector4"; return "float4";
                    case "Vector2Int": reader = "Vector2Int"; return "int2";
                    case "Vector3Int": reader = "Vector3Int"; return "int3";
                    case "Quaternion": reader = "Quaternion"; return "quaternion";
                    case "Color": reader = "Color"; return "Color";
                }
                return null;
            }
            if (IsGodot(named))
            {
                switch (named.Name)
                {
                    case "Vector2": reader = "Vector2"; return "float2";
                    case "Vector3": reader = "Vector3"; return "float3";
                    case "Vector4": reader = "Vector4"; return "float4";
                    case "Vector2I": reader = "Vector2I"; return "int2";
                    case "Vector3I": reader = "Vector3I"; return "int3";
                    case "Quaternion": reader = "Quaternion"; return "quaternion";
                    case "Color": reader = "Color"; return "Color";
                }
                return null;
            }
            if (IsMathematics(named))
            {
                switch (named.Name)
                {
                    case "float2": reader = "Float2"; return "float2";
                    case "float3": reader = "Float3"; return "float3";
                    case "float4": reader = "Float4"; return "float4";
                    case "int2": reader = "Int2"; return "int2";
                    case "int3": reader = "Int3"; return "int3";
                    case "quaternion": reader = "Rotation"; return "quaternion";
                }
                return null;
            }
            if (IsPurr(named, "Entity"))
            {
                reader = "Entity";
                return "Entity";
            }
            // A player goes as its place in the match, and is read as the player PurrNet has there (Lowerer.Players.cs)
            if (IsPlayerID(named))
            {
                reader = "Player";
                return "PlayerID";
            }
            if (IsTileAsset(named))
            {
                reader = "Row<" + named.ToDisplayString(SymbolDisplayFormat.FullyQualifiedFormat) + ">";
                return "Tiles.Tile";
            }
            if (IsAssetClass(named))
            {
                reader = "Row<" + named.ToDisplayString(SymbolDisplayFormat.FullyQualifiedFormat) + ">";
                return Qualified(AssetRoot(named));
            }
            return null;
        }

        // A field of the class the frame's fill writes as it is, so plain C# reads it: what a made event carries
        bool Filled(ITypeSymbol type) => type != null && Carried(type, out _, out _) != null;

        static string Said(ITypeSymbol type) => type == null ? "a value" : IsIdentity(type) ? "another entity's `" + type.Name + "`" : "a `" + Describe(type) + "`";

        // ---- Sorting a method's statements ----

        // Sorts the statements of a method of an identity that the simulation runs: which are shown lines, in which
        // runs, what each reads of the simulation, and which are refused. Called before anything else is learned of
        // the method, so the study and the writing leave shown lines alone (`Seen`).
        void Sort(Facts f)
        {
            // A property's `get` shows nothing: its lines are the simulation's
            if (f.Syntax == null || IsShownTree(f.Syntax.SyntaxTree))
                return;
            if (f.Identity == null || f.Method.IsGenericMethod || f.Identity.IsGenericType)
            {
                MixedLines(f);
                return;
            }
            // A view and a local handler are this machine's code already: what they would show, Update shows
            if (Has(f.Method, "View") || Has(f.Method, "On") && Has(f.Method, "Local"))
                return;
            cancel.ThrowIfCancellationRequested();
            if (f.Syntax.Body != null)
            {
                SortList(f, f.Syntax.Body.Statements);
            }
            else if (f.Syntax.ExpressionBody != null && f.Method.ReturnsVoid && IsViewCall(f.Syntax.ExpressionBody.Expression, f.Model, out var view))
            {
                AddRun(f, new List<ShownLine> { ViewLine(f, f.Syntax.ExpressionBody.Expression, view) });
            }
            else if (f.Syntax.ExpressionBody != null && f.Method.ReturnsVoid)
            {
                var only = SortOne(f, f.Syntax.ExpressionBody.Expression);
                if (only != null)
                    AddRun(f, new List<ShownLine> { only });
            }
            EitherStudy(f); // A line the Inspector decides: its shown half (Identity.Effects)
            if (f.Out.Count == 0)
                return;
            ShownLocalUses(f, f.Shown);
            foreach (var run in f.Runs)
                run.Lines.RemoveAll(l => l.Refused);
            f.Runs.RemoveAll(r => r.Lines.Count == 0);
        }

        void SortList(Facts f, IReadOnlyList<StatementSyntax> statements)
        {
            var following = new List<ShownLine>();
            void close()
            {
                if (following.Count > 0)
                    AddRun(f, following);
                following = new List<ShownLine>();
            }
            foreach (var statement in statements)
            {
                var line = SortStatement(f, statement);
                if (line != null && line.Explicit)
                {
                    // A View is a run of its own, whatever stands beside it
                    close();
                    AddRun(f, new List<ShownLine> { line });
                }
                else if (line != null && !line.Refused)
                    following.Add(line);
                else
                    close();
            }
            close();
        }

        void AddRun(Facts f, List<ShownLine> lines)
        {
            lines = lines.Where(l => !l.Refused).ToList();
            if (lines.Count == 0)
                return;
            var run = new ShownRun { Class = f.Identity, Method = f.Method, Syntax = f.Syntax, Explicit = lines[0].Explicit, Verified = lines[0].Verified };
            run.Lines.AddRange(lines);
            foreach (var line in lines)
                line.Run = run;
            f.Runs.Add(run);
        }

        // The line a statement is, where the simulation doesn't run it; null for the simulation's own (whose inner
        // statements are sorted each in its turn).
        ShownLine SortStatement(Facts f, StatementSyntax s)
        {
            var m = f.Model;
            switch (s)
            {
                case BlockSyntax block:
                    SortList(f, block.Statements);
                    return null;
                case CheckedStatementSyntax @checked:
                    SortList(f, @checked.Block.Statements);
                    return null;
                case LabeledStatementSyntax labeled:
                    Inner(f, labeled.Statement);
                    return null;
                case LocalFunctionStatementSyntax _:
                    return null;
                case ExpressionStatementSyntax _ when IsViewCall(s, m, out var view):
                    return ViewLine(f, s, view);
            }
            // An `if` or a loop whose head asks Unity is Unity's whole; one whose head is the simulation's is the
            // simulation's, with shown lines inside it
            var heads = Heads(s, out var inner);
            if (heads != null && !heads.Any(h => AsksUnity(h, m)))
            {
                foreach (var statement in inner)
                    Inner(f, statement);
                if (s is SwitchStatementSyntax @switch)
                    foreach (var section in @switch.Sections)
                        SortList(f, section.Statements);
                return null;
            }
            return AsksUnity(s, m) && !KeptAsItIs(s, m) ? SortOne(f, s) : null;
        }

        // An `if`'s or a loop's own statement: a block's are sorted as a list, one alone is a run of one.
        void Inner(Facts f, StatementSyntax s)
        {
            var line = SortStatement(f, s);
            if (line != null)
                AddRun(f, new List<ShownLine> { line });
        }

        // What decides whether and how often a statement's own statements run, and those statements; null for a
        // statement that has none.
        static List<SyntaxNode> Heads(StatementSyntax s, out List<StatementSyntax> inner)
        {
            inner = new List<StatementSyntax>();
            var heads = new List<SyntaxNode>();
            switch (s)
            {
                case IfStatementSyntax test:
                    heads.Add(test.Condition);
                    inner.Add(test.Statement);
                    if (test.Else != null)
                        inner.Add(test.Else.Statement);
                    return heads;
                case WhileStatementSyntax loop:
                    heads.Add(loop.Condition);
                    inner.Add(loop.Statement);
                    return heads;
                case DoStatementSyntax loop:
                    heads.Add(loop.Condition);
                    inner.Add(loop.Statement);
                    return heads;
                case ForStatementSyntax loop:
                    if (loop.Declaration != null)
                        heads.Add(loop.Declaration);
                    heads.AddRange(loop.Initializers);
                    if (loop.Condition != null)
                        heads.Add(loop.Condition);
                    heads.AddRange(loop.Incrementors);
                    inner.Add(loop.Statement);
                    return heads;
                case ForEachStatementSyntax loop:
                    heads.Add(loop.Expression);
                    inner.Add(loop.Statement);
                    return heads;
                case ForEachVariableStatementSyntax loop:
                    heads.Add(loop.Expression);
                    inner.Add(loop.Statement);
                    return heads;
                case SwitchStatementSyntax @switch:
                    heads.Add(@switch.Expression);
                    foreach (var section in @switch.Sections)
                        heads.AddRange(section.Labels);
                    return heads;
            }
            return null;
        }

        // A statement that asks Unity, read as a shown line: what it reads of the simulation, and why it can't be one.
        ShownLine SortOne(Facts f, SyntaxNode node)
        {
            var m = f.Model;
            if (!(node is StatementSyntax) && (!AsksUnity(node, m) || KeptAsItIs(node, m)))
                return null;
            var line = new ShownLine { Node = node, Model = m };
            f.Out[node] = line;
            f.Shown.Add(line);
            if (node is LocalDeclarationStatementSyntax declaration)
                foreach (var variable in declaration.Declaration.Variables)
                    if (m.GetDeclaredSymbol(variable) is ILocalSymbol declared)
                        line.Declares.Add(declared);
            foreach (var designation in node.Under<SingleVariableDesignationSyntax>())
                if (m.GetDeclaredSymbol(designation) is ILocalSymbol given && !(node is StatementSyntax s && Scoped(designation, s)))
                    line.Declares.Add(given);
            foreach (var local in line.Declares)
                f.ShownLocals.Add(local);
            ClassData(f, line);
            if (!line.Refused)
                Jumps(f, line);
            if (!line.Refused)
                Sets(f, line);
            if (!line.Refused)
                SimulationCalls(f, line);
            // What the line does to the simulation is said first, as no View mends it. Then only a raise is still taken
            // out of the simulation; any other line says where it goes (Identity.Apart). One that makes a local is
            // said once its local's readers are known (ShownLocalUses): a line of the simulation's that reads it is
            // given what Unity answered, which a View can't mend either
            if (!line.Refused && !IsRaise(node, m) && line.Declares.Count == 0 && !f.Deciding)
            {
                // A call that turns a simulated object is no View's: what keeps its method out of the simulation
                // (Identity.Active.Helpers)
                if (TurnedApart(node, m, out var turning) is string kept)
                    Refuse(line, turning, "PCS0510", kept);
                else
                    Refuse(line, ApartAt(f, node), "PCS0548", Apart(f, line));
            }
            if (!line.Refused)
                Values(f, line);
            if (!line.Refused)
                Timing(f, line);
            return line;
        }

        // Whether a name a statement gives (`out var x`, `is T x`) ends with the statement: it does inside an `if`'s
        // or a loop's own statements, and for a loop's head.
        static bool Scoped(SyntaxNode designation, StatementSyntax statement)
        {
            if (statement is ExpressionStatementSyntax || statement is LocalDeclarationStatementSyntax)
                return false;
            if (statement is IfStatementSyntax test)
                return !test.Condition.Span.Contains(designation.Span);
            return true;
        }

        void Refuse(ShownLine line, SyntaxNode at, string id, string message, string summary = null)
        {
            if (line.Refused)
                return;
            // A line that runs a helper of the engine's is said at the call, with what the helper uses (Identity.Helpers)
            if (line.Model != null && (id == "PCS0541" || id == "PCS0542" || !line.Explicit && id == "PCS0543")
                && EngineAsked(line.Node, line.Model) is (Helper engines, var called))
            {
                at = called;
                int said = message.IndexOf("isn't simulated", StringComparison.Ordinal);
                message = said < 0 ? EngineCause(engines) + ". " + message : message.Insert(said + "isn't simulated".Length, ": " + EngineCause(engines));
            }
            line.Refused = true;
            line.RefusalId = id;
            line.Refusal = message;
            line.Summary = summary;
            line.RefusalAt = at;
        }

        // A statement or an expression as a message quotes it: on one line, and no longer than a line reads well
        static string Brief(SyntaxNode node)
        {
            // An `if` or a loop by its head: what it holds is on the lines below it
            var last = node.GetLastToken();
            switch (node)
            {
                case IfStatementSyntax test: last = test.CloseParenToken; break;
                case WhileStatementSyntax loop: last = loop.CloseParenToken; break;
                case ForStatementSyntax loop: last = loop.CloseParenToken; break;
                case CommonForEachStatementSyntax loop: last = loop.CloseParenToken; break;
                case SwitchStatementSyntax choice: last = choice.CloseParenToken; break;
            }
            // Its words with a space where the code has any, and none of its comments
            var text = new StringBuilder();
            bool space = false;
            foreach (var token in node.DescendantTokens())
            {
                if (text.Length > 0 && (space || token.LeadingTrivia.Count > 0))
                    text.Append(' ');
                text.Append(token.Text);
                space = token.TrailingTrivia.Count > 0;
                if (token == last)
                    break;
            }
            string all = text.ToString().TrimEnd(';');
            return all.Length > 72 ? all.Substring(0, 69) + "..." : all;
        }

        // What Unity (or plain C#) answers is this machine's: the ways the simulation can have it
        const string WaysIn = "Each machine can get a different value. Send player input through `IInput.Sample` or a [Command]. "
            + "For a fixed value, use a field set in the Inspector.";

        // ...and what `PlayerPrefs` answers, a value this machine saved (a best score, a setting): each machine has its
        // own, which the match can't keep. Kept in a [Local] field, set in plain C# that Unity runs on each machine as it
        // shows the object (`OnEnable` with no mark), a machine that joins later too: the field it is set in (`set`)
        // named, and the line (`moved`) written there
        string SavedAdvice(IFieldSymbol set, SyntaxNode moved) => "`PlayerPrefs` is different on each machine. "
            + (set == null ? "Keep the value in a `[Local]` field (`[Local] int highScore;`) and set it from plain C#"
                : FieldKind(set) == "local" ? "Set this [Local] field from plain C#"
                : $"Mark the field `[Local]` (`[Local] {set.Type.ToDisplayString(SymbolDisplayFormat.MinimallyQualifiedFormat)} {set.Name};`) and set it from plain C#")
            + (moved != null ? $": `void OnEnable() {{ {OneLine(moved)} }}`" : ", in an unmarked `OnEnable`")
            + ". If the match needs the value, send it in a [Command].";

        // A statement as one line of the words: its spaces and line breaks one space each
        static string OneLine(SyntaxNode node) => System.Text.RegularExpressions.Regex.Replace(node.ToString(), @"\s+", " ").Trim();

        // Who a line asks, as its messages say it: Unity, where what it reaches first is an object Unity has (an
        // Animator's member, a static of Unity's, and the game's own assets and scripts: a ScriptableObject, a
        // MonoBehaviour that is no identity), and plain C# where Unity never saw it (a member of a plain class the
        // game declares, a C# event, a static of the game's, whatever its class derives from).
        string Who(SyntaxNode line, CachedModel m)
        {
            if (!(FirstAsked(line, m) is ExpressionSyntax asked))
                return "Unity";
            var symbol = m.GetSymbolInfo(asked).Symbol;
            if (symbol is IEventSymbol)
                return "plain C#";
            ITypeSymbol owner = symbol is IMethodSymbol || (symbol is IFieldSymbol || symbol is IPropertySymbol) && !IsIdentity(symbol.ContainingType) ? symbol.ContainingType : m.GetTypeInfo(asked).Type;
            while (owner is IArrayTypeSymbol array)
                owner = array.ElementType;
            if (owner is INamedTypeSymbol generic && IsCollection(generic) && generic.TypeArguments.Length > 0)
                owner = generic.TypeArguments[generic.TypeArguments.Length - 1];
            if (owner == null)
                return "Unity";
            // A static is its class's own code; anything else is asked of an object, which is Unity's where its class
            // derives from one of Unity's
            bool own = symbol != null && symbol.IsStatic;
            for (var type = owner; type != null; type = own ? null : type.BaseType)
            {
                string ns = type.ContainingNamespace?.ToDisplayString() ?? "";
                if (ns == "UnityEngine" || ns.StartsWith("UnityEngine.", StringComparison.Ordinal) || ns == "UnityEditor" || ns == "TMPro")
                    return "Unity";
            }
            return "plain C#";
        }

        // ---- What the class holds as data ----

        // A .NET collection: an array, or a type of System.Collections and under it
        static bool IsCollection(ITypeSymbol type) =>
            type is IArrayTypeSymbol || type is INamedTypeSymbol named && (named.ContainingNamespace?.ToDisplayString() ?? "").StartsWith("System.Collections", StringComparison.Ordinal);

        // Plain objects the class holds as data: an instance of a class the game declares that is no Unity object,
        // or a collection of such. (An interface alone is another object's code as far as its type says: a
        // MonoBehaviour's, as Unity's developers reach one. Not where a simulated class implements it and the
        // simulation still can't reach entities through it, implemented by plain C# as well or generic: a line
        // through it would run that class's code as plain C#, which InterfaceAdvice says what to do about,
        // Identity.Interfaces.)
        bool IsPlainData(ITypeSymbol type) => IsPlainOwn(type) && (IsCollection(type) || type.TypeKind == TypeKind.Class || ImplementedUnreached(type));

        bool ImplementedUnreached(ITypeSymbol type) =>
            type is INamedTypeSymbol face && face.TypeKind == TypeKind.Interface && !IsSimulatedInterface(face)
            && Interfaces.TryGetValue(face.OriginalDefinition, out var implemented) && implemented.Simulated.Count > 0;

        // The class in a plain type that the simulation can't hold: `Card` of a `List<Card>`
        INamedTypeSymbol PlainClass(ITypeSymbol type)
        {
            switch (type)
            {
                case IArrayTypeSymbol array:
                    return PlainClass(array.ElementType);
                case INamedTypeSymbol named:
                    if (IsCollection(named) || named.DeclaringSyntaxReferences.Length == 0)
                        return named.TypeArguments.Select(PlainClass).FirstOrDefault(found => found != null);
                    return IsPlainOwn(named) ? named : null;
            }
            return null;
        }

        // A field of a simulated class, reached on the entity itself (or a static of one), that holds what the
        // simulation can't and Unity's Inspector didn't give as one object: "plain" for plain objects of the game's,
        // "unity" for a collection of Unity's objects. Null for every other expression.
        string HeldData(ExpressionSyntax e, CachedModel m, out ISymbol field)
        {
            field = null;
            var symbol = m.GetSymbolInfo(e).Symbol;
            if (!(symbol is IFieldSymbol || symbol is IPropertySymbol property && IsAutoProperty(property)) || !IsIdentity(symbol.ContainingType) || InShownPart(symbol))
                return null;
            var type = symbol is IFieldSymbol held ? held.Type : ((IPropertySymbol)symbol).Type;
            if (FieldKind(symbol) != "unity")
                return null;
            string kind = IsPlainData(type) ? "plain" : IsCollection(type) ? "unity" : null;
            if (kind != null)
                field = symbol;
            return kind;
        }

        // A shown line runs as plain C# on each machine, outside the simulation. What the class holds as data in a
        // plain object is state its author believes is the match's, and a line that reached it would silently make
        // it this machine's alone: refused, with what the simulation can hold instead. A collection of Unity's own
        // objects (clips, waypoints, renderers set in the Inspector) may be read, and not changed or handed on.
        void ClassData(Facts f, ShownLine line)
        {
            var m = f.Model;
            foreach (var part in line.Node.DescendantNodesAndSelf())
            {
                if (!(part is IdentifierNameSyntax id) || id.Parent is MemberBindingExpressionSyntax || id.Parent is NameColonSyntax || id.Parent is NameEqualsSyntax || IsInitialized(id))
                    continue;
                ExpressionSyntax root = id;
                if (id.Parent is MemberAccessExpressionSyntax through && through.Name == id)
                {
                    // `this.drawPile`, and a static by its class (`Table.drawPile`); another entity's is the lowering's to refuse
                    var on = Strip(through.Expression);
                    if (!(on is ThisExpressionSyntax || on is BaseExpressionSyntax || m.GetSymbolInfo(on).Symbol is ITypeSymbol))
                        continue;
                    root = through;
                }
                string kind = HeldData(root, m, out var field);
                if (kind == null || IsConstant(root, line.Node, m))
                    continue;
                var type = field is IFieldSymbol held ? held.Type : ((IPropertySymbol)field).Type;
                if (kind == "plain")
                {
                    var plain = PlainClass(type);
                    // The class the Input System generates of an actions asset (InputActionWords)
                    if (InputActionWords(type, $"`{field.Name}` holds {An(Describe(type))}, generated of", false, line.Node is ExpressionStatementSyntax { Expression: AssignmentExpressionSyntax _ } ? ActionSetUp(field.Name) : null) is string actions)
                    {
                        Refuse(line, root, "PCS0547", actions);
                        return;
                    }
                    string what = IsCollection(type) && plain != null ? $"a `{Describe(type)}`, and `{plain.Name}` is a plain C# class" : $"a `{Describe(type)}`, a plain C# class";
                    // A class of the game's is the simulation's own where it can be kept as a value (Lowerer.Data.cs):
                    // its field is state, and a line that reaches it is the simulation's and never comes here. One
                    // that does come here cannot be a value, and "make it a struct" would be no advice: what is said
                    // is why this class can't be one, and what to write
                    if (plain != null && IsPlainClass(plain) && WhyNotData(plain) != null)
                    {
                        // (ClassRefused ends with what to write, "write `Stacked` as one", or, of a closed hierarchy, what keeps it from
                        // being one: Lowerer.Values.Hierarchy.cs)
                        Refuse(line, root, "PCS0547", $"`{field.Name}` is {what}, which the simulation can't store. Keep its data in "
                            + (IsCollection(type) ? "a `List<int>` of the items' numbers" : $"fields of `{field.ContainingType.Name}`") + $", or change the class. {ClassRefused(plain)}");
                        return;
                    }
                    // An interface of the game's the simulation doesn't reach entities through (Identity.Interfaces): a
                    // struct is no answer for an interface, and what is depends on what implements it
                    if (plain != null && plain.TypeKind == TypeKind.Interface && InterfaceAdvice(plain) is string face)
                    {
                        Refuse(line, root, "PCS0547", $"`{field.Name}` holds `{Describe(plain)}`, an interface the simulation can't reach entities through. {face}");
                        return;
                    }
                    string instead = plain == null ? "Keep its values in fields of the class"
                        : IsCollection(type) ? $"Make `{plain.Name}` a struct, so a `List<{plain.Name}>` can hold it"
                        : $"Make `{plain.Name}` a struct, or keep its values in fields of the class";
                    Refuse(line, root, "PCS0547", $"`{field.Name}` is {what}, which the simulation can't store. {instead}.");
                    return;
                }
                if (ReadsHeld(root, m, out string does))
                    continue;
                if (HoldsGodotScene(type))
                {
                    Refuse(line, root, "PCS0547", GodotScenesHeldWords(field, type));
                    return;
                }
                Refuse(line, root, "PCS0547", $"`{field.Name}` (`{Describe(type)}`) holds {(IsGodotHost ? "Godot" : "Unity")}'s objects, so a View may only read it, and {does}. Keep what changes in simulated state, such as a `List<int>` of indices into `{field.Name}`.");
                return;
            }
        }

        // Whether a use of a collection the class holds only reads it; `does` says what else it does
        static bool ReadsHeld(ExpressionSyntax root, CachedModel m, out string does)
        {
            does = "this line passes it to code that may change it";
            var up = Up(root);
            // `clips?.Length`, `clips?[i]`, `clips?.Contains(x)`: what is asked of it is where the `?.` leads
            SyntaxNode asked = up;
            if (up is ConditionalAccessExpressionSyntax maybe && Strip(maybe.Expression) == root)
            {
                SyntaxNode first = maybe.WhenNotNull;
                while (true)
                {
                    if (first is InvocationExpressionSyntax inner)
                        first = inner.Expression;
                    else if (first is MemberAccessExpressionSyntax member)
                        first = member.Expression;
                    else if (first is ElementAccessExpressionSyntax element)
                        first = element.Expression;
                    else if (first is ConditionalAccessExpressionSyntax again)
                        first = again.Expression;
                    else
                        break;
                }
                asked = first;
            }
            switch (asked)
            {
                case ElementAccessExpressionSyntax _:
                case ElementBindingExpressionSyntax _:
                    does = "this line sets one of its elements";
                    return !IsWritten(asked);
                case MemberAccessExpressionSyntax _:
                case MemberBindingExpressionSyntax _:
                    if (asked.Parent is InvocationExpressionSyntax call && call.Expression == asked)
                    {
                        var method = m.GetSymbolInfo(call).Symbol as IMethodSymbol;
                        does = $"`{(method?.ReducedFrom ?? method)?.Name ?? Brief(call)}` may change it";
                        return method != null && ReadsCollection(method);
                    }
                    does = "this line sets a member of it";
                    return !IsWritten(asked);
                case CommonForEachStatementSyntax _:
                    return true;
                case BinaryExpressionSyntax test when test.IsKind(SyntaxKind.EqualsExpression) || test.IsKind(SyntaxKind.NotEqualsExpression):
                    return test.Left.IsKind(SyntaxKind.NullLiteralExpression) || test.Right.IsKind(SyntaxKind.NullLiteralExpression);
                case IsPatternExpressionSyntax _:
                    return true;
            }
            return false;
        }

        // Assigned, incremented, or passed by ref or out
        static bool IsWritten(SyntaxNode place)
        {
            var up = Up(place);
            switch (up)
            {
                case AssignmentExpressionSyntax set:
                    return Strip(set.Left) == place;
                case PrefixUnaryExpressionSyntax prefix:
                    return prefix.IsKind(SyntaxKind.PreIncrementExpression) || prefix.IsKind(SyntaxKind.PreDecrementExpression);
                case PostfixUnaryExpressionSyntax postfix:
                    return postfix.IsKind(SyntaxKind.PostIncrementExpression) || postfix.IsKind(SyntaxKind.PostDecrementExpression);
                case ArgumentSyntax argument:
                    return !argument.RefKindKeyword.IsKind(SyntaxKind.None) && !argument.RefKindKeyword.IsKind(SyntaxKind.InKeyword);
            }
            return false;
        }

        // What asks a collection and changes nothing of it: LINQ, and the reads .NET's collections have
        static bool ReadsCollection(IMethodSymbol method)
        {
            var original = (method.ReducedFrom ?? method).OriginalDefinition;
            if (original.IsExtensionMethod && original.ContainingType?.ContainingNamespace?.ToDisplayString() == "System.Linq")
                return true;
            switch (original.Name)
            {
                case "Contains": case "ContainsKey": case "ContainsValue": case "IndexOf": case "LastIndexOf": case "TryGetValue": case "Peek": case "TryPeek":
                case "GetLength": case "GetValue": case "Exists": case "Find": case "FindIndex": case "FindLast": case "FindLastIndex": case "FindAll": case "TrueForAll":
                case "BinarySearch": case "GetEnumerator": case "ToArray": case "GetRange": case "CopyTo": case "ForEach": case "Equals": case "GetHashCode": case "ToString": case "GetType":
                    return true;
            }
            return false;
        }

        // What to do about a thing asked of Unity, or of plain C#. The game's own asset or script (a ScriptableObject, a MonoBehaviour
        // that is no identity) is the game's, never "Unity's own": what it is and where its values go (Identity.cs).
        // And what a GameObject has that the simulation has none of (its tag, whether it is on) has what the
        // simulation has instead (Identity.Objects).
        string Ways(SyntaxNode asked, CachedModel m, IFieldSymbol set = null, SyntaxNode moved = null)
        {
            // (what a helper of the engine's asks is what counts: Identity.Helpers)
            if (EngineAsked(asked, m).Helper is Helper engines)
            {
                while (engines.Engine == null)
                    engines = engines.EngineBy;
                ownAsk++;
                string ways = Ways(engines.Engine, engines.Model);
                ownAsk--;
                return ways;
            }
            // A place on the screen made a place in the world: the input that sends it, whole (Identity.Input)
            if (ReadsScreen(asked, m))
                return ScreenAdvice;
            // What the camera's Transform works out of a value of the simulation's, which its place and rotation do too
            if (CameraPlaceAdvice(asked, m) is string placed)
                return placed;
            // The Input System's actions (InputActionWords)
            if (InputActionWords(asked, m, $"`{Brief(asked)}` reads") is string actions)
                return actions;
            foreach (var part in asked.DescendantNodesAndSelf().OfType<ExpressionSyntax>())
            {
                // A value this machine saved: the field that holds it is this machine's, [Local]
                if (part is MemberAccessExpressionSyntax saved && m.GetSymbolInfo(saved).Symbol is IMethodSymbol prefs && prefs.ContainingType?.Name == "PlayerPrefs" && IsUnity(prefs.ContainingType))
                    return SavedAdvice(set, moved);
                if (part is MemberAccessExpressionSyntax access && m.GetSymbolInfo(access).Symbol is ISymbol member && OnlyUnitys(member))
                    return Sentence($"`{member.Name}` {GameObjectRefused[member.Name]}{HandedUnitysWords(access.Expression, m)}"); // (Identity.Active.Handed)
                if (IsGridLayout(m.GetTypeInfo(part).Type)) // (Unity.Tilemaps)
                    return GridLayoutWords(part);
                // The place of a node this machine shows (`mesh.GlobalPosition`): a field of the plain type has it (Godot.Math)
                if (part is MemberAccessExpressionSyntax at && GodotPlaceAdvice(at, m) is string its)
                    return its;
                if (!(part.Parent is MemberAccessExpressionSyntax through && through.Name == part) && GamesObject(m.GetTypeInfo(part).Type) is INamedTypeSymbol games && !IsIdentity(games))
                    return GamesObjectAdvice(games);
                // A class of the game's that is no data the simulation can keep: why it is none (Lowerer.Data.cs)
                if (!(part.Parent is MemberAccessExpressionSyntax of && of.Name == part) && m.GetTypeInfo(part).Type is INamedTypeSymbol plain && IsPlainClass(plain) && WhyNotData(plain) != null)
                    return ClassRefused(plain);
                // (Step 3c.) What that leaves, an interface of the game's or a collection of plain objects (`queue.Peek()`
                // of a `Queue<Crate>`), is asked of plain C#, not of Unity
                if (!(part.Parent is MemberAccessExpressionSyntax within && within.Name == part) && PlainHeld(m.GetTypeInfo(part).Type) is INamedTypeSymbol held)
                    return PlainObjectAdvice(held);
            }
            return WaysIn;
        }

        // A statement that asks Unity and then leaves the code around it decides what the simulation does next.
        void Jumps(Facts f, ShownLine line)
        {
            foreach (var part in line.Node.DescendantNodesAndSelf(n => !(n is AnonymousFunctionExpressionSyntax)))
            {
                switch (part)
                {
                    case ReturnStatementSyntax returned when returned == line.Node && returned.Expression != null:
                    {
                        Refuse(line, part, "PCS0542", $"`{Brief(part)}` returns a value from `{Brief(FirstAsked(line.Node, f.Model))}`, which isn't simulated. {Ways(FirstAsked(line.Node, f.Model), f.Model)}");
                        return;
                    }
                    case ReturnStatementSyntax _:
                    case ThrowStatementSyntax _:
                    case ThrowExpressionSyntax _:
                    case GotoStatementSyntax _:
                    {
                        Refuse(line, part, "PCS0542", $"`{Brief(part)}` depends on `{Brief(FirstAsked(line.Node, f.Model))}`, which isn't simulated. {Ways(FirstAsked(line.Node, f.Model), f.Model)}");
                        return;
                    }
                    case BreakStatementSyntax _:
                    case ContinueStatementSyntax _:
                        if (!part.Ancestors().TakeWhile(a => a != line.Node.Parent).Any(a => a is WhileStatementSyntax || a is DoStatementSyntax || a is ForStatementSyntax || a is CommonForEachStatementSyntax
                                || a is SwitchStatementSyntax && part is BreakStatementSyntax))
                        {
                            Refuse(line, part, "PCS0542", $"`{Brief(part)}` depends on `{Brief(FirstAsked(line.Node, f.Model))}`, which isn't simulated. {Ways(FirstAsked(line.Node, f.Model), f.Model)}");
                            return;
                        }
                        break;
                }
            }
        }

        // The first thing a statement asks of Unity: what its messages name
        SyntaxNode FirstAsked(SyntaxNode node, CachedModel m)
        {
            foreach (var part in node.DescendantNodesAndSelf())
                if (part is ExpressionSyntax e && AsksUnity(e, m))
                {
                    // The whole of what is reached: `slider.value`, `animator.GetBool("grounded")`
                    SyntaxNode whole = e;
                    while (whole.Parent is MemberAccessExpressionSyntax access && access.Expression == whole || whole.Parent is InvocationExpressionSyntax call && call.Expression == whole)
                        whole = whole.Parent;
                    return whole;
                }
            return node;
        }

        // A local or a parameter of the simulation's code: one declared outside the line, by no shown line.
        bool Outer(ISymbol symbol, Facts f, ShownLine line)
        {
            if (symbol is IParameterSymbol parameter)
                return Same(parameter.ContainingSymbol, f.Method);
            if (!(symbol is ILocalSymbol local) || f.ShownLocals.Contains(local) || eitherLocals.Contains(local))
                return false;
            var declared = local.DeclaringSyntaxReferences.FirstOrDefault()?.GetSyntax();
            return declared == null || !line.Node.Span.Contains(declared.Span);
        }

        // What a place the line writes is: null where it is Unity's or plain C#'s own (a Unity object's member, a
        // field of the class that holds one, a local of the line's), and otherwise what of the simulation it is.
        string SimulationPlace(ExpressionSyntax target, Facts f, ShownLine line)
        {
            var m = f.Model;
            var e = Strip(target);
            while (true)
            {
                switch (e)
                {
                    case TupleExpressionSyntax tuple:
                        return tuple.Arguments.Select(a => SimulationPlace(a.Expression, f, line)).FirstOrDefault(p => p != null);
                    case DeclarationExpressionSyntax _:
                        return null;
                    case ElementAccessExpressionSyntax element:
                    {
                        if (IsSimulated(element.Expression, m))
                            return "the entity's own `" + element.Expression + "`";
                        var inner = m.GetTypeInfo(element.Expression).Type;
                        if (inner != null && (IsUnityOwn(inner) || IsPlainOwn(inner)))
                            return null;
                        e = Strip(element.Expression);
                        continue;
                    }
                    case MemberAccessExpressionSyntax access when !(Strip(access.Expression) is ThisExpressionSyntax) && !(Strip(access.Expression) is BaseExpressionSyntax):
                    {
                        if (m.GetSymbolInfo(access).Symbol is ISymbol member && member.IsStatic)
                            return IsIdentity(member.ContainingType) || IsMarked(member.ContainingType) ? "`" + access + "`" : null;
                        if (IsSimulated(access.Expression, m))
                            return "the entity's own `" + access + "`";
                        var inner = m.GetTypeInfo(access.Expression).Type;
                        if (inner != null && (IsUnityOwn(inner) || IsPlainOwn(inner)))
                            return null;
                        e = Strip(access.Expression);
                        continue;
                    }
                }
                break;
            }
            var symbol = m.GetSymbolInfo(e).Symbol;
            switch (symbol)
            {
                case ILocalSymbol _:
                case IParameterSymbol _:
                    return Outer(symbol, f, line) ? "`" + symbol.Name + "`, which simulated lines read" : null;
                case IEventSymbol _:
                    return null;
                case IFieldSymbol _:
                case IPropertySymbol _:
                    if (symbol.IsStatic)
                        return IsIdentity(symbol.ContainingType) || IsMarked(symbol.ContainingType) ? "`" + symbol.Name + "`" : null;
                    if (IsIdentity(symbol.ContainingType))
                    {
                        if (symbol is IPropertySymbol property && !IsAutoProperty(property))
                            return "`" + symbol.Name + "`, a property with code";
                        // A [Local] field is this machine's, which plain C# sets, never a line the simulation runs: a shown
                        // line made of it would be heard only where the simulation passes it, never for an object the
                        // match starts with
                        if (FieldKind(symbol) == "local")
                            return "the [Local] field `" + symbol.Name + "` (only plain C# may set it)";
                        return FieldKind(symbol) == "unity" ? null : "the simulated field `" + symbol.Name + "`";
                    }
                    return null;
            }
            var type = m.GetTypeInfo(e).Type;
            return type != null && (IsUnityOwn(type) || IsPlainOwn(type)) && !IsSimulated(e, m) ? null : "`" + Brief(target) + "`";
        }

        // A line that asks Unity and writes the simulation's state is two lines: which half to move, and how.
        void Sets(Facts f, ShownLine line)
        {
            var m = f.Model;
            foreach (var target in Writes(line.Node is StatementSyntax ? line.Node : line.Node.Parent))
            {
                // (what a line written both ways makes is Unity's object in its shown half: Identity.Effects)
                if (line.Run?.Either != null && IsEitherMade(target, m))
                    continue;
                var place = SimulationPlace(target, f, line);
                if (place == null)
                    continue;
                var from = target.Parent is AssignmentExpressionSyntax set && set.Left == target ? set.Right : null;
                // What is set is what Unity answered where the value holds a thing asked of it (`charge = bar.value`,
                // `health = (int)bar.value * 2`); a value that asks nothing beside a line that does is a line of two halves
                bool answered = from != null
                    ? from.DescendantNodesAndSelf(n => !(n is AnonymousFunctionExpressionSyntax)).OfType<ExpressionSyntax>().Any(part => AsksUnity(part, m))
                    : target.Parent is ArgumentSyntax;
                // Under an `if` or a loop that asks Unity, the write is the simulation's own line
                // The class's own field, the one [Local] would make this machine's where it is set (SavedAdvice)
                var own = (Strip(target) is IdentifierNameSyntax || Strip(target) is MemberAccessExpressionSyntax mine && Strip(mine.Expression) is ThisExpressionSyntax)
                    && m.GetSymbolInfo(target).Symbol is IFieldSymbol field && !field.IsStatic ? field : null;
                if (line.Node is StatementSyntax s && Heads(s, out _) != null && !answered)
                    Refuse(line, target, "PCS0542", $"This sets {place} based on `{Brief(FirstAsked(line.Node, m))}`, which isn't simulated. {Ways(FirstAsked(line.Node, m), m, own, line.Node is StatementSyntax ? line.Node : null)}");
                else if (answered)
                    Refuse(line, target, "PCS0542", $"This sets {place} from `{Brief(FirstAsked(from ?? line.Node, m))}`, which isn't simulated. {Ways(FirstAsked(from ?? line.Node, m), m, own, line.Node is StatementSyntax ? line.Node : null)}");
                else
                    Refuse(line, target, "PCS0541", $"This line sets {place} and also uses `{Brief(FirstAsked(line.Node, m))}`, which isn't simulated. Set it on its own line first, then use `View(() => ...)` for the rest.");
                return;
            }
            // A call that moves or changes the entity itself: `transform.LookAt(cam.transform)`, `gameObject.SetActive(shown)`
            foreach (var call in line.Node.DescendantNodesAndSelf().OfType<InvocationExpressionSyntax>())
            {
                if (!(call.Expression is MemberAccessExpressionSyntax on) || !IsSimulated(on.Expression, m) || !(m.GetSymbolInfo(call).Symbol is IMethodSymbol asked) || OwnReads(asked))
                    continue;
                Refuse(line, call, "PCS0541", $"`{on.Expression}.{asked.Name}` changes the entity based on `{Brief(FirstAsked(line.Node, m))}`, which isn't simulated. {WaysIn}");
                return;
            }
            // A call that changes a value of the simulation's where it is: `velocity.Normalize()`, `scores.Add(1)`
            foreach (var call in line.Node.DescendantNodesAndSelf().OfType<InvocationExpressionSyntax>())
            {
                if (!(call.Expression is MemberAccessExpressionSyntax access) || !(m.GetSymbolInfo(call).Symbol is IMethodSymbol method) || !Changes(method, access.Expression, m))
                    continue;
                var place = SimulationPlace(access.Expression, f, line);
                if (place == null)
                    continue;
                Refuse(line, call, "PCS0541", $"`{method.Name}` changes {place}, and this line also uses `{Brief(FirstAsked(line.Node, m))}`, which isn't simulated. Put the two on separate lines, with `View(() => ...)` around the second.");
                return;
            }
        }

        // What a shown line may ask of the entity's own Transform or GameObject where it runs: what changes nothing.
        static bool OwnReads(IMethodSymbol method) =>
            method.Name.StartsWith("Transform", StringComparison.Ordinal) || method.Name.StartsWith("InverseTransform", StringComparison.Ordinal)
            || method.Name.StartsWith("GetComponent", StringComparison.Ordinal) || method.Name == "TryGetComponent" || method.Name == "CompareTag" || method.Name == "IsChildOf"
            || method.Name == "Find" || method.Name == "GetChild" || method.Name == "GetSiblingIndex" || method.Name == "GetInstanceID" || method.Name == "ToString";

        // A shown line never changes the simulation and asks it nothing where it runs: a call of the simulation's
        // goes on its own line.
        void SimulationCalls(Facts f, ShownLine line)
        {
            var m = f.Model;
            foreach (var call in line.Node.DescendantNodesAndSelf().OfType<InvocationExpressionSyntax>())
            {
                // (Unity's `Destroy` of what an effect made is Unity's own, as is a line's the Inspector decides: Identity.Effects)
                if (!(m.GetSymbolInfo(call).Symbol is IMethodSymbol method) || IsEffectPart(call, m) || IsEitherPart(call, m))
                    continue;
                // (A View's own call is what makes it one: Identity.View)
                if (line.Explicit && call == ViewCallOf(line))
                    continue;
                string name = (method.ReducedFrom ?? method).Name;
                // A helper is as its kind is: one of the engine's or neither side's runs in plain C# (Identity.Helpers)
                if (HelperOf(method) is Helper helper)
                {
                    if (!helper.Simulated)
                        continue;
                    bool given = !method.ReturnsVoid && !(call.Parent is ExpressionStatementSyntax);
                    Refuse(line, call, "PCS0543", $"`{name}` {ChangesCause(helper)}, " + (line.Explicit
                        ? "so it can't run inside `View(...)`. Call it before the `View`" + (given ? $" (`var value = {Brief(call)};`) and use `value` inside." : ".")
                        : $"and this line also uses `{Brief(FirstAsked(line.Node, m))}`, which isn't simulated. Call `{name}` on its own line" + (given ? $" first (`var value = {Brief(call)};`) and use `value` here." : ".")));
                    return;
                }
                // (Unity's `Destroy` in a View of an object no entity is behind, one the View made or one only it shows,
                // is Unity's own)
                if (line.Explicit && SimulationCall(method, out var said) && !DestroysUnitysOwn(call, method, m))
                {
                    bool value = !method.ReturnsVoid && !(call.Parent is ExpressionStatementSyntax);
                    var orig = (method.ReducedFrom ?? method).OriginalDefinition;
                    bool unattributedHelper = !orig.IsStatic && orig.MethodKind == MethodKind.Ordinary && IsIdentity(orig.ContainingType) && !Entries.Any(k => Has(orig, k));
                    string extra = unattributedHelper ? " If it only updates visuals or [Local] fields, put those statements directly inside the lambda." : "";
                    Refuse(line, call, "PCS0543", $"`{name}` {said}, so it can't run inside `View(...)`. Call it before the `View`"
                        + (value ? $" (`var value = {Brief(call)};`) and use `value` inside." : ".") + extra);
                    return;
                }
                if (line.Explicit)
                {
                    var own = (method.ReducedFrom ?? method).OriginalDefinition;
                    if (own.IsStatic && own.DeclaringSyntaxReferences.Length > 0 && !IsGenerated(own) && CallsSimulation(own))
                    {
                        Refuse(line, call, "PCS0543", $"`{name}` calls the simulation, so it can't run inside `View(...)`. Call it before the `View`, keep the result in a local and use that inside.");
                        return;
                    }
                    continue;
                }
                if (SimulationCall(method, out var why))
                {
                    bool value = !method.ReturnsVoid && !(call.Parent is ExpressionStatementSyntax);
                    Refuse(line, call, "PCS0543", $"`{name}` {why}, and this line also uses `{Brief(FirstAsked(line.Node, m))}`, which isn't simulated. Call `{name}` on its own line"
                        + (value ? $" first (`var value = {Brief(call)};`) and use `value` here." : "."));
                    return;
                }
                var original = (method.ReducedFrom ?? method).OriginalDefinition;
                if (original.IsStatic && original.DeclaringSyntaxReferences.Length > 0 && !IsGenerated(original) && CallsSimulation(original))
                {
                    Refuse(line, call, "PCS0543", $"`{name}` calls the simulation, and this line also uses `{Brief(FirstAsked(line.Node, m))}`, which isn't simulated. Call `{name}` on its own line first, keep the result in a local and use that here.");
                    return;
                }
            }
            if (line.Explicit)
                SimulationNames(line, m); // (Identity.Helpers)
        }

        // ---- What a line reads of the simulation ----

        void Values(Facts f, ShownLine line)
        {
            var m = f.Model;
            foreach (var part in line.Node.DescendantNodesAndSelf())
            {
                if (line.Refused)
                    return;
                if (!(part is ExpressionSyntax e))
                    continue;
                ExpressionSyntax root = null;
                if (e is IdentifierNameSyntax id)
                {
                    if (id.Parent is MemberAccessExpressionSyntax through && through.Name == id || id.Parent is MemberBindingExpressionSyntax || id.Parent is NameColonSyntax
                        || id.Parent is NameEqualsSyntax || IsInitialized(id))
                        continue;
                    root = id;
                }
                else if ((e is ThisExpressionSyntax || e is BaseExpressionSyntax) && e.Parent is MemberAccessExpressionSyntax own && own.Expression == e)
                {
                    root = own;
                }
                if (root == null || IsConstant(root, line.Node, m))
                    continue;
                Value(f, line, root);
            }
        }

        // Inside what the compiler works out itself (a constant, `nameof`): nothing read where the line runs
        static bool IsConstant(ExpressionSyntax e, SyntaxNode within, CachedModel m)
        {
            for (SyntaxNode at = e; at != null && at != within.Parent; at = at.Parent)
                if (at is ExpressionSyntax part && m.GetConstantValue(part).HasValue)
                    return true;
            return false;
        }

        void Value(Facts f, ShownLine line, ExpressionSyntax root)
        {
            var m = f.Model;
            var symbol = m.GetSymbolInfo(root).Symbol;
            switch (symbol)
            {
                case INamedTypeSymbol clock when IsPurr(clock, "Match") && Up(root) is MemberAccessExpressionSyntax read && read.Expression == root
                    && m.GetSymbolInfo(read).Symbol is IPropertySymbol tick && IsMatchClock(tick):
                    // The tick's clock, as the code around the line reads it
                    Add(f, line, read, "C:" + tick.Name, null, studied: true);
                    return;
                case IPropertySymbol tick when IsMatchClock(tick) && !(Up(root) is MemberAccessExpressionSyntax access && access.Name == root):
                    Add(f, line, root, "C:" + tick.Name, null, studied: true);
                    return;
                case ILocalSymbol _:
                case IParameterSymbol _:
                    if (Outer(symbol, f, line))
                        Carry(f, line, root, "V:" + symbol.Name, null);
                    return;
                case IFieldSymbol _:
                case IPropertySymbol _:
                    break;
                default:
                    return;
            }
            if (symbol.IsStatic)
                return;
            var owner = symbol.ContainingType;
            if (IsUnity(owner) && (symbol.Name == "transform" || symbol.Name == "gameObject") && IsSimulated(root, m))
            {
                // The entity's own Transform as the simulation has it at the line: `transform.position`. The Transform
                // itself, handed to Unity, is the object's own
                ExpressionSyntax part = root;
                while (Up(part) is MemberAccessExpressionSyntax climbed && Strip(climbed.Expression) == part
                       && m.GetSymbolInfo(climbed).Symbol is IPropertySymbol p && (p.Name == "transform" || p.Name == "gameObject") && IsUnity(p.ContainingType))
                    part = climbed;
                if (m.GetTypeInfo(part).Type is INamedTypeSymbol reached && reached.Name == "Transform" && Up(part) is MemberAccessExpressionSyntax member && Strip(member.Expression) == part
                    && m.GetSymbolInfo(member).Symbol is IPropertySymbol value && !value.IsStatic && Carried(value.Type, out _, out _) != null
                    && !(Up(member) is AssignmentExpressionSyntax))
                    Add(f, line, member, "T:" + value.Name, null, studied: true);
                return;
            }
            // The entity's own body a class keeps (`rb = GetComponent<Rigidbody2D>();`, Unity.Physics.Kept): a value of
            // it as the simulation has it at the line, `rb.linearVelocity`, as the Transform's is. The body itself, handed
            // to Unity, would be Unity's, which the simulation doesn't move
            if (symbol is IFieldSymbol kept && IsOwnBody(kept))
            {
                if (Up(root) is MemberAccessExpressionSyntax read && Strip(read.Expression) == root
                    && m.GetSymbolInfo(read).Symbol is IPropertySymbol value && !value.IsStatic && Carried(value.Type, out _, out _) != null
                    && !(Up(read) is AssignmentExpressionSyntax))
                    Add(f, line, read, "B:" + kept.Name + "." + value.Name, null, studied: true);
                else
                    Refuse(line, root, "PCS0544", $"{ShownWords.Of(line)[0].ToString().ToUpperInvariant()}{ShownWords.Of(line).Substring(1)} can't capture the whole {kept.Type.Name} `{kept.Name}`. Read what you need on the line before (`var value = {kept.Name}.linearVelocity;`) and use `value` here.");
                return;
            }
            if (!IsIdentity(owner))
                return;
            if (symbol is IPropertySymbol property && !IsAutoProperty(property))
            {
                if (symbol.Name == "entity" || IsIdentityBase(owner))
                    return;
                Refuse(line, root, "PCS0544", $"`{symbol.Name}` is a property with code, which {ShownWords.Of(line)} can't run. Read it on the line before (`var value = {symbol.Name};`) and use `value` here.");
                return;
            }
            // A prefab's field the Inspector decides: the shown half reads it from the object, which Unity keeps as it
            // saved it (Identity.Effects)
            if (IsEither(symbol))
                return;
            switch (FieldKind(symbol))
            {
                case "state":
                    Carry(f, line, root, "F:" + symbol.Name, symbol);
                    return;
                case "unity":
                    // Used as plain C#'s own, which is what it is: nothing more to say of it where it is declared
                    shownThrough.Add(symbol);
                    return;
                case "prefab":
                    // (a Godot View has its node's own PackedScene, which is the match's where only the Inspector sets it)
                    if (IsGodotHost)
                    {
                        if (GodotSceneChanged(symbol))
                            Refuse(line, root, "PCS0544", GodotSceneChangedWords(symbol, ShownWords.Of(line)));
                        return;
                    }
                    Refuse(line, root, "PCS0544", $"`{symbol.Name}` holds a prefab that simulated code spawns, so {ShownWords.Of(line)} can't use it. Use a separate field for a prefab you only show.");
                    return;
            }
        }

        static SyntaxNode Up(SyntaxNode node)
        {
            var parent = node.Parent;
            while (parent is ParenthesizedExpressionSyntax)
                parent = parent.Parent;
            return parent;
        }

        // A value of the simulation's as the line is handed it: the value itself where a made event can carry it, or
        // the first of its fields that one can (`hit.damage`, `body.mass`).
        void Carry(Facts f, ShownLine line, ExpressionSyntax root, string key, ISymbol field)
        {
            var m = f.Model;
            var at = root;
            var type = m.GetTypeInfo(at).Type;
            bool direct = field != null;
            while (true)
            {
                if (direct ? Filled(type) : Carried(type, out _, out _) != null)
                    break;
                if (at.Parent is MemberAccessExpressionSyntax access && access.Expression == at && !(access.Parent is InvocationExpressionSyntax call && call.Expression == access)
                    && m.GetSymbolInfo(access).Symbol is ISymbol member && !member.IsStatic && (member is IFieldSymbol || member is IPropertySymbol p && IsAutoProperty(p)))
                {
                    at = access;
                    type = m.GetTypeInfo(at).Type;
                    key += "." + member.Name;
                    direct = false;
                    continue;
                }
                string what = root.ToString().StartsWith("this.", StringComparison.Ordinal) ? root.ToString().Substring(5) : root.ToString();
                if (field != null && objectFields.Contains(field))
                {
                    // The simulation's other lines read it as an entity (Identity.Objects), so no Unity object is in it
                    Refuse(line, root, "PCS0544", $"`{what}` is a simulated entity, so {ShownWords.Of(line)} can't use it as {(IsGodotHost ? "Godot's node" : "Unity's object")}. Read the value you need on the line before (`var value = ...;`) and use `value` here. "
                        + (IsGodotHost ? "To change how the node looks, do it in `_Process`, from what simulated code keeps in a field." : "For Unity's object, use a separate field that only Views read."));
                    return;
                }
                string before = "Read the value you need on the line before (`var value = ...;`) and use `value` here";
                if (IsGodotHost && IsGodotPackedScene(type))
                    before = "Use this node's own `[Export] public PackedScene` field here, or load the scene here: `GD.Load<PackedScene>(\"res://spark.tscn\")`";
                Refuse(line, root, "PCS0544", Sentence($"`{what}` is {Said(type)}, which {ShownWords.Of(line)} can't capture whole. {before}{HandedUnitysWords(root, m)}")); // (Identity.Active.Handed)
                return;
            }
            Add(f, line, at, key, direct ? field : null, studied: !direct);
        }

        // Records a value the line reads. One the study has to see (a local, the Transform, the clock, a field under
        // one) is left where the study looks; one of the class's own fields is settled later, when it is known
        // whether the simulation writes it.
        void Add(Facts f, ShownLine line, ExpressionSyntax at, string key, ISymbol field, bool studied)
        {
            var value = line.Values.FirstOrDefault(v => v.Key == key);
            if (value == null)
            {
                string text = at.ToString();
                value = new ShownValue { Key = key, Type = f.Model.GetTypeInfo(at).Type, Field = field, Text = text.StartsWith("this.", StringComparison.Ordinal) ? text.Substring(5) : text };
                line.Values.Add(value);
            }
            value.At.Add(at);
            if (studied)
                f.Handed.Add(at);
        }

        // ---- When a line runs ----

        // The Unity object's member a statement sets, or the event it raises: `bar.fillAmount = x`, `panel.SetActive(x)`,
        // `Changed?.Invoke(x)`. Null for any other statement.
        ExpressionSyntax SetOrRaise(SyntaxNode node, CachedModel m, out bool raise)
        {
            raise = false;
            var e = node is ExpressionStatementSyntax statement ? statement.Expression : node as ExpressionSyntax;
            if (e == null)
                return null;
            if (e is AssignmentExpressionSyntax set)
                return set.IsKind(SyntaxKind.SimpleAssignmentExpression) && (Strip(set.Left) is MemberAccessExpressionSyntax || Strip(set.Left) is ElementAccessExpressionSyntax) ? set.Left : null;
            // `animator?.SetBool(...)`, `Changed?.Invoke(...)`
            var called = e;
            ExpressionSyntax on = null;
            if (e is ConditionalAccessExpressionSyntax maybe)
            {
                called = maybe.WhenNotNull;
                on = maybe.Expression;
            }
            if (!(called is InvocationExpressionSyntax call))
                return null;
            var method = m.GetSymbolInfo(call).Symbol as IMethodSymbol;
            if (method == null || !method.ReturnsVoid)
                return null;
            on = on ?? (call.Expression as MemberAccessExpressionSyntax)?.Expression ?? call.Expression;
            if (m.GetSymbolInfo(on).Symbol is IEventSymbol || method.MethodKind == MethodKind.DelegateInvoke && m.GetSymbolInfo(call.Expression).Symbol is IEventSymbol
                || method.Name == "Invoke" && method.ContainingType is INamedTypeSymbol unityEvent && InUnity(unityEvent) && unityEvent.Name.StartsWith("UnityEvent", StringComparison.Ordinal))
            {
                raise = true;
                return on;
            }
            // A setter by its name: SetActive, SetBool, SetFloat, SetText. A trigger is no state: it fires
            if (method.Name.StartsWith("Set", StringComparison.Ordinal) && method.Name.Length > 3 && char.IsUpper(method.Name[3]) && method.Name != "SetTrigger" && !method.IsStatic
                && m.GetTypeInfo(on).Type is ITypeSymbol target && (IsUnityOwn(target) || IsPlainOwn(target)))
                return call;
            return null;
        }

        void Timing(Facts f, ShownLine line)
        {
            var m = f.Model;
            // Unconditional in its method: one of the method's own statements, with nothing before it that can leave
            bool unconditional = f.Syntax.ExpressionBody != null && line.Node == f.Syntax.ExpressionBody.Expression;
            if (f.Syntax.Body != null && line.Node.Parent == f.Syntax.Body)
            {
                unconditional = true;
                foreach (var before in f.Syntax.Body.Statements)
                {
                    if (before == line.Node)
                        break;
                    if (before.DescendantNodesAndSelf(n => !(n is AnonymousFunctionExpressionSyntax)).Any(n => n is ReturnStatementSyntax || n is ThrowStatementSyntax || n is ThrowExpressionSyntax
                            || n is GotoStatementSyntax || n is YieldStatementSyntax || n is AwaitExpressionSyntax))
                    {
                        unconditional = false;
                        break;
                    }
                }
            }
            line.EveryTick = unconditional && Has(f.Method, "Simulate");
            line.MayKeep = unconditional && SetOrRaise(line.Node, m, out _) != null && line.Values.Count > 0 && line.Values.All(v => v.Field != null)
                && line.Declares.Count == 0 && !line.Node.Under<IdentifierNameSyntax>().Any(id => m.GetSymbolInfo(id).Symbol is ILocalSymbol local && f.ShownLocals.Contains(local))
                && !RaisesHeard(line.Node, m); // a raise the simulation's code hears is its own call, each time it is passed (Identity.Events)
        }

        // A local a shown line declares is the plain half's: the simulation's lines can't read it, and a line shown
        // in another run isn't handed it.
        void ShownLocalUses(Facts f, List<ShownLine> lines)
        {
            if (f.ShownLocals.Count == 0)
                return;
            var m = f.Model;
            foreach (var id in f.Syntax.Under<IdentifierNameSyntax>())
            {
                if (!(m.GetSymbolInfo(id).Symbol is ILocalSymbol local) || !f.ShownLocals.Contains(local))
                    continue;
                var declaring = lines.First(l => l.Declares.Contains(local));
                if (declaring.Refused)
                    continue;
                var use = id.AncestorsAndSelf().Select(a => f.Out.TryGetValue(a, out var found) ? found : null).FirstOrDefault(l => l != null);
                if (use == declaring || use != null && use.Run != null && use.Run == declaring.Run)
                    continue;
                if (use == null)
                {
                    Refuse(declaring, id, "PCS0542", $"`{local.Name}` comes from `{Brief(FirstAsked(declaring.Node, m))}`, which isn't simulated, and this line is. {Ways(FirstAsked(declaring.Node, m), m)}");
                }
                else if (!use.Refused)
                {
                    Refuse(use, id, "PCS0545", $"`{local.Name}` was made by an earlier view line, and simulated lines come between. Make `{local.Name}` again here, or move the view lines together.");
                }
            }
            // ...and a line that makes a local no line of the simulation's reads says where it goes, as any other
            foreach (var line in lines)
                if (!line.Refused && line.Declares.Count > 0 && !IsRaise(line.Node, m) && !f.Deciding)
                    Refuse(line, ApartAt(f, line.Node), "PCS0548", Apart(f, line));
            // A line whose local's line is refused has nothing to read
            for (bool changed = true; changed;)
            {
                changed = false;
                foreach (var line in lines.Where(l => !l.Refused))
                {
                    foreach (var id in line.Node.Under<IdentifierNameSyntax>())
                    {
                        if (m.GetSymbolInfo(id).Symbol is ILocalSymbol local && f.ShownLocals.Contains(local) && lines.First(l => l.Declares.Contains(local)) is ShownLine by && by != line && by.Refused)
                        {
                            line.Refused = true;
                            changed = true;
                            break;
                        }
                    }
                }
            }
        }

        // ---- What the study sees ----

        // A method's nodes as the study reads them: without its shown lines, and with what those are handed of the
        // simulation (a read of a local, of the Transform, of the clock), which the simulation's half does read.
        IEnumerable<SyntaxNode> Seen(Facts f)
        {
            // (a lambda subscribed to an event is no code of the method it is written in: Identity.Events.Lambdas)
            if (f.Out.Count == 0)
                return CodeNodes(f);
            return f.Code.DescendantNodes(n => !f.Out.ContainsKey(n) && !ApartFrom(f, n)).Where(n => !f.Out.ContainsKey(n) && !ApartFrom(f, n))
                .Concat(f.Handed.Where(h => Live(f, h)).SelectMany(h => h.DescendantNodesAndSelf()));
        }

        static bool Live(Facts f, SyntaxNode handed)
        {
            foreach (var at in handed.Ancestors())
                if (f.Out.TryGetValue(at, out var line))
                    return !line.Refused;
            return false;
        }

        bool InShown(Facts f, SyntaxNode node) => f.Out.Count > 0 && node.AncestorsAndSelf().Any(f.Out.ContainsKey);

        IEnumerable<ExpressionSyntax> Writes(Facts f) => f.Out.Count == 0 && lambdasApart.Count == 0 ? Writes(f.Code) : Writes(f.Code).Where(target => !InShown(f, target) && !InLambdaApart(f, target) && !RemovedNothing(target));

        // ---- Settling: which lines are kept true, what each run is handed, the names ----

        // After every method is learned and marked (so the fields the simulation writes are known), before what
        // callers hold is settled (a line handed a field reads the component).
        void SettleShown()
        {
            EitherSettle(); // (a field one of whose lines a shown line couldn't take is a spawner's: Identity.Effects)
            HashSet<ISymbol> written = null;
            var pending = learned.Where(f => !f.ShownSettled && f.Syntax != null).OrderBy(f => f.Syntax.SyntaxTree.FilePath, StringComparer.Ordinal).ThenBy(f => f.Syntax.SpanStart).ToList();
            foreach (var f in pending)
            {
                f.ShownSettled = true;
                if (f.Shown.Count == 0 && f.Runs.Count == 0)
                    continue;
                Unsettle(f);
                // The class takes a part: `partial`, on it and on what it is nested in
                var open = f.Syntax.Ancestors().OfType<TypeDeclarationSyntax>().Where(t => !t.Modifiers.Any(SyntaxKind.PartialKeyword)).ToList();
                foreach (var line in f.Shown.Where(l => l.Refused && l.RefusalId != null))
                    Report(line.RefusalAt, line.RefusalId, line.Refusal, line.Summary);
                foreach (var run in f.Runs.ToList())
                {
                    if (studied || f.Local)
                    {
                        // Reached by code the study didn't follow, or by this machine's: nothing sends its lines
                        foreach (var line in run.Lines)
                            Refuse(line, line.Node, "PCS0546", studied
                                ? $"`{f.Method.Name}` is only used as a value, so its use of `{Brief(FirstAsked(line.Node, f.Model))}` can't be checked. Call `{f.Method.Name}` by name from a simulated method."
                                : $"`{f.Method.Name}` is also called from a [View] or an [On<T>, Local] method, which can't use {ShownWords.Of(line)}. Write the line there as plain C#, and call `{f.Method.Name}` only from simulated methods.");
                        foreach (var line in run.Lines)
                            Report(line.RefusalAt, line.RefusalId, line.Refusal, line.Summary);
                        f.Runs.Remove(run);
                        continue;
                    }
                    if (open.Count > 0)
                    {
                        foreach (var line in run.Lines)
                            line.Refused = true;
                        f.Runs.Remove(run);
                        continue;
                    }
                    if (written == null)
                    {
                        written = new HashSet<ISymbol>(SymbolEqualityComparer.Default);
                        foreach (var other in learned.Where(other => other.Match))
                            written.UnionWith(other.FieldWrites);
                    }
                    SettleRun(f, run, written);
                    if (run.Lines.Count == 0)
                        f.Runs.Remove(run);
                }
                EitherSettled(f);
                if (open.Count > 0 && !f.Predicts && f.Shown.Any(l => l.RefusalId == null)) // (a [ShouldPredict] shows nothing: Identity.ShouldPredict)
                {
                    var first = f.Shown.First(l => l.RefusalId == null);
                    var type = (TypeDeclarationSyntax)f.Syntax.Parent;
                    string nested = open.Count > 1 || open[0] != type ? " Make " + string.Join(", ", open.Where(t => t != type).Select(t => "`" + t.Identifier.ValueText + "`")) + " partial too." : "";
                    int where = first.Node.GetLocation().GetLineSpan().StartLinePosition.Line + 1;
                    Report(type.Identifier, "PCS0540", $"`{type.Identifier.ValueText}` has {(first.Explicit ? "a `View(...)`" : "a view line")} (line {where}), so it must be partial: `{Head(type)}`.{nested}");
                }
            }
            if (!studied)
            {
                Parts();
                QuietParts();
                PartsAbove();
            }
        }

        static string Head(TypeDeclarationSyntax type)
        {
            var modifiers = type.Modifiers.Select(t => t.Text).Where(t => t != "partial").ToList();
            modifiers.Add("partial");
            return string.Join(" ", modifiers) + " " + type.Keyword.Text + " " + type.Identifier.ValueText;
        }

        void SettleRun(Facts f, ShownRun run, HashSet<ISymbol> written)
        {
            foreach (var line in run.Lines)
            {
                line.Kept = line.MayKeep && line.Values.Any(v => written.Contains(v.Field));
                line.Writes = line.MayKeep ? line.Values.Where(v => written.Contains(v.Field)).Select(v => v.Text).Distinct().ToList() : null;
                foreach (var value in line.Values)
                    value.Handed = !line.Kept && (value.Field == null || written.Contains(value.Field));
            }
            run.Lines.RemoveAll(l => l.Refused);
            run.Once.Clear();
            run.Once.AddRange(run.Lines.Where(l => !l.Kept));
            run.Values.Clear();
            foreach (var value in run.Once.SelectMany(l => l.Values))
            {
                var same = run.Values.FirstOrDefault(v => v.Key == value.Key);
                if (same == null)
                    run.Values.Add(new ShownValue { Key = value.Key, Text = value.Text, Type = value.Type, Field = value.Field, Handed = value.Handed }.With(value.At));
                else
                    same.At.AddRange(value.At);
            }
            run.Handed = run.Values.Where(v => v.Handed).ToList();
            foreach (var value in run.Handed)
            {
                value.Purr = Carried(value.Type, out var reader, out var cast);
                value.Reader = reader;
                value.Cast = cast ?? "";
            }
            if (run.Once.Count > 0)
            {
                // The send names the entity, and reads the component where it is handed one of its fields
                f.Entity = true;
                foreach (var value in run.Handed.Where(v => v.Field != null))
                {
                    f.Self.Use = Max(f.Self.Use, Access.Read);
                    f.FieldReads.Add(value.Field);
                }
            }
            Names(run);
            foreach (var line in run.Lines)
                Hint(f, run, line);
        }

        // The parameters of the plain half's method: each value under the name the line reads it by where that is
        // one name (`health`, so the line stands as it was written), and its path otherwise (`hit_damage`).
        static void Names(ShownRun run)
        {
            var taken = new HashSet<string>(StringComparer.Ordinal);
            foreach (var line in run.Once)
            {
                foreach (var token in line.Node.DescendantTokens())
                    if (token.IsKind(SyntaxKind.IdentifierToken))
                        taken.Add(token.ValueText);
            }
            var simple = new HashSet<string>(run.Handed.Select(v => v.Text).Where(t => SyntaxFacts.IsValidIdentifier(t)), StringComparer.Ordinal);
            // A name the lines declare themselves (a local, a lambda's parameter) can't be a parameter's too
            var declared = new HashSet<string>(StringComparer.Ordinal);
            foreach (var line in run.Once)
            {
                foreach (var node in line.Node.DescendantNodes())
                {
                    switch (node)
                    {
                        case VariableDeclaratorSyntax v: declared.Add(v.Identifier.ValueText); break;
                        case SingleVariableDesignationSyntax s: declared.Add(s.Identifier.ValueText); break;
                        case ForEachStatementSyntax fe: declared.Add(fe.Identifier.ValueText); break;
                        case ParameterSyntax p: declared.Add(p.Identifier.ValueText); break;
                    }
                }
            }
            var used = new HashSet<string>(StringComparer.Ordinal);
            foreach (var value in run.Handed)
            {
                string name;
                if (simple.Contains(value.Text) && !declared.Contains(value.Text))
                {
                    name = value.Text;
                }
                else
                {
                    var wanted = new StringBuilder();
                    foreach (char c in value.Text)
                        wanted.Append(char.IsLetterOrDigit(c) || c == '_' ? c : '_');
                    name = wanted.ToString().Trim('_');
                    if (name.Length == 0 || char.IsDigit(name[0]))
                        name = "value" + name;
                    string stem = name;
                    for (int n = 2; taken.Contains(name) || declared.Contains(name); n++)
                        name = stem + "_" + n.ToString(CultureInfo.InvariantCulture);
                }
                for (int n = 2; !used.Add(name); n++)
                    name = name + "_" + n.ToString(CultureInfo.InvariantCulture);
                value.Name = SyntaxFacts.GetKeywordKind(name) != SyntaxKind.None ? "@" + name : name;
            }
        }

        static string Listed(IEnumerable<string> names)
        {
            var all = names.Select(n => "`" + n + "`").ToList();
            return all.Count == 0 ? "" : all.Count == 1 ? all[0] : string.Join(", ", all.Take(all.Count - 1)) + " and " + all[all.Count - 1];
        }

        void Hint(Facts f, ShownRun run, ShownLine line)
        {
            // A View was said by the developer: nothing to explain of where it runs
            if (run.Explicit)
                return;
            if (run.Either != null)
            {
                EitherHint(f, run, line); // (Identity.Effects)
                return;
            }
            string shown = Brief(line.Node);
            if (line.Kept)
            {
                var follows = line.Values.Select(v => v.Text).ToList();
                // What decides: of two lines written alike, the one whose fields the simulation writes is kept true
                Report(line.Node, "PCS0921", $"Kept up to date: `{shown}` runs on each machine whenever {Listed(follows)} change{(follows.Count == 1 ? "s" : "")}, because simulated code writes {Listed(line.Writes)}.");
                return;
            }
            var handed = line.Values.Where(v => v.Handed).Select(v => v.Text).ToList();
            var read = line.Values.Where(v => !v.Handed).Select(v => v.Text).ToList();
            string values = (handed.Count == 0 ? "" : $" It uses {Listed(handed)} as {(handed.Count == 1 ? "it is" : "they are")} at this line.")
                + (read.Count == 0 ? "" : $" {Listed(read)} {(read.Count == 1 ? "is" : "are")} read from the object when it runs.");
            // ...and the methods the simulation's code subscribed are its own calls (Identity.Events)
            string once = $"`{shown}` runs on each machine when the simulation passes this line{RaisedToo(f, line.Node)}. A wrong prediction isn't undone.";
            // What decides: a line written as one kept true, none of whose fields the simulation writes
            if (line.MayKeep)
                values += $" It isn't kept up to date, because no simulated code writes {Listed(line.Values.Select(v => v.Text).Distinct())}.";
            var literal = LiteralSet(f, line);
            if (literal != null)
                Report(line.Node, "PCS0922", $"Shown once: {once}{values} To follow the fields instead, write {literal}.");
            else if (line.EveryTick)
                Report(line.Node, "PCS0923", $"Shown every tick: `{shown}` runs on each machine every tick for each `{f.Identity.Name}`.{values} To follow fields at no cost, set a Unity member from them alone (`bar.fillAmount = health / (float)maxHealth;`). To show something that happens, put it under an `if`.");
            else
                Report(line.Node, "PCS0920", $"Shown once: {once}{values}");
        }

        // `panel.SetActive(true)` alone under an `if` of the class's fields: the form that follows the fields instead.
        string LiteralSet(Facts f, ShownLine line)
        {
            var m = f.Model;
            if (line.Values.Count > 0)
                return null;
            var set = SetOrRaise(line.Node, m, out bool raise);
            if (set == null || raise)
                return null;
            ExpressionSyntax value = set is InvocationExpressionSyntax call && call.ArgumentList.Arguments.Count > 0 ? call.ArgumentList.Arguments.Last().Expression
                : (line.Node as ExpressionStatementSyntax)?.Expression is AssignmentExpressionSyntax assigned ? assigned.Right : null;
            if (value == null || !m.GetConstantValue(value).HasValue)
                return null;
            SyntaxNode under = line.Node.Parent is BlockSyntax block && block.Statements.Count == 1 ? block.Parent : line.Node.Parent;
            if (!(under is IfStatementSyntax test) || AsksUnity(test.Condition, m))
                return null;
            // The test reads the class's own fields and nothing else of the simulation
            bool fields = false;
            foreach (var id in test.Condition.DescendantNodesAndSelf().OfType<IdentifierNameSyntax>())
            {
                var symbol = m.GetSymbolInfo(id).Symbol;
                if (symbol is ILocalSymbol || symbol is IParameterSymbol || symbol is IMethodSymbol)
                    return null;
                if ((symbol is IFieldSymbol || symbol is IPropertySymbol) && !symbol.IsStatic && IsIdentity(symbol.ContainingType))
                {
                    if (FieldKind(symbol) != "state" || !Filled(symbol is IFieldSymbol field ? field.Type : ((IPropertySymbol)symbol).Type))
                        return null;
                    fields = true;
                }
            }
            if (!fields)
                return null;
            string condition = test.Condition.ToString();
            string written = value.ToString();
            if (m.GetConstantValue(value).Value is bool flag && test.Else == null)
            {
                string follows = flag ? condition : "!(" + condition + ")";
                string form = set is InvocationExpressionSyntax made
                    ? made.Expression + "(" + string.Join(", ", made.ArgumentList.Arguments.Take(made.ArgumentList.Arguments.Count - 1).Select(a => a.ToString()).Concat(new[] { follows })) + ");"
                    : set + " = " + follows + ";";
                return $"`{form}` with no `if`";
            }
            return $"a set from the class's fields with no `if`, using `{condition}` to work out the value in place of `{written}`";
        }

        // ---- The parts: each class's lines in the order they are written, their names and the events' ----

        string shownAssembly;

        string ShownAssembly()
        {
            if (shownAssembly != null)
                return shownAssembly;
            var name = new StringBuilder();
            foreach (char c in compilation.AssemblyName ?? "Game")
                name.Append(c < 128 && (char.IsLetterOrDigit(c) || c == '_') ? c : '_');
            return shownAssembly = name.Length == 0 ? "Game" : name.ToString();
        }

        void Parts()
        {
            var ids = new HashSet<int>();
            // (The [ViewCall]s' plays, whose numbers are their declarations' own and taken first: Identity.ViewCall)
            var called = CalledRuns(ids);
            var runs = facts.Values.SelectMany(f => f.Runs).Concat(called).OrderBy(r => r.Syntax.SyntaxTree.FilePath, StringComparer.Ordinal).ThenBy(r => r.Lines[0].Node.SpanStart).ToList();
            var same = new Dictionary<string, int>(StringComparer.Ordinal);
            foreach (var run in runs)
            {
                if (!shownOf.TryGetValue(run.Class, out var part))
                {
                    shownOf[run.Class] = part = new ShownPart { Class = run.Class, Godot = IsGodotHost };
                    shownParts.Add(part);
                }
                if (run.Called != null)
                {
                    // A static one is a case of the class's own `Purr__Called`; an object's is played as a View's is
                    var list = run.Method.IsStatic ? part.Called : part.Once;
                    run.Name = (run.Method.IsStatic ? "Purr__CallLine" : "Purr__Once") + list.Count.ToString(CultureInfo.InvariantCulture);
                    list.Add(run);
                    run.Event = CalledEvent(run.Called);
                    continue;
                }
                foreach (var line in run.Lines.Where(l => l.Kept))
                {
                    line.Name = "Purr__Kept" + part.Kept.Count.ToString(CultureInfo.InvariantCulture);
                    part.Kept.Add(line);
                    foreach (var value in line.Values)
                    {
                        var watched = part.Watched.FirstOrDefault(w => Same(w.Field, value.Field));
                        if (watched == null)
                            part.Watched.Add(watched = new ShownValue { Key = value.Key, Text = value.Field.Name, Type = value.Type, Field = value.Field });
                        value.Name = "Purr__kept_" + value.Field.Name;
                    }
                }
                if (run.Once.Count == 0)
                    continue;
                run.Name = "Purr__Once" + part.Once.Count.ToString(CultureInfo.InvariantCulture);
                part.Once.Add(run);
                // (`View(verified: true, ...)`'s is heard once the server confirmed the tick: the runner tells it by its name)
                run.Event = (run.Verified ? "PurrShownVerified_" : "PurrShown_") + ShownAssembly() + string.Concat(run.Handed.Select(v => "_" + v.Purr.Replace('.', '_')));
                // The line's number is what it says: the class, the method, the statements and what they are handed.
                // A game built from other scripts than the assembly Unity loaded names a line this one hasn't, or
                // the very same line
                var said = new StringBuilder(MetadataName(run.Class)).Append('\n').Append(run.Method.Name).Append('\n');
                foreach (var line in run.Once)
                {
                    foreach (var token in line.Node.DescendantTokens())
                        said.Append(token.Text).Append(' ');
                    said.Append('\n');
                }
                foreach (var value in run.Handed)
                    said.Append(value.Purr).Append(' ').Append(value.Text).Append('\n');
                string key = said.ToString();
                same[key] = same.TryGetValue(key, out int before) ? before + 1 : 0;
                said.Append(same[key].ToString(CultureInfo.InvariantCulture));
                uint hash = 2166136261;
                foreach (char c in said.ToString())
                {
                    hash = (hash ^ (byte)c) * 16777619;
                    hash = (hash ^ (byte)(c >> 8)) * 16777619;
                }
                int id = (int)(hash & 0x7FFFFFFF);
                while (id == 0 || !ids.Add(id))
                    id = id == int.MaxValue ? 1 : id + 1;
                run.Id = id;
            }
        }

        // A class under one whose part runs lines too: an object of it is asked for the lines of both, and each
        // interface is the object's last class's alone (an explicit implementation hides the ones above it), so what
        // its own part hasn't it hands up. The class above is this compilation's, or another assembly's with its part
        // compiled in (`Purr__Play`, `Purr__Show`, `Purr__Quiet`)
        void PartsAbove()
        {
            foreach (var part in shownParts)
                for (var above = part.Class.BaseType; above != null; above = above.BaseType)
                {
                    shownOf.TryGetValue(above.OriginalDefinition, out var over);
                    part.OnceAbove |= over != null ? over.Once.Count > 0 : above.GetMembers("Purr__Play").Length > 0;
                    part.KeptAbove |= over != null ? over.Kept.Count > 0 : above.GetMembers("Purr__Show").Length > 0;
                    part.QuietAbove |= over != null ? over.Quiet.Count > 0 : above.GetMembers("Purr__Quiet").Length > 0;
                }
        }

        // ---- The simulation's half ----

        // A shown statement where the code is written: the send of its run's made event at the run's first line
        // shown once, and nothing for every other (a line kept true lowers to nothing). False for the simulation's own.
        bool ShownStatement(SyntaxNode s, int depth)
        {
            if (code == null || code.Out.Count == 0 || !code.Out.TryGetValue(s, out var line))
                return false;
            var send = ShownSend(line);
            if (send != null)
                Line(depth, send);
            RaiseStatement(s, depth); // A raise of an event the simulation's code subscribes to is its call too (Identity.Events)
            if (!line.Refused)
                Because(line.Run != null && line.Run.Once.Count > 0 && line.Run.Once[0] != line ? "it's shown with the line before it"
                    : line.Run == null || line.Run.Event == null ? "it's kept shown as the match has it" : "it's shown", true);
            return true;
        }

        bool IsShown(SyntaxNode s) => code != null && code.Out.Count > 0 && code.Out.ContainsKey(s);

        string ShownSend(ShownLine line)
        {
            var run = line.Run;
            if (line.Refused || run == null || run.Once.Count == 0 || run.Once[0] != line || run.Event == null)
                return null;
            var fields = new List<string> { "self = " + code.Own, "line = " + run.Id.ToString(CultureInfo.InvariantCulture) };
            // [Shown]: under rollback it is the same event by its entity, its line and its order among the tick's sends
            // of them, so a value it is handed can be corrected without the line being shown again (purrc,
            // check_shown_attribute)
            var declared = new StringBuilder("[Shown]\nevent ").Append(run.Event).Append("\n{\n    Entity self;\n    int line;\n");
            for (int i = 0; i < run.Handed.Count; i++)
            {
                var value = run.Handed[i];
                if (value.Type is INamedTypeSymbol named && named.TypeKind == TypeKind.Enum)
                    Reach(named);
                fields.Add("a" + i.ToString(CultureInfo.InvariantCulture) + " = " + Expression(value.At[0]));
                declared.Append("    ").Append(value.Purr).Append(" a").Append(i.ToString(CultureInfo.InvariantCulture)).Append(";\n");
            }
            helpers["event " + run.Event] = declared.Append("}\n").ToString();
            return "Send(" + run.Event + " { " + string.Join(", ", fields) + " });";
        }

        // ---- What Unity's side is told ----

        // A class's shown lines for `<assembly>.identities.json`: each run shown once with its event, its number and
        // what it carries, and each line kept true with the fields it follows.
        string ShownRecord(INamedTypeSymbol type, Func<string, string> path, SyntaxTree script)
        {
            if (!shownOf.TryGetValue(type, out var part) || part.Once.Count + part.Kept.Count == 0)
                return null;
            string where(SyntaxNode node) => (node.SyntaxTree == script ? "" : "\"file\": " + Json(path(node.SyntaxTree.FilePath)) + ", ")
                + "\"line\": " + (node.GetLocation().GetLineSpan().StartLinePosition.Line + 1).ToString(CultureInfo.InvariantCulture);
            var entries = new List<string>();
            foreach (var run in part.Once)
            {
                var read = run.Values.Where(v => !v.Handed).Select(v => Json(v.Field.Name)).Distinct().ToList();
                // (A View's is played the way a line shown once is; `view` says it was written so: Identity.View)
                entries.Add("{ \"timing\": \"once\"" + (run.Explicit ? ", \"view\": " + (run.Verified ? "\"verified\"" : "\"predicted\"") : "") + ", \"method\": " + Json(run.Method.Name) + ", " + where(run.Once[0].Node)
                    + ", \"lines\": " + run.Once.Count.ToString(CultureInfo.InvariantCulture) + ", \"event\": " + Json(run.Event) + ", \"id\": " + run.Id.ToString(CultureInfo.InvariantCulture)
                    + ", \"plays\": " + Json(run.Name) + ", \"values\": [" + string.Join(", ", run.Handed.Select(v => "{ \"name\": " + Json(v.Text) + ", \"type\": " + Json(v.Purr) + " }"))
                    + "], \"reads\": [" + string.Join(", ", read) + "] }");
            }
            foreach (var line in part.Kept)
                entries.Add("{ \"timing\": \"kept\", \"method\": " + Json(line.Run.Method.Name) + ", " + where(line.Node) + ", \"lines\": 1, \"plays\": " + Json(line.Name)
                    + ", \"follows\": [" + string.Join(", ", line.Values.Select(v => Json(v.Field.Name))) + "] }");
            return "[\n        " + string.Join(",\n        ", entries) + "\n      ]";
        }
    }

    internal static class ShownValues
    {
        public static ShownValue With(this ShownValue value, IEnumerable<ExpressionSyntax> at)
        {
            value.At.AddRange(at);
            return value;
        }
    }
}
