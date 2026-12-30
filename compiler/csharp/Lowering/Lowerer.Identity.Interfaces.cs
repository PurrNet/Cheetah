// Interfaces on simulated classes: `interface IDamageable { void TakeDamage(int amount); int Health { get; } }` that
// the game's identities implement, and nothing else. A value of the interface is the entity (Purr's plain `Entity`): a
// field, a local, a parameter, what `x.GetComponent<IDamageable>()` gives and TryGetComponent's `out`. Whether it names
// one is whether the entity has a component of a class that implements the interface; a call or a property read through
// it goes through a function that tests the entity for each such class (and for the classes under them that override),
// as a call through a reference to a class with classes under it does (Identity.Inherit), so what it reads and changes
// is what any of those bodies reads and changes, of entities of their class.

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
        // ---- Which interfaces ----

        sealed class Implemented
        {
            public readonly List<INamedTypeSymbol> Simulated = new List<INamedTypeSymbol>();   // The topmost identities, in the files' order
            public readonly List<INamedTypeSymbol> Plain = new List<INamedTypeSymbol>();       // Every other class or struct
        }

        Dictionary<INamedTypeSymbol, Implemented> interfaces;

        // Each interface of the game's, with the types of the game's that implement it.
        Dictionary<INamedTypeSymbol, Implemented> Interfaces
        {
            get
            {
                if (interfaces != null)
                    return interfaces;
                interfaces = new Dictionary<INamedTypeSymbol, Implemented>(SymbolEqualityComparer.Default);
                var seen = new HashSet<INamedTypeSymbol>(SymbolEqualityComparer.Default);
                foreach (var tree in GameTrees())
                {
                    var m = ModelOf(tree);
                    foreach (var declared in tree.Declared<TypeDeclarationSyntax>())
                    {
                        if (!(m.GetDeclaredSymbol(declared) is INamedTypeSymbol type) || type.TypeKind == TypeKind.Interface || !seen.Add(type))
                            continue;
                        foreach (var i in type.AllInterfaces)
                        {
                            var of = i.OriginalDefinition;
                            if (!IsGamesInterface(of))
                                continue;
                            if (!interfaces.TryGetValue(of, out var implemented))
                                interfaces[of] = implemented = new Implemented();
                            if (!IsIdentity(type))
                                implemented.Plain.Add(type);
                            // A class under one that implements it implements it with it
                            else if (!(type.BaseType is INamedTypeSymbol above && above.AllInterfaces.Any(a => Same(a.OriginalDefinition, of))))
                                implemented.Simulated.Add(type);
                        }
                    }
                }
                return interfaces;
            }
        }

        static bool IsGamesInterface(INamedTypeSymbol type) =>
            type != null && type.TypeKind == TypeKind.Interface && type.DeclaringSyntaxReferences.Length > 0 && !IsMarker(type) && !IsMarked(type) && !IsGenerated(type);

        // An interface the simulation's code reaches through: the game's own, implemented by identities and by nothing
        // else.
        bool IsSimulatedInterface(ITypeSymbol type) =>
            type is INamedTypeSymbol named && named.TypeKind == TypeKind.Interface && !named.IsGenericType && Interfaces.TryGetValue(named.OriginalDefinition, out var implemented)
            && implemented.Simulated.Count > 0 && implemented.Plain.Count == 0;

        List<INamedTypeSymbol> Implementers(INamedTypeSymbol type) => Interfaces[type.OriginalDefinition].Simulated;

        // Every class an entity of which may be reached through the interface: the implementers and the classes under them.
        IEnumerable<INamedTypeSymbol> ImplementingClasses(INamedTypeSymbol type) => Implementers(type).SelectMany(Subtree);

        static ISymbol ImplementationOf(INamedTypeSymbol type, ISymbol member) => type.FindImplementationForInterfaceMember(member)?.OriginalDefinition;

        // An interface of the game's the simulation can't reach through, and what to write instead. Null where it can.
        string InterfaceAdvice(INamedTypeSymbol type)
        {
            if (type == null || !IsGamesInterface(type.OriginalDefinition) || IsSimulatedInterface(type))
                return null;
            Interfaces.TryGetValue(type.OriginalDefinition, out var implemented);
            if (type.IsGenericType && implemented != null && implemented.Simulated.Count > 0)
                return $"`{Describe(type)}` is a generic interface, which simulated code can't use. Declare one for each type, like `interface {type.Name}Of{Capitalize(type.TypeArguments.FirstOrDefault()?.ToDisplayString(SymbolDisplayFormat.MinimallyQualifiedFormat) ?? "")}`.";
            if (implemented == null || implemented.Plain.Count == 0 && implemented.Simulated.Count == 0)
                return $"No class implements `{type.Name}`, so simulated code can't use it. Add it to a class: `public {(IsGodotHost ? "partial " : "")}class Crate : SimulatedIdentity, {type.Name}`.";
            // A ScriptableObject's class is the build's data (Lowerer.ScriptableObjects): its assets are read through a
            // field of that class, as rows of it alone, and never through an interface
            var assets = implemented.Plain.Where(IsAssetClass).ToList();
            var plain = implemented.Plain.Where(t => !IsAssetClass(t)).ToList();
            string held = assets.Count == 0 ? null : $" {Listed(assets)} {(assets.Count == 1 ? "is a ScriptableObject" : "are ScriptableObjects")}. Use {(assets.Count == 1 ? "it" : "each")} by its class instead: `public {assets[0].Name} {Camel(assets[0].Name)};`.";
            if (implemented.Simulated.Count == 0)
            {
                if (plain.Count == 0)
                    return $"`{type.Name}` is only implemented by ScriptableObjects, which simulated code can't reach through an interface." + held;
                return $"`{type.Name}` can't be used in simulated code, because {Listed(plain)} {(plain.Count == 1 ? "isn't a SimulatedIdentity" : "aren't SimulatedIdentity classes")}. Derive {(plain.Count == 1 ? "it" : "them")} from SimulatedIdentity, or make {(plain.Count == 1 ? "it a struct and use that type" : "them structs and use those types")}." + held;
            }
            return $"`{type.Name}` can't be used in simulated code, because {Listed(implemented.Plain)} also implement{(implemented.Plain.Count == 1 ? "s" : "")} it and {(implemented.Plain.Count == 1 ? "isn't a SimulatedIdentity" : "aren't SimulatedIdentity classes")}. "
                + (plain.Count > 0 ? $"Derive {Listed(plain)} from SimulatedIdentity, or give" : "Give") + $" {Listed(implemented.Simulated)} an interface of {(implemented.Simulated.Count == 1 ? "its" : "their")} own." + held;
        }

        // The same of a component asked for by such an interface, `GetComponent<IDamageable>()`, and of the local that holds what
        // was found: null for every other expression.
        string AskedInterfaceAdvice(ExpressionSyntax e, CachedModel m)
        {
            SyntaxNode asks = Strip(e);
            if (asks is IdentifierNameSyntax && m.GetSymbolInfo(asks).Symbol is ILocalSymbol { Type: { TypeKind: TypeKind.Interface } } local)
                asks = local.DeclaringSyntaxReferences.FirstOrDefault()?.GetSyntax() switch
                {
                    VariableDeclaratorSyntax { Initializer: { Value: var value } } => Strip(value),
                    ForEachStatementSyntax loop => Strip(loop.Expression),
                    SingleVariableDesignationSyntax { Parent: DeclarationExpressionSyntax found } => found,
                    _ => null,
                };
            if (asks is DeclarationExpressionSyntax { Parent: ArgumentSyntax { Parent: { Parent: var takes } } })
                asks = takes;
            return asks is InvocationExpressionSyntax && m.GetSymbolInfo(asks).Symbol is IMethodSymbol { TypeArguments: { Length: 1 } types } method
                && types[0].TypeKind == TypeKind.Interface && (method.Name == "TryGetComponent" || method.Name.StartsWith("GetComponent", StringComparison.Ordinal))
                ? InterfaceAdvice(types[0] as INamedTypeSymbol) : null;
        }

        static string Listed(IEnumerable<INamedTypeSymbol> types)
        {
            var names = types.Select(t => "`" + t.Name + "`").ToList();
            return names.Count <= 1 ? names.FirstOrDefault() ?? "" : string.Join(", ", names.Take(names.Count - 1)) + " and " + names[names.Count - 1];
        }

        // A value of the interface is Purr's plain `Entity` (Lowerer.Types).
        string SelfOf(INamedTypeSymbol type) => type.TypeKind == TypeKind.Interface ? "Entity" : "Entity<" + ComponentName(type) + ">";

        HashSet<INamedTypeSymbol> reachedInterfaces;

        // The interfaces the game's code names as a type (a field, a local, a parameter, `GetComponent<IDamageable>()`,
        // `is`), and not only in a class's list of what it implements: what an entity is reached through.
        HashSet<INamedTypeSymbol> ReachedInterfaces
        {
            get
            {
                if (reachedInterfaces != null)
                    return reachedInterfaces;
                reachedInterfaces = new HashSet<INamedTypeSymbol>(SymbolEqualityComparer.Default);
                var names = new HashSet<string>(Interfaces.Keys.Where(IsSimulatedInterface).Select(i => i.Name), StringComparer.Ordinal);
                if (names.Count == 0)
                    return reachedInterfaces;
                foreach (var tree in GameTrees(names))
                {
                    var m = ModelOf(tree);
                    foreach (var name in tree.All<SimpleNameSyntax>())
                        if (names.Contains(name.Identifier.ValueText) && !name.Ancestors().Any(a => a is BaseListSyntax) && m.GetSymbolInfo(name).Symbol is INamedTypeSymbol named
                            && IsSimulatedInterface(named))
                            reachedInterfaces.Add(named.OriginalDefinition);
                }
                return reachedInterfaces;
            }
        }

        // The JSON of the interfaces a class implements (its own and its bases') that the code reaches entities through,
        // for Unity's side: a field of one names an object with such a class, and an object with two such classes
        // is refused at the bake. Nothing where it has none, so a game without interfaces has the facts it had.
        string InterfacesKey(INamedTypeSymbol symbol)
        {
            var names = symbol.AllInterfaces.Select(i => i.OriginalDefinition).Where(i => IsSimulatedInterface(i) && ReachedInterfaces.Contains(i))
                .Select(i => Qualified(i)).Distinct().OrderBy(n => n, StringComparer.Ordinal).ToList();
            return names.Count == 0 ? "" : "      \"interfaces\": [" + string.Join(", ", names.Select(Json)) + "],\n";
        }

        // The field Unity saves a field typed by an interface in (IHittable mark, or List<IHittable>), which it doesn't
        // save itself: <mark>k__BackingField, of SimulatedIdentity, which the post-processor adds (IdentityWeaver.Save)
        // and shows under the field's own name. Null for every other field, and for one Unity wouldn't save as written.
        string SavedThrough(FieldRecord field)
        {
            if (field.Kind != "state" || !(field.Member is IFieldSymbol member) || !Serialized(member, null))
                return null;
            var face = field.Type is INamedTypeSymbol list && list.Name == "List" && list.TypeArguments.Length == 1
                && list.ContainingNamespace?.ToDisplayString() == "System.Collections.Generic" ? list.TypeArguments[0] : field.Type;
            return IsSimulatedInterface(face) ? "<" + member.Name + ">k__BackingField" : null;
        }

        // An entity of two classes that implement an interface the code reaches through would be both, and a call
        // through it runs one class's: C# would pick by the components' order on the object, which the simulation
        // doesn't keep. Refused where the code makes one (a Spawn, AddComponent), and at the bake for an object.
        string BothImplement(SyntaxNode at, IEnumerable<INamedTypeSymbol> classes, string doing)
        {
            if (Interfaces.Count == 0)
                return null;
            var list = classes.ToList();
            foreach (var type in ReachedInterfaces)
            {
                var both = Implementers(type).Where(top => list.Any(c => IsUnder(c, top))).ToList();
                if (both.Count < 2)
                    continue;
                return RefuseAt(at, "PCS0505", $"This {doing}, and {Listed(both)} both implement `{type.Name}`, so a call through it could reach either. Put them on separate entities, or remove `{type.Name}` from all but one.");
            }
            return null;
        }

        // ---- What the facts are told ----

        // Facts.Call's: a call of the interface's method through a value of it may run the method of any class that
        // implements it, which is learned and is the simulation's where the call is (Identity.Inherit, open calls).
        bool InterfaceSite(CallSite site, ExpressionSyntax receiver)
        {
            var member = site.Callee;
            if (member.IsStatic || receiver == null || !IsSimulatedInterface(member.ContainingType))
                return false;
            site.Through = receiver;
            openSites[site] = Implementations(member).ToList();
            return true;
        }

        IEnumerable<IMethodSymbol> Implementations(IMethodSymbol member) =>
            ImplementingClasses(member.ContainingType).Select(c => ImplementationOf(c, member) as IMethodSymbol)
                .Where(m => m != null && !m.IsAbstract && IsIdentity(m.ContainingType)).Distinct<IMethodSymbol>(SymbolEqualityComparer.Default);

        // PropertiesNamed': the properties a read of the interface's may give.
        IPropertySymbol[] InterfaceProperties(IPropertySymbol member) =>
            member.IsStatic || !IsSimulatedInterface(member.ContainingType) ? Array.Empty<IPropertySymbol>()
                : ImplementingClasses(member.ContainingType).Select(c => ImplementationOf(c, member) as IPropertySymbol).Where(p => p != null && IsIdentity(p.ContainingType))
                    .Distinct<IPropertySymbol>(SymbolEqualityComparer.Default).ToArray();

        // ReachTargets': what a body run through the interface reads and changes of its entity is that class's
        // components, through the World.
        Held InterfaceHeld(CallSite site, IMethodSymbol target, Facts f) =>
            site.Through != null && IsSimulatedInterface(f.Model.GetTypeInfo(Strip(site.Through)).Type) && IsIdentity(target.ContainingType)
                ? new Held { Kind = Hold.Reference, Type = target.ContainingType, Entity = site.Through }
                : null;

        // References': a test against null, a property read through it, which ask the World.
        bool InterfaceAsks(ExpressionSyntax node, Facts f)
        {
            var m = f.Model;
            switch (node)
            {
                case BinaryExpressionSyntax b when (b.IsKind(SyntaxKind.EqualsExpression) || b.IsKind(SyntaxKind.NotEqualsExpression)) && NamesNone(b.Left) != NamesNone(b.Right):
                    return IsSimulatedInterface(m.GetTypeInfo(Strip(NamesNone(b.Right) ? b.Left : b.Right)).Type);
                case IsPatternExpressionSyntax pattern:
                    return IsSimulatedInterface(m.GetTypeInfo(Strip(pattern.Expression)).Type);
                case BinaryExpressionSyntax tested when tested.IsKind(SyntaxKind.IsExpression):
                    return IsSimulatedInterface(m.GetTypeInfo(Strip(tested.Left)).Type)
                        || IsSimulatedInterface(m.GetTypeInfo(tested.Right).Type) && HeldOf(tested.Left, f)?.Kind == Hold.Reference;
                case ConditionalAccessExpressionSyntax conditional:
                    return IsSimulatedInterface(m.GetTypeInfo(Strip(conditional.Expression)).Type);
                case MemberAccessExpressionSyntax access:
                    return m.GetSymbolInfo(access).Symbol is IPropertySymbol property && !property.IsStatic && IsSimulatedInterface(property.ContainingType);
                case MemberBindingExpressionSyntax binding:
                    return m.GetSymbolInfo(binding).Symbol is IPropertySymbol bound && !bound.IsStatic && IsSimulatedInterface(bound.ContainingType);
            }
            return false;
        }

        // ---- The entity a value of the interface names ----

        // As Purr: what `x.GetComponent<IDamageable>()` gives is `x`'s entity, and so is TryGetComponent's `out`; a
        // field, a local or a parameter of the interface is an `Entity` as it lowers.
        string InterfaceEntity(ExpressionSyntax e)
        {
            e = Strip(e);
            if (e is InvocationExpressionSyntax call && model.GetSymbolInfo(call).Symbol is IMethodSymbol method && ApiOf(method) == Api.GetComponent)
                return code == null || ReceiverOf(call) == null || SelfEntity(ReceiverOf(call), code)
                    ? OwnInterface(call, (INamedTypeSymbol)method.TypeArguments[0], method.Name)
                    : OtherComponent(call, method, Api.GetComponent, ReceiverOf(call), method.TypeArguments[0]);
            return Plain(e);
        }

        // `x.GetComponent<IDamageable>()`, `x.TryGetComponent(out IDamageable d)`, `x.HasComponent<IDamageable>()`
        // of another entity: the entity, and whether it has a class that implements the interface.
        string InterfaceComponent(InvocationExpressionSyntax call, IMethodSymbol method, Api api, ExpressionSyntax receiver, INamedTypeSymbol type)
        {
            if (PreviousOf(receiver, code))
                return RefuseAt(call, "PCS0528", $"`{receiver}` is the entity as the tick started, which has no `{type.Name}`. Use the current entity: `{(receiver is InvocationExpressionSyntax prev && prev.Expression is MemberAccessExpressionSyntax now ? now.Expression.ToString() : "target")}.{method.Name}<{type.Name}>()`.");
            string entity = EntityText(receiver);
            switch (api)
            {
                case Api.GetComponent:
                    return entity;
                case Api.TryGetComponent:
                    if (!(call.ArgumentList.Arguments.Last().Expression is DeclarationExpressionSyntax))
                        return RefuseAt(call, "PCS0504", $"Declare the variable in the call: `TryGetComponent(out {type.Name} {char.ToLowerInvariant(type.Name[1]) + type.Name.Substring(2)})`.");
                    if (Tried(call, receiver, call.ArgumentList.Arguments.Last(), entity, "Entity") is (string First, string Name) kept)
                        return KeptTest(kept, InterfaceHas(type) + "(" + kept.Name + ", " + TheWorld(call) + ")", false, call);
                    break;
            }
            return InterfaceHas(type) + "(" + entity + ", " + TheWorld(call) + ")";
        }

        // The same of the code's own entity: its class is known where it's compiled.
        string OwnInterface(SyntaxNode at, INamedTypeSymbol type, string call)
        {
            var mine = code?.Identity;
            if (mine != null && mine.AllInterfaces.Any(i => Same(i.OriginalDefinition, type.OriginalDefinition)))
            {
                string member = type.GetMembers().FirstOrDefault(m => !m.IsStatic && (m is IMethodSymbol method && method.MethodKind == MethodKind.Ordinary || m is IPropertySymbol))?.Name ?? "Member";
                return RefuseAt(at, "PCS0504", $"This entity is already {An(type.Name)}. Use its own members (`{member}`, not `{call}<{type.Name}>().{member}`), or pass `this`.");
            }
            return RefuseAt(at, "PCS0504", $"`{call}<{type.Name}>()` can't search its own entity{(mine == null ? "" : $", and `{mine.Name}` doesn't implement `{type.Name}`")}. Ask for the class that does: `{call}<{Implementers(type)[0].Name}>()`.");
        }

        // `d != null`: whether the entity has a class that implements the interface.
        string InterfaceThere(ExpressionSyntax e, bool present)
        {
            if (!IsSimulatedInterface(model.GetTypeInfo(Strip(e)).Type))
                return null;
            string has = InterfaceHas((INamedTypeSymbol)model.GetTypeInfo(Strip(e)).Type) + "(" + EntityText(e) + ", " + TheWorld(e) + ")";
            return present ? has : "!" + has;
        }

        // ---- `is` and `as` ----

        // `d is Crate c`, `target is IDamageable d`, `d is not IUsable`: whether the entity has the class, or a class
        // that implements the interface. Null where it's no such test.
        string InterfacePattern(IsPatternExpressionSyntax pattern)
        {
            if (code == null)
                return null;
            bool negated = pattern.Pattern is UnaryPatternSyntax not && not.IsKind(SyntaxKind.NotPattern);
            var inner = negated ? ((UnaryPatternSyntax)pattern.Pattern).Pattern : pattern.Pattern;
            if (!(ClassOf(inner, model) is INamedTypeSymbol tested))
                return null;
            ILocalSymbol named = null;
            if (inner is DeclarationPatternSyntax declared)
            {
                if (negated || !(declared.Designation is SingleVariableDesignationSyntax || declared.Designation is DiscardDesignationSyntax))
                    return null;
                named = declared.Designation is SingleVariableDesignationSyntax single ? model.GetDeclaredSymbol(single) as ILocalSymbol : null;
            }
            return InterfaceTest(pattern, pattern.Expression, tested, named, negated);
        }

        // `d is Crate`, and `d as Crate`, `unit as IDamageable`: the entity said to be of the class (which a test against
        // null then asks), or the entity as it is.
        string InterfaceAs(BinaryExpressionSyntax b)
        {
            if (code == null || !(model.GetTypeInfo(b.Right).Type is INamedTypeSymbol tested))
                return null;
            if (b.IsKind(SyntaxKind.IsExpression))
                return InterfaceTest(b, b.Left, tested, null, false);
            if (!Between(model.GetTypeInfo(b.Left).Type, tested, out bool fromInterface))
                return null;
            if (!fromInterface && HeldOf(b.Left, code) is Held own && (own.Kind == Hold.Own || own.Kind == Hold.Lookup))
                return OwnClassTest(b, tested);
            string entity = EntityText(b.Left);
            return IsIdentity(tested) ? "Entity<" + ComponentName(tested) + ">(" + entity + ")" : entity;
        }

        // A test from an interface to a class or another interface, or from a class to an interface. SimulatedIdentity
        // names an entity of any class, as a value of an interface does, and so does Godot's own node (`touched.Other`,
        // a `Node3D`)
        bool Between(ITypeSymbol from, INamedTypeSymbol tested, out bool fromInterface)
        {
            fromInterface = IsSimulatedInterface(from) || IsIdentityBase(from) || IsGodotEntityNode(from) && IsSimulatedInterface(tested);
            return fromInterface && (IsIdentity(tested) || IsSimulatedInterface(tested)) || IsSimulatedInterface(tested) && IsIdentity(from);
        }

        string InterfaceTest(SyntaxNode at, ExpressionSyntax e, INamedTypeSymbol tested, ILocalSymbol named, bool negated)
        {
            var from = model.GetTypeInfo(e).Type;
            if (!Between(from, tested, out bool fromInterface))
                return null;
            if (!fromInterface)
            {
                if (!(HeldOf(e, code) is Held held))
                    return null;
                if (held.Kind == Hold.Own || held.Kind == Hold.Lookup)
                    return OwnClassTest(at, tested);
                if (held.Previous)
                    return RefuseAt(at, "PCS0528", $"`{e}` is the entity as the tick started, whose class can't be tested. Test the current entity: `{(e is InvocationExpressionSyntax prev && prev.Expression is MemberAccessExpressionSyntax now ? now.Expression.ToString() : "target")} is {tested.Name}`.");
            }
            string entity = EntityText(e);
            bool toInterface = IsSimulatedInterface(tested);
            (string First, string Name)? kept = null;
            if (named != null)
            {
                string said = toInterface ? entity : "Entity<" + ComponentName(tested) + ">(" + entity + ")";
                kept = NameKept(at, e, named, said, toInterface ? "Entity" : null);
                entity = kept.Value.Name;
            }
            // A class that implements the interface: whether there is one
            if (!fromInterface && from.AllInterfaces.Any(i => Same(i.OriginalDefinition, tested.OriginalDefinition)))
                return kept == null ? IsThere(e, !negated) : KeptTest(kept, TheWorld(at) + ".Has<" + ComponentName((INamedTypeSymbol)from) + ">(" + entity + ")", negated, at);
            string has = toInterface ? InterfaceHas(tested) + "(" + entity + ", " + TheWorld(at) + ")" : TheWorld(at) + ".Has<" + ComponentName(tested) + ">(" + entity + ")";
            return KeptTest(kept, has, negated, at);
        }

        // ---- Calls and properties through it ----

        // `d.TakeDamage(1)`: the method of the entity's class, through a function that tests the entity.
        string InterfaceCall(InvocationExpressionSyntax call, IMethodSymbol method, IMethodSymbol member, ExpressionSyntax receiver)
        {
            var type = member.ContainingType;
            if (code == null)
                return RefuseAt(call, "PCS0521", $"`{member.Name}` is called through `{type.Name}`, which needs an entity. Call it from a method of a simulated class.");
            if (receiver == null)
                return RefuseAt(call, "PCS0513", $"`{member.Name}` needs {An(type.Name)} to call it on, like `target.{member.Name}(...)`.");
            if (ImplementationRefused(call, type, member) is string refused)
                return refused;
            var d = InterfaceDispatcherOf(member);
            MovedThrough(call, d, member.Name, receiver, false);
            return CalledAt(Dispatched(d) + "(" + string.Join(", ", CallArguments(call, method, d)) + ")", EntityText(receiver), call);
        }

        // `d.Health`: the property of the entity's class.
        string InterfaceProperty(MemberAccessExpressionSyntax m, IPropertySymbol member)
        {
            var type = member.ContainingType;
            if (IsChanged(m))
                return RefuseAt(m, "PCS0522", $"`{member.Name}` can't be set through `{type.Name}`. Add a method to the interface and call that: `void Set{member.Name}({Describe(member.Type)} value)`.");
            if (member.GetMethod == null)
                return RefuseAt(m, "PCS0522", $"`{member.Name}` can't be read, because it has no `get`. Add one.");
            if (ImplementationRefused(m, type, member) is string refused)
                return refused;
            // (one that is a function for some class is picked as a method is: Identity.Inherit)
            if (PickedAsMethod(m, InterfaceCases(member), out var unread))
                return unread ?? CalledAt(Dispatched(InterfaceDispatcherOf(member.GetMethod)) + "()", EntityText(m.Expression), m);
            var d = InterfacePropertyOf(member);
            var of = SpaceOf(member);
            return "(" + DispatchedRead(d) + " at " + EntityText(m.Expression) + ")";
        }

        // Where a class's member that a call through the interface runs isn't one the lowering can pick by class: one
        // implemented explicitly, a body in the interface, a class under an implementer that implements it again.
        string ImplementationRefused(SyntaxNode at, INamedTypeSymbol type, ISymbol member)
        {
            var refused = Refused(at, type, member);
            // ...and the classes' members it would run are refused with it, not said again to be plain C#
            if (refused == null)
                return null;
            // (and where the body is the interface's own, what it calls of the interface)
            var called = new List<ISymbol> { member };
            if (member.DeclaringSyntaxReferences.FirstOrDefault()?.GetSyntax() is MethodDeclarationSyntax own && (own.Body != null || own.ExpressionBody != null))
                called.AddRange(own.Under<InvocationExpressionSyntax>().Select(c => ModelOf(own.SyntaxTree).GetSymbolInfo(c).Symbol)
                    .Where(s => s != null && Same(s.ContainingType, type)));
            foreach (var c in ImplementingClasses(type))
                foreach (var each in called)
                    if (ImplementationOf(c, each) is ISymbol found && (found as IMethodSymbol ?? (found as IPropertySymbol)?.GetMethod) is IMethodSymbol body)
                        interfaceRefused.Add(body.OriginalDefinition);
            return refused;
        }

        readonly HashSet<IMethodSymbol> interfaceRefused = new HashSet<IMethodSymbol>(SymbolEqualityComparer.Default);

        string Refused(SyntaxNode at, INamedTypeSymbol type, ISymbol member)
        {
            if (member is IMethodSymbol generic && generic.IsGenericMethod)
                return RefuseAt(at, "PCS0522", $"`{type.Name}.{member.Name}` is generic, so simulated code can't call it through the interface. Use the types it needs instead of type parameters.");
            foreach (var top in Implementers(type))
            {
                var first = ImplementationOf(top, member);
                foreach (var c in Subtree(top))
                {
                    var found = ImplementationOf(c, member);
                    if (found == null)
                        continue;
                    if (found.ContainingType.TypeKind == TypeKind.Interface)
                        return RefuseAt(at, "PCS0522", $"`{type.Name}.{member.Name}` has its code in the interface, which isn't supported in simulated code. Move the code into `{c.Name}`.");
                    if (found is IMethodSymbol explicitly && explicitly.MethodKind == MethodKind.ExplicitInterfaceImplementation || found is IPropertySymbol property && property.ExplicitInterfaceImplementations.Length > 0)
                        return RefuseAt(at, "PCS0522", $"`{c.Name}` implements `{type.Name}.{member.Name}` explicitly, which isn't supported in simulated code. Make it public: `public {(member is IPropertySymbol shown ? Describe(shown.Type) + " " + member.Name + " => ...;" : MethodHead((IMethodSymbol)member) + " { ... }")}`.");
                    if (!Same(c, top) && first != null && !SameChain(first, found))
                        return RefuseAt(at, "PCS0522", $"`{c.Name}` implements `{type.Name}` again and hides `{top.Name}.{member.Name}`. Make `{top.Name}.{member.Name}` virtual, write `{(member is IPropertySymbol shown2 ? "public override " + Describe(shown2.Type) + " " + member.Name + " => ...;" : "public override " + MethodHead((IMethodSymbol)member) + " { ... }")}` in `{c.Name}`, and remove `{type.Name}` from its list.");
                }
            }
            return null;
        }

        // Whether `below` is `above` or overrides it, through the classes between.
        static bool SameChain(ISymbol above, ISymbol below)
        {
            if (above is IPropertySymbol a && below is IPropertySymbol b)
                return a.GetMethod != null && b.GetMethod != null && SameChain(a.GetMethod, b.GetMethod);
            if (!(above is IMethodSymbol up) || !(below is IMethodSymbol down))
                return Same(above, below);
            return Same(Slot(up), Slot(down));
        }

        static string MethodHead(IMethodSymbol method) =>
            (method.ReturnsVoid ? "void" : Describe(method.ReturnType)) + " " + method.Name + "(" + string.Join(", ", method.Parameters.Select(p => Describe(p.Type) + " " + p.Name)) + ")";

        // ---- The functions ----

        // `void IDamageable_TakeDamage_any(int amount) given (Entity self) = Crate: Crate_TakeDamage, Unit: Unit_TakeDamage;`: a case
        // for each class that implements it, and for each class under one that runs another body, deepest first within each.
        Dispatcher InterfaceDispatcherOf(IMethodSymbol member)
        {
            member = member.OriginalDefinition;
            var type = member.ContainingType;
            string key = member.ToDisplayString() + " through the interface";
            if (dispatchers.TryGetValue(key, out var made))
                return made;
            var d = new Dispatcher { Method = member, Over = type, Name = AnyName(type, NameSaid(member)) };
            dispatchers[key] = d;
            foreach (var top in Implementers(type))
                if (ImplementationOf(top, member) is IMethodSymbol implementation)
                    d.Cases.AddRange(CasesOf(implementation, top));
            Settle(d);
            return d;
        }

        PropertyDispatcher InterfacePropertyOf(IPropertySymbol member)
        {
            member = member.OriginalDefinition;
            var type = member.ContainingType;
            string key = member.ToDisplayString() + " through the interface";
            if (propertyDispatchers.TryGetValue(key, out var made))
                return made;
            var d = new PropertyDispatcher { Property = member, Over = type, Name = AnyName(type, member.Name) };
            propertyDispatchers[key] = d;
            d.Cases.AddRange(InterfaceCases(member));
            propertyQueue.Enqueue(d);
            return d;
        }

        // The property each class that implements the interface gives for it, and each class under one that overrides it
        List<(INamedTypeSymbol Root, IPropertySymbol Read)> InterfaceCases(IPropertySymbol member)
        {
            var cases = new List<(INamedTypeSymbol Root, IPropertySymbol Read)>();
            foreach (var top in Implementers(member.OriginalDefinition.ContainingType))
                if (ImplementationOf(top, member.OriginalDefinition) is IPropertySymbol implementation)
                    cases.AddRange(PropertyCasesOf(implementation, top));
            return cases;
        }

        readonly Dictionary<INamedTypeSymbol, string> interfaceTests = new Dictionary<INamedTypeSymbol, string>(SymbolEqualityComparer.Default);
        readonly Queue<INamedTypeSymbol> interfaceTestQueue = new Queue<INamedTypeSymbol>();

        // `bool IDamageable_has(Entity self, World world)`: whether the entity has a class that implements it.
        string InterfaceHas(INamedTypeSymbol type)
        {
            type = type.OriginalDefinition;
            if (!interfaceTests.TryGetValue(type, out var name))
            {
                interfaceTests[type] = name = type.Name + "_has";
                interfaceTestQueue.Enqueue(type);
            }
            var of = SpaceOf(type);
            return of.Length == 0 || of == space ? name : of + "." + name;
        }

        // LowerViews': the next test waiting. False where none is.
        bool WriteInterfaceTest()
        {
            if (interfaceTestQueue.Count == 0)
                return false;
            var type = interfaceTestQueue.Dequeue();
            var syntax = type.DeclaringSyntaxReferences.Select(r => r.GetSyntax()).OfType<InterfaceDeclarationSyntax>().FirstOrDefault();
            if (syntax == null)
                return true;
            model = ModelOf(syntax.SyntaxTree);
            Begin(syntax, "function");
            code = null;
            From(syntax);
            Into(SpaceOf(type), type);
            if (output.Length > 0)
                output.Append('\n');
            var tests = Implementers(type).Select(c => "world.Has<" + ComponentName(c) + ">(self)").ToList();
            Line(0, $"// Whether the entity is {An(type.Name)}: whether it has {(tests.Count == 1 ? "the class" : "a class")} that implements it");
            Line(0, "bool " + interfaceTests[type] + "(Entity self, World world)");
            Line(0, "{");
            Line(1, "return " + string.Join(" || ", tests) + ";");
            Line(0, "}");
            return true;
        }
    }
}
