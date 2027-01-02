// A simulated identity: a class that derives from Purr's SimulatedIdentity is a component (its fields) and the code
// that runs for the entities that have it (its methods), written as a Unity developer writes a MonoBehaviour. It is
// only a spelling: each [Simulate], [On<T>], [View] and [Command] method lowers to the system, handler, view or command a
// static method would have been, handed what its code uses of its entity (Identity.Facts), and a method that is none
// of those is a function, lowered when lowered code reaches it. Unity's own messages (Update, OnMouseDown) are never
// lowered: they are plain C#, which may read the simulation's fields and not write them. Beside the Purr, what Unity's
// side needs of each identity is written as `<assembly>.identities.json`.

using System;
using System.Collections.Generic;
using System.Globalization;
using System.Linq;
using System.Text;
using Microsoft.CodeAnalysis;
using Microsoft.CodeAnalysis.CSharp;
using Microsoft.CodeAnalysis.CSharp.Syntax;

namespace PurrNet.Cheetah.CSharp
{
    public sealed partial class Lowerer
    {
        // The Purr names of identities' methods, which a static twin has under names of its own
        readonly HashSet<string> identityNames = new HashSet<string>(StringComparer.Ordinal);
        readonly HashSet<ISymbol> identitiesSeen = new HashSet<ISymbol>(SymbolEqualityComparer.Default);
        readonly HashSet<ISymbol> identitiesRefused = new HashSet<ISymbol>(SymbolEqualityComparer.Default);

        // The methods written as Purr: every other body is plain C#
        readonly HashSet<ISymbol> lowered = new HashSet<ISymbol>(SymbolEqualityComparer.Default);

        sealed class FieldRecord
        {
            public ISymbol Member;
            public ITypeSymbol Type;
            public string Kind;         // "state", "local" (this machine's: [Local]) or "unity" (a Unity object: no part of the component)
            public string Default;      // As the Purr has it
            public bool Prefab;         // An identity-typed field that is passed to Instantiate or Spawn: a prefab ("unity", with its shape)
        }

        sealed class IdentityRecord
        {
            public INamedTypeSymbol Type;
            public ClassDeclarationSyntax Syntax;
            public readonly List<FieldRecord> Fields = new List<FieldRecord>();
        }

        readonly List<IdentityRecord> identityRecords = new List<IdentityRecord>();

        // What a class or a struct declares and Purr declares beside it, in their namespace, has its class in its name
        // there, `Class_Member`, as a C# class is no container in Purr: two classes each have a `Move`, a `static float
        // Step(float x)`, a static [Simulate] `Tick`, a `const Speed`. Always, and not only where two names meet, so a
        // name doesn't move when a class is added. What Purr declares inside its type
        // keeps its name (a struct's instance method), and so does what was written in Purr itself.
        internal static string PurrName(ISymbol symbol)
        {
            // A property's `get` that is a function has the property's name, as a method would
            var named = symbol is IMethodSymbol get && get.MethodKind == MethodKind.PropertyGet && get.AssociatedSymbol != null && BesideItsClass(symbol) ? get.AssociatedSymbol : symbol;
            // ...and one that takes what another of its name does there has its parameters' types in its name too (Lowerer.Overloads.cs)
            string mark = symbol is IMethodSymbol method ? OverloadMark(method) : "";
            return (BesideItsClass(symbol) ? ClassInNames(symbol.ContainingType) + "_" + named.Name : symbol.Name) + mark;
        }

        static bool BesideItsClass(ISymbol symbol)
        {
            var of = symbol.ContainingType;
            if (of == null || of.TypeKind == TypeKind.Enum || IsPurrApi(symbol) || IsGenerated(symbol))
                return false;
            switch (symbol)
            {
                case IMethodSymbol { MethodKind: MethodKind.Ordinary } method:
                    return method.IsStatic || IsIdentity(of) || IsAssetClass(of);
                case IMethodSymbol { MethodKind: MethodKind.PropertyGet, IsStatic: false }:
                    return IsIdentity(of) || IsAssetClass(of);
                case IFieldSymbol field:
                    return field.IsConst || field.IsStatic && field.IsReadOnly;
                case IPropertySymbol property: // A ScriptableObject's, a function of its row (ScriptableObjects)
                    return !property.IsStatic && IsAssetClass(of);
                default:
                    return false;
            }
        }

        // A type as its members' names have it: a simulated class's and a data type's is the type's name in Purr; any
        // other's has the classes it is written in too (`Rules.Math.Step` is `Rules_Math_Step`), as two classes may each
        // have a static class `Math` in them.
        static string ClassInNames(INamedTypeSymbol type) =>
            type.ContainingType == null || IsIdentity(type) || IsAssetClass(type) ? type.Name : ClassInNames(type.ContainingType) + "_" + type.Name;

        // The messages Unity sends a MonoBehaviour by name: plain C#, never lowered.
        static readonly HashSet<string> UnityMessages = new HashSet<string>(StringComparer.Ordinal)
        {
            "Awake", "Start", "Update", "FixedUpdate", "LateUpdate", "OnEnable", "OnDisable", "OnDestroy", "OnGUI", "Reset", "OnValidate",
            "OnCollisionEnter", "OnCollisionStay", "OnCollisionExit", "OnCollisionEnter2D", "OnCollisionStay2D", "OnCollisionExit2D",
            "OnTriggerEnter", "OnTriggerStay", "OnTriggerExit", "OnTriggerEnter2D", "OnTriggerStay2D", "OnTriggerExit2D",
            "OnMouseDown", "OnMouseUp", "OnMouseUpAsButton", "OnMouseEnter", "OnMouseExit", "OnMouseOver", "OnMouseDrag",
            "OnBecameVisible", "OnBecameInvisible", "OnApplicationQuit", "OnApplicationPause", "OnApplicationFocus",
            "OnDrawGizmos", "OnDrawGizmosSelected", "OnAnimatorMove", "OnAnimatorIK", "OnRenderObject", "OnPreRender", "OnPostRender",
            "OnPreCull", "OnWillRenderObject", "OnRenderImage", "OnParticleCollision", "OnParticleTrigger", "OnTransformChildrenChanged",
            "OnTransformParentChanged", "OnControllerColliderHit", "OnJointBreak", "OnJointBreak2D", "OnBeforeTransformParentChanged",
        };

        // The messages Unity sends while a scene is authored, which set the values an entity starts with. Godot sends none:
        // a `Reset` there is the game's own
        bool IsAuthoringMessage(string name) => !IsGodotHost && (name == "Reset" || name == "OnValidate");

        // Whether a method is one of those, of a simulated class. So is what it calls of the class's own: it may change the
        // match's fields too, as there is no match yet
        bool IsAuthoring(IMethodSymbol method) => !method.IsStatic && IsAuthoringMessage(method.Name) && IsIdentity(method.ContainingType);

        // The messages a marked method keeps Unity's name for (Lowerer.Identity.Messages.cs): the mark each goes with.
        static string MessageMark(string name) => name == "Update" || name == "FixedUpdate" || name == "LateUpdate" ? "Simulate" : MessageEvent(name) != null ? "On" : null;

        // ...and the event an [On<T>] one hears, by its name: an entity's life as Unity names an object's.
        static string MessageEvent(string name) => name switch
        {
            "Awake" => "EarlySpawned",
            "OnEnable" => "EarlySpawned",
            "Start" => "Spawned",
            "OnDisable" => "Destroyed",
            "OnDestroy" => "Destroyed",
            _ => TouchEvent(name) ?? JointEvent(name),
        };

        // ...and the event its form is written with (Identity.Forms), a handler of the same moment under a name of its
        // own: the one it hears, but `Enabled` for `OnEnable` and `Disabled` for `OnDisable`, C#'s names for an object or
        // a script turned on and off, which lower as those messages do (Identity.Messages, MessageOf)
        static string FormEvent(string name) => name switch
        {
            "OnEnable" => "Enabled",
            "OnDisable" => "Disabled",
            _ => MessageEvent(name),
        };

        // ...and the other way: the message a handler of an event of the API's stands for, the moment it is: `Awake` for
        // `EarlySpawned`, `OnEnable` for `Enabled`, `Start` for `Spawned`, `OnDisable` for `Disabled`, `OnDestroy` for
        // `Destroyed`; null for another event
        static string LifecycleMessage(string heard) => heard switch
        {
            "EarlySpawned" => "Awake",
            "Enabled" => "OnEnable",
            "Spawned" => "Start",
            "Disabled" => "OnDisable",
            "Destroyed" => "OnDestroy",
            _ => null,
        };

        // A message of Unity's physics: Unity sends it from each machine's own physics, which is not the simulation's
        static bool IsPhysicsMessage(string name) =>
            name.StartsWith("OnCollision", StringComparison.Ordinal) || name.StartsWith("OnTrigger", StringComparison.Ordinal)
            || name == "OnControllerColliderHit" || name == "OnParticleCollision" || name == "OnJointBreak" || name == "OnJointBreak2D";

        // Where what a message of Unity's did to simulation state goes instead, for the messages a [Command] is the
        // wrong answer to; null for the others (a click, a key: what this machine asks for).
        string InsteadOfMessage(string message, string field, IMethodSymbol method)
        {
            if (IsGodotHost)
                return InsteadOfGodotMessage(message);
            // A message the simulation runs under Unity's own name once it is marked (Lowerer.Identity.Messages.cs):
            // the mark is what to do
            switch (MessageMark(message))
            {
                case "Simulate":
                    return MarkOrForm(message, "Simulate", method) + ". For player input, use a [Command]";
                case "On":
                    return MarkOrForm(message, "On", method) + (field == null || MessageEvent(message) is not ("EarlySpawned" or "Spawned") ? "" : $", or give `{field}` its starting value where it's declared");
            }
            if (IsPhysicsMessage(message))
                return "Find the touch in a [Simulate] method instead, for example with `Physics.OverlapSphere`";
            return null;
        }

        // Unity's own object: a class of the scene's that is no identity, nor a ScriptableObject of the game's (the
        // build's data, ScriptableObjects)
        static bool IsUnityObject(ITypeSymbol type)
        {
            if (IsIdentity(type) || IsIdentityBase(type) || IsAssetClass(type))
                return false;
            for (var t = type; t != null; t = t.BaseType)
                if (t.Name == "Object" && NamespaceEquals(t.ContainingNamespace, "UnityEngine")
                    || t.Name == "GodotObject" && NamespaceEquals(t.ContainingNamespace, "Godot"))
                    return true;
            return false;
        }

        // The game's own class that is an object of Unity's (a MonoBehaviour that is no identity), as the type or as
        // what it holds (`List<Spinner>`); null for Unity's own classes and for every other type.
        static INamedTypeSymbol GamesObject(ITypeSymbol type)
        {
            switch (type)
            {
                case IArrayTypeSymbol array:
                    return GamesObject(array.ElementType);
                case INamedTypeSymbol named:
                    if (named.DeclaringSyntaxReferences.Length > 0 && IsUnityObject(named))
                        return named;
                    return named.TypeArguments.Select(GamesObject).FirstOrDefault(found => found != null);
            }
            return null;
        }

        static bool IsScriptable(INamedTypeSymbol type)
        {
            for (var b = type.BaseType; b != null; b = b.BaseType)
                if (b.Name == "ScriptableObject" && IsUnity(b) || b.Name == "Resource" && IsGodot(b))
                    return true;
            return false;
        }

        // What one is, and what to write where the simulation's code would reach it: it is the game's, never
        // "Unity's own". (A ScriptableObject of the game's is none: the simulation reads it, Lowerer.ScriptableObjects.cs.)
        static string GamesObjectAdvice(INamedTypeSymbol type) =>
            PurrComponentName(type) is string component
                ? $"`{type.Name}` is the component `{component}` as Unity's scenes and plain C# have it, so simulated code can't use it. Use the match's own through its object: `public GameObject target;` and `target.GetComponent<PurrNet.Cheetah.Game.{component}>()`."
            : NoNodeOf(type) is string engines
                ? $"`{type.Name}` is {An(engines)}, so simulated code can't use it. Put the values it needs in fields of the node, such as `[Export] public int Damage;`, or use `{type.Name}` from plain C#."
                : $"`{type.Name}` isn't a SimulatedIdentity, so simulated code can't use it. Derive `{type.Name}` from SimulatedIdentity, or use it from plain C#.";

        // Godot's class that a class of the game's extends where that is no node (`Resource`), so it can't be a
        // SimulatedIdentity. Null for a node's class, and in Unity
        static string NoNodeOf(INamedTypeSymbol type)
        {
            INamedTypeSymbol engines = null;
            for (var t = type; t != null; t = t.BaseType)
            {
                if (!IsGodot(t))
                    continue;
                if (t.Name == "Node")
                    return null;
                engines ??= t;
            }
            return engines?.Name;
        }

        // A reference to an entity by one of its identities, or a list of them.
        static bool HoldsIdentity(ITypeSymbol type) => type switch
        {
            IArrayTypeSymbol array => HoldsIdentity(array.ElementType),
            INamedTypeSymbol named => IsIdentity(named) || IsIdentityBase(named) || named.TypeArguments.Any(HoldsIdentity),
            _ => false,
        };

        // A component's name where code names it: an identity's class, or a struct that is one.
        string ComponentName(ITypeSymbol type)
        {
            if (IsRigidbody(type))
                return RigidbodyComponent;
            if (IsRigidbody2D(type))
                return Rigidbody2DComponent;
            if (IsCharacterController(type))
                return ControllerComponent;
            if (IsWheel(type))
                return WheelComponent;
            if (IsCar(type))
                return CarComponent;
            if (IsPurrAnimator(type))
                return AnimatorComponent;
            if (IsAgent(type))
            {
                AsksFor(type);
                return AgentOf(type).Component;
            }
            if (IsPurrMeshCollider(type))
            {
                usesPurrMeshCollider = true;
                return MeshColliderComponent;
            }
            if (IsPurrChunkViewer(type))
            {
                return ChunkViewerComponent;
            }
            if (!IsIdentity(type))
                Reach(type);
            return Reference(type);
        }

        // ---- The class ----

        void Identity(ClassDeclarationSyntax syntax, INamedTypeSymbol symbol)
        {
            if (NodeOf(symbol) != null)
            {
                NodeRecord(syntax, symbol); // One of a .purr file's, which Purr has (Lowerer.Godot.Components.cs)
                return;
            }
            if (identitiesSeen.Add(symbol))
                Component(syntax, symbol);
            if (identitiesRefused.Contains(symbol))
                return;
            Hides(syntax, symbol);
            foreach (var member in syntax.Members)
            {
                switch (member)
                {
                    case FieldDeclarationSyntax field:
                        foreach (var variable in field.Declaration.Variables)
                            if (model.GetDeclaredSymbol(variable) is IFieldSymbol f && Has(f, "Asset"))
                                Reach(f);
                        break;
                    case ConstructorDeclarationSyntax constructor when !constructor.Modifiers.Any(m => m.IsKind(SyntaxKind.StaticKeyword)):
                        Report(constructor.Identifier, "PCS0503", $"`{symbol.Name}` can't have a constructor. Set starting values on the fields, or in `[On<Events.EarlySpawned>] void OnEarlySpawned()`.");
                        break;
                    case MethodDeclarationSyntax method:
                        EntryMethod(method, identity: true);
                        break;
                }
            }
            ActiveCoroutines(symbol); // Stopped as its object is turned off (Identity.Active)
        }

        // Unity saves one script class for a file: the class named after the file, else the first class declared in
        // it. Any other class in the file can't be saved on a prefab or a scene's object (a missing script).
        static ClassDeclarationSyntax ScriptClass(SyntaxTree tree)
        {
            string file = System.IO.Path.GetFileNameWithoutExtension(tree.FilePath);
            ClassDeclarationSyntax first = null;
            foreach (var declared in tree.GetRoot().DescendantNodes(n => n is CompilationUnitSyntax || n is BaseNamespaceDeclarationSyntax).OfType<ClassDeclarationSyntax>())
            {
                if (declared.Identifier.ValueText == file)
                    return declared;
                if (first == null)
                    first = declared;
            }
            return first;
        }

        // An identity is a script Unity saves on objects: it has to be its file's script class (in one of its files,
        // where it is partial).
        void NotItsFilesScript(ClassDeclarationSyntax syntax, INamedTypeSymbol symbol)
        {
            var declarations = symbol.DeclaringSyntaxReferences.Select(r => r.GetSyntax()).OfType<ClassDeclarationSyntax>().Where(d => !IsWrittenTree(d.SyntaxTree)).ToList();
            if (declarations.Count == 0 || declarations.Any(d => string.IsNullOrEmpty(d.SyntaxTree.FilePath) || ScriptClass(d.SyntaxTree) == d))
                return;
            string file = System.IO.Path.GetFileName(syntax.SyntaxTree.FilePath);
            if (symbol.ContainingType != null)
            {
                Report(syntax.Identifier, "PCS0526", $"Move `{symbol.Name}` to its own file, `{symbol.Name}.cs`. " + (IsGodotHost ? "Godot can't attach a class declared inside another to a node." : "Unity can't save a class declared inside another on a prefab or a scene object."));
                return;
            }
            Report(syntax.Identifier, "PCS0526", $"Move `{symbol.Name}` from {file} to its own file, `{symbol.Name}.cs`. " + (IsGodotHost ? "Godot attaches a script to a node by its file, whose class has the file's name." : "Unity saves only one script class per file."));
        }

        // The component an identity is: its fields, whatever their access, but those that are Unity's objects.
        void Component(ClassDeclarationSyntax syntax, INamedTypeSymbol symbol)
        {
            // One under another is a component of its own fields (Identity.Inherit)
            if (!IdentityKept(syntax, symbol))
            {
                identitiesRefused.Add(symbol);
                return;
            }
            if (Has(symbol, "Local"))
                Report(syntax.Identifier, "PCS0037", $"Remove [Local] from `{symbol.Name}`. To make a local one, use `Local.Spawn(new {symbol.Name}())`. To keep one field local, mark that field [Local].");
            NotItsFilesScript(syntax, symbol);

            // A static of the class is no part of the component: plain C# may keep one that changes (a view's
            // cache, a count for the editor), and one that code Purr runs uses is the match's, in a singleton made
            // for the class (Identity.Statics).
            var record = new IdentityRecord { Type = symbol, Syntax = syntax };
            var written = new List<FieldRecord>();
            foreach (var member in MembersInOrder(symbol))
            {
                // What the generated part keeps for the class's shown lines is no field of the game's
                if (InShownPart(member))
                    continue;
                ITypeSymbol type;
                if (member is IFieldSymbol field && !field.IsStatic && !field.IsConst && !field.IsImplicitlyDeclared)
                    type = field.Type;
                else if (member is IPropertySymbol property && IsAutoProperty(property))
                    type = property.Type;
                else
                    continue;
                var kind = FieldKind(member, type, report: true);
                if (kind == null)
                    continue;
                // Code kept in a collection (`List<Action>`): Unity's object's, plain C#'s, and said where the
                // simulation's code uses it (Identity.Events.Code)
                if ((kind == "state" || kind == "local") && CodeInCollection(type))
                {
                    CodeCollectionField(member, type);
                    kind = "unity";
                }
                // Code (an Action, a Func): Unity's object keeps plain C#'s delegate, and the component the match's, a
                // value or a list of which methods (Identity.Events.Code, `CodeFields`; Identity.Events, `HeardFields`)
                if (kind == "state" && KeptAsCode(type))
                    kind = "unity";
                // A field of the game's own ScriptableObjects (`List<CardData> drawPile`) looks like the game's state
                // and is none of the simulation's: said where it is declared, as a hint (it may be meant: what
                // only this machine shows). [Local] says it is known.
                if (kind == "unity" && !IsLocalMember(member) && !shownThrough.Contains(member) && GamesObject(type) is INamedTypeSymbol games && !ViewCallReaches(member))
                    Report(member.Locations[0], "PCS0910", $"`{member.Name}` is of type `{Describe(type)}`, so it isn't simulated. " + GamesObjectAdvice(games) + " If that's intended, mark the field [Local].");
                // A prefab's field is the component's, of its own kind: its shape says what it is (`form: "prefab"`)
                var entry = new FieldRecord { Member = member, Type = type, Kind = kind, Prefab = kind == "prefab" };
                record.Fields.Add(entry);
                if (entry.Kind != "unity")
                    written.Add(entry);
            }

            Declare(symbol, syntax, syntax.Identifier);
            // What code tells the addon's PurrCar counts in that tick, as what it tells the car itself does
            string header = (IsPurrCar(symbol) ? "[Before(Box3D.PhysicsStages.Step)]\n" : "") + PassedAttributes(symbol) + "component " + symbol.Name;
            // The properties with code that are the component's own (Identity.Properties)
            var computed = OwnProperties(symbol);
            // ...and the counts a class that cancels or stops by a name keeps (Identity.Stops)
            var counts = StoppingFields(symbol);
            counts.AddRange(HeardFields(symbol)); // ...and the lists of the methods subscribed to its events (Identity.Events)
            counts.AddRange(WaitingFields(symbol)); // ...and whether each of its native views that wait is waiting (Identity.Workers)
            counts.AddRange(GodotShapeFields(symbol)); // ...and the collision shapes it finds by their paths (Godot.Shapes)
            var places = BehaviorTreeFields(symbol); // ...and where it is in each of its behavior trees (BehaviorTrees)
            if (written.Count == 0 && computed.Count == 0 && counts.Count == 0 && places.Count == 0)
            {
                Line(0, header + " { }");
            }
            else
            {
                Line(0, header);
                Line(0, "{");
                var saved = model;
                var savedCode = code;
                code = null;
                foreach (var entry in written)
                {
                    // A partial class's fields are in the file each is written in
                    model = ModelOf(entry.Member.DeclaringSyntaxReferences[0].SyntaxTree);
                    entry.Default = Field(entry.Member, "component", anyAccess: true);
                }
                foreach (var line in counts)
                    Line(1, line);
                foreach (var place in places)
                {
                    From(place.At); // What purrc says of one no code runs is said where it is declared
                    Line(1, place.Text);
                }
                for (int i = 0; i < computed.Count; i++)
                {
                    var declared = (PropertyDeclarationSyntax)computed[i].DeclaringSyntaxReferences[0].GetSyntax();
                    model = ModelOf(declared.SyntaxTree);
                    if (written.Count > 0 || counts.Count > 0 || places.Count > 0 || i > 0)
                        output.Append('\n');
                    Property(declared);
                    // Its accessors are the simulation's code, as a method it runs is
                    if (computed[i].GetMethod != null)
                        lowered.Add(computed[i].GetMethod);
                    if (computed[i].SetMethod != null)
                        lowered.Add(computed[i].SetMethod);
                }
                model = saved;
                code = savedCode;
                From(syntax);
                Line(0, "}");
            }
            identityRecords.Add(record);
            ScriptDeclarations(symbol); // ...and what says its script is off (Identity.Enabled)
        }

        // What a field of an identity is: the simulation's state, this machine's ([Local]), or Unity's own (an object
        // of the scene: no part of the component). Null where it is refused, said once where it's declared.
        string FieldKind(ISymbol member, ITypeSymbol type, bool report)
        {
            // A field handed to Instantiate or Spawn holds a prefab (Identity.Prefabs): a field of the component, a
            // `Prefab<Enemy>` or a `Prefab`, which the bake writes the Inspector's prefab into. Plain C# goes on
            // reading Unity's own object in it, so Unity's side is told to leave it as it is
            if (prefabs.Contains(member))
            {
                if (report && IsLocalMember(member))
                    Report(member.Locations[0], "PCS0529", IsGodotHost ? $"Simulated code instantiates `{member.Name}`{SpawnedAt(member)}, so it can't be [Local]. Remove [Local]."
                        : $"`{member.Name}` holds a prefab used by the simulation. Remove [Local]. To make a local object from it, use `Local.Spawn({member.Name})`.");
                return "prefab";
            }
            // A GameObject or a Transform the simulation's code names is the entity it is of (Identity.Objects)
            if (objectFields.Contains(member))
                return IsLocalMember(member) ? "local" : "state";
            // ...and so is another entity's Rigidbody, a reference to the entity that has the body (Unity.Physics.Kept)
            if (bodyFields.Contains(member))
                return IsLocalMember(member) ? "local" : "state";
            // The array a NonAlloc query fills is no field of the component: each method that calls the query has its
            // own list for it (Unity.Physics.Buffers). One that can't be is refused where the query is called
            if (BufferOf(member) != null)
                return null;
            // A joint the code keeps, its entity (Unity.Physics.Joints.Code)
            if (JointFieldKind(member, type, report) is string joint)
                return joint;
            if (Joint2DFieldKind(member, type, report) is string joint2D)
                return joint2D;
            // (...a SimulatedIdentity only plain C# names is Unity's object, as a GameObject is)
            if (HoldsBase(type))
                return "unity";
            if (IsUnityOwn(type))
                return IsLocalMember(member) && type is INamedTypeSymbol unity && IsUnity(unity) && UnityTypes.ContainsKey(unity.Name) ? "local" : "unity";
            // A plain object of the game's (an instance of a class that is no part of the simulation) is plain C#'s
            // own as a Unity object is Unity's: a line that reaches it is a shown line (Identity.Shown)
            if (IsPlainOwn(type) || (IsLocalList(member, type) && !dataFields.Contains(member)) || IsLocalNumber(member, type))
                return "unity";
            // The game's own data is the simulation's where a line of the simulation's names the field, and plain
            // C#'s own where only plain C# does (Lowerer.Data.cs)
            if (HoldsData(type) && !dataFields.Contains(member) && !IsLocalMember(member))
                return "unity";
            // A Resource only this machine's code reads may be of any class, saved or not (ScriptableObjects)
            if (HoldsGodotAsset(type) && !dataFields.Contains(member))
                return "unity";
            if (HoldsTiles(type) && !tileFields.Contains(member.OriginalDefinition) && !IsLocalMember(member)) // (...and so a tile, Unity's own object: Unity.Tilemaps)
                return "unity";
            return IsLocalMember(member) ? "local" : "state";
        }

        static string Describe(ITypeSymbol type) => type.ToDisplayString(SymbolDisplayFormat.MinimallyQualifiedFormat);

        static bool HoldsBase(ITypeSymbol type) => type switch
        {
            IArrayTypeSymbol array => HoldsBase(array.ElementType),
            INamedTypeSymbol named => IsIdentityBase(named) || named.TypeArguments.Any(HoldsBase),
            _ => false,
        };

        // Unity's Instantiate, and Spawn (the simulation's own).
        static bool IsMaking(IMethodSymbol method)
        {
            method = (method.ReducedFrom ?? method).OriginalDefinition;
            return method.Name == "Instantiate" && IsUnity(method.ContainingType) && method.ContainingType.Name == "Object"
                || method.Name == "Spawn" && (IsPurrApi(method) || IsIdentityBase(method.ContainingType));
        }

        string FieldKind(ISymbol member) =>
            FieldKind(member, member is IFieldSymbol f ? f.Type : ((IPropertySymbol)member).Type, report: false);

        // ---- Methods Purr runs ----

        // A marked method of a struct, a record or an interface: the simulation runs a class's methods, and this one
        // would never run, with nothing to say so.
        void MarkedOutsideClass(MethodDeclarationSyntax method)
        {
            if (method.AttributeLists.Count == 0 || method.Parent is ClassDeclarationSyntax || !(model.GetDeclaredSymbol(method) is IMethodSymbol m))
                return;
            if (!(MethodMarks.FirstOrDefault(k => Has(m, k)) is string mark))
                return;
            string kind = method.Parent is InterfaceDeclarationSyntax ? "an interface" : method.Parent is StructDeclarationSyntax ? "a struct" : "a record";
            Report(method.Identifier, "PCS0039", $"`{m.Name}` is marked [{mark}], but `{m.ContainingType.Name}` is {kind}, and only a class's methods run. Move it into a static class, or into a class that derives from SimulatedIdentity.");
        }

        // A [Simulate], [On<T>], [View] or [Command] method: static, or an identity's own.
        static bool LocalArgument(ITypeSymbol t)
        {
            switch (t.SpecialType)
            {
                case SpecialType.System_Boolean: case SpecialType.System_String: case SpecialType.System_Byte:
                case SpecialType.System_Int32: case SpecialType.System_Int64: case SpecialType.System_Single:
                case SpecialType.System_Double: return true;
            }
            if (t.TypeKind == TypeKind.Enum) return true;
            string name = t.ToDisplayString();
            return name == "UnityEngine.Vector2" || name == "UnityEngine.Vector3" || name == "UnityEngine.Vector4" ||
                   name == "UnityEngine.Vector2Int" || name == "UnityEngine.Vector3Int" || name == "Godot.Vector2" ||
                   name == "Godot.Vector3" || name == "Godot.Vector4" || name == "Godot.Vector2I" ||
                   name == "Godot.Vector3I" || name == "Godot.Vector4I";
        }

        // The attribute that says how a method is sent, which only a [Command] is
        static string Sent(IMethodSymbol m) => new[] { "Secret", "Channel", "Unordered" }.FirstOrDefault(word => Has(m, word));

        void EntryMethod(MethodDeclarationSyntax method, bool identity)
        {
            var m = model.GetDeclaredSymbol(method);
            if (IsHalf(m)) // (the one with the body has its attributes too)
                return;
            var kinds = MethodMarks.Where(k => Has(m, k)).ToList();
            if (kinds.Contains("Command") && Has(m, "Local"))
            {
                // A console entry stays an ordinary host method, including on an identity.
                bool receiver = m.IsStatic || identity;
                for (var t = m.ContainingType; !receiver && t != null; t = t.BaseType)
                    receiver = t.Name == (IsGodotHost ? "Node" : "MonoBehaviour") && NamespaceEquals(t.ContainingNamespace, IsGodotHost ? "Godot" : "UnityEngine");
                if (!IsDev(m) || kinds.Count != 1 || Has(m, "Native") || Has(m, "WithOwnership") || Has(m, "WithoutOwnership") ||
                    Has(m, "With") || Has(m, "Without") || Sent(m) != null || m.Parameters.Any(p => Has(p, "Sender")))
                    Report(method.Identifier, "PCS0009", "Use [Dev, Command, Local] alone. Local commands aren't sent, and have no sender, ownership or match filters.");
                else if (!receiver || m.IsGenericMethod || m.ContainingType.IsGenericType || m.IsAbstract || m.IsAsync ||
                         !m.ReturnsVoid && m.ReturnType.SpecialType != SpecialType.System_String || m.Parameters.Length > 64 ||
                         m.Parameters.Any(p => p.RefKind != RefKind.None || !LocalArgument(p.Type)))
                    Report(method.Identifier, "PCS0009", "Use a synchronous static method or an instance method on a game object, returning void or string. Pass numbers, bool, string, vectors or enums by value.");
                return;
            }
            if (Sent(m) is string word && !kinds.Contains("Command"))
                Report(method.Identifier, "PCS0009", $"[{word}] only works on [Command] methods. Mark `{m.Name}` as one, or remove [{word}].");
            if (IsNativeEntry(m))
            {
                NativeEntry(method, m);
                return;
            }
            // [Native] on a view compiles it with the simulation
            if (Has(m, "Native") && !(kinds.Count == 1 && kinds[0] == "View"))
            {
                Report(method.Identifier, "PCS0009", kinds.Count == 1 && kinds[0] != "View"
                    ? $"[Native] works on a standalone static method or [View]. Remove it from `{m.Name}`, which is [{kinds[0]}]."
                    : $"[Native] needs a standalone static method or a [View]. Write `[View, Native] void {m.Name}()`, or remove [Native].");
                return;
            }
            if (kinds.Count == 0)
            {
                if (Has(m, "With") || Has(m, "Without"))
                    Report(method.Identifier, "PCS0009", $"[With] and [Without] only work on [Simulate], [On<T>] and [View] methods. Mark `{m.Name}` as one, or remove them.");
                return;
            }
            if (kinds.Count > 1)
            {
                Report(method.Identifier, "PCS0010", $"`{m.Name}` can't be all of [{string.Join("], [", kinds)}]. Split it into one method for each.");
                return;
            }
            if (!m.IsStatic)
            {
                if (!identity)
                {
                    Report(method.Identifier, "PCS0011", $"`{m.Name}` must be static here. Make it `static`, or move it into a class that derives from SimulatedIdentity.");
                    return;
                }
                if (kinds[0] == PredictMark && !OverrideKept(method, m, PredictMark))
                    return;
                if (kinds[0] == PredictMark) // (Identity.ShouldPredict)
                {
                    ShouldPredict(method, m);
                    return;
                }
                if (GodotLifecycleMarked(method, m, kinds[0]))
                    return;
                if (!IsGodotHost && UnityMessages.Contains(m.Name) && !MessageKept(method, m, kinds[0]))
                    return;
                // ...and one whose own form runs as it does is written in it (Identity.Forms)
                if (!IsGodotHost && UnityMessages.Contains(m.Name))
                    MessageForm(method, m, kinds[0]);
                // An override runs where the method it replaces runs (Identity.Inherit)
                if (!OverrideKept(method, m, kinds[0]))
                    return;
                if (m.IsGenericMethod)
                {
                    Report(method.Identifier, "PCS0519", $"`{m.Name}` can't have type parameters, as the simulation calls it. Write it with specific types.");
                    return;
                }
                // An event of the match's own (a player joining) is sent to no entity: every entity that has the
                // class hears it (Identity.Heard), but for what is refused
                if (HeardEvent(m) is INamedTypeSymbol sent && NotHeard(m, sent) is string why)
                {
                    Report(method.Identifier, "PCS0531", why);
                    return;
                }
            }
            if (kinds[0] == PredictMark)
            {
                ShouldPredict(method, m);
                return;
            }
            // Only a handler waits: a system and a view run to their end each tick or frame, and a command in the
            // tick it arrives in
            bool velocity = HearsVelocity(m); // (a tick of its own: Unity.Agents)
            if ((kinds[0] != "On" && kinds[0] != "OnChanged" || velocity) && IsEnumerator(m.ReturnType))
            {
                Report(method.ReturnType, "PCS0508", $"`{m.Name}` is a coroutine, and {(velocity ? "an [On<Events.VelocityComputed>]" : $"a [{kinds[0]}]")} method can't wait. " + (kinds[0] == "View"
                    ? "Remove [View] and start it from plain C#."
                    : "Make it `void` and start a coroutine in it: `StartCoroutine(M());`."));
                return;
            }
            // (A [View] that waits isn't run again until it is done: Identity.Views, native-views.md)
            bool mayWait = kinds[0] == "On" && !velocity || kinds[0] == "OnChanged" || kinds[0] == "View";
            if (!m.ReturnsVoid && !(mayWait && IsTask(m.ReturnType, out var value) && value == null))
            {
                Report(method.ReturnType, "PCS0012", mayWait
                    ? $"`{m.Name}` can't return a value. Make it `void`, or `async PurrTask` to wait inside it."
                    : $"`{m.Name}` can't return a value. Make it `void`.");
                return;
            }
            // A class's [View], [On<T>, Local] and [OnChanged(...), Local] are this machine's plain C# (Identity.Views)
            if (MovedToPlain(m))
            {
                PlainEntry(method, m);
                return;
            }
            switch (kinds[0])
            {
                case "Command":
                    Command(method, m);
                    break;
                default:
                    Entry(method, m, kinds[0] == "Simulate" || velocity ? "system" : (kinds[0] == "On" || kinds[0] == "OnChanged") ? "event" : "view");
                    break;
            }
        }

        // Purr's events that are sent to the match and no entity (`builtin_event(..., true)` in compiler/src/check.c).
        static readonly HashSet<string> MatchEvents = new HashSet<string> { "PlayerJoined", "PlayerLeft", "Connected", "Disconnected" };

        // `[Verified] Walker sure` beside `Walker now`: a simulated class as a parameter is the object itself, as it is
        // now, so the mark would be lost and `sure` read what `now` does. A row holds both.
        bool ConfirmedRefused(IParameterSymbol p, string kind)
        {
            if (!Has(p, "Verified"))
                return false;
            string type = p.Type.Name, row = type + "Row", hint = kind == "view"
                ? $"Read it from a row: `struct {row} : IRow {{ public Entity entity; [Verified] public {type} {p.Name}; }}`, with `Query<{row}> rows` as the parameter."
                : kind == "event" ? "Put [Verified] on the [On<T>, Local] method, and all it reads is what the server confirmed." : "Remove [Verified].";
            Report(p.DeclaringSyntaxReferences[0].GetSyntax(), "PCS0553", $"[Verified] doesn't work on the parameter `{type} {p.Name}`, which is the object as it is now. {hint}");
            return true;
        }

        // What Purr hands a method it runs, in the order written: the entity's Transform, the identity's own component,
        // the parameters as declared, the components its code reaches (GetComponent<T>()), the tick's clock and the
        // World, each `mut` where the code writes it; then the filters, a component nothing reads of being one.
        List<string> Bindings(IMethodSymbol method, IEnumerable<IParameterSymbol> parameters, string kind)
        {
            var f = code;
            var list = new List<string>();
            var filters = new List<string>();
            var bound = new HashSet<string>(StringComparer.Ordinal);
            var body = method.DeclaringSyntaxReferences.Length > 0 ? method.DeclaringSyntaxReferences[0].GetSyntax() : null;
            var handed = new HashSet<Bound>();

            void add(Bound component)
            {
                string name = ComponentName(component.Type);
                if (component.Use == Access.None)
                {
                    filters.Add("with " + name);
                    return;
                }
                list.Add((component.Use == Access.Write ? "mut " : "") + name + " " + component.Name);
                bound.Add(name);
            }

            if (f != null && f.Transform != Access.None)
                list.Add((f.Transform == Access.Write ? "mut " : "") + "Transform " + f.TransformName);
            GodotAddBindings(f, list, entry: true);
            PackageAddBindings(f, list, entry: true);
            if (f?.Self != null)
                add(f.Self);
            foreach (var p in parameters)
            {
                if (f != null && (IsIdentity(p.Type) || IsOwnParameter(p)) && f.Aliases.TryGetValue(p, out var component))
                {
                    if (p.RefKind == RefKind.Out)
                    {
                        Report(p.DeclaringSyntaxReferences[0].GetSyntax(), "PCS0028", $"`{p.Name}` can't be `out` here. Write `{p.Type.Name} {p.Name}`.");
                        return null;
                    }
                    if (ConfirmedRefused(p, kind))
                        return null;
                    // The identity's own class as a parameter is the component it has already, and so is one named twice
                    if (component != f.Self && handed.Add(component))
                        add(component);
                    continue;
                }
                if (IsGodotHost && IsGodotNodeBase(p.Type))
                {
                    Report(p.DeclaringSyntaxReferences[0].GetSyntax(), "PCS0017", ParameterError(p, kind));
                    return null;
                }
                if (IsSenderObject(p)) // Who sent the command, whose object its body starts with (Identity.Players)
                {
                    if (kind != "command")
                        SenderMisplaced(p, kind);
                    else if (SenderBinding(p) is string sent)
                        list.Add(sent);
                    continue;
                }
                if (FilterFor(body, p) is string unread)
                {
                    filters.Add(unread);
                    continue;
                }
                if (Unasked(body, p))
                    continue;
                var binding = BindingParameter(p, kind);
                if (binding == null)
                    return null;
                list.Add(binding);
            }
            if (f != null)
            {
                foreach (var component in f.Components.Where(b => b.Parameter == null))
                    add(component);
                // A loop over FindAll<Enemy>() goes through a query of the method's: the rows' own component where
                // the loop reads its fields, a filter where it reaches them only through the World
                foreach (var query in f.Queries)
                    list.Add(QueryParameter(query));
                if (f.Time && f.TimeParameter == null)
                    list.Add("Time " + f.TimeName);
                if (PhysicsParameter(f) is string physics)
                    list.Add(physics);
                if (Physics2DParameter(f) is string physics2D)
                    list.Add(physics2D);
                if (f.ViewTime && f.ViewTimeParameter == null)
                    list.Add("ViewTime " + f.ViewTimeName);
                // The pairs a Stay's are kept in (Unity.Physics.Stays)
                if (StaysParameter(f) is string stays)
                    list.Add(stays);
                // The devices of the player who owns the entity, where its code reads `Input` (Identity.Input)
                if (f.Devices && f.DevicesParameter == null)
                    list.Add("Devices " + f.DevicesName);
                // ...and the player's input, where it asks the player's camera and screen (Identity.Screen)
                if (ScreenParameter(f) is string screen)
                    list.Add(screen);
                if (f.World != Access.None && f.WorldParameter == null)
                    list.Add((f.World == Access.Write ? "mut " : "") + "World " + f.WorldName);
                // The statics its code uses: each class's singleton (Identity.Statics)
                list.AddRange(StaticsParameters(f));
                foreach (var filter in f.Filters)
                    filters.Add((filter.With ? "with " : "without ") + ComponentName(filter.Type));
                filters.AddRange(f.BodyFilters);
            }
            filters.AddRange(Filters(method));
            filters.AddRange(RegionFilters()); // The region it is lowered for (Identity.Inherit)
            filters.AddRange(ActiveFilters(kind)); // Not for an object that is off (Identity.Active)
            var said = new HashSet<string>(StringComparer.Ordinal);
            foreach (var filter in filters)
            {
                // A component the method is handed is one its entities have: `with` says nothing more
                if (filter.StartsWith("with ", StringComparison.Ordinal) && bound.Contains(filter.Substring(5)))
                    continue;
                if (said.Add(filter))
                    list.Add(filter);
            }
            return list;
        }

        // ---- Functions: what one is handed beside its own parameters ----

        Facts Known(IMethodSymbol method)
        {
            if (method == null)
                return null;
            method = (method.ReducedFrom ?? method).OriginalDefinition;
            if (facts.TryGetValue(method, out var known))
                return known;
            var learned = Learn(method);
            if (learned != null)
                Settle();
            return learned;
        }

        // ---- Where entities are made ----

        // A Spawn that makes an identity: each component its code needs is among the others (an error here, naming
        // the method and the line that needs it), and a Transform is added where its code reaches `transform`.
        // Null where the Spawn makes none.
        string IdentitySpawn(InvocationExpressionSyntax call, IMethodSymbol method)
        {
            var arguments = call.ArgumentList.Arguments;
            var types = arguments.Select(a => model.GetTypeInfo(a.Expression).Type).ToList();
            if (!types.Any(t => t != null && IsIdentity(t)))
                return null;
            SiblingsSpawned(call, types);
            // Two classes an interface the code reaches through picks between (Identity.Interfaces)
            if (BothImplement(call, types.OfType<INamedTypeSymbol>().Where(IsIdentity), "makes an entity of both") is string both)
                return both;
            bool transform = false;
            for (int i = 0; i < arguments.Count; i++)
            {
                if (!(types[i] is INamedTypeSymbol identity) || !IsIdentity(identity))
                    continue;
                // A component is made where the Spawn is written; a prefab comes first (Identity.Prefabs)
                if (!(Strip(arguments[i].Expression) is BaseObjectCreationExpressionSyntax))
                    return IsPrefabValue(arguments[i].Expression, model)
                        ? RefuseAt(call, "PCS0523", $"A prefab goes first in a Spawn: `Spawn({arguments[i].Expression}, new Body {{ ... }})`.")
                        : NoPrefab(call, arguments[i].Expression, null);
                foreach (var need in NeedsOf(identity, out _, types.OfType<INamedTypeSymbol>().ToList()))
                {
                    if (types.Any(t => Same(t, need.Type) || StandsFor(t, need.Type) || Gives(t, need.Type)))
                        continue;
                    var where = need.At.GetLocation().GetLineSpan();
                    var by = IsUnder(identity, need.By.ContainingType) ? identity : need.By.ContainingType;
                    Report(arguments[i], "PCS0505", $"This Spawn makes a `{identity.Name}` with no `{need.Type.Name}`, which `{by.Name}.{NameSaid(need.By)}` needs ({System.IO.Path.GetFileName(where.Path)} line {where.StartLinePosition.Line + 1}). Add `new {SpawnedAs(need.Type)}()` to this Spawn, or test for it there with `TryGetComponent(out {WrittenAs(need.Type)} {char.ToLowerInvariant(need.Type.Name[0]) + need.Type.Name.Substring(1)})`.");
                }
                transform |= NeedsTransform(identity);
            }
            // Separate `inChunk: chunk` argument if present (packages/chunks)
            ArgumentSyntax inChunkArg = null;
            var compArgs = new List<ArgumentSyntax>();
            for (int i = 0; i < arguments.Count; i++)
            {
                if (types[i] != null && IsChunkStruct(types[i]))
                    inChunkArg = arguments[i];
                else
                    compArgs.Add(arguments[i]);
            }
            string text = string.Join(", ", compArgs.Select(a => Expression(a.Expression)));
            if (IsGodotHost)
            {
                bool has3D = types.Any(t => t != null && IsGodot3DBody(t));
                bool has2D = types.Any(t => t != null && IsGodot2DBody(t));
                bool hasChar3D = types.Any(t => t != null && IsGodotCharacter3D(t));
                bool hasChar2D = types.Any(t => t != null && IsGodotCharacter2D(t));
                if (has3D) text += ", Box3D.Body";
                if (has2D) text += ", Box2D.Body";
                if (types.Select(GodotRigidClass).FirstOrDefault(GodotAsksRigid) is string rigid) text += ", " + GodotRigid(rigid);
                if (types.Any(IsGodotCar)) text += ", Vehicles.Vehicle";
                if (godotHasBelts && types.Any(t => t != null && GodotBodyKind(t) is "Static3D" or "Kinematic3D" or "Static2D" or "Kinematic2D"))
                    text += ", " + GodotBeltComponent(has2D);
                if (hasChar3D) text += ", Godot.Character3D";
                if (hasChar2D) text += ", Godot.Character2D";
                if (keptAngles.Count > 0 && types.FirstOrDefault(t => IsIdentity(t) && Lineage((INamedTypeSymbol)t).Any(of => keptAngles.Contains(Qualified(of)))) is ITypeSymbol turned)
                    text += GodotPutFlat(turned) ? ", Godot.KeptAngle" : ", Godot.KeptAngles";
                // Direct spawns have no PackedScene to attach the default Godot layer and mask.
                if (godotHasLayers && (has2D || has3D))
                {
                    bool area = types.Any(t => t != null && GodotBodyKind(t) is "Area2D" or "Area3D");
                    string box = has2D ? "Box2D" : "Box3D";
                    text += ", " + "Godot.Layers { layer = 1, mask = 1 }, " + box + ".CollisionFilter { category = 0x100000001, mask = "
                        + (area ? "1 }, Godot.Area" : "0x100000001 }");
                }
            }
            if (inChunkArg != null)
            {
                text += ", Visibility { group = " + Expression(inChunkArg.Expression) + ".group }";
            }
            // Unity always has a Transform; an entity has one where its code uses it
            if (!types.Any(t => IsPurr(t, "Transform")))
            {
                if (placed.TryGetValue(call, out var place))
                    text += ", Transform { " + place + " }";
                else if (transform)
                    text += ", Transform";
            }
            if (spawnedOwner.TryGetValue(call, out var ownerValue) && !types.Any(t => IsPurr(t, "Owner")))
                text += ", Owner { player = " + ownerValue + " }";
            return (IsPurr(method.ContainingType, "Local") ? "local Spawn(" : "Spawn(") + text + ")";
        }

        bool NeedsTransform(INamedTypeSymbol identity)
        {
            NeedsOf(identity, out var transform);
            return transform;
        }

        // ---- Plain C# ----

        // What isn't lowered is plain C#: Unity's messages, and every method no [Simulate], [On<T>], [View] or [Command]
        // reaches. It reads the simulation's fields (Unity's side puts this frame's values in them); a write there, or
        // a call of a method the simulation runs, would change this machine alone, until the next tick took it back.
        void Plain()
        {
            if (!IsGodotHost)
                foreach (var use in PlainClockUses(GameTrees(), ModelOf, this, cancel))
                    Report(use.Key, "PCS0588", use.Value);

            var state = new HashSet<string>(StringComparer.Ordinal);
            foreach (var record in identityRecords)
            {
                foreach (var field in record.Fields.Where(f => f.Kind == "state" || f.Kind == "prefab"))
                    state.Add(field.Member.Name);
                // A property with code that is the component's own is set as a field is
                foreach (var property in OwnProperties(record.Type).Where(p => p.SetMethod != null))
                    state.Add(property.Name);
                foreach (var member in record.Type.GetMembers().Where(member => InspectorsOwn(member) != null))
                    state.Add(member.Name);
            }
            plainBodies.Clear();
            var run = new HashSet<string>(StringComparer.Ordinal);
            var writers = new HashSet<string>(StringComparer.Ordinal);
            foreach (var f in facts.Values)
            {
                if (f.Entry && !Has(f.Method, "Command") && !MovedToPlain(f.Method))
                    run.Add(f.Method.Name);
                else if (!f.Entry && lowered.Contains(f.Method) && NeedsSimulation(f))
                    writers.Add(f.Method.Name);
            }
            foreach (var made in madeCalls)
                writers.Add(made.Name);
            if (identityRecords.Count == 0 && identitiesRefused.Count == 0)
                return;

            // What a line that is refused calls isn't lowered, and is the simulation's all the same: the line's error is enough
            // (but one with type parameters is never lowered, and says so where it writes)
            var asked = new HashSet<ISymbol>(SymbolEqualityComparer.Default);
            var callers = new Stack<Facts>(facts.Values.Where(f => f.Entry && !MovedToPlain(f.Method) || lowered.Contains(f.Method)));
            while (callers.Count > 0)
                foreach (var site in callers.Pop().Calls)
                    if (!lowered.Contains(site.Callee) && site.Callee.TypeParameters.Length == 0 && asked.Add(site.Callee) && facts.TryGetValue(site.Callee, out var callee))
                        callers.Push(callee);

            // Most files name none of what these ask about
            var (calledWords, none) = (WordNumbers(run.Concat(writers)), new HashSet<string>());
            BindNames(PlainStaticNames());
            var shared = new List<PlainBody>(); // What simulated code runs and plain C# may call too
            var names = GameTrees().ToDictionary(tree => tree, tree => MayBeState(tree, state));
            BindNames(names);
            var authored = porting ? AuthoredOnly() : null; // (Identity.Helpers; else PlainSides asks who calls each)
            // (and the code that may write what is spelled as state)
            BindAhead(names.Where(file => file.Value.Length > 0).SelectMany(file => CodeOf(file.Key).Where(member => file.Value.In(member).Count > 0
                && member.UnderOf<AssignmentExpressionSyntax, PrefixUnaryExpressionSyntax, PostfixUnaryExpressionSyntax, ArgumentSyntax>().Any(node => file.Value.In(node).Count > 0))));
            foreach (var tree in GameTrees())
            {
                var m = ModelOf(tree);
                bool called = MayHaveAny(tree, calledWords);
                var (named, statically) = (names[tree], tree.Named(PlainStaticNames()));
                foreach (var body in tree.AllOf<BaseMethodDeclarationSyntax, AccessorDeclarationSyntax, PropertyDeclarationSyntax>().Where(n => n is BaseMethodDeclarationSyntax || n is AccessorDeclarationSyntax
                    || n is PropertyDeclarationSyntax property && property.ExpressionBody != null))
                {
                    var declared = m.GetDeclaredSymbol(body);
                    var method = declared as IMethodSymbol ?? (declared as IPropertySymbol)?.GetMethod;
                    if (IsGodotHost && !porting && method != null && lowered.Contains(method) && !Entries.Any(k => Has(method, k)))
                        shared.Add(new PlainBody { Body = body, Model = m, Method = method });
                    // What Purr runs is said of where it's lowered, or where it's refused, and what purr wrote is its own
                    if (method == null || NodeOf(method.ContainingType) != null || lowered.Contains(method) || asked.Contains(method) || method.ContainingType == null || Entries.Any(k => Has(method, k)) && !MovedToPlain(method) || RefusedOverridable(method)
                        || interfaceRefused.Contains(method) || madeCalls.Contains(method) || HeardRefused(method) || HeardRaisedPlain(method))
                        continue;
                    // A struct's methods are the simulation's values' own; a constructor of an identity is refused already
                    if (method.ContainingType.TypeKind == TypeKind.Struct && IsMarked(method.ContainingType))
                        continue;
                    if (method.MethodKind == MethodKind.Constructor && IsIdentity(method.ContainingType))
                        continue;
                    // Unity's authoring messages set the values the entity starts with, before there is a simulation
                    bool authoring = IsAuthoring(method);
                    if (authored != null && authored.Contains(method.OriginalDefinition))
                        continue;
                    string name = method.MethodKind == MethodKind.Constructor ? method.ContainingType.Name : (method.AssociatedSymbol ?? method).Name;
                    void checks() => PlainChecks(body, m, method, name, state, named, statically, called ? run : none, called ? writers : none);
                    // (a helper's are said where the engine's code calls it, or not at all: Identity.Helpers)
                    if (porting || authoring)
                        checks();
                    else
                        PlainChecked(body, m, method, name, checks);
                }
            }
            if (porting)
                return;
            PlainSides(); // (Identity.Helpers)
            UnshownHeard(); // (Identity.Unshown)
            if (IsGodotHost)
                GodotUnshown(shared);
        }

        // What plain C# can't do, in one method of it
        void PlainChecks(SyntaxNode body, CachedModel m, IMethodSymbol method, string name, HashSet<string> state, SimpleNameSyntax[] named, SimpleNameSyntax[] statically, HashSet<string> run, HashSet<string> writers)
        {
            // Unity's authoring messages set the values the entity starts with, before there is a simulation
            if (!IsAuthoring(method))
            {
                PlainWrites(body, m, method, name, state, named);
                PlainHeldWrites(body, m, method, name, state, named); // (Identity.Plain.Held)
                PlainDestroys(body, m, method, name);
                PlainKeeps(body, m, method, name); // (Identity.Woken)
                PlainStatics(body, m, method, name, statically);
                PlainRaises(body, m, method, name);
                PlainTurns(body, m, method); // (Identity.Active.Plain)
                PlainMoves(body, m, method); // (Identity.Moved.Plain)
                GodotHiddenCommands(body, m);
                if (IsGodotHost) GodotPhysicsReads(body, m, method);
                if (IsGodotHost) GodotPlainWrites(body, m, method, name);
            }
            // A message of Unity's physics in an identity is gameplay as a rule, and none of it is simulated
            if (!method.IsStatic && IsIdentity(method.ContainingType) && IsPhysicsMessage(method.Name) && body is MethodDeclarationSyntax touched)
                Report(touched.Identifier, "PCS0909", TouchUnmarked(method) ?? $"`{method.Name}` is a Unity physics message, so it runs only on this machine. For gameplay, find the touch in a [Simulate] method, for example with `Physics.OverlapSphere`.");
            PlainCalls(body, m, method, name, run, writers);
        }

        // The file's names spelled as state, less those that are a plain class's own: a word many classes have (`health`,
        // `points`) would have every method that says it bound
        SimpleNameSyntax[] MayBeState(SyntaxTree tree, HashSet<string> state)
        {
            var spelled = tree.Named(state);
            if (spelled.Length == 0)
                return spelled;
            var own = new Dictionary<(SyntaxNode, string), bool>();
            return Array.FindAll(spelled, name =>
            {
                // Another object's member, or a member by its name in a pattern, an initializer, a named argument
                if (name.Parent is MemberAccessExpressionSyntax access ? access.Name == name && access.Expression is not ThisExpressionSyntax
                    : name.Parent is MemberBindingExpressionSyntax or NameColonSyntax or NameEqualsSyntax or QualifiedNameSyntax or AliasQualifiedNameSyntax
                      || name.Parent is AssignmentExpressionSyntax { Parent: InitializerExpressionSyntax } set && set.Left == name)
                    return true;
                // A name alone is the member the class it is in declares, before one of a base or of a class around it, unless
                // it is a local, which is no state either
                var type = name.FirstAncestorOrSelf<TypeDeclarationSyntax>();
                if (type == null)
                    return true;
                string word = name.Identifier.ValueText;
                if (!own.TryGetValue((type, word), out bool plain))
                    own[(type, word)] = plain = ModelOf(tree).GetDeclaredSymbol(type) is INamedTypeSymbol declared && !IsIdentity(declared)
                        && declared.GetMembers(word).Any(member => member is IFieldSymbol || member is IPropertySymbol);
                return !plain;
            });
        }

        static bool NeedsSimulation(Facts f) => NeedsEntity(f) || ChangesState(f);

        // A helper can need its match entity just to read where it is in the world.
        static bool NeedsEntity(Facts f) => f.Entity || f.Looks || f.Placed && f.Transform == Access.Read;

        static bool ChangesState(Facts f) =>
            f.Self != null && f.Self.Use == Access.Write || f.Components.Any(b => b.Use == Access.Write) || f.Aliases.Values.Any(b => b.Use == Access.Write)
            || f.Transform == Access.Write || f.World == Access.Write
            || GodotWrites(f);

        // ...of what Godot's own nodes have in the match: its body, its character, its layers, its car
        static bool GodotWrites(Facts f) =>
            f.GodotBody3D == Access.Write || f.GodotBody2D == Access.Write || f.GodotChar3D == Access.Write || f.GodotChar2D == Access.Write
            || f.GodotLayers == Access.Write || f.GodotVehicle == Access.Write || f.GodotAngles == Access.Write;

        // (`names`: those of the file that are spelled as state is)
        void PlainWrites(SyntaxNode body, CachedModel m, IMethodSymbol method, string name, HashSet<string> state, SimpleNameSyntax[] names)
        {
            if (IsNumbered(method)) // (what calls it calls its number: Lowerer.ReadAs.None.cs)
                return;
            // A write is said of a name that is state, or of an event a view subscribes to: a body with neither is asked nothing
            bool namesState(SyntaxNode code) => names.In(code).Count > 0;
            if (!MovedToPlain(method) && !namesState(body))
                return;
            // (...and of an argument, unless it may be a `ref` local, which is another name for one: Written)
            bool aliased = MayHave(body.SyntaxTree, "ref");
            var targets = Writes(body, asked: argument => aliased || namesState(argument));
            // ...and what a call changes where it is: a list's Add, a struct's own method (a view's: Identity.Views)
            if (!MovedToPlain(method))
                targets = targets.Concat(ChangedByCalls(body, m, namesState));
            foreach (var target in targets)
            {
                if (GodotShows(target, m)) // (Godot.Tiles)
                    continue;
                // A class's view subscribing to an event whose listeners the match keeps (Identity.Events): what it
                // adds is Unity's listener alone, on this machine. Plain C# elsewhere keeps what it had, a listener
                // each machine calls as it plays the raise
                if (MovedToPlain(method) && target.Parent is AssignmentExpressionSyntax subscribed && (subscribed.IsKind(SyntaxKind.AddAssignmentExpression) || subscribed.IsKind(SyntaxKind.SubtractAssignmentExpression))
                    && m.GetSymbolInfo(Strip(target)).Symbol is IEventSymbol heard && IsSubscribed(heard))
                {
                    Report(target, "PCS0506", $"`{heard.Name}` has simulated listeners, and `{name}` runs only on this machine. Subscribe in a [Simulate], [On<T>] or [Command] method. To only show something, subscribe in an unmarked `Start`.");
                    continue;
                }
                // The field written is the last of the identity's the place names: `health`, `this.health`,
                // `ball.velocity.x`
                for (var e = Strip(target); e != null;)
                {
                    SimpleNameSyntax named = e as IdentifierNameSyntax ?? (e as MemberAccessExpressionSyntax)?.Name;
                    if (named != null && state.Contains(named.Identifier.ValueText) && m.GetSymbolInfo(e).Symbol is ISymbol inspectors && InspectorsOwn(inspectors) is string its)
                    {
                        Report(named, "PCS0945", InspectorsWords(inspectors, its)); // (Lowerer.Godot.Components.cs)
                        break;
                    }
                    if (named != null && state.Contains(named.Identifier.ValueText) && m.GetSymbolInfo(e).Symbol is ISymbol symbol && IsMatchField(symbol))
                    {
                        if (!GodotReadies(target)) // (Lowerer.Godot.Shapes.cs)
                            PlainWritten(target, symbol, method, name);
                        break;
                    }
                    e = e is MemberAccessExpressionSyntax access ? HeldBy(access, m, method) : e is ElementAccessExpressionSyntax element ? Strip(element.Expression) : null;
                }
            }
        }

        // Whether a member is a field of a simulated class that the match keeps
        bool IsMatchField(ISymbol symbol) =>
            (symbol is IFieldSymbol || symbol is IPropertySymbol set && (IsAutoProperty(set) || IsOwnProperty(set))) && !symbol.IsStatic && IsIdentity(symbol.ContainingType)
            && (FieldKind(symbol) == "state" || FieldKind(symbol) == "prefab");

        // PCS0506 of one write of the match's field in plain C#. `by`: the local that holds an object of the field's
        void PlainWritten(ExpressionSyntax target, ISymbol symbol, IMethodSymbol method, string name, string by = null)
        {
            bool message = IsHostMessage(method);
            if (by == symbol.Name)
                by = null;
            string its = by == null ? $"`{symbol.Name}`" : $"`{by}` comes from `{symbol.Name}`, which";
            string where = by == null ? "" : $", which `{by}` comes from";
            string local = $" If `{symbol.Name}` is only for display, mark it [Local].";
            if (MovedToPlain(method))
            {
                Report(target, "PCS0506", $"{its} is simulation state, and {ViewKind(method)} can't change it. Change it in a [Simulate], [On<T>] or [Command] method.{local}");
                return;
            }
            // A [ViewCall] is called from the code that may: the change goes there (Identity.ViewCall)
            if (IsCalledView(method))
            {
                Report(target, "PCS0506", $"{its} is simulation state, and a [ViewCall] method can't change it. Change it in simulated code, before the call of `{name}`.{local}");
                return;
            }
            bool own = !method.IsStatic && IsIdentity(method.ContainingType) && method.MethodKind == MethodKind.Ordinary;
            string ask = $"Change it in a [Command] and call that here: `[Command] void Set{Capitalize(symbol.Name)}(..., [Sender] PlayerID sender = default)`";
            // ...but one the Inspector may yet wire to a UnityEvent the simulation raises is a hint, so it
            // compiles and can be wired (Identity.Events.Inspector)
            if (!message && own && InspectorMayWire(method))
            {
                InspectorPending(method, symbol.Name);
                return;
            }
            // A message a PlayerInput sends with an action's value (`void OnMove(InputValue value)`)
            if (method.Parameters.Any(p => IsInputAction(p.Type)))
            {
                if (!HandlesAction(method))
                    Report(target, "PCS0506", $"`{name}` runs only on this machine, so it can't change `{symbol.Name}`{where}. {ActionHandlerAdvice(method)}{local}");
                return;
            }
            Report(target, "PCS0506", message
                ? $"`{name}` runs only on this machine, so it can't change `{symbol.Name}`{where}. {InsteadOfMessage(name, symbol.Name, method) ?? ask}.{local}"
                : !own
                ? $"{its} is simulation state, and nothing the simulation runs reaches this code. {ask}.{local}"
                : $"{its} is simulation state, and nothing the simulation runs calls `{name}`. Call it from a [Simulate] method, or make it a command: `[Command] void {name}(..., [Sender] PlayerID sender = default)`.{InspectorCaution(method)}{local}");
        }

        // What each call of `body` changes of what it's called on: `items` of `items.Add(x)` and of `items?.Add(x)`
        IEnumerable<ExpressionSyntax> ChangedByCalls(SyntaxNode body, CachedModel m, Func<SyntaxNode, bool> asked)
        {
            foreach (var call in body.Under<InvocationExpressionSyntax>())
            {
                var on = call.Expression is MemberAccessExpressionSyntax access ? access.Expression
                    : call.Expression is MemberBindingExpressionSyntax ? call.FirstAncestorOrSelf<ConditionalAccessExpressionSyntax>()?.Expression : null;
                if (on != null && asked(on) && m.GetSymbolInfo(call).Symbol is IMethodSymbol called && (Changes(called, on, m) || ChangesLayer(called)))
                    yield return on;
            }
        }

        // What holds the member a write names, where writing the member changes that too: a struct (`ball.velocity.x`
        // changes `velocity`), a class of the game's that is data (`sack.gold`), and, in plain C# that is no view, a
        // GameObject or a Transform (`lid.localPosition` is said of `lid` where the simulation keeps it; a view's is
        // PCS0553, Identity.Views). Through a reference to another object the member written is that object's own,
        // said there or not at all: `other.hp` is `hp`, and `other.shown`, `other.enabled` aren't `other`
        ExpressionSyntax HeldBy(MemberAccessExpressionSyntax access, CachedModel m, IMethodSymbol method)
        {
            var held = Strip(access.Expression);
            var type = m.GetTypeInfo(held).Type;
            return type != null && (type.IsValueType || IsDataClass(type) || IsEntityObject(type) && !MovedToPlain(method)) ? held : null;
        }

        // The attribute text for a Unity message: `Simulate` or `On<Events.Spawned>` etc.
        internal static string OnMarkFor(string message) => IsStayMessage(message) ? StayMark(message) : "On<Events." + EventWord(FormEvent(message)) + ">";

        // What marking a message does, where an unmarked one changes simulation state: the quick fix writes the mark
        // (CodeFixes/Fixes.cs reads "Mark the method `[...]`"). An override is the kind of method it replaces
        // (Identity.Inherit), so the mark goes on the one it overrides, which the fix doesn't reach: no fix is offered.
        static string MarkIt(string message, string mark, IMethodSymbol method = null)
        {
            var slot = method != null && method.IsOverride ? Slot(method) : null;
            string which = slot == null ? "the method" : $"`{slot.ContainingType.Name}.{message}`, which this one overrides,";
            return $"Mark {which} `[{(mark == "Simulate" ? "Simulate" : OnMarkFor(message))}]`";
        }

        // Unity's `Destroy` of a simulated entity's object or component, in plain C#: it would take Unity's object
        // off this machine and leave the simulation's entity, on every machine. An error: nothing right comes of it,
        // and before this it was plain C# with no word said (a coin's `Destroy(gameObject)` in `OnTriggerEnter`).
        // Godot's `QueueFree()` is the same, whose node the runner makes again for the next frame.
        void PlainDestroys(SyntaxNode body, CachedModel m, IMethodSymbol method, string name)
        {
            if (IsGodotHost ? !MayHave(body.SyntaxTree, "QueueFree") && !MayHave(body.SyntaxTree, "Free")
                    : !MayHave(body.SyntaxTree, "Destroy") && !MayHave(body.SyntaxTree, "DestroyImmediate"))
                return;
            bool own = !method.IsStatic && IsIdentity(method.ContainingType);
            foreach (var call in body.Under<InvocationExpressionSyntax>())
            {
                if (viewChangesSaid.Contains(call) || !(DestroyedBy(call, m) is string what))
                    continue;
                // Under the guard of a static that is the one of its class (`Instance`): the simulation destroys the entity
                if (guardDestroys.Contains(call))
                    continue;
                bool message = own && IsHostMessage(method);
                // A [ViewCall] is called by the simulation's code, which destroys the entity itself (Identity.ViewCall)
                string ask = IsCalledView(method) ? $". Destroy it in simulated code, before the call of `{name}`."
                    : MovedToPlain(method) ? ". Destroy it in a [Simulate], [On<T>] or [Command] method."
                    : own && method.MethodKind == MethodKind.Ordinary && !message
                    ? $", as nothing the simulation runs calls `{name}`. Call it from a [Simulate] method, or make it a command: `[Command] void {name}(..., [Sender] PlayerID sender = default)`."
                    : $". Put the `{(IsGodotHost ? "QueueFree" : "Destroy")}` in a [Command] method and call that here.";
                string instead = message ? InsteadOfMessage(name, null, method) : null;
                Report(call, "PCS0532", $"`{Brief(WholeCall(call))}` would only destroy this machine's copy of {what}" + (IsGodotHost ? ", and the match brings it back" : "") + (instead == null ? ask : ". " + instead + "."));
            }
        }

        // `other?.QueueFree()` whole, of which the call is `.QueueFree()`
        static SyntaxNode WholeCall(InvocationExpressionSyntax call) =>
            call.Expression is MemberBindingExpressionSyntax && call.Parent is ConditionalAccessExpressionSyntax whole ? whole : call;

        // Whether a call is in an `[On<Events.Destroyed>, Local]` method
        static bool HearsItsEnd(SyntaxNode call, CachedModel m) =>
            call.Ancestors().OfType<MethodDeclarationSyntax>().FirstOrDefault() is MethodDeclarationSyntax method && m.GetDeclaredSymbol(method) is IMethodSymbol heard
            && heard.GetAttributes().Any(a => a.AttributeClass is { IsGenericType: true, Name: "On" or "OnAttribute" } on && on.TypeArguments[0].Name == "Destroyed");

        // What of the match's a line of plain C# destroys with the engine's own call (`Destroy(gameObject)`, `QueueFree()`),
        // in words: "this entity", "`other`'s entity". Null for anything else
        string DestroyedBy(InvocationExpressionSyntax call, CachedModel m)
        {
            string called = CalledName(call);
            if (called != null && !(IsGodotHost ? called is "QueueFree" or "Free" : called is "Destroy" or "DestroyImmediate") || !(m.GetSymbolInfo(call).Symbol is IMethodSymbol destroy))
                return null;
            var inside = m.GetEnclosingSymbol(call.SpanStart);
            if (IsGodotHost)
            {
                if (!(destroy.Name is "QueueFree" or "Free") || !IsGodot(destroy.ContainingType))
                    return null;
                var node = ReceiverOf(call) ?? (Strip(call.Expression) as MemberAccessExpressionSyntax)?.Expression;
                // (one that hears its own end may free itself: the match is done with it)
                if (node == null || node is ThisExpressionSyntax)
                    return !inside.IsStatic && IsIdentity(inside.ContainingType) && !HearsItsEnd(call, m) ? "this node" : null;
                return OfTheMatch(node, m) ? $"`{node}`, a `{m.GetTypeInfo(node).Type.Name}`" : null;
            }
            if (call.ArgumentList.Arguments.Count == 0 || !(destroy.Name is "Destroy" or "DestroyImmediate") || !IsUnity(destroy.ContainingType) || destroy.ContainingType.Name != "Object")
                return null;
            var target = Strip(call.ArgumentList.Arguments[0].Expression);
            var of = target is MemberAccessExpressionSyntax part && part.Name.Identifier.ValueText == "gameObject" ? Strip(part.Expression) : null;
            if (!inside.IsStatic && IsIdentity(inside.ContainingType)
                && (target is ThisExpressionSyntax || target is IdentifierNameSyntax self && self.Identifier.ValueText == "gameObject" && m.GetSymbolInfo(self).Symbol?.ContainingType is INamedTypeSymbol unity && IsUnity(unity)
                    || of is ThisExpressionSyntax))
                return target is ThisExpressionSyntax ? $"this `{inside.ContainingType.Name}`" : "this entity";
            return m.GetTypeInfo(of ?? target).Type is INamedTypeSymbol reached && IsIdentity(reached)
                ? of != null ? $"`{of}`'s entity" : $"`{target}`, a `{reached.Name}`" : null;
        }

        void PlainCalls(SyntaxNode body, CachedModel m, IMethodSymbol method, string name, HashSet<string> run, HashSet<string> writers)
        {
            string mark = !method.IsStatic && method.MethodKind == MethodKind.Ordinary && IsIdentity(method.ContainingType) ? MessageMark(method.Name) : null;
            foreach (var call in body.Under<InvocationExpressionSyntax>())
            {
                var callee = (call.Expression as SimpleNameSyntax ?? (call.Expression as MemberAccessExpressionSyntax)?.Name)?.Identifier.ValueText;
                // The same API accepts classes in the simulation and component structs in plain Unity code.
                if (callee == "FindAll" && !IsGodotHost && !MovedToPlain(method)
                    && m.GetSymbolInfo(call).Symbol is IMethodSymbol find && ApiOf(find) == Api.FindAll
                    && find.TypeArguments.Length == 1 && (IsIdentity(find.TypeArguments[0]) || IsIdentityBase(find.TypeArguments[0])))
                {
                    string type = find.TypeArguments[0].ToDisplayString(SymbolDisplayFormat.MinimallyQualifiedFormat);
                    Report(call, "PCS0525", $"`{Brief(call)}` in plain C# reads component structs. `{type}` is a simulated class. Use `UnityEngine.Object.FindObjectsByType<{type}>(FindObjectsSortMode.None)` here, or loop over `FindAll<{type}>()` in simulated code.");
                    continue;
                }
                if (callee == null || !run.Contains(callee) && !writers.Contains(callee) || viewChangesSaid.Contains(call))
                    continue;
                if (m.GetSymbolInfo(call).Symbol is IMethodSymbol target)
                    PlainNames(call, (target.ReducedFrom ?? target).OriginalDefinition, body, method, name, mark);
            }
            // ...and one handed on as a value, which a button or a timer runs on this machine: `button.onClick.AddListener(Refill)`
            if (porting || writers.Count == 0)
                return;
            foreach (var at in body.SyntaxTree.Named(writers).In(body))
            {
                SyntaxNode whole = at.Parent is MemberAccessExpressionSyntax on && on.Name == at ? on : at;
                if (!(whole.Parent is InvocationExpressionSyntax) && ListenerPart(at, m) != 2 && NamedMethod(at, m) is IMethodSymbol handed)
                    PlainNames(whole, handed, body, method, name, mark);
                else if (whole.FirstAncestorOrSelf<ArgumentSyntax>(a => a.Parent?.Parent is InvocationExpressionSyntax { Expression: not IdentifierNameSyntax { Identifier: { ValueText: "nameof" } } }) is ArgumentSyntax by
                    && NamedLater((InvocationExpressionSyntax)by.Parent.Parent, m, method.ContainingType) is IMethodSymbol later && later.Name == at.Identifier.ValueText)
                    PlainNames(by.Expression, later, body, method, name, mark);
            }
        }

        // One method of the simulation's that plain C# calls or hands on
        void PlainNames(SyntaxNode at, IMethodSymbol target, SyntaxNode body, IMethodSymbol method, string name, string mark)
        {
            if (IsAuthoring(method) && IsHelper(target)) // (it sets what the entity starts with, as the message itself may)
                return;
            var kind = MovedToPlain(target) ? null : new[] { "Simulate", "On", "View" }.FirstOrDefault(k => Has(target, k));
            if (kind != null)
                Report(at, "PCS0507", $"`{target.Name}` is a [{kind}] method, which only the simulation calls. From `{name}`, call a [Command], or move the shared code into a helper method.");
            else if (facts.TryGetValue(target, out var f) && !f.Entry && lowered.Contains(target) && NeedsEntity(f) && !target.ReturnsVoid && !ChangesState(f))
                Report(at, "PCS0506", $"`{target.Name}` needs the match entity, and `{name}` runs only on this machine. Compute the displayed value here from the object's fields and transform, or store the result in a simulated field and read it here.");
            else if (f != null && !f.Entry && lowered.Contains(target) && NeedsSimulation(f) || madeCalls.Contains(target) && !lowered.Contains(target))
                Report(at, "PCS0506", EngineCalls(new PlainBody { Body = body, Method = method, Name = name, Mark = mark }, target, HelperOf(target) is Helper { Simulated: true } helper ? ChangesCause(helper) : "changes simulation state", true, at));
        }

        // ---- What Unity's side needs: `<assembly>.identities.json` ----

        sealed class Shape
        {
            public string Form, Type, Cs, Enum, Of;
            public int Element = -1, Key = -1, Length; // (Key: a Dictionary's, whose values are the Element)
            public List<KeyValuePair<string, int>> Fields;
            public List<string> Keys;
            public List<List<string>> Formerly; // Each field's names before ([FormerlySerializedAs])
            public List<string> Starts; // ...and what its struct starts with, in a class of the game's data (StartsFact)
        }

        // For each identity: its component, where its class is, its fields (the simulation's, this machine's and
        // Unity's own) as Unity serializes them, the components its entities need, whether its code reaches the
        // Transform, and the methods the simulation runs under their Purr names. Shapes and enums are as
        // purr's components.json has them (compiler/cli/unity_code.h).
        string IdentitiesFile(Func<string, string> path)
        {
            var shapes = new List<Shape>();
            var enums = new List<INamedTypeSymbol>();
            var json = new StringBuilder();
            json.Append("{ \"version\": 1, \"assembly\": ").Append(Json(compilation.AssemblyName ?? "")).Append(",\n  \"identities\": [");
            bool first = true;
            foreach (var record in identityRecords)
            {
                var symbol = record.Type;
                var needs = NeedsOf(symbol, out var transform);
                // The file Unity has the class as a script of: the one named after it, where it is partial
                var parts = symbol.DeclaringSyntaxReferences.Select(r => r.GetSyntax()).OfType<ClassDeclarationSyntax>().Where(d => !IsShownTree(d.SyntaxTree)).ToList();
                var script = parts.FirstOrDefault(d => System.IO.Path.GetFileNameWithoutExtension(d.SyntaxTree.FilePath) == symbol.Name)
                    ?? parts.FirstOrDefault(d => !string.IsNullOrEmpty(d.SyntaxTree.FilePath) && ScriptClass(d.SyntaxTree) == d) ?? record.Syntax;
                var span = script.Identifier.GetLocation().GetLineSpan();
                json.Append(first ? "\n" : ",\n");
                first = false;
                json.Append("    { \"name\": ").Append(Json(Qualified(symbol))).Append(", \"class\": ").Append(Json(MetadataName(symbol))).Append(BaseKey(symbol))
                    .Append(DevKey(symbol)).Append(", \"file\": ").Append(Json(path(span.Path))).Append(", \"line\": ").Append(span.StartLinePosition.Line + 1)
                    .Append(IsGodotHost && IsGodotBodyNode(symbol) ? ", \"body\": true" : "") // (a scene with one at its root has a body there: the bake)
                    .Append(", \"transform\": ").Append(transform ? "true" : "false").Append(",\n      \"fields\": [");
                for (int i = 0; i < record.Fields.Count; i++)
                {
                    var field = record.Fields[i];
                    var backing = field.Member as IFieldSymbol ?? symbol.GetMembers().OfType<IFieldSymbol>().FirstOrDefault(b => Same(b.AssociatedSymbol, field.Member));
                    json.Append(i == 0 ? "\n" : ",\n").Append("        { \"name\": ").Append(Json(field.Member.Name))
                        .Append(", \"key\": ").Append(Json(field.Member is IPropertySymbol ? "<" + field.Member.Name + ">k__BackingField" : field.Member.Name));
                    var formerly = FormerNames(field.Member, backing);
                    // A field typed by an interface (IHittable mark), or a list of one, which Unity doesn't save: the
                    // post-processor gives the class a field it does, under the name a property's own would have and read
                    // from the field's own name too (a reference saved while it was typed by a class), and the bake reads
                    // the object from it
                    var saved = SavedThrough(field);
                    if (saved != null)
                    {
                        json.Append(", \"saved\": ").Append(Json(saved));
                        formerly.Add(field.Member.Name);
                    }
                    if (formerly.Count > 0)
                        json.Append(", \"formerly\": [").Append(string.Join(", ", formerly.Select(Json))).Append(']');
                    json.Append(", \"kind\": ").Append(Json(field.Kind)).Append(", \"serialized\": ").Append(Serialized(field.Member, backing) ? "true" : "false");
                    if (field.Kind == "local")
                        json.Append(", \"lowered\": ").Append(Json(LoweredUse(field.Member)));
                    // The line that makes an object from a prefab's field: what the bake names where the Inspector's
                    // value is no prefab
                    if (field.Prefab && prefabUses.TryGetValue(field.Member, out var use))
                        json.Append(", \"spawned\": { \"file\": ").Append(Json(path(use.GetLocation().GetLineSpan().Path))).Append(", \"line\": ")
                            .Append(use.GetLocation().GetLineSpan().StartLinePosition.Line + 1).Append(" }");
                    json.Append(EffectFact(field.Member, field.Kind, path)); // ...and the line that makes an effect of it (Identity.Effects)
                    json.Append(HidesFact(field.Member, field.Type, field.Kind)); // ...and whether this machine's own code turns its object off (Identity.Hides)
                    json.Append(TurnedFact(field.Member, field.Type)); // ...and whether the simulation only turns it (Identity.Active.Fields)
                    // The object's own body, which only a line of the simulation gives the field: plain C# that reads
                    // it is handed the object's (Unity.Physics.Kept)
                    if (field.Kind == "unity" && IsOwnBody(field.Member))
                        json.Append(", \"own\": true");
                    // A UnityEvent the simulation raises: the build reads its Inspector's listeners (Identity.Events.Inspector)
                    if (field.Kind == "unity" && inspectorRaised.Contains(field.Member.OriginalDefinition))
                        json.Append(", \"listeners\": true");
                    if (field.Kind != "unity")
                    {
                        json.Append(", \"shape\": ").Append(ShapeOf(field.Type, field.Member, shapes, enums, field.Prefab ? field.Member : null));
                        if (field.Default != null)
                            json.Append(", \"default\": ").Append(Json(field.Default));
                        json.Append(StartsFact(field.Member, field.Type)); // ...and what a scene saved before its struct had a field leaves out (Small)
                        // A readonly PlayerID has no Inspector data. Tell the bake which arrays
                        // declare slots in code, without changing ordinary List<T> overrides.
                        if (!IsGodotHost && field.Type is IArrayTypeSymbol slots && IsPlayerID(slots.ElementType)
                            && field.Default != null && field.Default.StartsWith("[", StringComparison.Ordinal) && field.Default != "[]")
                            json.Append(", \"playerSlots\": true");
                        json.Append(TagFieldShown(field.Member)); // ...which plain C# isn't shown where it is a tag's number (Identity.TagSearch)
                    }
                    json.Append(" }");
                }
                json.Append(record.Fields.Count == 0 ? "],\n" : "\n      ],\n");
                var reqList = needs.Select(n => Qualified(n.Type)).Concat(Collider2DNeeds(symbol)).Concat(OwnBodyNeeds(symbol));
                json.Append("      \"requires\": [").Append(string.Join(", ", reqList.Select(Json))).Append("],\n");
                // Its code turns its object's collider off (Unity.Physics.Switch): the build makes each of its
                // colliders an entity with a filter of its own
                if (FactsOn(symbol).Any(f => f.ColliderSwitched))
                    json.Append("      \"switchesColliders\": true,\n");
                // ...or its CharacterController (Unity.Controller): it touches nothing then (Identity.Hides)
                if (FactsOn(symbol).Any(f => f.ControllerSwitched))
                    json.Append("      \"switchesController\": true,\n");
                json.Append(MovedKeys(symbol)); // Code moves its objects by their Transforms, or sizes them (Unity.Physics.Moved)
                json.Append(ChildrenKey(symbol)); // Its code asks what is under its object (Identity.Children)
                json.Append(FindsKey(symbol)); // ...and finds under it by name (Identity.Names)
                json.Append(PlainKeys(symbol)); // ...and what the plain GameObjects above it answer (Identity.Plain)
                json.Append(TouchesKey(symbol)); // ...and the touches its handlers hear (Touches)
                json.Append(InterfacesKey(symbol));
                json.Append(KeepsKey(symbol, path)); // ...and whether it keeps its own object across scene loads (Identity.Statics)
                json.Append(LeavesParentKey(symbol, path)); // ...and whether it can be out from under its parent by then (Identity.Woken)
                json.Append(MovesSceneKey(symbol)); // ...or code moves it to another scene (Identity.Scenes)
                json.Append(GodotShapesKey(symbol, path)); // ...and the collision shapes its code finds by path (Godot.Shapes)
                json.Append(PlaceKey(symbol, path)); // ...and where its code has its node's own place (Godot.Nodes)

                // The script's file first, then the class's other parts by their files' names: a method of another
                // part says which file its line is in. Its static ones too, `Class_Method` as the others: what reads a
                // schedule names each by its C# (`Arena.Setup`)
                var methods = FactsIn(symbol).Where(f => (f.Entry || f.Predicts) && (f.Identity != null || f.Method.IsStatic) && lowered.Contains(f.Method))
                    .OrderBy(f => f.Syntax.SyntaxTree == script.SyntaxTree ? 0 : 1).ThenBy(f => f.Syntax.SyntaxTree.FilePath, StringComparer.Ordinal).ThenBy(f => f.Syntax.SpanStart).ToList();
                // A method an `Invoke` names is called by a handler written for it, the method to whoever reads a
                // schedule (Lowerer.Identity.Clock.cs)
                var run = methods.Where(f => !Has(f.Method, "Command")).SelectMany(f =>
                    new[] { QualifiedMethod(f.Method) }
                    .Concat(TurnedNames(f)).Select(purr => // ...and its copies for an object turned on or off (Identity.Active)
                    (Purr: purr, Method: f.Method, Kind: f.Predicts ? "predict" : Has(f.Method, "Simulate") ? "simulate" : (Has(f.Method, "On") || Has(f.Method, "OnChanged")) ? "on" : "view", f.Syntax)))
                    .Concat(LaterHandlers(symbol).Where(l => facts.ContainsKey(l.Method)).Select(l => (l.Purr, l.Method, Kind: "on", facts[l.Method].Syntax)));
                json.Append("      \"methods\": [").Append(string.Join(", ", run.Select(m =>
                    "{ \"purr\": " + Json(m.Purr) + ", \"method\": " + Json(m.Method.Name) + ", \"kind\": " + Json(m.Kind)
                    + (m.Syntax.SyntaxTree == script.SyntaxTree ? "" : ", \"file\": " + Json(path(m.Syntax.SyntaxTree.FilePath))) + ", \"line\": "
                    + (m.Syntax.Identifier.GetLocation().GetLineSpan().StartLinePosition.Line + 1).ToString(CultureInfo.InvariantCulture) + " }"))).Append("],\n");
                json.Append("      \"commands\": [").Append(string.Join(", ", methods.Where(f => Has(f.Method, "Command")).Select(f =>
                    "{ \"purr\": " + Json(QualifiedMethod(f.Method)) + ", \"method\": " + Json(f.Method.Name) + DevKey(f.Method) + ", \"payload\": ["
                    + string.Join(", ", f.Method.Parameters.Where(IsPayload).Select(p => ShapeOf(p.Type, p, shapes, enums, prefabs.Contains(p) ? p : null).ToString(CultureInfo.InvariantCulture))) + "]"
                    // Where it is written, as a method's is: what shows a command links its name to its line
                    + (f.Syntax.SyntaxTree == script.SyntaxTree ? "" : ", \"file\": " + Json(path(f.Syntax.SyntaxTree.FilePath))) + ", \"line\": "
                    + (f.Syntax.Identifier.GetLocation().GetLineSpan().StartLinePosition.Line + 1).ToString(CultureInfo.InvariantCulture) + " }"))).Append("]");
                // The class's shown lines (Identity.Shown), where it has any
                if (ShownRecord(symbol, path, script.SyntaxTree) is string shown)
                    json.Append(",\n      \"shown\": ").Append(shown);
                json.Append(ViewsKey(symbol, path, script.SyntaxTree)); // ...and the methods Unity's runner calls (Identity.Views)
                // The class's statics the simulation keeps (Identity.Statics), where it has any
                if (StaticsRecordJson(symbol, shapes, enums) is string kept)
                    json.Append(",\n      \"statics\": ").Append(kept);
                json.Append(ScriptFacts(symbol)); // What says its script is off, where it can be (Identity.Enabled)
                json.Append(" }");
            }
            json.Append(first ? "],\n" : "\n  ],\n");
            // The game's data types (Lowerer.ScriptableObjects.cs), whose fields' shapes are listed with the rest
            var data = AssetFacts(path, shapes, enums);

            json.Append("  \"shapes\": [");
            for (int i = 0; i < shapes.Count; i++)
            {
                var shape = shapes[i];
                json.Append(i == 0 ? "\n" : ",\n").Append("    { \"form\": ").Append(Json(shape.Form)).Append(", \"type\": ").Append(Json(shape.Type));
                if (shape.Cs != null)
                    json.Append(", \"cs\": ").Append(Json(shape.Cs));
                if (shape.Enum != null)
                    json.Append(", \"enum\": ").Append(Json(shape.Enum));
                if (shape.Of != null)
                    json.Append(", \"of\": ").Append(Json(shape.Of));
                if (shape.Key >= 0)
                    json.Append(", \"key\": ").Append(shape.Key);
                if (shape.Element >= 0)
                    json.Append(", \"element\": ").Append(shape.Element);
                if (shape.Length > 0)
                    json.Append(", \"length\": ").Append(shape.Length);
                if (shape.Fields != null)
                    json.Append(", \"fields\": [").Append(string.Join(", ", shape.Fields.Select((f, k) =>
                        "{ \"name\": " + Json(f.Key) + ", \"key\": " + Json(shape.Keys[k])
                        + (shape.Formerly[k].Count > 0 ? ", \"formerly\": [" + string.Join(", ", shape.Formerly[k].Select(Json)) + "]" : "")
                        + ", \"shape\": " + f.Value.ToString(CultureInfo.InvariantCulture) + (shape.Starts?[k] ?? "") + " }"))).Append(']');
                json.Append(" }");
            }
            json.Append(shapes.Count == 0 ? "],\n" : "\n  ],\n");

            json.Append("  \"enums\": [");
            for (int i = 0; i < enums.Count; i++)
            {
                var members = enums[i].GetMembers().OfType<IFieldSymbol>().Where(f => f.HasConstantValue).ToList();
                var stored = enums[i].EnumUnderlyingType?.SpecialType;
                json.Append(i == 0 ? "\n" : ",\n").Append("    { \"name\": ").Append(Json(Qualified(enums[i])))
                    .Append(stored == SpecialType.System_Byte ? ", \"size\": 1" : stored == SpecialType.System_UInt16 ? ", \"size\": 2" : "")
                    .Append(IsFlags(enums[i]) ? ", \"flags\": true" : "").Append(", \"members\": [")
                    .Append(string.Join(", ", members.Select(f => Json(f.Name)))).Append("], \"values\": [")
                    .Append(string.Join(", ", members.Select(f => Convert.ToInt64(f.ConstantValue, CultureInfo.InvariantCulture).ToString(CultureInfo.InvariantCulture)))).Append("] }");
            }
            json.Append(enums.Count == 0 ? "]" : "\n  ]");
            // Unity's tags the code names: the build gives each one's component to the objects that have the tag
            if (tags.Count > 0)
                json.Append(",\n  \"tags\": [").Append(TagFacts()).Append("\n  ]");
            // ...its layers, by name, and whether it reads an object's layer or the matrix (Unity.Physics.Layers)
            json.Append(LayerFacts());
            json.Append(NavMeshNamesFacts()); // ...and whether it asks a NavMesh area's or an agent type's number (Unity.Links)
            json.Append(Physics2DStaticsFacts()); // Whether it ignores pairs of 2D colliders (Unity.Physics2D.Ignored)
            json.Append(Bodies2DFacts()); // ...and asks whether another object has a PurrRigidbody2D (Unity.Physics.OwnBody)
            json.Append(Weigh2DFacts()); // ...and names another object's body's mass or inertia (Unity.Physics2D.Weight)
            json.Append(EveryBodyFacts()); // ...and moves another object's body, sets its constraints or changes its colliders (Unity.Physics.Beside, .Colliders)
            json.Append(ColliderPartFacts()); // ...and tells an object's colliders apart by their mark
            json.Append(ActiveFacts()); // Whether it turns objects off (Identity.Active)
            json.Append(ChildrenFacts()); // Whether it asks what is under an object not its own (Identity.Children)
            json.Append(PlainFacts()); // ...or what the plain GameObjects above any object answer (Identity.Plain)
            json.Append(NameFacts()); // The names and paths it finds objects by (Identity.Names)
            json.Append(JointFacts()); // Whether it measures joints or connects them elsewhere (Unity.Physics.Joints.Code)
            json.Append(ScaleFacts()); // ...and sets a Transform's scale, which a spawned body's shapes take (Unity.Physics.Scales)
            json.Append(MovedFacts()); // ...and whose Transforms it moves or sizes, which their physics follows (Unity.Physics.Moved)
            json.Append(SourceFacts()); // Whether it asks which entity is a shown object (Unity.Physics.Queries)
            // The ScriptableObject classes whose assets the bake makes rows of, where the game has any
            if (data != null)
                json.Append(",\n  \"data\": [").Append(data).Append("\n  ]");
            json.Append(TagFieldFacts(path)); // The string fields read as tags, which the build writes the functions of (Identity.TagFields)
            json.Append(KeyFacts(path)); // The KeyCode fields read as keys, which the build writes the functions of (Identity.Keys)
            json.Append(AxisFacts(path)); // The Input Manager's names the code reads, which the build writes the functions of (Identity.Axes)
            json.Append(ActionLimitFacts()); // ...and the actions whose values it reads, which the build writes the limits of (Identity.ActionLimits)
            json.Append(ListenerFacts()); // The Inspector's listeners the lowering read, with their cases (Identity.Events.Inspector)
            json.Append(ChangesFacts(path)); // ...and the methods a button's event can't call in the editor (Identity.Helpers)
            json.Append(AnimatorFacts(path)); // The animator's names the code uses (Unity.Animator)
            json.Append(NavigationFacts(path)); // ...and what it asks the baked NavMeshes (Navigation)
            json.Append(ClipEventFacts()); // ...and the events a clip's Function can name
            json.Append(StaticViewsKey(path)); // The static [View]s, plain C# Unity's runner calls once a frame (Identity.Views)
            json.Append(ViewCallsKey(path)); // The static [ViewCall]s, which a made event with no entity plays (Identity.ViewCall)
            json.Append(ClassesKey(path)); // The methods the simulation runs of every other class
            json.Append(SamplerKey()); // What the loaded sampler of the camera, screen and input actions was made of (Identity.Screen)
            json.Append(NativePassesKey()); // How many native passes Unity's runner asks for between plain ones (Identity.Passes)
            json.Append(" }\n");
            return json.ToString();
        }

        // The classes that are no simulated identity and have code the simulation runs, for `<assembly>.identities.json`:
        // `, "classes": [{ "name": "Yard.Rules", "class": "Yard.Rules", "file": ..., "line": ..., "methods": [...],
        // "commands": [...] }]`, each method by its Purr name and its own, so that what names one says it as the C#
        // does (`Rules.Setup`: purrc's diag_csharp_method, the editor's PurrSchedule). One with only functions that
        // code reaches is listed with no methods: a schedule names those by their class's name.
        string ClassesKey(Func<string, string> path)
        {
            var written = lowered.OfType<IMethodSymbol>().Where(m => m.IsStatic && m.MethodKind == MethodKind.Ordinary && !IsIdentity(m.ContainingType) && BesideItsClass(m) && !IsWorker(m) && !IsNativeEntry(m)
                    && !IsShownTree(m.DeclaringSyntaxReferences[0].SyntaxTree))
                .GroupBy(m => m.ContainingType, SymbolEqualityComparer.Default).OrderBy(g => NamesOfClass((INamedTypeSymbol)g.Key), StringComparer.Ordinal).ToList();
            if (written.Count == 0)
                return "";
            var classes = new List<string>();
            foreach (var group in written)
            {
                var type = (INamedTypeSymbol)group.Key;
                var at = (TypeDeclarationSyntax)type.DeclaringSyntaxReferences[0].GetSyntax();
                string method(IMethodSymbol m)
                {
                    var name = ((MethodDeclarationSyntax)m.DeclaringSyntaxReferences[0].GetSyntax()).Identifier;
                    string kind = Has(m, "Command") ? "" : ", \"kind\": " + Json(Has(m, "Simulate") ? "simulate" : Has(m, "View") ? "view" : SaysPredicted(m) ? "predict" : "on");
                    return "{ \"purr\": " + Json(QualifiedMethod(m)) + ", \"method\": " + Json(m.Name) + kind
                        + (name.SyntaxTree == at.SyntaxTree ? "" : ", \"file\": " + Json(path(name.SyntaxTree.FilePath))) + ", \"line\": " + LineOf(name) + " }";
                }
                var run = group.Where(m => MethodMarks.Any(k => Has(m, k))).OrderBy(m => m.DeclaringSyntaxReferences[0].SyntaxTree == at.SyntaxTree ? 0 : 1)
                    .ThenBy(m => m.DeclaringSyntaxReferences[0].SyntaxTree.FilePath, StringComparer.Ordinal).ThenBy(m => m.DeclaringSyntaxReferences[0].Span.Start).ToList();
                classes.Add("\n    { \"name\": " + Json(NamesOfClass(type)) + ", \"class\": " + Json(MetadataName(type)) + ", \"file\": " + Json(path(at.SyntaxTree.FilePath))
                    + ", \"line\": " + LineOf(at.Identifier) + ", \"methods\": [" + string.Join(", ", run.Where(m => !Has(m, "Command")).Select(method))
                    + "], \"commands\": [" + string.Join(", ", run.Where(m => Has(m, "Command")).Select(method)) + "] }");
            }
            return ",\n  \"classes\": [" + string.Join(",", classes) + "\n  ]";
        }

        static string LineOf(SyntaxToken name) => (name.GetLocation().GetLineSpan().StartLinePosition.Line + 1).ToString(CultureInfo.InvariantCulture);

        // A class as its members' Purr names start, with its namespace: `Yard.Rules` of `Yard.Rules_Setup`
        static string NamesOfClass(INamedTypeSymbol type)
        {
            var of = SpaceOf(type);
            return of.Length == 0 ? ClassInNames(type) : of + "." + ClassInNames(type);
        }

        // The names Unity saved a field under before ([FormerlySerializedAs]), which a file saved then still has: an
        // identity's field's, its property's backing field's, a struct's field's.
        static List<string> FormerNames(params ISymbol[] members) =>
            members.Where(s => s != null).Distinct(SymbolEqualityComparer.Default).SelectMany(s => s.GetAttributes())
                .Where(a => a.AttributeClass?.Name == "FormerlySerializedAsAttribute" && a.ConstructorArguments.Length == 1 && a.ConstructorArguments[0].Value is string)
                .Select(a => (string)a.ConstructorArguments[0].Value).ToList();

        // A declaration's Purr name with its namespace, as other files name it.
        static string Qualified(ISymbol symbol)
        {
            if (IsRigidbody(symbol as ITypeSymbol))
                return RigidbodyComponent;
            if (IsRigidbody2D(symbol as ITypeSymbol))
                return Rigidbody2DComponent;
            if (IsCharacterController(symbol as ITypeSymbol))
                return ControllerComponent;
            if (IsWheel(symbol as ITypeSymbol))
                return WheelComponent;
            if (IsCar(symbol as ITypeSymbol))
                return CarComponent;
            if (IsCarDrive(symbol))
                return CarDriveEnum;
            if (IsPurrAnimator(symbol as ITypeSymbol))
                return AnimatorComponent;
            if (AgentOf(symbol as ITypeSymbol) is AgentWords agent)
                return agent.Component;
            if (IsPurrMeshCollider(symbol as ITypeSymbol))
                return MeshColliderComponent;
            if (IsPurrChunkViewer(symbol as ITypeSymbol))
                return ChunkViewerComponent;
            if (NodeOf(symbol) is string component)
                return component;
            var of = SpaceOf(symbol);
            return of.Length == 0 ? symbol.Name : of + "." + symbol.Name;
        }

        internal static string QualifiedMethod(IMethodSymbol method)
        {
            var of = SpaceOf(method);
            return of.Length == 0 ? PurrName(method) : of + "." + PurrName(method);
        }

        static string MetadataName(INamedTypeSymbol type)
        {
            string name = type.MetadataName;
            for (var outer = type.ContainingType; outer != null; outer = outer.ContainingType)
                name = outer.MetadataName + "+" + name;
            var ns = type.ContainingNamespace;
            return ns == null || ns.IsGlobalNamespace ? name : ns.ToDisplayString().Replace("@", "") + "." + name;
        }

        // Whether Unity serializes the field: public or [SerializeField], and not static, readonly or [NonSerialized].
        static bool Serialized(ISymbol member, IFieldSymbol backing)
        {
            bool marked(ISymbol s, string attribute) => s != null && s.GetAttributes().Any(a => a.AttributeClass?.Name == attribute);
            if (member is IPropertySymbol)
                return marked(backing, "SerializeField");
            var field = (IFieldSymbol)member;
            // A started coroutine is no value Unity saves, nor is code (an Action, a Func)
            if (field.IsReadOnly || marked(field, "NonSerializedAttribute") || IsCoroutineHandle(field.Type) || KeptAsCode(field.Type))
                return false;
            return field.DeclaredAccessibility == Accessibility.Public || marked(field, "SerializeField");
        }

        // Whether the code written as Purr reads or writes a field that is this machine's.
        string LoweredUse(ISymbol field)
        {
            bool read = false, write = false;
            foreach (var f in facts.Values.Where(f => lowered.Contains(f.Method)))
            {
                read |= f.FieldReads.Contains(field);
                write |= f.FieldWrites.Contains(field);
            }
            return read && write ? "both" : write ? "write" : read ? "read" : "none";
        }

        // What a call of a command passes: everything but what the match hands its code (the generator's own rule,
        // Generator.IsPayload). An Entity is the entity a static command is for where it is the first, and what the
        // caller sends otherwise; an identity is what the caller sends in an identity's command (a reference), and
        // the entity's own component in a static one.
        bool IsPayload(IParameterSymbol p)
        {
            if (Has(p, "Sender") || IsPurr(p.Type, "World") || p.Type is INamedTypeSymbol q && IsPurr(q, "Query"))
                return false;
            if (IsPurr(p.Type, "Entity"))
                return !(p.ContainingSymbol is IMethodSymbol command && command.IsStatic && Same(command.Parameters.FirstOrDefault(first => IsPurr(first.Type, "Entity")), p));
            if (IsIdentity(p.Type))
                return IsReferenceParameter(p);
            // One of any class is never the command's own component: it is who the caller names
            if (IsIdentityBase(p.Type))
                return true;
            if (IsMarked(p.Type))
                return false;
            return !(p.Type is INamedTypeSymbol t && IsPurrApi(t) && t.IsValueType && !IsPurr(t, "PlayerID") && !IsPurr(t, "TrackedTransform"));
        }

        // A value's shape, as components.json has it: its form, its Purr type, and what it is made of. `cs` is the C#
        // type where its name isn't the Purr type's (Unity serializes UnityEngine.Quaternion and
        // Unity.Mathematics.quaternion differently).
        // `prefab` is the field that holds a prefab, or a list or an array of them (Identity.Prefabs), where the value is one.
        int ShapeOf(ITypeSymbol type, ISymbol member, List<Shape> shapes, List<INamedTypeSymbol> enums, ISymbol prefab = null)
        {
            // A curve, a key of one or a gradient: Unity's keys, which the bake reads into its struct (Unity.Curves)
            if (CurveShape(type, shapes) is int curve)
                return curve;
            // ...and a ContactFilter2D: its parts by their names (Unity.Physics2D.Filters)
            if (ContactFilterShape(type, shapes) is int filter)
                return filter;
            // ...and a BoundsInt (Unity.Tilemaps)
            if (BlockShape(type, shapes) is int block)
                return block;
            // ...and a PhysicsMaterial2D: the asset it names, which the bake reads (Unity.Physics2D.Materials)
            if (Material2DShape(type, shapes) is int material)
                return material;
            var shape = new Shape();
            var length = member == null ? null : Attribute(member, "Length");
            if (RankOf(type) > 1)
            {
                // One of more dimensions, which Unity saves none of (Lowerer.Arrays.Many.cs)
                shape.Form = "literal";
                shape.Type = SilentTypeName(type);
            }
            else if (type is IArrayTypeSymbol array && length?.ConstructorArguments[0].Value is int n)
            {
                shape.Form = "array";
                shape.Element = ShapeOf(array.ElementType, null, shapes, enums, prefab);
                shape.Length = n;
                shape.Type = shapes[shape.Element].Type + "[" + shape.Length.ToString(CultureInfo.InvariantCulture) + "]";
            }
            else if (type is IArrayTypeSymbol listed)
            {
                // An array with no length said is a list, and Unity saves it as it saves one (Lowerer.Arrays.cs); of
                // prefabs where the field holds them, as a list is
                shape.Form = "list";
                shape.Element = ShapeOf(listed.ElementType, null, shapes, enums, prefab);
                shape.Type = "List<" + shapes[shape.Element].Type + ">";
            }
            else if (type is INamedTypeSymbol reference && IsIdentity(reference))
            {
                // A reference to an entity by one of its identities; or a prefab whose root has it
                shape.Form = prefab != null ? "prefab" : "entity";
                shape.Type = prefab != null ? "Prefab<" + Qualified(reference) + ">" : "Entity";
                shape.Of = Qualified(reference);
            }
            else if (type is INamedTypeSymbol through && IsSimulatedInterface(through))
            {
                // A reference to an entity by an interface its classes implement (Identity.Interfaces)
                shape.Form = "entity";
                shape.Type = "Entity";
                shape.Of = Qualified(through.OriginalDefinition);
            }
            else if (prefab != null && IsPrefabPart(type))
            {
                // A prefab by a component of its root's: `public PurrRigidbody puckPrefab;`
                shape.Form = "prefab";
                shape.Type = IsPrefabComponent(type) ? "Prefab<" + ComponentName(type) + ">" : "Prefab";
                shape.Of = type.Name;
            }
            else if (IsAnyJoint(type))
            {
                // A joint the code keeps: the entity of the joint, which the code gives it (Unity.Physics.Joints.Code)
                shape.Form = "entity";
                shape.Type = "Entity";
            }
            else if (IsColliderPart(type))
            {
                // Another object's collider or one-way platform: the entity of it, which for an object's second collider
                // is a part of its own where the game tells them apart (Unity.Physics.Colliders)
                shape.Form = "entity";
                shape.Type = "Entity";
                shape.Of = type.Name;
            }
            else if (IsKeptBody(type))
            {
                // Another object's Rigidbody or wheel: the entity of the object the Inspector names, which has one (the bake
                // takes a reference to the component for its object's, as Unity saves it: Unity.Physics.Kept)
                shape.Form = "entity";
                shape.Type = "Entity";
                shape.Of = type.Name;
            }
            else if (IsEntityObject(type) || prefab != null && IsGodotPackedScene(type))
            {
                // A GameObject or a Transform: the entity of the object, whatever it has; or a prefab, any of the
                // game's, or one whose root has the class every object made from the field is asked for. A PackedScene
                // the simulation instantiates is one (Godot.Prefabs)
                shape.Form = prefab != null ? "prefab" : "entity";
                shape.Type = prefab == null ? "Entity" : prefabClass.TryGetValue(prefab, out var asked) ? "Prefab<" + Qualified(asked) + ">" : "Prefab";
                shape.Of = prefab != null && prefabClass.TryGetValue(prefab, out var root) ? Qualified(root) : null;
            }
            else if (type is INamedTypeSymbol tile && IsTileAsset(tile))
            {
                // A tile asset: which row of the package's tiles (Unity.Tilemaps)
                shape.Form = "data";
                shape.Type = "Tiles.Tile";
                shape.Cs = MetadataName(tile);
            }
            else if (type is INamedTypeSymbol asset && IsAssetClass(asset))
            {
                // An asset of a ScriptableObject of the game's: which row of the build's data (Lowerer.ScriptableObjects.cs)
                shape.Form = "data";
                shape.Type = Qualified(AssetRoot(asset));
                string cs = MetadataName(asset);
                shape.Cs = cs == shape.Type ? null : cs;
            }
            else if (type is INamedTypeSymbol named)
            {
                string ns = named.ContainingNamespace?.ToDisplayString() ?? "";
                if (IsCollection(named, "List") || IsCollection(named, "HashSet"))
                {
                    shape.Form = IsCollection(named, "List") ? "list" : "set";
                    shape.Element = ShapeOf(named.TypeArguments[0], null, shapes, enums, shape.Form == "list" ? prefab : null);
                    shape.Type = (shape.Form == "list" ? "List<" : "Set<") + shapes[shape.Element].Type + ">";
                }
                else if (IsGodotHost && IsCollection(named, "Dictionary"))
                {
                    // (which the node of a .purr component has in the Inspector: Lowerer.Godot.Components.cs)
                    shape.Form = "map";
                    shape.Key = ShapeOf(named.TypeArguments[0], null, shapes, enums);
                    shape.Element = ShapeOf(named.TypeArguments[1], null, shapes, enums, prefab);
                    shape.Type = SilentTypeName(type, prefab);
                }
                else
                {
                    // The game's own structs and enums by their whole Purr names, whatever namespace is being written
                    // ...and its own data classes, which Unity saves as it does a struct
                    bool data = IsDataClass(named);
                    bool own = (named.TypeKind == TypeKind.Enum || named.TypeKind == TypeKind.Struct || data) && named.DeclaringSyntaxReferences.Length > 0;
                    shape.Type = own ? SavedName(named) : SilentTypeName(type, IsCollection(named, "Dictionary") || IsQueue(named) || IsStack(named) ? prefab : null);
                    string cs = own ? MetadataName(named) : named.ToDisplayString();
                    shape.Cs = cs == shape.Type || IsPurrApi(named) ? null : cs;
                    switch (named.SpecialType)
                    {
                        case SpecialType.System_Boolean: shape.Form = "bool"; break;
                        case SpecialType.System_Char: shape.Form = "char"; break;
                        case SpecialType.System_String: shape.Form = "string"; break;
                        case SpecialType.System_Byte: case SpecialType.System_Int32: case SpecialType.System_Int64: case SpecialType.System_Single: case SpecialType.System_Double:
                            shape.Form = "number"; break;
                        default:
                            // Unity's number for the key, as Unity saves it (Identity.Keys); so a Unity enum the
                            // simulation holds as a number (a Rigidbody2D's constraints, a touch's phase): Purr has no
                            // enum of that name for the bake to write a member of
                            if (IsKeyCode(named) || named.TypeKind == TypeKind.Enum && shape.Type == "int")
                                shape.Form = "number";
                            else if (named.TypeKind == TypeKind.Enum)
                            {
                                shape.Form = "enum";
                                shape.Enum = Qualified(named);
                                if (!enums.Any(e => Same(e, named)))
                                    enums.Add(named);
                            }
                            else if (IsPurr(named, "Entity") || IsPurr(named, "LocalEntity"))
                                shape.Form = "entity";
                            else if (IsPurr(named, "PlayerID"))
                                shape.Form = "number";
                            // A LayerMask is its bits, which Unity saves as m_Bits (Unity.Physics.Layers)
                            else if (IsLayerMask(named))
                                shape.Form = "layers";
                            else if (shape.Type == "float2" || shape.Type == "float3" || shape.Type == "float4" || shape.Type == "int2" || shape.Type == "int3" || shape.Type == "quaternion")
                                shape.Form = shape.Type;
                            else if (shape.Type == "Color")
                                shape.Form = "color";
                            else if ((named.TypeKind == TypeKind.Struct || data) && named.DeclaringSyntaxReferences.Length > 0 && ns != "UnityEngine" && ns != "Unity.Mathematics")
                                shape.Form = "struct";
                            else
                                shape.Form = "literal";
                            break;
                    }
                }
            }
            else
            {
                shape.Form = "literal";
                shape.Type = SilentTypeName(type);
            }
            // One shape for one thing: two lists of entities are two shapes where one's elements are any object's and
            // the other's have a class (`Transform[] waypoints` beside `Enemy[] enemies`), though both are `List<Entity>`
            int found = shapes.FindIndex(s => s.Form == shape.Form && s.Type == shape.Type && s.Cs == shape.Cs && s.Of == shape.Of && s.Element == shape.Element && s.Key == shape.Key);
            if (found >= 0)
                return found;
            int at = shapes.Count;
            shapes.Add(shape);
            if (shape.Form == "struct")
            {
                // A struct's authored fields: Purr's names, Unity's keys and their shapes
                shape.Fields = new List<KeyValuePair<string, int>>();
                shape.Keys = new List<string>();
                shape.Formerly = new List<List<string>>();
                shape.Starts = new List<string>();
                // (code, which Unity saves none of, is the match's alone: Identity.Events.Code)
                foreach (var field in MembersInOrder((INamedTypeSymbol)type).OfType<IFieldSymbol>().Where(f => !f.IsStatic && !f.IsConst && !f.IsImplicitlyDeclared && !KeptAsCode(f.Type)))
                {
                    shape.Fields.Add(new KeyValuePair<string, int>(field.Name, ShapeOf(field.Type, field, shapes, enums, prefabs.Contains(field) ? field : null)));
                    shape.Keys.Add(field.Name);
                    shape.Formerly.Add(FormerNames(field));
                    shape.Starts.Add(type.TypeKind == TypeKind.Struct ? "" : StartsFact(field, field.Type)); // (a struct's are its own maker's)
                }
            }
            return at;
        }

        // The whole Purr name of a type of the game's own, a generic one's with what it is of: `Slot<int>` and
        // `Slot<Vector3>` are two types, whose values the scenes have in two forms.
        string SavedName(ITypeSymbol type)
        {
            if (type is IArrayTypeSymbol array && array.Rank == 1)
                return "List<" + SavedName(array.ElementType) + ">";
            if (type is INamedTypeSymbol named)
            {
                if (IsCollection(named, "List") || IsCollection(named, "HashSet"))
                    return (IsCollection(named, "List") ? "List<" : "Set<") + SavedName(named.TypeArguments[0]) + ">";
                if (!IsIdentity(named) && named.DeclaringSyntaxReferences.Length > 0 && (named.TypeKind == TypeKind.Enum || named.TypeKind == TypeKind.Struct || IsDataClass(named)))
                    return Qualified(named) + (named.TypeArguments.Length == 0 ? "" : "<" + string.Join(", ", named.TypeArguments.Select(SavedName)) + ">");
            }
            return SilentTypeName(type);
        }

        // A type's Purr name, where the Purr written named it already: nothing new is said of it.
        // (`prefab`: the member that holds prefabs, where the type is a map of them: `Map<int, Prefab<Enemy>>`.)
        string SilentTypeName(ITypeSymbol type, ISymbol prefab = null)
        {
            int said = diagnostics.Count;
            string name = prefab != null ? PrefabType(type, prefab, null) : TypeName(type, null);
            Unsay(said);
            return name;
        }

        static string Json(string text)
        {
            var result = new StringBuilder("\"");
            foreach (char c in text ?? "")
            {
                switch (c)
                {
                    case '"': result.Append("\\\""); break;
                    case '\\': result.Append("\\\\"); break;
                    case '\n': result.Append("\\n"); break;
                    case '\r': result.Append("\\r"); break;
                    case '\t': result.Append("\\t"); break;
                    default:
                        if (c < ' ')
                            result.Append("\\u").Append(((int)c).ToString("x4", CultureInfo.InvariantCulture));
                        else
                            result.Append(c);
                        break;
                }
            }
            return result.Append('"').ToString();
        }
    }
}
