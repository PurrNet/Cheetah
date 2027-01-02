// Code: systems, handlers, views and commands (the attributed static methods), the functions they reach,
// their parameters and signatures, and what a body writes.

using System;
using System.Collections.Generic;
using System.Linq;
using System.Text;
using Microsoft.CodeAnalysis;
using Microsoft.CodeAnalysis.CSharp;
using Microsoft.CodeAnalysis.CSharp.Syntax;

namespace PurrNet.Cheetah.CSharp
{
    public sealed partial class Lowerer
    {
        // What the body being lowered is: "system", "view", "event", "command", "method", "function", "constant".
        string context = "";
        bool localCode;
        IParameterSymbol entityParameter;
        HashSet<ISymbol> mutableLocals = new HashSet<ISymbol>(SymbolEqualityComparer.Default);

        // Locals that are another place's list (`var items = bag.items;`): C# shares it, so Purr names the place.
        Dictionary<ISymbol, string> borrows = new Dictionary<ISymbol, string>(SymbolEqualityComparer.Default);

        static readonly string[] Entries = { "Simulate", "On", "OnChanged", "View", "Command" };

        // An async handler's bindings its body writes (C# can't say `ref` there): Purr's `mut`
        HashSet<ISymbol> asyncWritten = new HashSet<ISymbol>(SymbolEqualityComparer.Default);

        // The parameters a function's code assigns to, which its body copies into locals as it starts (`Body`)
        List<IParameterSymbol> copiedParameters = new List<IParameterSymbol>();

        // A kind of code the simulation runs, as its C# says it: a message names the attribute, never Purr's word
        static string Attributed(string kind) =>
            kind == "system" ? "a [Simulate] method" : kind == "event" ? "an [On<T>] method" : kind == "view" ? "a [View] method" : kind == "command" ? "a [Command] method" : kind == PredictMark ? "a [ShouldPredict] method" : "a " + kind;

        void Begin(SyntaxNode node, string kind)
        {
            asyncWritten = new HashSet<ISymbol>(SymbolEqualityComparer.Default);
            context = kind;
            localCode = false;
            entityParameter = null;
            mutableLocals = new HashSet<ISymbol>(SymbolEqualityComparer.Default);
            borrows = new Dictionary<ISymbol, string>(SymbolEqualityComparer.Default);
            // What a method's code is handed with no parameter written (Identity.Facts); a property, an operator and
            // a constant are handed nothing
            code = null;
            NamesIn(node);
            if (node is MethodDeclarationSyntax declared && model.GetDeclaredSymbol(declared) is IMethodSymbol symbol)
            {
                Unview(); // What the last body was lowered with (Identity.Inherit)
                code = Known(symbol);
                Viewed(code); // In the view it is lowered for (Identity.Inherit)
                lowered.Add(symbol.OriginalDefinition);
                // Code nothing Purr runs was seen to call (a function named as a value) is taken as the simulation's
                // (A worker is this machine's: Identity.Workers)
                // (...and what an input's `Sample` reads of Godot's actions is its own: Godot.InputMap)
                if (code != null && !code.Match && !code.Local && !code.SampledReads)
                {
                    Mark(code, !IsWorker(symbol), IsWorker(symbol));
                    Settle();
                }
            }
            // A property's `get` that is a function is handed what it reaches, as a method is
            else if (GetterAt(node) is IMethodSymbol getter && IsFunctionProperty((IPropertySymbol)getter.AssociatedSymbol))
            {
                Unview();
                code = Known(getter);
                Viewed(code);
                lowered.Add(getter.OriginalDefinition);
            }
            // ...and so is a constructor that makes a value (Lowerer.Small.cs)
            else if (node is ConstructorDeclarationSyntax making && model.GetDeclaredSymbol(making) is IMethodSymbol maker)
                code = Known(maker);
            ReachParts(node);
        }

        void Code(ClassDeclarationSyntax syntax, INamedTypeSymbol symbol)
        {
            if (symbol.AllInterfaces.Any(IsMarker))
            {
                Report(syntax.Identifier, "PCS0008", $"`{symbol.Name}` can't be a class, because simulation data is copied by value. Make it a struct.");
                return;
            }
            foreach (var member in syntax.Members)
            {
                if (member is FieldDeclarationSyntax field)
                {
                    if (field.AttributeLists.Count == 0 || !MayNameAsset(syntax.SyntaxTree))
                        continue;
                    foreach (var variable in field.Declaration.Variables)
                        if (model.GetDeclaredSymbol(variable) is IFieldSymbol f && Has(f, "Asset"))
                            Reach(f);
                    continue;
                }
                if (member is MethodDeclarationSyntax method)
                    EntryMethod(method, identity: false);
            }
        }

        // Whether a file may mark a field [Asset]: a big game's plain fields have attributes of Unity's, and each asked
        // for costs a binding of it
        bool MayNameAsset(SyntaxTree tree) => MayHaveAny(tree, AssetWords) || (assetRenamed ??= trees.Any(t => MayHaveAny(t, AssetWords) && MayHave(t, "global")));
        static readonly string[] AssetWords = { "Asset", "AssetAttribute" };
        bool? assetRenamed;

        void Entry(MethodDeclarationSyntax syntax, IMethodSymbol method, string kind)
        {
            // Once for each region of the classes under its own (Identity.Inherit)
            if (EntryRegions(syntax, method, kind))
                return;
            if (!CoroutineKept(syntax, method))
                return;
            Begin(syntax, kind);
            if (kind == "event" && code?.Identity != null && OnlyKeepsRegistry(syntax))
            {
                // Not among the class's methods in the facts file either: there is nothing of that name to run
                lowered.Remove(method.OriginalDefinition);
                return;
            }
            localCode = kind == "view" || (kind == "event" && Has(method, "Local"));
            entityParameter = method.Parameters.FirstOrDefault(p => IsPurr(p.Type, "Entity") || IsPurr(p.Type, "LocalEntity"));
            var parameters = method.Parameters.Where(p => !Same(p, entityParameter)).ToList();
            string head = kind;
            // An identity's `Awake`, `Start`, `OnEnable`, `OnDisable` or `OnDestroy`, or `[On<Events.EarlySpawned>]` etc.
            string message = kind == "event" ? MessageOf(method) : null;
            INamedTypeSymbol eventType = kind == "event" ? OnEventType(method) : null;
            OnChangedInfo changedInfo = kind == "event" && Has(method, "OnChanged") ? ResolveOnChanged(syntax, method, report: true) : null;
            if (kind == "event" && Has(method, "OnChanged") && changedInfo == null)
                return;
            IParameterSymbol handled = null;
            if (kind == "event" && changedInfo != null)
            {
                bool verified = Has(method, "Verified");
                head = (Has(method, "Local") ? "local " : "") + (IsWaiting(method) ? "async " : "") + "event("
                    + (verified ? "verified " : "") + changedInfo.PurrEventName
                    + (changedInfo.ValueParams.Count > 0 ? " purrChange" : "") + ")";
                foreach (var vp in changedInfo.ValueParams)
                    parameters.Remove(vp);
            }
            else if (kind == "event")
            {
                if (EventMismatched(method, eventType, parameters, out handled))
                    return;
                if (eventType == null && handled == null && message == null)
                {
                    Report(syntax.Identifier, "PCS0013", $"`{method.Name}` has no event type. Write `[On<Damage>] void {method.Name}(Damage d)` or `[On<Events.Spawned>] void {method.Name}()`.");
                    return;
                }
                var heardType = eventType ?? handled?.Type;
                if (TouchHeard(heardType) == VelocityComputed) // (a static one of this machine's, native: every other is a tick, or plain C#)
                {
                    Report(syntax.Identifier, "PCS0519", $"`[On<{EventDisplay(heardType)}>, Local]` must be on an instance method of the agent's node, but `{method.Name}` is static. Move it to the node's class.");
                    return;
                }
                // `Events.Enabled` and `Events.Disabled` are C#'s names for an object's own turn, which Purr has no event of:
                // heard as a moment of the SimulatedIdentity on the object (MessageOf), and by no method of none
                if (message == null && heardType != null && IsPurrApi(heardType) && heardType.Name is "Enabled" or "Disabled")
                {
                    bool on = heardType.Name == "Enabled";
                    string of = method.IsStatic ? "static" : $"in `{method.ContainingType.Name}`, which isn't a SimulatedIdentity";
                    // (this machine's, as the object turns, is Unity's own message: Identity.Views)
                    string write = Has(method, "Local")
                        ? $"For code on this machine only, use Unity's `void {(on ? "OnEnable" : "OnDisable")}()`."
                        : $"Move it to the object's class as `[On<Events.{heardType.Name}>] void {(on ? "OnEnabled" : "OnDisabled")}()`.";
                    Report(syntax.Identifier, "PCS0519", $"`[On<Events.{heardType.Name}>]` must be on an instance method of a SimulatedIdentity, but `{method.Name}` is {of}. {write}");
                    return;
                }
                string partedName = OffDropsPartedName(method, handled);
                // ...or a turn, in its copy for an object turned on or off (Identity.Active)
                string trigger = TurningTrigger(message != null
                    ? MessageTrigger(syntax, method, handled)
                    : (IsChunksEvent(heardType) ? "Chunks." + (code != null && code.Each ? "Chunk" : "") + heardType.Name : Reference(heardType)) + (handled != null && Reads(syntax, handled) ? " " + handled.Name : partedName != null ? " " + partedName : ""));
                if (trigger == null)
                    return;
                trigger = ChunkHanded(syntax, parameters, heardType, trigger);
                NoteTouchHeard(code?.Identity, trigger, method.Name); // The facts' `touches` (Touches)
                bool verified = Has(method, "Verified") || (handled != null && Has(handled, "Verified"));
                head = (Has(method, "Local") ? "local " : "") + (IsWaiting(method) ? "async " : "") + "event("
                    + (verified ? "verified " : "") + trigger + ")";
                if (handled != null)
                    parameters.Remove(handled);
                if (heardType != null)
                    Reach(heardType);
                TouchHanded(syntax, method, parameters);
                TouchedHanded(syntax, method, handled, partedName); // A touch in Unity's words (Lowerer.Touches.cs)
            }
            else if (HearsVelocity(method))
            {
                if (!VelocityHanded(syntax, method, parameters)) // (Unity.Agents)
                    return;
            }
            else if (Has(method, "Local"))
            {
                Report(syntax.Identifier, "PCS0026", $"[Local] only works on [On<T>] methods, and `{method.Name}` is {Attributed(kind)}. Remove it, or use [View].");
            }

            if (IsWaiting(method))
                asyncWritten = new HashSet<ISymbol>(Writes(syntax).Select(w => model.GetSymbolInfo(Root(w)).Symbol).OfType<IParameterSymbol>(), SymbolEqualityComparer.Default);
            if (localCode && code != null)
            {
                foreach (var component in code.Components)
                {
                    if (component.Use != Access.Write || !IsOwnParameter(component.Parameter)) continue;
                    Report(component.At, "PCS0553", $"Local code cannot change `{component.Name}`. Move the write to [Simulate] or a non-local [On<T>] method.");
                    return;
                }
            }
            if (code != null && (code.Heard || code.Each) && EachRefused(syntax, method, eventType ?? handled?.Type))
                return;
            if (code != null && code.Heard)
            {
                Heard(syntax, method, eventType ?? handled?.Type, handled, parameters, head, changedInfo);
                return;
            }
            var list = Bindings(method, parameters, kind);
            if (list == null)
                return;
            // Devices read for objects nothing says are a player's are said, of code that lowers (Identity.Input)
            bool handed = code != null && (code.Devices && code.DevicesParameter == null || code.Screen && code.InputParameter == null);
            int refusals = handed ? Refusals : 0;

            if (turning == Turning.None) // A copy for a turn follows its method (Identity.Active)
            {
                Declare(method, syntax, syntax.Identifier);
                if (message == "Start")
                    Starts(method);
                Order(method);
            }
            TickOrder(syntax, method, kind); // [Tick], LateUpdate, [Before<T>]/[After<T>], [Before/After(Stages.Tick/Physics)] (Identity.Late)
            FixedStepMark(method, kind); // Only in the ticks with the fixed step (Identity.TimeScale)
            if (message != null && TurningOrder(MessageOrder(method)) is string after)
                Line(0, after);
            // ...and a static one's, which has its class in its name as an instance method's has (PurrName)
            if (IsIdentity(method.ContainingType))
                identityNames.Add(TurningName(ViewName(method)));
            var prevOnChanged = activeOnChanged;
            activeOnChanged = changedInfo;
            try
            {
                // This machine's code that waits (a static [View, Native], a static [On<T>, Local]): a task the
                // view or the handler starts (Identity.Workers, WaitingEntry)
                if (localCode && method.IsAsync)
                {
                    WaitingEntry(syntax, method, kind, head, list, handled, eventType ?? handled?.Type, changedInfo);
                }
                else
                {
                    if (code != null && code.Each)
                        Line(0, "[Each]");
                    CoroutineMark(syntax, method);
                    Line(0, head + " " + TurningName(ViewName(method)) + "(" + string.Join(", ", list) + ")");
                    Body(syntax, 0);
                }
            }
            finally
            {
                activeOnChanged = prevOnChanged;
            }
            if (handed && Refusals == refusals)
                OwnerHint(method, syntax.Identifier, kind, list);
            ActiveCopies(syntax, method, message); // Its copies for an object turned on or off (Identity.Active)
        }

        // The event a handler takes, which is the one it is marked with: true, said, for another
        bool EventMismatched(IMethodSymbol method, INamedTypeSymbol eventType, List<IParameterSymbol> parameters, out IParameterSymbol handled)
        {
            handled = parameters.FirstOrDefault(p => IsEvent(p.Type));
            if (eventType == null || handled == null || Same(handled.Type, eventType))
                return false;
            Report(handled.DeclaringSyntaxReferences[0].GetSyntax(), "PCS0013", $"`{method.Name}` is marked `[On<{EventDisplay(eventType)}>]`, so its parameter must be `{EventDisplay(eventType)}`, not `{EventDisplay(handled.Type)}`.");
            return true;
        }

        // What Purr hands code: components, singletons, the input, Time/Session/Devices, rows, the World.
        string BindingParameter(IParameterSymbol p, string kind)
        {
            var at = p.DeclaringSyntaxReferences[0].GetSyntax();
            if (IsPurr(p.Type, "World"))
                return (p.RefKind == RefKind.Ref || code != null && code.World == Access.Write && Same(p, code.WorldParameter) ? "mut " : "") + "World " + p.Name;
            if (p.Type is INamedTypeSymbol query && IsPurr(query, "Query") && query.TypeArguments.Length == 1)
                return Query(query.TypeArguments[0], p.Name, at, WrittenRowFields(p), p);
            if (Has(p, "Sender"))
            {
                if (kind != "command")
                    SenderMisplaced(p, kind);
                else if (!IsPurr(p.Type, "PlayerID"))
                    Report(at, "PCS0027", $"[Sender] must be on a `PlayerID`, or on the simulated class of the player's object: `[Sender] PlayerID {p.Name}`.");
                return "PlayerID " + p.Name;
            }
            if (IsMarked(p.Type) && !IsRow(p.Type) || (p.Type is INamedTypeSymbol t && IsPurrApi(t) && t.IsValueType && !IsPurr(t, "TrackedTransform")))
            {
                if (p.RefKind == RefKind.Out)
                {
                    Report(at, "PCS0028", $"`{p.Name}` can't be `out` in {Attributed(kind)}. Use `in` to read it or `ref` to change it.");
                    return null;
                }
                Reach(p.Type);
                return (Changes(p) || asyncWritten.Contains(p) ? "mut " : "") + (Has(p, "Local") ? "local " : "") + (Has(p, "Verified") ? "verified " : "")
                    + PassedAttributes(p) + TypeName(p.Type, at) + " " + p.Name;
            }
            // One of Unity's own bodies or joints is said as it is wherever the code names one (Unity.Physics.Own)
            if (UnitysOwn(p.Type) is INamedTypeSymbol unitys)
            {
                OwnTypeRefused(at, unitys);
                return null;
            }
            Report(at, "PCS0017", ParameterError(p, kind));
            return null;
        }

        // Give the replacement for this parameter, without listing unrelated valid parameter types.
        string ParameterError(IParameterSymbol p, string kind)
        {
            var type = p.Type;
            bool own = p.ContainingSymbol is IMethodSymbol m && !m.IsStatic && IsIdentity(m.ContainingType);
            if (TouchHandedOff(p) is string touch)
                return touch;
            if (own && IsEntityObject(type))
                return $"Remove `{type.Name} {p.Name}`. Use `{(type.Name == "Transform" ? "transform" : "gameObject")}` inside the method.";
            if (own && (IsAnyJoint(type) || IsAnyCollider(type) || IsEffector2D(type)))
                return $"Replace parameter `{p.Name}` with `var {p.Name} = GetComponent<{type.Name}>();` inside the method. Check for null.";
            if (type is INamedTypeSymbol u && IsUnity(u) && compilation.GetTypeByMetadataName("PurrNet.Cheetah.Builtins." + u.MetadataName) != null)
                return $"Replace `UnityEngine.{u.Name}` with `PurrNet.Cheetah.Builtins.{u.Name}`.";
            if (IsGodotHost && IsGodotNodeBase(type))
                return $"`{type.Name}` is a base type. Use your simulated node subclass as the parameter type.";
            for (var t = type.BaseType; t != null; t = t.BaseType)
                if (t.Name == "Component" && IsUnity(t))
                    return $"`{type.Name}` belongs to Unity. Access it in [View] or `View(() => ...)`.";
            if (kind == "system" && type.SpecialType is SpecialType.System_Single or SpecialType.System_Double && (p.Name == "dt" || p.Name.StartsWith("delta", StringComparison.OrdinalIgnoreCase)))
                return $"Remove `{type.ToDisplayString(SymbolDisplayFormat.MinimallyQualifiedFormat)} {p.Name}`. Use `Match.{(IsGodotHost ? "DeltaTime" : "deltaTime")}` inside the method, which is the tick's length.";
            return $"`{type.ToDisplayString(SymbolDisplayFormat.MinimallyQualifiedFormat)} {p.Name}` is invalid for {Attributed(kind)}. Store the value in an IComponent or ISingleton struct and pass that.";
        }

        // `Query<FighterRow> fighters` is `query (Body body, with Fighter) fighters`: the row's fields are the bindings.
        // [With] and [Without] on the parameter filter this query alone, where the row's own filter every query of it.
        string Query(ITypeSymbol rowType, string name, SyntaxNode at, HashSet<string> written = null, IParameterSymbol parameter = null)
        {
            if (!IsRow(rowType) || !(rowType is INamedTypeSymbol row))
            {
                Report(at, "PCS0029", $"A query's row type must be a struct that implements IRow: `public struct {Capitalize(name)}Row : IRow {{ public Entity entity; public Body body; }}`");
                return null;
            }
            var bindings = new List<string>();
            foreach (var field in MembersInOrder(row).OfType<IFieldSymbol>().Where(f => !f.IsStatic && !f.IsImplicitlyDeclared))
            {
                if (IsPurr(field.Type, "Entity") || IsPurr(field.Type, "LocalEntity"))
                {
                    if (field.Name != "entity")
                        Report(field.Locations[0], "PCS0030", $"A row's `Entity` field must be named `entity`. Rename `{field.Name}`.");
                    continue;
                }
                if (!IsComponent(field.Type))
                {
                    Report(field.Locations[0], "PCS0031", $"`{field.Name}` is a {field.Type.Name}, but a row can only hold components and its `entity`.");
                    continue;
                }
                Reach(field.Type);
                bindings.Add((written != null && written.Contains(field.Name) ? "mut " : "") + (Has(field, "Previous") ? "previous " : "") + (Has(field, "Verified") ? "verified " : "") + (Has(field, "Local") ? "local " : "")
                    + (IsIdentity(field.Type) ? ComponentName(field.Type) : TypeName(field.Type, at)) + " " + Word(field.Name));
            }
            bindings.AddRange(Filters(row));
            if (parameter != null)
                bindings.AddRange(Filters(parameter).Where(filter => !bindings.Contains(filter)));
            if (bindings.Count == 0)
                Report(at, "PCS0032", $"`{row.Name}` has no components. Add one, or a [With] filter.");
            return "query (" + string.Join(", ", bindings) + ") " + name;
        }

        // The row fields code writes through a loop over `query` (`foreach (ref var f in fighters) f.fighter.flash = 1;`,
        // `foreach (ref var f in fighters.Parallel())`, or `Parallel.ForEach(fighters, (ref Row f) => ...)`):
        // Purr's `mut` bindings, which local code may write the local fields of.
        HashSet<string> WrittenRowFields(IParameterSymbol query)
        {
            var method = query.ContainingSymbol.DeclaringSyntaxReferences.FirstOrDefault()?.GetSyntax();
            return method == null ? new HashSet<string>(StringComparer.Ordinal) : RowFieldsWritten(method, query);
        }

        // Refuses mutating an entity/component inside a parallel query/list/grid loop in simulated code.
        bool ParallelEditRefused(SyntaxNode at, string what)
        {
            if (atOnce == 0 || localCode)
                return false;
            Report(at, "PCS0525", $"`{Short(at)}` changes `{what}` inside a parallel loop, which can only read rows and send events. Remove `.Parallel()`, or move the change to a [Simulate] method.");
            return true;
        }

        IEnumerable<string> Filters(ISymbol symbol)
        {
            foreach (var word in new[] { "With", "Without" })
            {
                foreach (var a in Attributes(symbol, word))
                {
                    var t = a.AttributeClass.IsGenericType ? a.AttributeClass.TypeArguments[0] as INamedTypeSymbol
                        : a.ConstructorArguments.Length == 1 ? a.ConstructorArguments[0].Value as INamedTypeSymbol : null;
                    if (t == null)
                        continue;
                    if (!IsComponent(t) && !Implements(t, "IScene"))
                    {
                        Report(a.ApplicationSyntaxReference.GetSyntax(), "PCS0014", $"[{word}] needs a component or a scene type, and `{t.Name}` is neither.");
                        continue;
                    }
                    Reach(t);
                    bool local = a.NamedArguments.Any(n => n.Key == "Local" && n.Value.Value is bool b && b);
                    yield return word.ToLowerInvariant() + (local ? " local " : " ") + Reference(t);
                }
            }
            if (Has(symbol, "WithOwnership"))
                yield return "with ownership";
            if (Has(symbol, "WithoutOwnership"))
                yield return "without ownership";
        }

        // [Stage], [Before], [After], [Channel], [Unordered]: on the line before.
        void Order(ISymbol symbol)
        {
            var attributes = PassedAttributes(symbol);
            if (attributes.Length > 0)
                Line(0, attributes.TrimEnd());
        }

        void Command(MethodDeclarationSyntax syntax, IMethodSymbol method)
        {
            if (!CommandKept(syntax, method))
                return; // One whose body would turn on the entity's class (Identity.Inherit)
            Begin(syntax, "command");
            // A static command is for the entity it takes first; an identity's is for its own, and every Entity it
            // takes is what the caller sends
            entityParameter = method.IsStatic ? method.Parameters.FirstOrDefault(p => IsPurr(p.Type, "Entity")) : null;
            // Whoever may send it is said by a check of the sender, or by `[WithOwnership]`: the entity's owner alone
            if (!method.Parameters.Any(p => Has(p, "Sender")) && !Has(method, "WithOwnership"))
            {
                Report(syntax.Identifier, "PCS0036", method.IsStatic
                    ? $"`{method.Name}` must take the player who sent the command. Add `[Sender] PlayerID sender` and check it before acting."
                    : $"`{method.Name}` must take the player who sent the command. Add `[Sender] PlayerID sender = default` and check it, or mark the method [WithOwnership] to accept only the owner.");
                return;
            }
            var payload = new List<string>();
            var handed = new List<IParameterSymbol>();
            foreach (var p in method.Parameters.Where(p => !Same(p, entityParameter)))
            {
                bool binding = !IsPayload(p);
                if (binding)
                {
                    handed.Add(p);
                    continue;
                }
                if (p.RefKind != RefKind.None)
                {
                    Report(p.DeclaringSyntaxReferences[0].GetSyntax(), "PCS0033", $"`{p.Name}` can't be `ref` or `out` in a [Command], because arguments are sent as copies.");
                    return;
                }
                payload.Add(PassedAttributes(p) + TypeOf(p, p.Type, syntax) + " " + p.Name + DefaultArgument(p));
            }
            if (ComponentSent(handed))
                return;
            var bindings = Bindings(method, handed, "command");
            if (bindings == null)
                return;
            CommandCalled(syntax, method);
            Declare(method, syntax, syntax.Identifier);
            Order(method);
            if (IsIdentity(method.ContainingType))
                identityNames.Add(PurrName(method));
            Line(0, "command(" + string.Join(", ", payload) + ") " + PurrName(method) + "(" + string.Join(", ", bindings) + ")");
            Body(syntax, 0);
        }

        // `Change(Hero to, ref Hero hero)`: each parameter of a component's type is the entity's own, so the one that isn't
        // `ref` was meant to be what the player sends
        bool ComponentSent(List<IParameterSymbol> handed)
        {
            bool found = false;
            foreach (var same in handed.Where(p => IsMarked(p.Type) && !IsIdentity(p.Type) && !Has(p, "Sender")).GroupBy(p => p.Type, SymbolEqualityComparer.Default).Where(g => g.Count() > 1))
            {
                var kept = same.FirstOrDefault(p => p.RefKind != RefKind.None) ?? same.First();
                string type = kept.Type.Name;
                foreach (var p in same.Where(p => !Same(p, kept)))
                {
                    found = true;
                    Report(p.DeclaringSyntaxReferences[0].GetSyntax(), "PCS0040", $"`{p.Name}` can't be sent, because `{type}` is a {Kind(kept.Type)}: a command gets its own `{type}` from the match, as `{kept.Name}`. Send a struct of your own with the fields to change: `public struct {type}Change {{ ... }}` and `{type}Change {p.Name}`.");
                }
            }
            return found;
        }

        readonly Dictionary<string, IMethodSymbol> commandNames = new Dictionary<string, IMethodSymbol>(StringComparer.Ordinal);
        readonly Dictionary<string, IMethodSymbol> commandFaces = new Dictionary<string, IMethodSymbol>(StringComparer.Ordinal);

        // A static command is called through its namespace's PurrCommands, where two classes' commands of one name that
        // take the same values would be one method (Generator.cs, Write)
        void CommandCalled(MethodDeclarationSyntax syntax, IMethodSymbol method)
        {
            // What is sent says which command it is by its name alone, so a class has one of a name
            string named = QualifiedMethod(method);
            if (commandNames.TryGetValue(named, out var first) && !Same(first, method) && Same(first.ContainingType, method.ContainingType))
            {
                Report(syntax.Identifier, "PCS0019", $"`{method.ContainingType.Name}` has two [Command] methods named `{method.Name}`, and a command is sent by its name. Rename one.");
                return;
            }
            commandNames[named] = method;
            if (!method.IsStatic)
                return;
            string of = method.ContainingNamespace.ToDisplayString() + "/";
            var faces = Generator.Faces(method).Select(face => of + face).ToList();
            var other = faces.Select(face => commandFaces.TryGetValue(face, out var known) ? known : null).FirstOrDefault(known => known != null);
            if (other != null)
                Report(syntax.Identifier, "PCS0019", $"`{method.ContainingType.Name}.{method.Name}` and `{other.ContainingType.Name}.{other.Name}` are both called as `PurrCommands.{method.Name}` with the same values. Rename one.");
            else
                foreach (var face in faces)
                    commandFaces[face] = method;
        }

        // A function lowered code reaches: a static method, an extern C function or a constant's or asset's field.
        void Function(MethodDeclarationSyntax syntax, IMethodSymbol method)
        {
            if (Entries.Any(k => Has(method, k)))
                return;
            if (!CoroutineKept(syntax, method))
                return;
            Begin(syntax, "function");
            if (!method.IsStatic && IsIdentity(method.ContainingType))
            {
                if (identitiesRefused.Contains(method.ContainingType))
                    return;
                // An abstract method has no body: each class under it has its own (Identity.Inherit)
                if (method.IsAbstract)
                    return;
                identityNames.Add(ViewName(method));
            }
            Declare(method, syntax, syntax.Identifier);
            if (method.IsExtern)
            {
                // C's name for it, which isn't Purr's: that has the class in it
                Line(0, "[NativeName(" + Quote(NativeName(method)) + ")]");
                var passed = PassedAttributes(method);
                if (passed.Length > 0)
                    Line(0, passed.TrimEnd());
                Line(0, "extern " + Signature(method, syntax) + ";");
                return;
            }
            var attributes = PassedAttributes(method);
            if (attributes.Length > 0)
                Line(0, attributes.TrimEnd());
            // A [Worker]: a worker another program starts, as plain C# does by its call (Identity.Workers)
            if (IsWorker(method))
            {
                if (workersRefused.Contains(method.OriginalDefinition))
                    return;
                Line(0, "[Embed]");
                Line(0, "local worker " + Signature(method, syntax));
                workerBody = method;
                // Worker inputs cross by value. Changes belong to this invocation's local copy.
                foreach (var p in method.Parameters)
                    if (CollectionParameterChanged(p) || DataParameterChanged(p)) copiedParameters.Add(p);
                Body(syntax, 0);
                workerBody = null;
                // What it was handed with no parameter written is the match's, which no worker has: said where it is
                // named (WorkerReaches), and here for what that didn't see
                if (facts.TryGetValue(method.OriginalDefinition, out var handed) && HiddenParameters(handed).Count > 0)
                    Report(syntax.Identifier, "PCS0597", $"`{method.Name}` is a [Worker], so it has only what it is passed, and it reads the match's own state. Read what it needs before you start the worker, and pass it in.");
                return;
            }
            if (IsNativeEntry(method))
            {
                if (facts.TryGetValue(method.OriginalDefinition, out var state) && HiddenParameters(state).Count != 0)
                    Report(syntax.Identifier, "PCS0499", $"[Native] method '{method.Name}' needs simulation state. Pass the values it reads as arguments.");
                Line(0, "[Native]");
            }
            CoroutineMark(syntax, method);
            Line(0, Signature(method, syntax));
            Body(syntax, 0);
            SampledCopy(method, () =>
            {
                Begin(syntax, "function");
                Line(0, Signature(method, syntax));
                Body(syntax, 0);
            });
        }

        // `[async ]Type Name<T>(parameters)[ given (needs)][ fails E][ where ...]`
        string Signature(IMethodSymbol method, SyntaxNode at)
        {
            var text = new StringBuilder();
            var returns = method.ReturnType;
            if (IsTask(returns, out var awaited))
            {
                // (A [Worker] returns its PurrTask<T>'s value, and doesn't wait: Identity.Workers)
                if (!IsWorker(method))
                    text.Append("async ");
                returns = awaited;
            }
            // (A plain method that starts a coroutine is a plain function: Lowerer.Identity.Clock.cs)
            string fails = null;
            if (IsResult(returns, out var value, out var error))
            {
                fails = TypeName(error, at);
                returns = value;
            }
            text.Append(returns == null ? "void" : TypeOf(method, returns, at)).Append(' ').Append(Word(ViewName(method) + SampledSuffix(method))).Append(TypeParameters(method.TypeParameters, at));
            // What its code needs with no parameter written: said after its own, where its callers pass nothing for it, and
            // before them in a struct's method, which is passed it (Identity.Given)
            var needs = HiddenParameters(facts.TryGetValue(method.OriginalDefinition, out var known) ? known : null);
            bool member = IsMember(method);
            var parameters = new List<string>();
            // A ScriptableObject's method is handed its row (ScriptableObjects)
            if (RowParameter(method) is string self)
                parameters.Add(self);
            if (member)
                parameters.AddRange(needs);
            string own = Parameters(method.Parameters, at);
            if (own.Length > 0)
                parameters.Add(own);
            text.Append('(').Append(string.Join(", ", parameters)).Append(')');
            if (!member)
                text.Append(Given(needs));
            if (fails != null)
                text.Append(" fails ").Append(fails);
            text.Append(Constraints(method.TypeParameters, at));
            return text.ToString();
        }

        string Parameters(IEnumerable<IParameterSymbol> parameters, SyntaxNode at)
        {
            var list = new List<string>();
            foreach (var p in parameters)
            {
                // (Lowerer.Params.cs)
                if (p.IsParams && ParamsRefused(p) is string odd)
                    Report(p.Locations[0], "PCS0034", odd);
                if (p.Type is INamedTypeSymbol q && IsPurr(q, "Query"))
                {
                    list.Add(Query(q.TypeArguments[0], p.Name, at, null, p));
                    continue;
                }
                string modifier = p.RefKind switch
                {
                    RefKind.Ref => RefWord(p),
                    RefKind.Out => "out ",
                    RefKind.In when !Has(p, "Local") => "purr_ref ", // Another name of what it's handed: purrc sees to it (refs.h)
                    _ => "",
                };
                // An identity is a class in C#, which a method changes through any parameter: `mut` where it does, and
                // `in` where it reads it, so that it sees what is changed of the same object meanwhile
                if (IsIdentity(p.Type) && (p.RefKind == RefKind.None || p.RefKind == RefKind.In) && p.ContainingSymbol is IMethodSymbol owner
                    && facts.TryGetValue(owner.OriginalDefinition, out var learned) && learned.Aliases.TryGetValue(p, out var component))
                    modifier = component.Use == Access.Write ? "mut " : component.Use == Access.Read && HandedItself(learned) ? "in " : "";
                // So is one of the game's data classes: what the method changes of it is changed where the caller
                // keeps it (Lowerer.Data.Changed.cs)
                if (p.ContainingSymbol is IMethodSymbol native && !IsWorker(native) &&
                    (DataParameterChanged(p) || CollectionParameterChanged(p) || (IsNativeEntry(native) && NativeElement(p.Type) != null)))
                    modifier = "mut ";
                // ...and the component itself where the method reads and writes its fields, an Entity where it uses
                // it as a reference
                // (code kept in a collection is refused at the parameter, by its name: Identity.Events.Code)
                string type = IsIdentity(p.Type) && !IsReferenceParameter(p) ? ComponentName(p.Type)
                    : TypeOf(p, p.Type, CodeInCollection(p.Type) ? p.DeclaringSyntaxReferences.FirstOrDefault()?.GetSyntax() ?? at : at);
                list.Add(PassedAttributes(p) + modifier + (Has(p, "Local") ? "local " : "") + type + " " + p.Name + DefaultArgument(p));
                // ...and beside it its entity, where a method called on it uses that (Identity.Entities, Handed)
                if (IsIdentity(p.Type) && !IsReferenceParameter(p) && HandedParameter(p) is string entity)
                    list.Add(entity);
            }
            return string.Join(", ", list);
        }

        // A `ref` is the place it's handed: where that comes to hold another object, whoever puts it there, so does the
        // parameter. Any other `mut` is the object, where objects are shared (place in compiler/src/ast.h).
        string RefWord(IParameterSymbol p) => SayCopies && !p.Type.IsValueType && p.Type.SpecialType != SpecialType.System_String ? "mut purr_ref " : "mut ";

        string DefaultArgument(IParameterSymbol p)
        {
            // (After a parameter with a default there is one here too: what a call with no values hands it)
            if (p.IsParams && p.Ordinal > 0 && p.ContainingSymbol is IMethodSymbol before && before.Parameters[p.Ordinal - 1].HasExplicitDefaultValue)
                return " = []";
            if (!p.HasExplicitDefaultValue)
                return "";
            var syntax = p.DeclaringSyntaxReferences.FirstOrDefault()?.GetSyntax() as ParameterSyntax;
            return syntax?.Default != null ? " = " + Expression(syntax.Default.Value) : "";
        }

        string TypeParameters(IEnumerable<ITypeParameterSymbol> parameters, SyntaxNode at)
        {
            var list = parameters.Select(p => p.Name).ToList();
            return list.Count == 0 ? "" : "<" + string.Join(", ", list) + ">";
        }

        // C#'s constraints that say what Purr's do: `IComparable<T>` is `comparable`; `struct` says nothing in Purr.
        string Constraints(IEnumerable<ITypeParameterSymbol> parameters, SyntaxNode at)
        {
            var text = new StringBuilder();
            foreach (var p in parameters)
            {
                var words = new List<string>();
                foreach (var c in p.ConstraintTypes)
                {
                    if (c is INamedTypeSymbol n && n.Name == "IComparable" && n.ContainingNamespace?.ToDisplayString() == "System")
                        words.Add("comparable");
                    else
                        Report(p.Locations[0], "PCS0035", $"`{p.Name}` can't be constrained to {c.ToDisplayString()}. Only `where T : IComparable<T>` is supported in simulated code.");
                }
                if (words.Count > 0)
                    text.Append(" where ").Append(p.Name).Append(" : ").Append(string.Join(", ", words));
            }
            return text.ToString();
        }

        // ---- Bodies ----

        void Body(SyntaxNode syntax, int depth)
        {
            Analyze(syntax);
            Line(depth, "{");
            OnChangedPrelude(depth + 1);
            ChunkPrelude(depth + 1);
            TouchPrelude(depth + 1);
            ActivePrelude(syntax, depth + 1); // Whether a turn's copy runs, and a Start held back (Identity.Active)
            BufferPrelude(syntax, depth + 1); // The lists its NonAlloc queries fill (Unity.Physics.Buffers)
            SenderPrelude(syntax, depth + 1); // The object of whoever sent the command (Identity.Players)
            foreach (var captured in objectsTaken)
                Line(depth + 1, "mut var " + captured.Name + " = " + captured.Name + "Taken;"); // (Identity.Events.Lambdas)
            objectsTaken.Clear();
            // A parameter the code assigns to is a local that starts as what was passed, as it is in C#: the
            // parameter keeps its name (a call may name it), and the code reads and writes the local
            var copied = copiedParameters;
            copiedParameters = new List<IParameterSymbol>();
            foreach (var p in copied)
            {
                // (a `set`'s `value` is its own word there, which no local has)
                // (...nor where the set is a method of its own, which named it already: Property)
                bool handed = renamed.TryGetValue(p, out var given);
                string local = ChainName(handed ? "kept" : p.IsImplicitlyDeclared ? "given" : p.Name, syntax), from = handed ? given : p.Name;
                Line(depth + 1, "mut " + TypeName(p.Type, syntax) + " " + local + " = " + (workerBody != null ? Copied(from) : from) + ";");
                renamed[p] = local;
            }
            WholeBody(syntax, depth + 1, () => BodyOf(syntax, depth));
            foreach (var p in copied)
                renamed.Remove(p);
            Line(depth, "}");
        }

        void BodyOf(SyntaxNode syntax, int depth)
        {
            switch (syntax)
            {
                case BaseMethodDeclarationSyntax method when method.ExpressionBody != null:
                    if (code?.Consumed.Contains(method.ExpressionBody) == true)
                    {
                        LeftOut(method.ExpressionBody, AnotherName);
                        break;
                    }
                    bool returns = model.GetDeclaredSymbol(method) is IMethodSymbol m && !m.ReturnsVoid && !(IsTask(m.ReturnType, out var t) && t == null);
                    ExpressionBody(method.ExpressionBody.Expression, returns, depth + 1);
                    break;
                case BaseMethodDeclarationSyntax method when method.Body != null:
                    // A coroutine a name stops keeps its count of stops as it starts (Identity.Stops)
                    if (StopsKept(method.Body) is string count)
                        Line(depth + 1, count);
                    Statements(method.Body.Statements, depth + 1);
                    break;
                // A property's `get` or `set`: its `=>`, or its accessor
                case ArrowExpressionClauseSyntax arrow:
                    ExpressionBody(arrow.Expression, true, depth + 1);
                    break;
                case AccessorDeclarationSyntax accessor when accessor.ExpressionBody != null:
                    ExpressionBody(accessor.ExpressionBody.Expression, accessor.IsKind(SyntaxKind.GetAccessorDeclaration), depth + 1);
                    break;
                case AccessorDeclarationSyntax accessor when accessor.Body != null:
                    Statements(accessor.Body.Statements, depth + 1);
                    break;
                // A lambda subscribed to an event, as a function (Identity.Events.Lambdas)
                case AnonymousFunctionExpressionSyntax lambda when lambda.ExpressionBody != null:
                    // (a Func's, kept in a field, gives its value: Identity.Events.Code)
                    ExpressionBody(lambda.ExpressionBody, model.GetSymbolInfo(lambda).Symbol is IMethodSymbol gives && !gives.ReturnsVoid, depth + 1);
                    break;
                case AnonymousFunctionExpressionSyntax lambda when lambda.Block != null:
                    Statements(lambda.Block.Statements, depth + 1);
                    break;
            }
        }

        void ExpressionBody(ExpressionSyntax expression, bool returns, int depth)
        {
            owing.Add(expression);
            Told(expression, depth, () => ExpressionWritten(expression, returns, depth));
        }

        void ExpressionWritten(ExpressionSyntax expression, bool returns, int depth)
        {
            From(expression);
            if (returns && DataReturned(expression, depth)) // (Lowerer.Data.Changed.cs)
                return;
            if (returns)
                foreach (var said in AnglesLetGo(expression))
                    Beside(depth, said);
            if (returns && MaybeReturn(expression, depth))
                return;
            // `=> new int[n]`: an array made with its length (Lowerer.Arrays.cs)
            if (returns && ArrayReturned(expression, depth))
                return;
            if (returns)
            {
                // (with what goes before it, as a `return` statement's: Lowerer.Ahead.cs)
                var given = new List<string>();
                string returned = WithAhead(expression, given, () => Return(expression));
                foreach (var read in given)
                    Line(depth, read);
                Line(depth, returned);
            }
            else if (!GodotSpawnBody(expression, depth) && !ShownStatement(expression, depth) && !RaiseStatement(expression, depth) && !(code != null && registries.Count > 0 && IsRegistryKeeping(expression))
                && !(expression.Parent?.Parent is MethodDeclarationSyntax && KeepsAcrossScenes(expression, depth))
                && !LastSiblingBody(expression, depth)) // `=> transform.SetAsLastSibling()`, as the statements it is (Identity.Names)
                ExpressionStatement(expression, depth);
            if (!returns)
                LetAnglesGo(expression, depth, true);
        }

        // Whether a written place is reached through an identity (`enemy.health`, `shot.victim.armor`, `marked[0].aim.x`).
        bool ThroughIdentity(ExpressionSyntax target)
        {
            for (var e = Strip(target); e != null;)
            {
                if (e is MemberAccessExpressionSyntax access)
                {
                    // A wrapper property also changes the entity's component, not the parameter itself.
                    // Neither does what is written through its object: `at.transform.position += up` in a [Command]'s `GameObject at`.
                    if (model.GetTypeInfo(access.Expression).Type is INamedTypeSymbol type && type.TypeKind == TypeKind.Class && (IsComponentType(type) || IsEntityObject(type)))
                        return true;
                    e = Strip(access.Expression);
                }
                else if (e is ElementAccessExpressionSyntax element)
                {
                    e = Strip(element.Expression);
                }
                else
                {
                    break;
                }
            }
            return false;
        }

        // Which locals change after they're declared (`mut var`), which are another place's list, and which
        // parameters the code writes that Purr hands read-only.
        void Analyze(SyntaxNode body)
        {
            NamedRefused(body);
            FixedGiven(body); // (Lowerer.Arrays.cs)
            // What is changed of a copy (Lowerer.Collections.Shared.cs)
            ChangedCopies(body);
            if (!SayCopies) // (One object by two names is one object then: Lowerer.Sharing.cs)
            {
                // What the body does with the game's data classes that would make one object two values (Lowerer.Data.Changed.cs)
                DataBody(body);
                // A list handed, made where it is handed, to a method that changes it (Lowerer.Collections.Methods.cs)
                CollectionArguments(body);
                WorkedOutAfter(body); // (Lowerer.Data.Order.cs)
                SharedStores(body); // (Lowerer.Collections.Shared.cs)
                CopiedRows(body);
                PartsRefused(body);
                LoopsOverCopies(body); // (Lowerer.Collections.Given.cs)
                HandedStructs(body);
                HandedToWaiting(body); // (Lowerer.Collections.Waiting.cs)
            }
            foreach (var target in Writes(body))
            {
                // A field of an identity is the entity's, wherever the reference to it is kept: the name it is
                // reached through doesn't change
                if (ThroughIdentity(target))
                    continue;
                // ...and an asset's is the build's, which nothing writes: said where it is written (ScriptableObjects)
                if (ThroughAsset(target))
                    continue;
                var symbol = model.GetSymbolInfo(Root(target)).Symbol;
                if (symbol is ILocalSymbol)
                {
                    mutableLocals.Add(symbol);
                    // (`var same = xs; same[0] = 1;` writes xs)
                    if (!(Strip(target) is IdentifierNameSyntax) && RootOf(target) is ILocalSymbol under)
                        mutableLocals.Add(under);
                }
                // One of the game's data classes is changed through its parameter, which is `mut` for it
                else if (symbol is IParameterSymbol handed && handed.RefKind == RefKind.None && IsDataClass(handed.Type) && (IsHanded(target) || !(Strip(target) is IdentifierNameSyntax)))
                    continue;
                // ...and so is a list, the caller's own in C# (Lowerer.Collections.Methods.cs)
                else if (symbol is IParameterSymbol list && (CollectionParameterChanged(list) || IsUnityBuffer(list.Type)) && (IsHanded(target) || !(Strip(target) is IdentifierNameSyntax)))
                    continue;
                else if (symbol is IParameterSymbol p && p.RefKind == RefKind.None && !Same(p, entityParameter) && !asyncWritten.Contains(p) && !IsIdentity(p.Type))
                {
                    // A bound body passed by ref or out gets PCS0527 at the call. Suggesting ref here contradicts it.
                    if (target.Parent is ArgumentSyntax arg && (arg.RefKindKeyword.IsKind(SyntaxKind.RefKeyword) || arg.RefKindKeyword.IsKind(SyntaxKind.OutKeyword))
                        && IsKeptBody(p.Type) && HeldOf(target, code) is Held held && (held.Kind == Hold.Own || held.Kind == Hold.Lookup))
                        continue;
                    if (SaysNames(p.Type) || CopiedParameter(p, body))
                    {
                        if (!copiedParameters.Any(known => Same(known, p)))
                            copiedParameters.Add(p);
                    }
                    else if (IsShared(p.Type))
                        Report(target, "PCS0015", $"`{p.Name}` is read-only here. Take it as `ref {p.Type.ToDisplayString(SymbolDisplayFormat.MinimallyQualifiedFormat)} {p.Name}` to change the caller's, or change a copy: `var {p.Name}Copy = {(p.Type is IArrayTypeSymbol ? p.Name : IsBuilder(p.Type) ? CopyOf(p.Type, p.Name) : "new " + p.Type.ToDisplayString(SymbolDisplayFormat.MinimallyQualifiedFormat) + "(" + p.Name + ")")};`");
                    else
                        Report(target, "PCS0015", $"You can't assign to the parameter `{p.Name}` in simulated code. Use a local (`var {p.Name}Copy = {p.Name};`), or take it as `ref` to change the caller's.");
                }
                // A parameter that names an object, given another object: the reference is what every read of it
                // in the method is written from, so the one the method works on is a local the code names
                else if (symbol is IParameterSymbol named && named.RefKind == RefKind.None && IsIdentity(named.Type) && Strip(target) is IdentifierNameSyntax
                         && !Same(named, entityParameter) && (context == "function" || context == "method" || IsSenderObject(named)))
                {
                    Report(target, "PCS0015", $"You can't assign another `{named.Type.Name}` to the parameter `{named.Name}`. Use a local: `var current = {named.Name};`");
                }
            }
            // A struct component taken out of the entity is a copy in C#, which the entity never sees changed
            if (code != null && body == code.Code)
                foreach (var copy in code.CopyWrites)
                    Report(copy, "PCS0520", $"`{Root((ExpressionSyntax)copy)}` is a copy, so this change is lost. Get it with `if (TryGetComponent(out {CopySaid(copy)})) ...`, or write it back: `AddComponent({Root((ExpressionSyntax)copy)});`");
            // A local whose struct a call changes is changed too.
            foreach (var call in body.Under<InvocationExpressionSyntax>())
            {
                if (!(CalledWithin(call) is ExpressionSyntax access) || !(model.GetSymbolInfo(call).Symbol is IMethodSymbol m) || !Changes(m, access))
                    continue;
                var root = model.GetSymbolInfo(Root(access)).Symbol;
                if (root is ILocalSymbol local)
                {
                    mutableLocals.Add(local);
                    if (RootOf(access) is ILocalSymbol under)
                        mutableLocals.Add(under);
                }
                // ...and so is a parameter's, which is the method's own copy in C# (`v.Normalize()`)
                else if (root is IParameterSymbol { RefKind: RefKind.None } handed && !Same(handed, entityParameter) && ValueAll(access))
                {
                    if (!CopiedParameter(handed, body))
                        Report(access, "PCS0015", $"`{Short(call)}` changes a copy of `{handed.Name}`, so the change is lost. Use a local (`var {handed.Name}Copy = {handed.Name};`), or take it as `ref` to change the caller's.");
                    else if (!copiedParameters.Any(known => Same(known, handed)))
                        copiedParameters.Add(handed);
                }
                // ...and what a list in it is given: the struct is a copy, whose list is the caller's
                else if (SayCopies && root is IParameterSymbol { RefKind: RefKind.None, Type: { IsValueType: true } } holds && !Same(holds, entityParameter) && Strip(access) is MemberAccessExpressionSyntax)
                {
                    if (!copiedParameters.Any(known => Same(known, holds)))
                        copiedParameters.Add(holds);
                }
            }
        }

        // Whether a place is a value in a value all the way to its root, with no object or list on the way
        bool ValueAll(ExpressionSyntax place)
        {
            for (place = Strip(place); ; place = Strip(((MemberAccessExpressionSyntax)place).Expression))
            {
                if (model.GetTypeInfo(place).Type is not { IsValueType: true })
                    return false;
                if (!(place is MemberAccessExpressionSyntax))
                    return place is IdentifierNameSyntax;
            }
        }

        // `Armor armor` of a struct taken out of the entity, as TryGetComponent names it
        string CopySaid(SyntaxNode copy)
        {
            var root = Root((ExpressionSyntax)copy);
            string type = model.GetTypeInfo(root).Type?.Name ?? "Component";
            return type + " " + (root is IdentifierNameSyntax local ? local.Identifier.ValueText : char.ToLowerInvariant(type[0]) + type.Substring(1));
        }

        // Whether a parameter the code assigns to is copied into a local (`Body`): a method's own, in code other code
        // calls, that holds a value. What the simulation hands a method it runs (a component, an event) is refused,
        // as the change would be lost; a list is the caller's own in C#, which a copy would not be.
        bool CopiedParameter(IParameterSymbol p, SyntaxNode body) =>
            (context == "function" || context == "method") && p.ContainingSymbol is IMethodSymbol owner
            && owner.DeclaringSyntaxReferences.Any(r => r.GetSyntax() == body)
            && !IsShared(p.Type) && !IsPurr(p.Type, "Query") && !IsPurr(p.Type, "World");

        // Whether calling `method` on a value changes it: a list's or a map's changes, or a struct's method that writes its fields.
        // `on`, where given, is the value it is called on (read with `m`, or the model): a UnityEvent no simulated code
        // listens to keeps no list, so its `RemoveAllListeners()` changes nothing.
        bool Changes(IMethodSymbol method, ExpressionSyntax on = null, CachedModel m = null)
        {
            if (method.IsStatic)
                return false;
            // (`Slot<int>`'s method writes the fields its declaration has, `Slot<T>`'s)
            var owner = method.ContainingType.OriginalDefinition;
            if (owner.ContainingNamespace?.ToDisplayString() == "System.Collections.Generic" || IsCollection(owner, "List"))
                return method.Name is "Add" or "Insert" or "RemoveAt" or "Remove" or "Clear" or "Sort" or "Reverse" or "TryAdd"
                    or "AddRange" or "RemoveAll" or "RemoveRange" or "InsertRange" or "UnionWith" or "ExceptWith" or "IntersectWith" or "RemoveWhere" or "SymmetricExceptWith"
                    or "Enqueue" or "Dequeue" or "TryDequeue" or "Push" or "Pop" or "TryPop";
            // A StringBuilder is text that grows (Lowerer.Text.cs)
            if (IsBuilder(owner))
                return method.Name.StartsWith("Append", StringComparison.Ordinal) || method.Name is "Clear" or "Insert" or "Remove" or "Replace";
            // A generator rolls by stepping its state; a grid's Clear and a list's Resize change them
            if (IsPurr(owner, "Random"))
                return method.Name.StartsWith("Next", StringComparison.Ordinal);
            if ((IsPurr(owner, "Grid2") || IsPurr(owner, "Grid3")) && method.Name == "Clear")
                return true;
            if (IsPurr(owner, "Audience") && method.Name is "Add" or "Remove")
                return true;
            if (IsPurr(owner, "Visibility") && method.Name is "Set" or "Reset")
                return true;
            if (ChangesGeometryMesh(method))
                return true;
            if (ChangesNavigationNavMesh(method))
                return true;
            // Unity's vectors and rotations changed where they are: `velocity.Normalize()`, `scale.Set(1, 2, 3)`
            if (IsUnity(owner) && owner.TypeKind == TypeKind.Struct && method.ReturnsVoid
                && (method.Name is "Set" or "Normalize" or "Scale" or "Clamp" or "SetLookRotation" or "SetFromToRotation"))
                return true;
            // A ContactFilter2D's SetLayerMask, SetNormalAngle and the like (Unity.Physics2D.Filters)
            if (ChangesContactFilter2D(method))
                return true;
            // ...and a BoundsInt's SetMinMax (Unity.Tilemaps)
            if (ChangesBlock(method))
                return true;
            if (method.IsExtensionMethod && method.Name == "Resize")
                return true;
            // A UnityEvent's listeners, where the simulation's code subscribes to one: its list (Identity.Events)
            if (heard.Count > 0 && InUnity(owner) && owner.Name.StartsWith("UnityEvent", StringComparison.Ordinal) && method.Name is "AddListener" or "RemoveListener" or "RemoveAllListeners")
                return on == null || HeardOf(on, m ?? model) != null;
            // A method of a closed hierarchy's changes it where any body it may run does (Lowerer.Values.Hierarchy.cs)
            if (KeptFamily(owner) is Family family)
                return FamilyMethodWrites(family, method, viaBase: false);
            if (method.DeclaringSyntaxReferences.FirstOrDefault()?.GetSyntax() is MethodDeclarationSyntax syntax && (owner.TypeKind == TypeKind.Struct || IsDataClass(owner)))
            {
                var saved = model;
                model = ModelOf(syntax);
                bool writes = WritesOwnFields(syntax, owner);
                model = saved;
                return writes;
            }
            return false;
        }

        // Every place the code writes: assigned, incremented, passed by ref or out (each place of a tuple assigned to,
        // and the place a `ref` local names: Written, Lowerer.Forms.cs). `into`, where given, is what is looked inside.
        // `asked`: the arguments whose writes are wanted, asked before their call is bound; all where null.
        IEnumerable<ExpressionSyntax> Writes(SyntaxNode body, Func<ArgumentSyntax, bool> asked = null) =>
            Writes(body.UnderOf<AssignmentExpressionSyntax, PrefixUnaryExpressionSyntax, PostfixUnaryExpressionSyntax, ArgumentSyntax>(), asked);

        IEnumerable<ExpressionSyntax> Writes(IEnumerable<SyntaxNode> nodes, Func<ArgumentSyntax, bool> asked = null)
        {
            foreach (var node in nodes)
            {
                switch (node)
                {
                    case AssignmentExpressionSyntax a when !SetsMember(a):
                        foreach (var place in Written(a.Left)) yield return place;
                        break;
                    case PrefixUnaryExpressionSyntax u when u.IsKind(SyntaxKind.PreIncrementExpression) || u.IsKind(SyntaxKind.PreDecrementExpression):
                        foreach (var place in Written(u.Operand)) yield return place;
                        break;
                    case PostfixUnaryExpressionSyntax u when u.IsKind(SyntaxKind.PostIncrementExpression) || u.IsKind(SyntaxKind.PostDecrementExpression):
                        foreach (var place in Written(u.Operand)) yield return place;
                        break;
                    // `in` hands a value over to be read (IsWritten): `ref` and `out` are what write
                    case ArgumentSyntax arg when !arg.RefKindKeyword.IsKind(SyntaxKind.None) && !arg.RefKindKeyword.IsKind(SyntaxKind.InKeyword)
                                                 && arg.Expression is not DeclarationExpressionSyntax:
                        foreach (var place in Written(arg.Expression)) yield return place;
                        break;
                    case ArgumentSyntax arg when asked != null && !asked(arg):
                        break;
                    // One of the game's data classes handed to a method that changes it (Lowerer.Data.Changed.cs)
                    case ArgumentSyntax arg when DataArgumentChanged(arg):
                        foreach (var place in Written(arg.Expression)) yield return place;
                        break;
                    // A list handed to a method that changes it, an array a list's CopyTo writes (Lowerer.Collections.Methods.cs)
                    case ArgumentSyntax arg when CollectionArgumentChanged(arg):
                        foreach (var place in Written(arg.Expression)) yield return place;
                        break;
                    case ArgumentSyntax arg when NavigationArgumentChanged(arg):
                        foreach (var place in Written(arg.Expression)) yield return place;
                        break;
                }
            }
        }

        ExpressionSyntax Root(ExpressionSyntax e)
        {
            while (true)
            {
                switch (e)
                {
                    case CastExpressionSyntax cast when ObjectOf(cast) != cast: e = ObjectOf(cast); continue;
                    case MemberAccessExpressionSyntax m: e = m.Expression; continue;
                    case ElementAccessExpressionSyntax el: e = el.Expression; continue;
                    case ParenthesizedExpressionSyntax p: e = p.Expression; continue;
                    case MemberBindingExpressionSyntax asked when SayCopies && AskedOf(asked) is ExpressionSyntax on: e = on; continue; // `held?.nums`
                    default: return e;
                }
            }
        }

        bool Reads(SyntaxNode body, IParameterSymbol parameter) =>
            body.Under<IdentifierNameSyntax>().Any(id => Same(model.GetSymbolInfo(id).Symbol, parameter));

        static string Capitalize(string s) => s.Length == 0 ? s : char.ToUpperInvariant(s[0]) + s.Substring(1);
    }
}
