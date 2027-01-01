// Statics of a simulated class. A static that changes is one value for the whole game in Unity; in the simulation it
// is one value for the match, in a singleton the lowering makes for the class (`CoinStatics`), which a method that
// reads it is handed and one that writes it is handed `mut`. A `static List<Creep>` the class only adds itself to as
// it appears and removes itself from as it goes, and that code only goes through or counts, is no state at all: it
// is every entity that has a `Creep`, a query. `public static GameManager Instance` is a static like any other, a
// reference to an entity.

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
        // The singleton made for a class's statics: the ones the simulation's code reads or writes.
        sealed class StaticsRecord
        {
            public INamedTypeSymbol Owner;
            public string Name;
            public readonly HashSet<ISymbol> Kept = new HashSet<ISymbol>(SymbolEqualityComparer.Default);
            public readonly Dictionary<ISymbol, string> Defaults = new Dictionary<ISymbol, string>(SymbolEqualityComparer.Default);
        }

        // A static list of a class's own instances that is every entity with the class.
        sealed class Registry
        {
            public INamedTypeSymbol Of;
            public bool SimulationAdds;         // It is added to in an [On<T>] method, which Unity doesn't run
            public SyntaxNode AddedAt;
        }

        readonly Dictionary<INamedTypeSymbol, StaticsRecord> statics = new Dictionary<INamedTypeSymbol, StaticsRecord>(SymbolEqualityComparer.Default);
        readonly Dictionary<ISymbol, Registry> registries = new Dictionary<ISymbol, Registry>(SymbolEqualityComparer.Default);
        // A static list of identities that is no registry: the use that makes it a list to keep, and what that use is
        readonly Dictionary<ISymbol, KeyValuePair<SyntaxNode, string>> listed = new Dictionary<ISymbol, KeyValuePair<SyntaxNode, string>>(SymbolEqualityComparer.Default);
        // `static readonly` collections some code changes: state, where one nothing changes is a constant
        readonly HashSet<ISymbol> changedReadonly = new HashSet<ISymbol>(SymbolEqualityComparer.Default);
        // ...and those nothing changes that no constant can hold (a dictionary, rows of rows, a list of text): kept as
        // state too, and plain C#'s own is right as it is
        readonly HashSet<ISymbol> heldReadonly = new HashSet<ISymbol>(SymbolEqualityComparer.Default);

        // Whether a constant of the simulation's holds a type: a number, a vector, text, a struct of those, and a list of
        // them with no text and no collection in it.
        static bool ConstantHolds(ITypeSymbol type, bool listed = false, int depth = 0)
        {
            if (type is IArrayTypeSymbol array)
                return !listed && array.Rank == 1 && ConstantHolds(array.ElementType, true, depth + 1);
            if (type?.SpecialType == SpecialType.System_String)
                return !listed;
            if (!(type is INamedTypeSymbol named) || type.TypeKind == TypeKind.Enum || depth > 8)
                return true;
            if (IsCollection(named, "List"))
                return !listed && ConstantHolds(named.TypeArguments[0], true, depth + 1);
            if (IsCollection(named, "Dictionary") || IsCollection(named, "HashSet") || IsQueue(named) || IsStack(named))
                return false;
            return named.DeclaringSyntaxReferences.Length == 0 || named.TypeKind != TypeKind.Struct && !IsDataClass(named)
                || named.GetMembers().OfType<IFieldSymbol>().Where(f => !f.IsStatic && !f.IsConst).All(f => ConstantHolds(f.Type, listed, depth + 1));
        }
        // The alias a counted loop over a registry declares for its row (`Creep c = All[i];`): written as no statement
        readonly HashSet<SyntaxNode> registryAliases = new HashSet<SyntaxNode>();

        // `public static GameManager Instance;` that nothing sets but the class itself, to `this` in `Awake`: the one
        // entity with the class. Unity runs that line on each machine, for plain C#; for the simulation the lowering
        // writes what it means, a method every GameManager hears as it is made.
        sealed class OneOf
        {
            public SyntaxNode At;               // `Instance = this;`
            public bool First;                  // Under a test of the static: the first made keeps the place
            public bool Destroys;               // And one made while it lives destroys itself, as the usual guard has it
            public readonly HashSet<SyntaxNode> Lines = new HashSet<SyntaxNode>();     // The writes Unity runs: plain C#'s own
        }

        readonly Dictionary<ISymbol, OneOf> ones = new Dictionary<ISymbol, OneOf>(SymbolEqualityComparer.Default);
        // `Destroy(gameObject)` under such a static's guard, in `Awake`: the simulation destroys the entity itself
        readonly HashSet<SyntaxNode> guardDestroys = new HashSet<SyntaxNode>();
        // The messages whose `DontDestroyOnLoad(gameObject)` is in the handler written for such a static (Identity.Woken)
        readonly HashSet<SyntaxNode> oneHolders = new HashSet<SyntaxNode>();

        static readonly HashSet<string> BirthMessages = new HashSet<string>(StringComparer.Ordinal) { "Awake", "OnEnable", "Start" };
        static readonly HashSet<string> DeathMessages = new HashSet<string>(StringComparer.Ordinal) { "OnDisable", "OnDestroy" };

        static ITypeSymbol StaticType(ISymbol symbol) => symbol is IFieldSymbol field ? field.Type : (symbol as IPropertySymbol)?.Type;

        // A static of a simulated class that could change: a field that is no constant, or a property C# keeps a
        // field for. Whether a `static readonly` one does change is known once every use was read (Statics). One of a
        // class with type parameters isn't: the class is refused (PCS0500), and C# keeps one for each type it is made with.
        static bool IsStaticCandidate(ISymbol symbol) => ChangingStaticOfIdentity(symbol) && !symbol.ContainingType.IsGenericType || IsPlainTable(symbol);

        // A `static readonly` table of a class that is no simulated one (`static class Prices`), which no constant holds
        static bool IsPlainTable(ISymbol symbol) => symbol is IFieldSymbol { IsStatic: true, IsReadOnly: true, IsImplicitlyDeclared: false } field && field.ContainingType is INamedTypeSymbol owner
            && owner.TypeKind == TypeKind.Class && !owner.IsGenericType && !IsIdentity(owner) && field.DeclaringSyntaxReferences.Length > 0 && !IsGenerated(field) && !Has(field, "Asset")
            && field.Type.TypeKind != TypeKind.Delegate && !ConstantHolds(field.Type);

        // ...and one of a class with type parameters, which PCS0500 names, typed as the class is made (`Singleton<T>`'s
        // `static T Instance`, a `GameManager` in `Singleton<GameManager>`)
        static bool IsStaticCandidateOfGeneric(ISymbol symbol) => ChangingStaticOfIdentity(symbol) && symbol.ContainingType.IsGenericType;

        static bool ChangingStaticOfIdentity(ISymbol symbol)
        {
            if (symbol == null || !symbol.IsStatic || symbol.DeclaringSyntaxReferences.Length == 0 || !IsIdentity(symbol.ContainingType) || IsGenerated(symbol))
                return false;
            switch (symbol)
            {
                case IFieldSymbol field:
                    return !field.IsConst && !field.IsImplicitlyDeclared && !Has(field, "Asset") && field.Type.TypeKind != TypeKind.Delegate;
                case IPropertySymbol property:
                    return property.Type.TypeKind != TypeKind.Delegate
                        && property.ContainingType.GetMembers().OfType<IFieldSymbol>().Any(f => Same(f.AssociatedSymbol, property));
            }
            return false;
        }

        static bool IsReadOnlyStatic(ISymbol symbol) => symbol is IFieldSymbol field ? field.IsReadOnly : symbol is IPropertySymbol property && property.SetMethod == null;

        // A static of a simulated class that changes: the match's where the simulation's code uses it. The array a
        // NonAlloc query fills is each method's own list instead (Unity.Physics.Buffers)
        bool IsMatchStatic(ISymbol symbol) => IsStaticCandidate(symbol) && (!IsReadOnlyStatic(symbol) || changedReadonly.Contains(symbol)) && BufferOf(symbol) == null;

        Registry RegistryOf(ExpressionSyntax e, CachedModel m)
        {
            if (e == null || registries.Count == 0)
                return null;
            e = Strip(e);
            if (!(e is IdentifierNameSyntax || e is MemberAccessExpressionSyntax))
                return null;
            var symbol = m.GetSymbolInfo(e).Symbol;
            return symbol != null && registries.TryGetValue(symbol, out var registry) ? registry : null;
        }

        // The expression a name is the whole of: `All`, or `Creep.All`.
        static ExpressionSyntax Whole(SimpleNameSyntax name) =>
            name.Parent is MemberAccessExpressionSyntax through && through.Name == name ? (ExpressionSyntax)through : name;

        // Whether what is done to a place at `e` changes it: assigned, counted up or down, passed by ref, or a call
        // that changes what it is made on (`All.Add(x)`, `scores[i].Clear()`).
        bool ChangesPlace(ExpressionSyntax e, CachedModel m)
        {
            while (true)
            {
                switch (e.Parent)
                {
                    case ParenthesizedExpressionSyntax p:
                        e = p;
                        continue;
                    case ElementAccessExpressionSyntax element when element.Expression == e:
                        e = element;
                        continue;
                    case MemberAccessExpressionSyntax access when access.Expression == e:
                        if (access.Parent is InvocationExpressionSyntax call && call.Expression == access)
                            return m.GetSymbolInfo(call).Symbol is IMethodSymbol method && Changes(method, access.Expression, m);
                        // A field of a struct kept there is the struct's place; a field of a class it names is another's
                        if (m.GetTypeInfo(e).Type?.IsValueType != true)
                            return false;
                        e = access;
                        continue;
                    case AssignmentExpressionSyntax set:
                        return set.Left == e && !SetsMember(set);
                    case PrefixUnaryExpressionSyntax u:
                        return u.IsKind(SyntaxKind.PreIncrementExpression) || u.IsKind(SyntaxKind.PreDecrementExpression);
                    case PostfixUnaryExpressionSyntax u:
                        return u.IsKind(SyntaxKind.PostIncrementExpression) || u.IsKind(SyntaxKind.PostDecrementExpression);
                    case ArgumentSyntax argument:
                        return !argument.RefKindKeyword.IsKind(SyntaxKind.None);
                }
                return false;
            }
        }

        // Every static of the simulated classes, sorted before anything is studied: which `static readonly`
        // collections change, and which lists of a class's instances are registries.
        void Statics()
        {
            var spelled = new HashSet<string>(StringComparer.Ordinal);
            foreach (var tree in GameTrees())
            {
                var m = ModelOf(tree);
                foreach (var declared in tree.Declared<ClassDeclarationSyntax>())
                {
                    if (!(m.GetDeclaredSymbol(declared) is INamedTypeSymbol type))
                        continue;
                    foreach (var member in type.GetMembers())
                        if (member.IsStatic && IsStaticCandidate(member))
                            spelled.Add(member.Name);
                }
            }
            if (spelled.Count == 0)
                return;
            BindNames(spelled);
            var uses = new Dictionary<ISymbol, List<SimpleNameSyntax>>(SymbolEqualityComparer.Default);
            foreach (var tree in GameTrees(spelled))
            {
                var m = ModelOf(tree);
                foreach (var name in tree.All<SimpleNameSyntax>())
                {
                    if (!spelled.Contains(name.Identifier.ValueText))
                        continue;
                    var symbol = m.GetSymbolInfo(name).Symbol;
                    if (!IsStaticCandidate(symbol))
                        continue;
                    if (!uses.TryGetValue(symbol, out var at))
                        uses[symbol] = at = new List<SimpleNameSyntax>();
                    at.Add(name);
                }
            }
            foreach (var entry in uses)
            {
                var symbol = entry.Key;
                if (IsReadOnlyStatic(symbol))
                {
                    if (!entry.Value.Any(name => ChangesPlace(Whole(name), ModelOf(name.SyntaxTree))))
                    {
                        if (ConstantHolds(StaticType(symbol)))
                            continue;
                        heldReadonly.Add(symbol);
                    }
                    else if (IsPlainTable(symbol))
                        continue; // (PCS0020, where it is declared)
                    changedReadonly.Add(symbol);
                }
                if (StaticType(symbol) is INamedTypeSymbol list && IsCollection(list, "List") && list.TypeArguments[0] is INamedTypeSymbol of && IsIdentity(of))
                    SortList(symbol, of, entry.Value);
                else if (Same(StaticType(symbol), symbol.ContainingType))
                    SortOne(symbol, entry.Value);
            }
        }

        // Whether a static of the class's own type is the one entity with the class: nothing sets it but the class
        // itself, to `this` in one line of `Awake`, `OnEnable` or `Start`, and to `null` as it goes.
        void SortOne(ISymbol symbol, List<SimpleNameSyntax> uses)
        {
            var owner = symbol.ContainingType;
            var one = new OneOf();
            MethodDeclarationSyntax wakes = null;
            foreach (var name in uses)
            {
                var m = ModelOf(name.SyntaxTree);
                var e = Whole(name);
                if (!ChangesPlace(e, m))
                    continue;
                if (!(e.Parent is AssignmentExpressionSyntax set) || !set.IsKind(SyntaxKind.SimpleAssignmentExpression) || !(set.Parent is ExpressionStatementSyntax || set.Parent is ArrowExpressionClauseSyntax))
                    return;
                var method = name.Ancestors().FirstOrDefault(n => n is BaseMethodDeclarationSyntax || n is AnonymousFunctionExpressionSyntax || n is LocalFunctionStatementSyntax || n is AccessorDeclarationSyntax) as MethodDeclarationSyntax;
                if (method == null || !(m.GetDeclaredSymbol(method) is IMethodSymbol inside) || inside.IsStatic || !Same(inside.ContainingType, owner) || Entries.Any(k => Has(inside, k)))
                    return;
                var value = Strip(set.Right);
                if (value is ThisExpressionSyntax && BirthMessages.Contains(inside.Name) && one.At == null)
                {
                    one.At = set.Parent;
                    wakes = method;
                }
                else if (!value.IsKind(SyntaxKind.NullLiteralExpression) || !DeathMessages.Contains(inside.Name))
                    return;
                one.Lines.Add(set);
            }
            if (one.At == null)
                return;
            // The guard: a test of the static around the line, or before it with a way out
            var woke = ModelOf(wakes.SyntaxTree);
            bool asks(ExpressionSyntax condition) => condition.DescendantNodesAndSelf().OfType<SimpleNameSyntax>().Any(n => n.Identifier.ValueText == symbol.Name && Same(woke.GetSymbolInfo(n).Symbol, symbol));
            foreach (var test in wakes.Under<IfStatementSyntax>().Where(t => asks(t.Condition)))
            {
                bool around = one.At.Ancestors().Contains(test);
                if (!around && test.SpanStart > one.At.SpanStart)
                    continue;
                one.First |= around || test.Statement.DescendantNodesAndSelf().Any(n => n is ReturnStatementSyntax);
                foreach (var call in test.Under<InvocationExpressionSyntax>())
                {
                    if (call.ArgumentList.Arguments.Count != 1 || !(woke.GetSymbolInfo(call).Symbol is IMethodSymbol destroy)
                        || destroy.Name != "Destroy" && destroy.Name != "DestroyImmediate" || !IsUnity(destroy.ContainingType))
                        continue;
                    var gone = Strip(call.ArgumentList.Arguments[0].Expression);
                    if (gone is MemberAccessExpressionSyntax part && part.Expression is ThisExpressionSyntax)
                        gone = part.Name;
                    if (!(gone is ThisExpressionSyntax) && !(gone is IdentifierNameSyntax own && own.Identifier.ValueText == "gameObject"))
                        continue;
                    one.First = one.Destroys = true;
                    guardDestroys.Add(call);
                }
            }
            ones[symbol] = one;
            // What the guard destroys is an entity, which only the simulation can: it keeps the static for that alone. So it
            // does for the entity that a guard has the message keep across scene loads
            if (one.Destroys || one.First && wakes.Under<ExpressionStatementSyntax>().Any(line => KeepsAcrossScenes(line.Expression, woke)))
                RecordOf(owner).Kept.Add(symbol);
        }

        // What `Instance = this;` in `Awake` means to the simulation: each entity of the class, as it is made, is the
        // one where there is none (or whatever the guard says), by a method written for it.
        void OneKept(StaticsRecord record, ISymbol symbol, OneOf one)
        {
            var owner = record.Owner;
            string handed = char.ToLowerInvariant(record.Name[0]) + record.Name.Substring(1);
            string type = ComponentName(owner), held = handed + "." + symbol.Name, name = owner.Name + "_Keeps" + symbol.Name, key = space + "/" + name;
            From(one.At);
            if (names.TryGetValue(key, out var other))
            {
                Report(one.At, "PCS0019", $"The simulation needs the name `{name}` for this line, and {Where(other)} declares one too. Rename that.");
                return;
            }
            names[key] = symbol;
            output.Append('\n');
            var holder = one.At.Ancestors().OfType<MethodDeclarationSyntax>().First();
            string message = holder.Identifier.ValueText;
            // `DontDestroyOnLoad(gameObject);` beside it: Unity keeps the object, and the match its entity (Scene.Keep)
            var holderModel = ModelOf(holder.SyntaxTree);
            var keeps = FollowedKeep(holder, holderModel);
            Line(0, $"// `{symbol.Name} = this;` in `{owner.Name}`'s `{message}`, which Unity runs on each machine for plain C#: what it means to the simulation, as a `{owner.Name}` is made"
                + (one.Destroys ? ", with its guard" : ""));
            // Where Unity runs the line among the object's own moments: an `Awake`'s before the class's [On<T>] methods of
            // its making (`EarlySpawned`, `Enabled`), which find the static set to it, an `OnEnable`'s after the first
            // and before the second; a `Start`'s is written after them all. Every `Spawned` comes after it.
            if (message == "Awake" && Ordered("Before", owner, "Awake", "OnEnable") is string before)
                Line(0, before);
            if (message == "OnEnable")
            {
                if (After(owner, "Awake") is string after)
                    Line(0, after);
                if (Ordered("Before", owner, "OnEnable") is string ahead)
                    Line(0, ahead);
            }
            Line(0, $"event(EarlySpawned) {name}({(one.First ? "World world, " : "")}mut {StaticsType(owner)} {handed}, with {type})");
            Line(0, "{");
            if (one.Destroys)
            {
                Line(1, $"if (world.Has<{type}>({held}) && {held} != this)");
                Line(1, "{");
                Line(2, "this.Destroy();");
                Line(2, "return;");
                Line(1, "}");
                Line(1, $"{held} = this;");
            }
            else
                Line(1, one.First ? $"if (!world.Has<{type}>({held})) {held} = this;" : $"{held} = this;");
            if (keeps != null)
            {
                oneHolders.Add(holder);
                // Under a guard that destroys nothing, only the one that is `Instance` is kept
                var guard = one.At.Ancestors().OfType<IfStatementSyntax>().FirstOrDefault();
                bool only = one.First && !one.Destroys && (guard == null || guard.Span.Contains(keeps.Span));
                if (only)
                {
                    Line(1, $"if ({held} == this)");
                    Line(1, "{");
                }
                WokenKeep(owner, holder, keeps, holderModel, only ? 2 : 1);
                if (only)
                    Line(1, "}");
            }
            Line(0, "}");
        }

        // Whether a static list of a class's instances is a registry: the class adds itself as it appears and removes
        // itself as it goes, and every other use goes through the list or counts it.
        void SortList(ISymbol symbol, INamedTypeSymbol of, List<SimpleNameSyntax> uses)
        {
            var registry = new Registry { Of = of };
            bool adds = false, removes = false;
            SyntaxNode other = null;
            string does = null;
            void not(SyntaxNode at, string what)
            {
                if (other != null)
                    return;
                other = at;
                does = what;
            }
            foreach (var name in uses)
            {
                var m = ModelOf(name.SyntaxTree);
                var e = Whole(name);
                SyntaxNode up = e.Parent;
                while (up is ParenthesizedExpressionSyntax)
                    up = up.Parent;
                switch (up)
                {
                    case ForEachStatementSyntax loop when Strip(loop.Expression) == e:
                        continue;
                    case ElementAccessExpressionSyntax element when Strip(element.Expression) == e:
                        if (CountedOver(element, m) == null)
                            not(element, "read by index (`" + element + "`)");
                        continue;
                    case MemberAccessExpressionSyntax access when Strip(access.Expression) == e:
                    {
                        string member = access.Name.Identifier.ValueText;
                        if (!(access.Parent is InvocationExpressionSyntax call) || call.Expression != access)
                        {
                            if (member != "Count")
                                not(access, "used for its `" + member + "`");
                            continue;
                        }
                        var method = name.Ancestors().OfType<MethodDeclarationSyntax>().FirstOrDefault();
                        var inside = method == null ? null : m.GetDeclaredSymbol(method) as IMethodSymbol;
                        // A statement of the method's own, run whenever the method is: an entity added on a condition
                        // would be in the list only then
                        bool itself = (call.Parent is ExpressionStatementSyntax line && line.Parent == method?.Body || call.Parent is ArrowExpressionClauseSyntax arrow && arrow.Parent == method)
                            && call.ArgumentList.Arguments.Count == 1 && Strip(call.ArgumentList.Arguments[0].Expression) is ThisExpressionSyntax
                            && inside != null && !inside.IsStatic && Same(inside.ContainingType, of);
                        // An [On<T>] method of the event: one that takes it, or a message the simulation runs under
                        // Unity's own name once it is marked (`[On<Events.Enabled>] void OnEnable()`, Identity.Messages), or as its form
                        // (`[On<Events.Enabled>] void OnEnabled()`, which is written as `OnEnable`)
                        bool heard(string sent) => Has(inside, "On") && (inside.Parameters.Any(p => IsPurr(p.Type, sent)) || MessageOf(inside) is string message && MessageEvent(message) == sent);
                        // ...either moment of a spawn's (`Start` hears the second)
                        bool born = heard("EarlySpawned") || heard("Spawned");
                        if (itself && member == "Add" && (BirthMessages.Contains(inside.Name) && !Entries.Any(k => Has(inside, k)) || born))
                        {
                            adds = true;
                            if (born)
                            {
                                registry.SimulationAdds = true;
                                registry.AddedAt = call;
                            }
                        }
                        else if (itself && member == "Remove" && (DeathMessages.Contains(inside.Name) && !Entries.Any(k => Has(inside, k)) || heard("Destroyed")))
                            removes = true;
                        else
                            not(call, member == "Add" || member == "Remove"
                                ? $"changed by `{call}`, which isn't the class adding itself (`{symbol.Name}.Add(this)` in `Awake`, `OnEnable` or `Start`) or removing itself (`{symbol.Name}.Remove(this)` in `OnDisable` or `OnDestroy`)"
                                : $"used with `{member}`");
                        continue;
                    }
                    case AssignmentExpressionSyntax set when set.Left == e:
                        not(set, "assigned");
                        continue;
                }
                not(e, "used as a value (`" + Brief(up as SyntaxNode ?? e) + "`)");
            }
            if (other == null && adds && !removes)
                not(uses[0], $"never removed from (`{symbol.Name}.Remove(this)` in `OnDisable` or `OnDestroy`)");
            if (other == null && !adds)
                not(uses[0], $"never added to by its class (`{symbol.Name}.Add(this)` in `Awake`, `OnEnable` or `Start`)");
            if (other == null)
                registries[symbol] = registry;
            else
                listed[symbol] = new KeyValuePair<SyntaxNode, string>(other, does);
        }

        // `for (int i = 0; i < All.Count; i++)` whose body names `i` only as `All[i]`: a loop through the list. Gives
        // the list's symbol, or null.
        ISymbol Counted(ForStatementSyntax loop, CachedModel m, out ILocalSymbol index)
        {
            index = null;
            if (loop.Declaration == null || loop.Declaration.Variables.Count != 1 || loop.Incrementors.Count != 1 || loop.Initializers.Count != 0)
                return null;
            var declarator = loop.Declaration.Variables[0];
            if (!(m.GetDeclaredSymbol(declarator) is ILocalSymbol i) || i.Type.SpecialType != SpecialType.System_Int32
                || !(declarator.Initializer?.Value is LiteralExpressionSyntax zero) || !(zero.Token.Value is int start) || start != 0)
                return null;
            if (!(loop.Condition is BinaryExpressionSyntax less) || !less.IsKind(SyntaxKind.LessThanExpression) || !Same(m.GetSymbolInfo(Strip(less.Left)).Symbol, i)
                || !(Strip(less.Right) is MemberAccessExpressionSyntax count) || count.Name.Identifier.ValueText != "Count")
                return null;
            var list = m.GetSymbolInfo(Strip(count.Expression)).Symbol;
            if (list == null || !IsStaticCandidate(list))
                return null;
            bool steps = loop.Incrementors[0] switch
            {
                PostfixUnaryExpressionSyntax post => post.IsKind(SyntaxKind.PostIncrementExpression) && Same(m.GetSymbolInfo(Strip(post.Operand)).Symbol, i),
                PrefixUnaryExpressionSyntax pre => pre.IsKind(SyntaxKind.PreIncrementExpression) && Same(m.GetSymbolInfo(Strip(pre.Operand)).Symbol, i),
                AssignmentExpressionSyntax add => add.IsKind(SyntaxKind.AddAssignmentExpression) && Same(m.GetSymbolInfo(Strip(add.Left)).Symbol, i)
                    && Strip(add.Right) is LiteralExpressionSyntax one && one.Token.Value is int by && by == 1,
                _ => false,
            };
            if (!steps)
                return null;
            foreach (var id in loop.Statement.Under<IdentifierNameSyntax>())
            {
                if (id.Identifier.ValueText != i.Name || !Same(m.GetSymbolInfo(id).Symbol, i))
                    continue;
                // `All[i]`, read: the row
                if (!(id.Parent is ArgumentSyntax argument) || !(argument.Parent is BracketedArgumentListSyntax brackets) || brackets.Arguments.Count != 1
                    || !(brackets.Parent is ElementAccessExpressionSyntax element) || !Same(m.GetSymbolInfo(Strip(element.Expression)).Symbol, list)
                    || element.Parent is AssignmentExpressionSyntax set && set.Left == element)
                    return null;
            }
            index = i;
            return list;
        }

        // The counted loop an element read of a static list is the row of, or null.
        ForStatementSyntax CountedOver(ElementAccessExpressionSyntax element, CachedModel m)
        {
            if (element.ArgumentList.Arguments.Count != 1 || !(m.GetSymbolInfo(Strip(element.ArgumentList.Arguments[0].Expression)).Symbol is ILocalSymbol by))
                return null;
            var list = m.GetSymbolInfo(Strip(element.Expression)).Symbol;
            foreach (var loop in element.Ancestors().OfType<ForStatementSyntax>())
                if (Counted(loop, m, out var index) is ISymbol over && Same(index, by))
                    return Same(over, list) ? loop : null;
            return null;
        }

        // `Creep c = All[i];` as a statement of a counted loop's own block: the row's name.
        static LocalDeclarationStatementSyntax RowAlias(ForStatementSyntax loop, ISymbol list, ILocalSymbol index, CachedModel m, out ILocalSymbol alias)
        {
            alias = null;
            if (!(loop.Statement is BlockSyntax block))
                return null;
            var reads = block.Under<ElementAccessExpressionSyntax>()
                .Where(e => Same(m.GetSymbolInfo(Strip(e.Expression)).Symbol, list) && e.ArgumentList.Arguments.Count == 1 && Same(m.GetSymbolInfo(Strip(e.ArgumentList.Arguments[0].Expression)).Symbol, index)).ToList();
            if (reads.Count != 1)
                return null;
            foreach (var statement in block.Statements.OfType<LocalDeclarationStatementSyntax>())
            {
                if (statement.Declaration.Variables.Count != 1 || statement.Declaration.Variables[0].Initializer == null || Strip(statement.Declaration.Variables[0].Initializer.Value) != reads[0])
                    continue;
                if (!(m.GetDeclaredSymbol(statement.Declaration.Variables[0]) is ILocalSymbol local))
                    return null;
                // A name the loop gives another entity later is no name for the row
                var declared = local;
                if (block.Under<AssignmentExpressionSyntax>().Any(set => Same(m.GetSymbolInfo(Strip(set.Left)).Symbol, declared)))
                    return null;
                alias = local;
                return statement;
            }
            return null;
        }

        // ---- A static property with code ----

        // `public static int Alive => All.Count;` of any class or struct of the game: a read of it is its expression, written where
        // the read is, as the code that reads it could have written it itself. So it is one whose `get` is one
        // expression of statics, constants and math: what that names, the method that reads the property is handed
        // (the class's singleton, the query a registry is), and nothing is called.
        readonly Dictionary<ISymbol, KeyValuePair<ExpressionSyntax, string>> staticCode = new Dictionary<ISymbol, KeyValuePair<ExpressionSyntax, string>>(SymbolEqualityComparer.Default);

        static bool IsStaticCode(ISymbol symbol) =>
            symbol is IPropertySymbol property && property.IsStatic && !property.IsIndexer && property.DeclaringSyntaxReferences.Length > 0
            && (property.ContainingType.TypeKind == TypeKind.Class || property.ContainingType.TypeKind == TypeKind.Struct) && !IsGenerated(property) && !IsPurrApi(property)
            // ...one C# keeps no field for (`public static int Total { get; set; }` is a static like any other)
            && (!property.ContainingType.GetMembers().OfType<IFieldSymbol>().Any(f => Same(f.AssociatedSymbol, property)) || IsSetOnce(property));

        // `static float Speed { get; } = 3f;` outside a simulated class, whose statics are the match's: the value after
        // it, which nothing changes.
        static bool IsSetOnce(IPropertySymbol property) =>
            property.SetMethod == null && !IsIdentity(property.ContainingType) && property.DeclaringSyntaxReferences[0].GetSyntax() is PropertyDeclarationSyntax p && p.Initializer != null;

        // The expression a read of such a property is, or null with what keeps it from being one, as the rest of a
        // sentence that starts with its name.
        ExpressionSyntax StaticCode(ISymbol symbol, out string why)
        {
            why = null;
            if (!IsStaticCode(symbol))
                return null;
            symbol = symbol.OriginalDefinition;
            if (!staticCode.TryGetValue(symbol, out var known))
            {
                staticCode[symbol] = new KeyValuePair<ExpressionSyntax, string>(null, "reads itself");
                staticCode[symbol] = known = JudgedStatic((IPropertySymbol)symbol);
            }
            why = known.Value;
            return known.Key;
        }

        KeyValuePair<ExpressionSyntax, string> JudgedStatic(IPropertySymbol property)
        {
            KeyValuePair<ExpressionSyntax, string> no(string why) => new KeyValuePair<ExpressionSyntax, string>(null, why);
            if (!(property.DeclaringSyntaxReferences[0].GetSyntax() is PropertyDeclarationSyntax syntax))
                return no("is declared where its code can't be read");
            if (property.SetMethod != null)
                return no("has a `set` with code");
            ExpressionSyntax value = syntax.ExpressionBody?.Expression ?? syntax.Initializer?.Value;
            if (value == null && syntax.AccessorList?.Accessors.FirstOrDefault(a => a.IsKind(SyntaxKind.GetAccessorDeclaration)) is AccessorDeclarationSyntax get)
                value = get.ExpressionBody?.Expression ?? (get.Body != null && get.Body.Statements.Count == 1 && get.Body.Statements[0] is ReturnStatementSyntax only ? only.Expression : null);
            if (value == null)
                return no("has a `get` of several statements");
            var m = ModelOf(value.SyntaxTree);
            foreach (var node in value.DescendantNodesAndSelf())
            {
                switch (node)
                {
                    case AnonymousFunctionExpressionSyntax _:
                        return no("contains a lambda (`=>`)");
                    case AwaitExpressionSyntax _:
                        return no("uses `await`");
                    case DeclarationExpressionSyntax _:
                    case DeclarationPatternSyntax _:
                        return no($"declares a variable (`{node}`)");
                    case InvocationExpressionSyntax call:
                    {
                        if (!(m.GetSymbolInfo(call).Symbol is IMethodSymbol called))
                            break;
                        var of = called.ContainingType;
                        if (called.DeclaringSyntaxReferences.Length > 0 && (called.IsStatic || of?.IsValueType != true))
                            return no($"calls the method `{called.Name}`");
                        if (of != null && IsUnity(of) && !of.IsValueType && of.Name != "Mathf")
                            return no($"calls Unity (`{call}`)");
                        break;
                    }
                    case SimpleNameSyntax name:
                    {
                        var named = m.GetSymbolInfo(name).Symbol;
                        if (named == null || named is ITypeSymbol || named is INamespaceSymbol || named is IMethodSymbol || named is ILocalSymbol || named is IParameterSymbol)
                            break;
                        var owner = named.ContainingType;
                        if (named.IsStatic)
                        {
                            if (IsMatchClock(named) || IsUnityTime(owner))
                                return no($"reads the clock (`{Whole(name)}`)");
                            if (syntax.Initializer != null && (IsMatchStatic(named) || named is IPropertySymbol changing && !IsSetOnce(changing)) && named.DeclaringSyntaxReferences.Length > 0)
                                return no($"starts from `{Whole(name)}`, which can change after");
                            if (IsStaticCode(named) && StaticCode(named, out var inner) == null)
                                return no($"reads `{named.Name}`, a static property that {inner}");
                            break;
                        }
                        // A value's own member (a vector's `x`, a list's `Count`) is the value's; an object's is another's
                        if (owner != null && (IsIdentity(owner) || IsIdentityBase(owner) || IsUnityObject(owner)))
                            return no($"reads another object, `{Whole(name)}` ({Describe(owner)})");
                        break;
                    }
                }
            }
            return new KeyValuePair<ExpressionSyntax, string>(value, null);
        }

        // The statics a static property with code names, for the method that reads it: the study's part.
        void StaticCodeUses(Facts f, ISymbol property, HashSet<ISymbol> seen = null)
        {
            if (!(StaticCode(property, out _) is ExpressionSyntax value))
                return;
            seen = seen ?? new HashSet<ISymbol>(SymbolEqualityComparer.Default);
            if (!seen.Add(property.OriginalDefinition))
                return;
            var m = ModelOf(value.SyntaxTree);
            // The method that reads it also runs what it calls, `it.Words()`, and each `ToString` that isn't left out
            var called = value.DescendantNodesAndSelf().OfType<InvocationExpressionSyntax>().Select(call => m.GetSymbolInfo(call).Symbol?.OriginalDefinition).OfType<IMethodSymbol>()
                .Where(method => IsMember(method) && (!Same(ItsToString(method.ContainingType), method) || OwnToString(method.ContainingType) != null));
            foreach (var callee in SaidIn(value.Parent, m).Concat(called))
                if ((studied ? FactsOf(callee) : Learn(callee)) != null && !f.Calls.Any(site => Same(site.Callee, callee)))
                    f.Calls.Add(new CallSite { Callee = callee });
            foreach (var name in value.DescendantNodesAndSelf().OfType<SimpleNameSyntax>())
            {
                var named = m.GetSymbolInfo(name).Symbol;
                if (named == null || !named.IsStatic || !(named is IFieldSymbol || named is IPropertySymbol))
                    continue;
                if (IsStaticCode(named))
                    StaticCodeUses(f, named, seen);
                else
                    StaticUse(f, Whole(name), named, Access.Read);
            }
        }

        // A read of a static property with code, by the simulation's code: its expression, or why it has none.
        string StaticCodeRead(ExpressionSyntax at, IPropertySymbol property)
        {
            string type = Describe(property.Type);
            if (!(StaticCode(property, out var why) is ExpressionSyntax value))
                return RefuseAt(at, "PCS0537", $"`{property.Name}` is a static property that {why}. Make it a static method: `public static {type} {(property.Name.StartsWith("Get", StringComparison.Ordinal) ? property.Name : "Get" + property.Name)}() ...`.");
            if (IsWritten(at))
                return RefuseAt(at, "PCS0537", $"`{property.Name}` has no `set`, so it can't be set. Set the static it reads instead.");
            // Learned as the code is written (a function nothing had called): the study settles what it is handed
            if (code != null)
            {
                int known = code.Statics.Count + code.Queries.Count + code.Calls.Count;
                StaticCodeUses(code, property);
                if (code.Statics.Count + code.Queries.Count + code.Calls.Count != known)
                    Settle();
            }
            // The property may be of another file than the method that reads it: both what is written and what is asked
            // of the method's facts are of the property's
            var saved = model;
            var studied = code?.Model;
            model = ModelOf(value.SyntaxTree);
            if (code != null)
                code.Model = model;
            try
            {
                ReachParts(value);
                string text = Expression(value);
                // Inlining drops the property's declared type: without this, `X / 2` with `static float X => 9` divides ints
                if (AsNumber(text, value, property.Type) is string number)
                    return number;
                var bare = Strip(value);
                return bare is LiteralExpressionSyntax || bare is IdentifierNameSyntax || bare is MemberAccessExpressionSyntax || bare is InvocationExpressionSyntax || bare is ElementAccessExpressionSyntax
                    ? text : "(" + text + ")";
            }
            finally
            {
                model = saved;
                if (code != null)
                    code.Model = studied;
            }
        }

        // ---- A reference to a simulated class, kept in a static ----

        // `public static GameManager Instance;` is kept as an `Entity<GameManager>`: what is read through it is the
        // `GameManager` of entities that have one, where a plain `Entity` would make it every entity's for the
        // schedule. Null where a static is no such reference.
        INamedTypeSymbol StaticReference(ISymbol symbol) =>
            symbol != null && symbol.IsStatic && StaticType(symbol) is INamedTypeSymbol type && IsIdentity(type) && IsMatchStatic(symbol) && !registries.ContainsKey(symbol) ? type : null;

        string TypedReference(INamedTypeSymbol type) => "Entity<" + ComponentName(type) + ">";

        // What is assigned to such a static: said to be an entity with the class, which C# has checked.
        string StaticReferenceValue(ExpressionSyntax left, string value)
        {
            left = Strip(left);
            if (value == "default" || !(left is IdentifierNameSyntax || left is MemberAccessExpressionSyntax) || !(StaticReference(model.GetSymbolInfo(left).Symbol) is INamedTypeSymbol type))
                return value;
            // `this` in a method the simulation runs for the class's entities is one already
            if (value == "this" && code != null && code.Entry && Same(code.Identity, type))
                return value;
            string typed = TypedReference(type);
            return value.StartsWith(typed + "(", StringComparison.Ordinal) ? value : typed + "(" + value + ")";
        }

        // ---- The study: what a method uses of statics ----

        StaticsRecord RecordOf(INamedTypeSymbol owner)
        {
            if (!statics.TryGetValue(owner, out var record))
                statics[owner] = record = new StaticsRecord { Owner = owner, Name = IsScaleKey(owner) ? ScaleName : IsScenesKey(owner) ? ScenesNamed : IsReachedKey(owner) ? ReachedNamed : owner.Name + "Statics" };
            return record;
        }

        // A static of a simulated class named by the simulation's code: a registry asks for its query, and any other
        // for the class's singleton. True where the name was one.
        bool StaticUse(Facts f, ExpressionSyntax at, ISymbol symbol, Access use)
        {
            if (symbol == null || !symbol.IsStatic)
                return false;
            // A static property with code is read as its expression: what that names is what the code uses
            if (IsStaticCode(symbol))
            {
                StaticCodeUses(f, symbol);
                return true;
            }
            if (registries.TryGetValue(symbol, out var registry))
            {
                // The class adding and removing itself asks for nothing: the entity is in the query while it has the class
                bool keeping = at?.Parent is MemberAccessExpressionSyntax through && through.Expression == at && through.Parent is InvocationExpressionSyntax
                    && (through.Name.Identifier.ValueText == "Add" || through.Name.Identifier.ValueText == "Remove");
                if (!keeping && !f.Queries.Any(q => Same(q.Type, registry.Of) && !q.Inactive && !q.Owned))
                    f.Queries.Add(new FoundQuery { Type = registry.Of });
                return true;
            }
            if (!IsMatchStatic(symbol) || !Keepable(symbol))
                return false;
            var owner = symbol.ContainingType;
            RecordOf(owner).Kept.Add(symbol);
            f.Statics[owner] = f.Statics.TryGetValue(owner, out var known) ? Max(known, use) : use;
            return true;
        }

        // Whether a static's value is one the simulation can keep: not an object of Unity's or of plain C#'s
        bool Keepable(ISymbol symbol)
        {
            var type = StaticType(symbol);
            // A GameObject or a Transform the simulation's code names is the entity it is of, and so is each one a
            // static collection holds (Identity.Objects; Identity.Children for the hierarchy's waypoints)
            if (type != null && objectFields.Contains(symbol))
                return true;
            return type != null && !HoldsBase(type) && !IsUnityOwn(type) && !IsPlainOwn(type) && HasValue(type);
        }

        // A type the simulation has values of, as far as a static's own refusal goes: an object of .NET's (a
        // StringBuilder, a Random, a Stopwatch) is none, and is said as a static, where the code uses it
        static bool HasValue(ITypeSymbol type)
        {
            if (!(type is INamedTypeSymbol named) || named.IsValueType || named.SpecialType == SpecialType.System_String || IsIdentity(named))
                return true;
            if (IsCollection(named, "List") || IsCollection(named, "Dictionary") || IsCollection(named, "HashSet"))
                return named.TypeArguments.All(HasValue);
            return named.TypeKind != TypeKind.Class && named.TypeKind != TypeKind.Interface;
        }

        // A counted loop over a registry: a loop through the query, as a foreach over it is.
        void LearnCounted(Facts f, ForStatementSyntax loop)
        {
            if (!(Counted(loop, f.Model, out var index) is ISymbol list) || !registries.TryGetValue(list, out var registry))
                return;
            var query = f.Queries.FirstOrDefault(q => Same(q.Type, registry.Of) && !q.Inactive && !q.Owned);
            if (query == null)
                f.Queries.Add(query = new FoundQuery { Type = registry.Of });
            var declaration = RowAlias(loop, list, index, f.Model, out var alias);
            ILocalSymbol row = alias ?? index;
            if (declaration != null)
                registryAliases.Add(declaration);
            f.Found[row] = new FoundLoop { Query = query, Written = RowsWritten(f, loop.Statement, row, alias == null ? list : null) };
        }

        // ---- What a method is handed ----

        // The singleton of a class's statics, where code in `space` names it.
        string StaticsType(INamedTypeSymbol owner)
        {
            if (IsScaleKey(owner)) // The match's time scale (Identity.TimeScale)
                return ScaleSingleton;
            if (IsScenesKey(owner)) // ...and the match's scenes, where the code reads them (Identity.Scenes)
                return ScenesType;
            if (IsReachedKey(owner)) // ...and the nodes it finds from the scene's root (Godot.Found)
                return ReachedNamed;
            string of = SpaceOf(owner), name = RecordOf(owner).Name;
            return of.Length == 0 || of == space ? name : of + "." + name;
        }

        // Each class's singleton whose statics the method uses, `mut` where its code writes one.
        IEnumerable<string> StaticsParameters(Facts f) =>
            f.Statics.Keys.OrderBy(Qualified, StringComparer.Ordinal).Select(owner => (f.Statics[owner] == Access.Write ? "mut " : "") + StaticsType(owner) + " " + f.StaticsNames[owner]);

        string QueryParameter(FoundQuery query) =>
            "query (" + (query.Owned ? "Owner owner, " : "") + (query.Read ? (query.Changed ? "mut " : "") + QueryComponent(query) + " " + query.Binding : "with " + QueryComponent(query))
            + (IsRigidbody(query.Type) ? ", without Box3D.CharacterController" : "") // (a character's own body is no PurrRigidbody: Unity.Physics.OwnBody)
            + InactiveQueryFilter(query) + ") " + query.Name;

        // What a function is handed that is no entity's, after everything else: the statics, and the queries its
        // loops go through.
        IEnumerable<string> SharedParameters(Facts f) => StaticsParameters(f).Concat(f.Queries.Select(QueryParameter));

        // ---- What is written ----

        // A use of a static that changes, by the simulation's code: the field of its class's singleton.
        string MatchStatic(ExpressionSyntax at, ISymbol symbol)
        {
            if (!IsMatchStatic(symbol) || registries.ContainsKey(symbol))
                return null;
            var owner = symbol.ContainingType;
            if (!Keepable(symbol))
                return RefuseAt(at, "PCS0530", $"`{symbol.Name}` is a static `{Describe(StaticType(symbol))}`, which simulated code can't {(IsWritten(at) ? "change" : "read")}. Keep the values you need in their own statics (an `int`, a `Vector3`), or use a reference to a simulated class: `public static {owner.Name} Instance;`.");
            if (code == null)
                return RefuseAt(at, "PCS0521", $"`{symbol.Name}` is a static shared by the match, which only a method can read. Move this into a method, out of the property, operator or constant.");
            if (!code.StaticsNames.TryGetValue(owner, out var name))
            {
                // Learned as the code is written (a function nothing had called): the study settles it
                StaticUse(code, at, symbol, IsWritten(at) ? Access.Write : Access.Read);
                Settle();
                name = code.StaticsNames[owner];
            }
            RecordOf(owner).Kept.Add(symbol);
            ResultUsed(at, symbol);
            // Said where the schedule keeps a method that runs for each entity on one thread for it: a total that
            // only adds is gathered after the entities, and purrc alone knows which changes are such. (A handler, a
            // command, a static [Simulate] method that runs once a tick: none runs on threads, and none is told.)
            if ((IsWritten(at) || ChangesPlace(at, model)) && Threaded && staticWritesSaid.Add(code.Method.Name + "/" + Qualified(code.Method.ContainingType) + "/" + Qualified(owner)))
            {
                var type = StaticType(symbol);
                string gathered = IsCollection(type, "List") ? $"`{symbol.Name}.Add(...)`"
                    : type.SpecialType >= SpecialType.System_SByte && type.SpecialType <= SpecialType.System_Double ? $"`{symbol.Name} += amount;`, `-=`, `++`" : null;
                // What an add takes from its entity has to be plain values (numbers, fields, locals) for purrc to make
                // it after the entities: an amount read from a list or an array, or worked out by a method of the
                // game's, in the statement that adds it keeps the add where it is, and a local on the line before
                // is all it takes
                SyntaxNode place = at;
                while (place.Parent is MemberAccessExpressionSyntax through && through.Name == place) place = through;
                string amount = gathered != null && place.Parent is AssignmentExpressionSyntax add && add.Left == place
                    && (add.IsKind(SyntaxKind.AddAssignmentExpression) || add.IsKind(SyntaxKind.SubtractAssignmentExpression))
                    && add.Right.DescendantNodesAndSelf().Any(n => n is ElementAccessExpressionSyntax
                        || n is InvocationExpressionSyntax call && model.GetSymbolInfo(call).Symbol is IMethodSymbol called && called.DeclaringSyntaxReferences.Length > 0)
                    ? $" Put the amount in a local first: `var amount = {add.Right}; {symbol.Name} {add.OperatorToken.Text} amount;`."
                    : "";
                ReportThread(at, "PCS0931", $"Changing the static `{symbol.Name}` here keeps {(code.Entry ? $"`{code.Method.Name}`" : $"every method that calls {CalledSaid(code.Method)}")} on one thread. "
                    + (gathered != null
                        ? $"Only add to it ({gathered}) in a method that doesn't read it, or change it once a tick in a static [Simulate] method with no parameters." + amount
                        : "Change it once a tick, in a static [Simulate] method with no parameters."),
                    "it changes the singleton " + RecordOf(owner).Name);
            }
            return name + "." + symbol.Name;
        }

        readonly HashSet<string> staticWritesSaid = new HashSet<string>(StringComparer.Ordinal);

        // `All.Count` of a registry: how many entities have the class, counted. Null where `m` is no such read.
        string RegistryCount(MemberAccessExpressionSyntax m)
        {
            if (code == null || m.Name.Identifier.ValueText != "Count" || !(RegistryOf(m.Expression, model) is Registry registry))
                return null;
            var query = code.Queries.FirstOrDefault(q => Same(q.Type, registry.Of) && !q.Inactive && !q.Owned);
            if (query == null)
                return null;
            string type = registry.Of.Name, name = "CountOf" + Qualified(registry.Of).Replace(".", "");
            helpers[name] = "// How many entities have a " + type + ": what counting a list every " + type + " adds itself to gives\n" +
                $"cached int {name}(query (with {Qualified(registry.Of)}) rows)\n" +
                "{\n" +
                "    mut var count = 0;\n" +
                "    foreach (var row in rows)\n" +
                "        count += 1;\n" +
                "    return count;\n" +
                "}\n";
            return name + "(" + query.Name + ")";
        }

        // `All.Add(this);` and `All.Remove(this);` of a registry in a method the simulation runs: nothing, the entity
        // being in the query for as long as it has the class.
        bool IsRegistryKeeping(StatementSyntax s) => s is ExpressionStatementSyntax line && IsRegistryKeeping(line.Expression);

        bool IsRegistryKeeping(ExpressionSyntax e) =>
            Strip(e) is InvocationExpressionSyntax call && call.Expression is MemberAccessExpressionSyntax access
            && (access.Name.Identifier.ValueText == "Add" || access.Name.Identifier.ValueText == "Remove") && RegistryOf(access.Expression, model) != null;

        // `DontDestroyOnLoad(gameObject);` of the code's own object, which a manager's first method ends with: its entity
        // leaves its scene, `Scene.Keep(entity)`, so a load of another scene, or of the same again, leaves it, as Unity's
        // does; the runner moves its GameObject to Unity's DontDestroyOnLoad.
        bool KeepsAcrossScenes(ExpressionSyntax e, CachedModel m)
        {
            if (!(Strip(e) is InvocationExpressionSyntax call))
                return false;
            string named = call.Expression is IdentifierNameSyntax id ? id.Identifier.ValueText
                : call.Expression is MemberAccessExpressionSyntax access ? access.Name.Identifier.ValueText : null;
            // Godot's: `Reparent(GetTree().Root)` of the node's own, which a scene change doesn't free
            if (named == "Reparent")
                return KeepsGodotNode(call, m);
            if (call.ArgumentList.Arguments.Count != 1)
                return false;
            if (named != "DontDestroyOnLoad" || !(m.GetSymbolInfo(call).Symbol is IMethodSymbol method) || !InUnity(method.ContainingType))
                return false;
            var kept = Strip(call.ArgumentList.Arguments[0].Expression);
            if (kept is MemberAccessExpressionSyntax own && own.Expression is ThisExpressionSyntax)
                return own.Name.Identifier.ValueText == "gameObject" || own.Name.Identifier.ValueText == "transform";
            return kept is ThisExpressionSyntax || kept is IdentifierNameSyntax name && (name.Identifier.ValueText == "gameObject" || name.Identifier.ValueText == "transform")
                && m.GetSymbolInfo(name).Symbol is IPropertySymbol;
        }

        // `Reparent(GetTree().Root)` (or `this.`'s, and `GetTree()` as `this.GetTree()`), with keepGlobalTransform or not:
        // the node's own entity leaves its scene, as Unity's DontDestroyOnLoad
        bool KeepsGodotNode(InvocationExpressionSyntax call, CachedModel m)
        {
            var args = call.ArgumentList.Arguments;
            if (args.Count < 1 || args.Count > 2 || !(m.GetSymbolInfo(call).Symbol is IMethodSymbol method) || !IsGodot(method.ContainingType))
                return false;
            if (call.Expression is MemberAccessExpressionSyntax own && !(own.Expression is ThisExpressionSyntax))
                return false;
            return GodotTreeOf(args[0].Expression, m, out _) == GodotTree.Root;
        }

        // What the match says, once, of an object kept that is under another (Scene.Keep's words): the class, where its
        // code keeps it and the fix, in the engine's words
        string KeepWords(SyntaxNode at, string cls = null)
        {
            var place = at.GetLocation().GetLineSpan();
            string where = System.IO.Path.GetFileName(place.Path) + ":" + (place.StartLinePosition.Line + 1);
            cls ??= code?.Identity?.Name ?? "This object";
            return IsGodotHost
                ? $"{cls} ({where}) keeps itself with `Reparent(GetTree().Root)`, but it isn't at the top of its scene: it is under another node. Only a node at the top of its scene is kept when the scene changes, so this one stays in its scene. Keep the node at the top that it's under instead, or make this one a child of the scene's root."
                : $"{cls} ({where}) keeps its object with `DontDestroyOnLoad(gameObject)`, but the object isn't at the top of its scene: it is under another object. Only an object at the top of its scene is kept across scene loads, so this one stays in its scene. Keep the object at the top that it's under instead, move this one to the top of the scene, or call `transform.SetParent(null)` before it.";
        }

        // The identity's facts' `keeps`: where its code first keeps its own object across scene loads. The bake refuses the
        // class on an object that isn't at the top of its scene or prefab, which Unity wouldn't keep (an
        // error, not a line and nothing; compiler/cli/unity_assets.c, check_identities)
        string KeepsKey(INamedTypeSymbol identity, Func<string, string> path)
        {
            foreach (var part in identity.DeclaringSyntaxReferences.Select(r => r.GetSyntax()).OfType<ClassDeclarationSyntax>().Where(d => !IsShownTree(d.SyntaxTree)))
            {
                var m = ModelOf(part.SyntaxTree);
                foreach (var node in part.DescendantNodes())
                {
                    var line = node is ExpressionStatementSyntax statement ? statement.Expression
                        : node is ArrowExpressionClauseSyntax arrow && arrow.Parent is MethodDeclarationSyntax ? arrow.Expression : null;
                    if (line == null || !KeepsAcrossScenes(line, m))
                        continue;
                    var at = line.GetLocation().GetLineSpan();
                    return "      \"keeps\": { \"file\": " + Json(path(at.Path)) + ", \"line\": " + (at.StartLinePosition.Line + 1) + " },\n";
                }
            }
            return "";
        }

        bool KeepsAcrossScenes(ExpressionSyntax line, int depth)
        {
            if (!(KeptLine(line) is string kept))
                return false;
            Line(depth, kept);
            if (KeptParts(line) is string parts)
                Line(depth, parts);
            return true;
        }

        // ...as the line the match runs for it, or null
        string KeptLine(ExpressionSyntax line)
        {
            if (code?.Identity == null || !KeepsAcrossScenes(line, model))
                return null;
            sceneChanges = true;
            return "Scene.Keep(" + OwnEntity(line) + ", " + Quote(KeepWords(line)) + ");";
        }

        // ...then what goes with a node of Godot's and is under nothing in the match: its scene's bodies. null where none can
        string KeptParts(ExpressionSyntax line) => IsGodotHost && GodotChangesScene ? "Godot.KeepParts(" + OwnEntity(line) + ");" : null;

        // An [On<T>] method that does nothing but keep a registry (`[On<Events.Destroyed>] void Gone() { All.Remove(this); }`):
        // nothing is left of it, so no handler is written for it to run each time.
        bool OnlyKeepsRegistry(MethodDeclarationSyntax syntax)
        {
            if (registries.Count == 0)
                return false;
            if (syntax.ExpressionBody != null)
                return IsRegistryKeeping(syntax.ExpressionBody.Expression);
            return syntax.Body != null && syntax.Body.Statements.Count > 0 && syntax.Body.Statements.All(IsRegistryKeeping);
        }

        // A marked message that only keeps a registry leaves no handler, so nothing waits for one (Identity.Messages)
        bool LeavesNothing(IMethodSymbol method)
        {
            if (registries.Count == 0)
                return false;
            var syntax = method.DeclaringSyntaxReferences.Select(r => r.GetSyntax()).OfType<MethodDeclarationSyntax>().FirstOrDefault(s => s.Body != null || s.ExpressionBody != null);
            if (syntax == null)
                return false;
            var saved = model;
            model = ModelOf(syntax.SyntaxTree);
            try
            {
                return OnlyKeepsRegistry(syntax);
            }
            finally
            {
                model = saved;
            }
        }

        // The singletons, after everything that could name a static was written.
        void StaticsDeclarations()
        {
            foreach (var record in statics.Values.Where(r => r.Kept.Count > 0).OrderBy(r => Qualified(r.Owner), StringComparer.Ordinal))
            {
                var owner = record.Owner;
                var fields = MembersInOrder(owner).Where(record.Kept.Contains).ToList();
                var first = fields[0].DeclaringSyntaxReferences[0].GetSyntax();
                From(first);
                Into(SpaceOf(owner), owner);
                string key = space + "/" + record.Name;
                if (names.TryGetValue(key, out var other))
                    Report(first, "PCS0019", $"The simulation needs the name `{record.Name}` for `{owner.Name}`'s statics, and {Where(other)} declares one too. Rename that.");
                else
                    names[key] = fields[0];
                if (output.Length > 0)
                    output.Append('\n');
                Line(0, $"// The statics of `{owner.Name}` that the simulation's code reads or writes: one value each for the match");
                Line(0, "singleton " + record.Name);
                Said(Qualified(owner) + "Statics", owner.Name);
                Line(0, "{");
                var saved = model;
                var savedCode = code;
                code = null;
                foreach (var field in fields)
                {
                    if (HeardStatic(field)) // A `static event` the simulation's code subscribes to (Identity.Events)
                        continue;
                    model = ModelOf(field.DeclaringSyntaxReferences[0].SyntaxTree);
                    fieldTypeSaid = StaticReference(field) is INamedTypeSymbol held ? TypedReference(held) : null;
                    record.Defaults[field] = Field(field, "singleton", anyAccess: true);
                    fieldTypeSaid = null;
                }
                model = saved;
                code = savedCode;
                Line(0, "}");
                foreach (var field in fields)
                    if (ones.TryGetValue(field, out var one))
                        OneKept(record, field, one);
            }
        }

        // ---- Plain C# ----

        // What plain C# does to a static the simulation keeps, or reads of a registry only the simulation fills.
        // (`names`: those of the file that are spelled as one of PlainStaticNames)
        void PlainStatics(SyntaxNode body, CachedModel m, IMethodSymbol method, string name, SimpleNameSyntax[] names)
        {
            if (statics.Count == 0 && registries.Count == 0)
                return;
            // A static property with code is read where it is named: what its expression reads is said there
            if (method.AssociatedSymbol is IPropertySymbol own && StaticCode(own, out _) != null)
                return;
            bool message = IsHostMessage(method);
            foreach (var id in names.In(body))
            {
                var symbol = m.GetSymbolInfo(id).Symbol;
                if (symbol == null || !symbol.IsStatic || symbol.ContainingType == null || !(symbol is IFieldSymbol || symbol is IPropertySymbol))
                    continue;
                PlainStatic(Whole(id), Whole(id), symbol, m, method, name, message, null);
            }
        }

        // The names PlainStatic has something to say of, or reads through: a registry's, a kept static's, and a static
        // property's of the game's
        HashSet<string> plainStaticNames;
        HashSet<string> PlainStaticNames()
        {
            if (plainStaticNames != null)
                return plainStaticNames;
            plainStaticNames = new HashSet<string>(registries.Keys.Concat(statics.Values.SelectMany(s => s.Kept)).Select(s => s.Name), StringComparer.Ordinal);
            foreach (var tree in trees)
                foreach (var property in tree.Declared<PropertyDeclarationSyntax>())
                    if (property.Modifiers.Any(SyntaxKind.StaticKeyword))
                        plainStaticNames.Add(property.Identifier.ValueText);
            return plainStaticNames;
        }

        // One static plain C# names at `at`: `e` is where it is used, which is the property's own code where the
        // static is read through a static property (`Creep.Alive` for `All.Count`).
        void PlainStatic(ExpressionSyntax at, ExpressionSyntax e, ISymbol symbol, CachedModel m, IMethodSymbol method, string name, bool message, HashSet<ISymbol> through)
        {
            if (StaticCode(symbol, out _) is ExpressionSyntax value)
            {
                through = through ?? new HashSet<ISymbol>(SymbolEqualityComparer.Default);
                if (!through.Add(symbol.OriginalDefinition))
                    return;
                var inner = ModelOf(value.SyntaxTree);
                foreach (var read in value.DescendantNodesAndSelf().OfType<SimpleNameSyntax>())
                    if (inner.GetSymbolInfo(read).Symbol is ISymbol named && named.IsStatic && named.ContainingType != null && (named is IFieldSymbol || named is IPropertySymbol))
                        PlainStatic(at, Whole(read), named, inner, method, name, message, through);
                return;
            }
            string by = through == null ? "" : $" (read through `{at}`)";
            if (registries.TryGetValue(symbol, out var registry))
            {
                // The class's own adding and removing, where Unity runs them, keep this machine's list
                if (!registry.SimulationAdds || e.Parent is MemberAccessExpressionSyntax keeping && keeping.Parent is InvocationExpressionSyntax
                    && (keeping.Name.Identifier.ValueText == "Add" || keeping.Name.Identifier.ValueText == "Remove"))
                    return;
                var span = registry.AddedAt.GetLocation().GetLineSpan();
                var adding = registry.AddedAt.Ancestors().OfType<MethodDeclarationSyntax>().FirstOrDefault();
                string adder = adding?.Identifier.ValueText;
                // A message marked [On<T>], or its form, is the simulation's: unmarked, the same line is Unity's, on each
                // machine. What else it does stays in the simulation's handler of its event, said alike of a message and
                // its form (the porter reads the two as one, Porter.Forms.cs)
                string heard = adding != null && ModelOf(adding.SyntaxTree).GetDeclaredSymbol(adding) is IMethodSymbol added ? MessageOf(added) : null;
                string instead = $"Fill it in {(heard != null ? "unmarked messages" : "Unity's messages")} instead: `void OnEnable() {{ {symbol.Name}.Add(this); }}` and `void OnDisable() {{ {symbol.Name}.Remove(this); }}`."
                    + (heard != null ? $" Keep the rest of `{adder}` in its [On<Events.{FormEvent(heard).Split('.').Last()}>] method." : "");
                // A helper no code of the game's calls yet (one kept for classes under its own): it is plain C# until the
                // simulation's code calls it, which is the other way out
                bool uncalled = !message && method.MethodKind == MethodKind.Ordinary && method.DeclaredAccessibility != Accessibility.Public && !NamedInCode(method);
                string later = uncalled ? $" Or call `{name}` from simulated code, which sees the list filled." : "";
                Report(at, "PCS0533", $"`{symbol.Name}` is empty in plain C#{by}, because an [On<T>] method fills it ({System.IO.Path.GetFileName(span.Path)} line {span.StartLinePosition.Line + 1}). {instead}{later}");
                return;
            }
            // `Instance = this;` in `Awake` and what else Unity runs of such a static keep plain C#'s own, as written
            if (!statics.TryGetValue(symbol.ContainingType, out var record) || !record.Kept.Contains(symbol) || ones.ContainsKey(symbol))
                return;
            // A [Local] static is this machine's own and no match's, so what plain C# does with it is right as written
            if (IsLocalMember(symbol))
                return;
            // A read is right as written: Unity's side stores the match's value into the C# static before any Update
            // (the facts' `statics`, below). One of a type
            // plain C# can't be shown is said there, where the assembly's code is read (the post-processor)
            if (!ChangesPlace(e, m))
                return;
            string why = listed.TryGetValue(symbol, out var use)
                ? $" The simulation keeps this list because it is {use.Value}, {System.IO.Path.GetFileName(use.Key.GetLocation().GetLineSpan().Path)} line {use.Key.GetLocation().GetLineSpan().StartLinePosition.Line + 1}."
                : "";
            Report(at, "PCS0506", $"`{symbol.Name}` is a static shared by the match, and `{name}` is plain C#, so it can't change it.{why} "
                + Sentence((message ? InsteadOfMessage(method.Name, null, method) : null) ?? "Put the change in a [Command] method and call that here"));
        }

        // What Unity's side needs to put a class's statics where plain C# reads them: the singleton, and each field
        // as an identity's own is said. `"plain": true` is one plain C# keeps for itself, which Unity's side leaves
        // as plain C# set it: `Instance = this;` in an `Awake` Unity runs on each machine (SortOne), where the
        // simulation's own is the entity made first and this machine's the object that woke; and a `static readonly`
        // table nothing changes.
        string StaticsRecordJson(INamedTypeSymbol owner, List<Shape> shapes, List<INamedTypeSymbol> enums)
        {
            if (!statics.TryGetValue(owner, out var record) || record.Kept.Count == 0)
                return null;
            // A `static event`'s list is the simulation's alone: plain C#'s delegate stays as plain C# set it (Identity.Events)
            var fields = MembersInOrder(owner).Where(record.Kept.Contains).Where(member => !(member is IEventSymbol)).ToList();
            if (fields.Count == 0)
                return null;
            return "{ \"singleton\": " + Json(Qualified(owner) + "Statics") + ", \"fields\": [" + string.Join(", ", fields.Select(field =>
                "{ \"name\": " + Json(field.Name) + ", \"key\": " + Json(field is IPropertySymbol ? "<" + field.Name + ">k__BackingField" : field.Name)
                + ", \"kind\": " + Json(IsLocalMember(field) ? "local" : "state") + ", \"shape\": " + ShapeOf(StaticType(field), field, shapes, enums).ToString(System.Globalization.CultureInfo.InvariantCulture)
                + (record.Defaults.TryGetValue(field, out var value) && value != null ? ", \"default\": " + Json(value) : "")
                + (ones.ContainsKey(field) || heldReadonly.Contains(field) ? ", \"plain\": true" : "") + " }")) + "] }";
        }
    }
}
