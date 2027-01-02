// A closed hierarchy of the game's own data, kept as one tagged value.
//
// An interface or an abstract class of the game's, and the plain classes under it (Lowerer.Data.cs), each made in
// code: `interface IOrder { void Carry(Unit by); }`, `abstract class Order : IOrder { protected int weight; }`,
// `class Haul : Order { int trips; public override void Carry(Unit by) { ... } }`. The simulation keeps a value of any
// of them as one struct named for the root (the first interface, else the class at the top): `kind`, which class the
// value is of (1 up, in the files' order; 0 is `null`), and every class's fields side by side, with no defaults.
//
//  - **The bytes are one way for one value.** A class's maker sets `kind`, the fields its classes declare and their
//    initializers, and nothing else: every field no class of its lineage has stays zero, and a value's kind changes
//    only where a whole value is put in its place. Two equal values are equal bytes, in a snapshot and in the hash.
//  - **A slot** is a method a class overrides or an interface declares. The struct has a method by its name that runs
//    the body of the value's kind, by a test of `kind`, and does nothing (or returns `default`) for 0 and for a number
//    no class has, as one read from a restored or packed value may be. Each body is a method of its own, `Haul_Carry`,
//    which `base.Carry(...)` calls.
//  - **What a call through a slot reaches** is what any body reaches: the slot's facts are learned as those of a method
//    that calls each body (Identity.Facts, Learn), so its caller is handed what the bodies need, and a parameter is
//    `mut`, or an entity, where it is for any body.
//  - **`null` is kind 0**: `x == null` is `x.kind == 0`, a call on it does nothing, as a call on a missing component
//    does, `x is Haul` tests the kinds under `Haul`, and a cast is the value itself.
//  - What the classes have that a value can't keep is refused where the root is named, with what to write
//    (FamilyJudge); a value the Inspector or an asset fills is the bake's, which writes no class yet (PCS0570).

using System;
using System.Collections.Generic;
using System.Linq;
using System.Runtime.CompilerServices;
using System.Text;
using Microsoft.CodeAnalysis;
using Microsoft.CodeAnalysis.CSharp;
using Microsoft.CodeAnalysis.CSharp.Syntax;

namespace PurrNet.Cheetah.CSharp
{
    public sealed partial class Lowerer
    {
        // ---- The families ----

        sealed class Family
        {
            public INamedTypeSymbol Root;
            public readonly List<INamedTypeSymbol> Members = new List<INamedTypeSymbol>();  // classes and interfaces, in the files' order
            public readonly List<INamedTypeSymbol> Kinds = new List<INamedTypeSymbol>();    // the classes a value is of: kind = index + 1
            public readonly List<ISymbol> Fields = new List<ISymbol>();                      // fields and auto-properties, one of each name
            public readonly List<IMethodSymbol> Slots = new List<IMethodSymbol>();
            public readonly Dictionary<IMethodSymbol, IMethodSymbol> SlotOf = new Dictionary<IMethodSymbol, IMethodSymbol>(SymbolEqualityComparer.Default);
            public readonly HashSet<string> Mangled = new HashSet<string>(StringComparer.Ordinal); // names a plain method shares with another member
            public string Tag = "kind";
            public string Clash;    // two interface methods one method implements
            bool judged, judging;
            string why;

            public bool Judging => judging;

            // Why the simulation can't keep the family as a value; null where it can. Worked out once, when first asked:
            // a family whose fields hold another asks that one's while it is being worked out.
            public string Why
            {
                get
                {
                    if (judged || judging)
                        return judged ? why : null;
                    judging = true;
                    try
                    {
                        why = FamilyJudge(this);
                    }
                    finally
                    {
                        judging = false;
                        judged = true;
                    }
                    return why;
                }
            }

            public bool Has(ITypeSymbol type) => type is INamedTypeSymbol named && Members.Contains(named.OriginalDefinition, SymbolEqualityComparer.Default);
        }

        sealed class Families
        {
            public readonly Dictionary<INamedTypeSymbol, Family> Of = new Dictionary<INamedTypeSymbol, Family>(SymbolEqualityComparer.Default);
        }

        // Each compilation's, found once: a symbol is its compilation's own, and is forgotten with it
        static readonly ConditionalWeakTable<IAssemblySymbol, Families> families = new ConditionalWeakTable<IAssemblySymbol, Families>();

        // The family a class or an interface of the game's is in: null where it is in none (a plain class alone is data
        // as before, Lowerer.Data.cs).
        static Family FamilyOf(ITypeSymbol type)
        {
            if (!(type is INamedTypeSymbol named) || named.TypeKind != TypeKind.Class && named.TypeKind != TypeKind.Interface
                || named.DeclaringSyntaxReferences.Length == 0 || named.ContainingAssembly == null)
                return null;
            var found = families.GetValue(named.ContainingAssembly, FindFamilies);
            return found.Of.TryGetValue(named.OriginalDefinition, out var family) ? family : null;
        }

        // ...and one the simulation keeps
        static Family KeptFamily(ITypeSymbol type) => FamilyOf(type) is Family family && family.Why == null ? family : null;

        // The class the study of what is changed (Lowerer.Data.Changed.cs) counts a data class as: a closed
        // hierarchy's classes are one value, its root.
        static INamedTypeSymbol DataKey(INamedTypeSymbol type) => KeptFamily(type) is Family family ? family.Root.OriginalDefinition : type.OriginalDefinition;

        // (Lowerer.Parts.cs)
        static int SourceOrder(INamedTypeSymbol a, INamedTypeSymbol b) => ByPlace.Compare(PartsByPlace(a).First(), PartsByPlace(b).First());

        // The classes joined by what they derive from and the interfaces of the game's they implement. A group is a
        // family where it is more than one class, or has an interface or an abstract class; it is none where an interface
        // of it is implemented by something else too (a simulated class, a struct, Unity's), or a class of it derives
        // from a class of another kind: those keep what is said of them already.
        static Families FindFamilies(IAssemblySymbol assembly)
        {
            var found = new Families();
            var types = new List<INamedTypeSymbol>();
            void walk(INamespaceOrTypeSymbol container)
            {
                foreach (var member in container.GetMembers())
                {
                    if (member is INamespaceSymbol space)
                        walk(space);
                    else if (member is INamedTypeSymbol type && type.DeclaringSyntaxReferences.Length > 0 && !IsGenerated(type))
                    {
                        types.Add(type);
                        walk(type);
                    }
                }
            }
            walk(assembly.GlobalNamespace);
            bool games(INamedTypeSymbol t) => t != null && t.DeclaringSyntaxReferences.Length > 0 && !IsGenerated(t) && SymbolEqualityComparer.Default.Equals(t.ContainingAssembly, assembly);
            bool gameInterface(INamedTypeSymbol t) => t.TypeKind == TypeKind.Interface && games(t) && !IsMarker(t);

            var parent = new Dictionary<INamedTypeSymbol, INamedTypeSymbol>(SymbolEqualityComparer.Default);
            var spoiled = new HashSet<INamedTypeSymbol>(SymbolEqualityComparer.Default);
            INamedTypeSymbol find(INamedTypeSymbol t)
            {
                if (!parent.ContainsKey(t))
                    parent[t] = t;
                while (!SymbolEqualityComparer.Default.Equals(parent[t], t))
                    t = parent[t];
                return t;
            }
            void join(INamedTypeSymbol a, INamedTypeSymbol b)
            {
                var x = find(a);
                var y = find(b);
                if (!SymbolEqualityComparer.Default.Equals(x, y))
                    parent[y] = x;
            }
            foreach (var type in types)
            {
                if (type.TypeKind == TypeKind.Class && IsPlainClass(type))
                {
                    find(type);
                    var above = type.BaseType;
                    if (above != null && above.SpecialType != SpecialType.System_Object)
                    {
                        if (above.TypeKind == TypeKind.Class && games(above.OriginalDefinition) && IsPlainClass(above.OriginalDefinition))
                            join(type, above.OriginalDefinition);
                        else
                            spoiled.Add(type);
                    }
                    foreach (var implemented in type.Interfaces)
                    {
                        if (gameInterface(implemented.OriginalDefinition))
                            join(type, implemented.OriginalDefinition);
                        else
                            spoiled.Add(type);
                    }
                }
                else if (gameInterface(type))
                {
                    find(type);
                    foreach (var above in type.Interfaces)
                        if (gameInterface(above.OriginalDefinition))
                            join(type, above.OriginalDefinition);
                }
                else
                {
                    // Something no plain class implements an interface of the game's: the interface is that one's too
                    foreach (var implemented in type.AllInterfaces)
                        if (gameInterface(implemented.OriginalDefinition))
                            spoiled.Add(implemented.OriginalDefinition);
                }
            }
            var groups = new Dictionary<INamedTypeSymbol, List<INamedTypeSymbol>>(SymbolEqualityComparer.Default);
            foreach (var type in parent.Keys.ToList())
            {
                var root = find(type);
                if (!groups.TryGetValue(root, out var list))
                    groups[root] = list = new List<INamedTypeSymbol>();
                list.Add(type);
            }
            foreach (var group in groups.Values)
            {
                if (group.Any(spoiled.Contains))
                    continue;
                // A class alone is a data class; an interface no class of the game's implements (or an abstract class
                // nothing derives from) is another object's code, which no value can be of
                if (group.Count == 1 && group[0].TypeKind == TypeKind.Class && !group[0].IsAbstract
                    || !group.Any(t => t.TypeKind == TypeKind.Class && !t.IsAbstract))
                    continue;
                group.Sort(SourceOrder);
                var family = new Family();
                family.Members.AddRange(group);
                family.Root = group.FirstOrDefault(t => t.TypeKind == TypeKind.Interface)
                    ?? group.First(t => t.BaseType == null || !group.Contains(t.BaseType.OriginalDefinition, SymbolEqualityComparer.Default));
                family.Kinds.AddRange(group.Where(t => t.TypeKind == TypeKind.Class && !t.IsAbstract));
                FamilyShape(family);
                foreach (var member in group)
                    found.Of[member] = family;
            }
            return found;
        }

        // A family's fields, its slots and the methods each fills, and the names a plain method shares.
        static void FamilyShape(Family family)
        {
            var names = new HashSet<string>(StringComparer.Ordinal);
            foreach (var type in family.Members.Where(t => t.TypeKind == TypeKind.Class))
                foreach (var member in MembersByPlace(type))
                    if (!member.IsStatic && !member.IsImplicitlyDeclared && (member is IFieldSymbol field && !field.IsConst || member is IPropertySymbol property && IsAutoProperty(property))
                        && names.Add(member.Name))
                        family.Fields.Add(member);
            while (names.Contains(family.Tag))
                family.Tag += "Of";

            // Which interface method each method that implements one fills
            var fills = new Dictionary<IMethodSymbol, IMethodSymbol>(SymbolEqualityComparer.Default);
            foreach (var type in family.Members.Where(t => t.TypeKind == TypeKind.Class))
                foreach (var implemented in type.AllInterfaces.Where(family.Has))
                    foreach (var declared in implemented.GetMembers().OfType<IMethodSymbol>().Where(m => m.MethodKind == MethodKind.Ordinary && !m.IsStatic))
                    {
                        if (!(type.FindImplementationForInterfaceMember(declared) is IMethodSymbol body))
                            continue;
                        var top = Top(body.OriginalDefinition);
                        if (fills.TryGetValue(top, out var other) && !Same(other, declared.OriginalDefinition))
                            family.Clash ??= $"`{type.Name}.{body.Name}` implements both `{other.ContainingType.Name}.{other.Name}` and `{declared.ContainingType.Name}.{declared.Name}`. Rename one of the interface methods";
                        else
                            fills[top] = declared.OriginalDefinition;
                    }
            foreach (var type in family.Members)
                foreach (var method in MembersByPlace(type).OfType<IMethodSymbol>())
                {
                    if (method.IsStatic || method.MethodKind != MethodKind.Ordinary && method.MethodKind != MethodKind.ExplicitInterfaceImplementation)
                        continue;
                    var slot = SlotFor(family, method.OriginalDefinition, fills);
                    if (slot == null)
                        continue;
                    family.SlotOf[method.OriginalDefinition] = slot;
                    if (!family.Slots.Contains(slot, SymbolEqualityComparer.Default))
                        family.Slots.Add(slot);
                }
            // A plain method of a name another member uses too is written with its class's name before it
            var said = new Dictionary<string, int>(StringComparer.Ordinal);
            void say(string name) => said[name] = said.TryGetValue(name, out var n) ? n + 1 : 1;
            foreach (var name in names)
                say(name);
            foreach (var slot in family.Slots)
                say(slot.Name);
            foreach (var type in family.Members.Where(t => t.TypeKind == TypeKind.Class))
                foreach (var name in type.GetMembers().Where(m => !m.IsStatic && !m.IsImplicitlyDeclared
                             && (m is IMethodSymbol plain && plain.MethodKind == MethodKind.Ordinary && !family.SlotOf.ContainsKey(plain) || m is IPropertySymbol p && !IsAutoProperty(p)))
                             .Select(m => m.Name).Distinct())
                    say(name);
            foreach (var entry in said.Where(e => e.Value > 1))
                family.Mangled.Add(entry.Key);
        }

        static IMethodSymbol Top(IMethodSymbol method)
        {
            while (method.OverriddenMethod != null)
                method = method.OverriddenMethod.OriginalDefinition;
            return method;
        }

        // The slot a method of the family fills: an interface's method, or the method at the top of a chain of overrides.
        // Null for a plain method, which no class answers its own way.
        static IMethodSymbol SlotFor(Family family, IMethodSymbol method, Dictionary<IMethodSymbol, IMethodSymbol> fills)
        {
            if (method.ContainingType.TypeKind == TypeKind.Interface)
                return method.IsAbstract ? method : null;
            if (method.ExplicitInterfaceImplementations.FirstOrDefault() is IMethodSymbol explicitly && family.Has(explicitly.ContainingType))
                return explicitly.OriginalDefinition;
            var top = Top(method);
            if (!family.Has(top.ContainingType))
                return null;
            if (fills.TryGetValue(top, out var declared))
                return declared;
            return top.IsVirtual || top.IsAbstract || method.IsOverride ? top : null;
        }

        static bool HasBody(IMethodSymbol method) =>
            method.DeclaringSyntaxReferences.Select(r => r.GetSyntax()).OfType<MethodDeclarationSyntax>().Any(s => s.Body != null || s.ExpressionBody != null);

        static MethodDeclarationSyntax BodySyntax(IMethodSymbol method) =>
            method.DeclaringSyntaxReferences.Select(r => r.GetSyntax()).OfType<MethodDeclarationSyntax>().FirstOrDefault(s => s.Body != null || s.ExpressionBody != null);

        // The body a slot runs for a value of a class: the one the class, or the nearest class above it, declares.
        static IMethodSymbol BodyFor(Family family, IMethodSymbol slot, INamedTypeSymbol kind)
        {
            for (var at = kind; at != null && family.Has(at); at = at.BaseType?.OriginalDefinition)
                foreach (var method in at.GetMembers().OfType<IMethodSymbol>())
                    if (family.SlotOf.TryGetValue(method.OriginalDefinition, out var filled) && Same(filled, slot) && !method.IsAbstract && HasBody(method))
                        return method.OriginalDefinition;
            return null;
        }

        // Each body a slot may run, once, with the kinds it runs for
        static List<(IMethodSymbol Body, List<int> Kinds)> BodiesOf(Family family, IMethodSymbol slot)
        {
            var list = new List<(IMethodSymbol Body, List<int> Kinds)>();
            for (int i = 0; i < family.Kinds.Count; i++)
            {
                var body = BodyFor(family, slot, family.Kinds[i]);
                if (body == null)
                    continue;
                int at = list.FindIndex(e => Same(e.Body, body));
                if (at < 0)
                    list.Add((body, new List<int> { i + 1 }));
                else
                    list[at].Kinds.Add(i + 1);
            }
            return list;
        }

        // The methods of a slot: it, and each that fills it
        static IEnumerable<IMethodSymbol> SlotGroup(Family family, IMethodSymbol slot) =>
            new[] { slot }.Concat(family.SlotOf.Where(e => Same(e.Value, slot) && !Same(e.Key, slot)).Select(e => e.Key));

        // What a call of a family's method can run: the bodies of its slot (Identity.Objects, Reached). Empty for a
        // method of no family's.
        static IEnumerable<IMethodSymbol> FamilyFilling(IMethodSymbol method) =>
            RunFamily(method.ContainingType) is Family family && family.SlotOf.TryGetValue(method.OriginalDefinition, out var slot)
                ? SlotGroup(family, slot)
                : Enumerable.Empty<IMethodSymbol>();

        // What a family has that a value can't keep, said with what to write; null where it has none.
        static string FamilyJudge(Family family)
        {
            if (family.Clash != null)
                return family.Clash;
            var inside = new HashSet<INamedTypeSymbol>(family.Members, SymbolEqualityComparer.Default);
            var fields = new Dictionary<string, ISymbol>(StringComparer.Ordinal);
            foreach (var type in family.Members)
            {
                if (type.IsGenericType)
                    return $"`{type.Name}` has type parameters. Write a class for each type instead";
                if (type.IsRecord)
                    return $"`{type.Name}` is a record. Make it a class";
                foreach (var member in type.GetMembers())
                {
                    if (member.IsStatic || member.IsImplicitlyDeclared)
                        continue;
                    var syntax = member.DeclaringSyntaxReferences.FirstOrDefault()?.GetSyntax();
                    var modifiers = (syntax as MemberDeclarationSyntax ?? syntax?.FirstAncestorOrSelf<MemberDeclarationSyntax>())?.Modifiers ?? default;
                    if (modifiers.Any(m => m.IsKind(SyntaxKind.NewKeyword)))
                        return $"`{type.Name}.{member.Name}` hides an inherited member with `new`. Rename it";
                    switch (member)
                    {
                        case IEventSymbol raised:
                            return $"`{type.Name}` has a C# event (`{raised.Name}`)";
                        case IPropertySymbol property when type.TypeKind == TypeKind.Interface || property.IsVirtual || property.IsAbstract || property.IsOverride:
                            return $"`{type.Name}.{property.Name}` is a virtual property. Make it a method: `{Describe(property.Type)} Get{property.Name}()`";
                        case IPropertySymbol indexer when indexer.IsIndexer:
                            return $"`{type.Name}` has an indexer. Make it a method: `{Describe(indexer.Type)} At(...)`";
                        case IMethodSymbol body when type.TypeKind == TypeKind.Interface && body.MethodKind == MethodKind.Ordinary && !body.IsAbstract:
                            return $"`{type.Name}.{body.Name}` has a body in the interface. Move it to a base class: `abstract class {type.Name.TrimStart('I')}Base : {type.Name}`";
                        case IMethodSymbol generic when generic.IsGenericMethod && family.SlotOf.ContainsKey(generic.OriginalDefinition):
                            return $"`{type.Name}.{generic.Name}` is a generic virtual method. Write a method for each type instead";
                        case IMethodSymbol op when op.MethodKind == MethodKind.UserDefinedOperator || op.MethodKind == MethodKind.Conversion:
                            return $"`{type.Name}` has an operator. Make it a method";
                        case IMethodSymbol slot when family.SlotOf.ContainsKey(slot.OriginalDefinition) && slot.Parameters.FirstOrDefault(p => p.RefKind != RefKind.None || p.IsParams) is IParameterSymbol odd:
                            return $"`{type.Name}.{slot.Name}` takes `{odd.Name}` as `{(odd.IsParams ? "params" : odd.RefKind == RefKind.Out ? "out" : odd.RefKind == RefKind.In ? "in" : "ref")}`, which isn't supported in a virtual method. Return the value instead";
                        case IFieldSymbol field when !field.IsConst:
                        {
                            if (NotDataValue(field.Type, inside) is string why)
                                return $"its field `{type.Name}.{field.Name}` is {why}" + (why.EndsWith(HoldsItself, StringComparison.Ordinal) ? $". Store an index instead: `public int {field.Name};`" : "");
                            if (fields.TryGetValue(field.Name, out var other) && !Same(((IFieldSymbol)other).Type, field.Type))
                                return $"`{other.ContainingType.Name}.{field.Name}` and `{type.Name}.{field.Name}` have the same name but different types. Rename one";
                            fields[field.Name] = field;
                            break;
                        }
                        case IPropertySymbol auto when IsAutoProperty(auto):
                        {
                            if (NotDataValue(auto.Type, inside) is string why)
                                return $"its property `{type.Name}.{auto.Name}` is {why}";
                            if (fields.TryGetValue(auto.Name, out var other) && !(other is IPropertySymbol same && Same(same.Type, auto.Type)))
                                return $"`{other.ContainingType.Name}.{auto.Name}` and `{type.Name}.{auto.Name}` have the same name but different types. Rename one";
                            fields[auto.Name] = auto;
                            break;
                        }
                    }
                }
            }
            // Two slots of one name, or a slot named as a field is
            foreach (var slot in family.Slots)
            {
                if (family.Slots.FirstOrDefault(s => s.Name == slot.Name && !Same(s, slot)) is IMethodSymbol twin)
                    return $"`{slot.ContainingType.Name}.{slot.Name}` and `{twin.ContainingType.Name}.{twin.Name}` are virtual methods with the same name. Rename one";
                if (fields.TryGetValue(slot.Name, out var field))
                    return $"the field `{field.ContainingType.Name}.{field.Name}` and the method `{slot.ContainingType.Name}.{slot.Name}` have the same name. Rename one";
            }
            return null;
        }

        // ---- Names ----

        // A body of a slot: `Haul_Carry`, which the slot's method runs for the kinds it is the body of
        static string BodyName(Family family, IMethodSymbol method) =>
            method.ContainingType.Name + "_" + (family.SlotOf.TryGetValue(method.OriginalDefinition, out var slot) ? slot.Name : method.Name);

        // What a method of the family is called: a slot's by its name, a body by BodyName, a plain method by its own name,
        // with its class's before it where another member has that name
        static string FamilyMethodName(Family family, IMethodSymbol method, bool body)
        {
            method = method.OriginalDefinition;
            if (family.SlotOf.TryGetValue(method, out var slot))
                return body ? BodyName(family, method) : slot.Name;
            return family.Mangled.Contains(method.Name) ? method.ContainingType.Name + "_" + method.Name : method.Name;
        }

        // ---- What the rest of the lowering asks ----

        // The parameters at one place of every method of a slot, where `p` is one: what any of them is, all are (an
        // entity where any body uses it as one, `mut` where any changes it)
        static List<IParameterSymbol> FamilyParameters(IParameterSymbol p)
        {
            if (!(p?.ContainingSymbol is IMethodSymbol method) || !(RunFamily(method.ContainingType) is Family family)
                || !family.SlotOf.TryGetValue(method.OriginalDefinition, out var slot))
                return null;
            return SlotGroup(family, slot).Where(m => p.Ordinal < m.Parameters.Length).Select(m => m.Parameters[p.Ordinal].OriginalDefinition).ToList();
        }

        // The slot's facts are those of a method that calls each body it may run, handing each what it is handed
        // (Identity.Facts, Learn): its declaration, where it has no body of its own
        static SyntaxNode FamilySlotDeclaration(IMethodSymbol method) =>
            RunFamily(method.ContainingType) is Family family && family.Slots.Contains(method, SymbolEqualityComparer.Default)
                ? method.DeclaringSyntaxReferences.Select(r => r.GetSyntax()).OfType<MethodDeclarationSyntax>().FirstOrDefault()
                : null;

        void FamilyBodies(Facts f)
        {
            if (!(RunFamily(f.Method.ContainingType) is Family family) || !family.Slots.Contains(f.Method, SymbolEqualityComparer.Default))
                return;
            foreach (var (body, _) in BodiesOf(family, f.Method))
            {
                if (Same(body, f.Method))
                    continue;
                var site = new CallSite { Callee = body };
                for (int i = 0; i < f.Method.Parameters.Length && i < body.Parameters.Length; i++)
                    if (f.Aliases.TryGetValue(f.Method.Parameters[i], out var bound))
                        site.Arguments.Add(new Passed { Parameter = body.Parameters[i], Bound = bound });
                f.Calls.Add(site);
            }
        }

        // A call of a method a class overrides goes to the slot, which runs the body of the value's kind; `base.M()` runs
        // the body it names (Identity.Facts, Call)
        static void FamilySite(CallSite site, ExpressionSyntax receiver)
        {
            if (site.Callee.IsStatic || !(RunFamily(site.Callee.ContainingType) is Family family) || receiver != null && Strip(receiver) is BaseExpressionSyntax
                || !family.SlotOf.TryGetValue(site.Callee.OriginalDefinition, out var slot) || Same(slot, site.Callee))
                return;
            site.Callee = slot;
            foreach (var passed in site.Arguments)
                if (passed.Parameter.Ordinal < slot.Parameters.Length)
                    passed.Parameter = slot.Parameters[passed.Parameter.Ordinal];
        }

        // Whether a method of the family changes the value it is called on: a slot where any of its bodies does
        readonly Dictionary<IMethodSymbol, bool> familyWrites = new Dictionary<IMethodSymbol, bool>(SymbolEqualityComparer.Default);

        bool FamilyMethodWrites(Family family, IMethodSymbol method, bool viaBase)
        {
            method = method.OriginalDefinition;
            var methods = !viaBase && family.SlotOf.TryGetValue(method, out var slot) ? SlotGroup(family, slot).ToList() : new List<IMethodSymbol> { method };
            foreach (var each in methods)
            {
                if (familyWrites.TryGetValue(each, out var known))
                {
                    if (known)
                        return true;
                    continue;
                }
                familyWrites[each] = false;
                if (!(BodySyntax(each) is MethodDeclarationSyntax syntax))
                    continue;
                var saved = model;
                model = ModelOf(syntax);
                try
                {
                    if (familyWrites[each] = FamilyBodyWrites(family, syntax))
                        return true;
                }
                finally
                {
                    model = saved;
                }
            }
            return false;
        }

        // Whether a body writes the value's fields: one of any class of the family, or through a method of its own
        bool FamilyBodyWrites(Family family, SyntaxNode syntax)
        {
            bool Field(ExpressionSyntax place) =>
                model.GetSymbolInfo(Root(place)).Symbol is ISymbol s && (s is IFieldSymbol || s is IPropertySymbol) && !s.IsStatic && family.Has(s.ContainingType);
            return Writes(syntax).Any(target => Root(target) is ThisExpressionSyntax || Field(target))
                || syntax.Under<InvocationExpressionSyntax>().Any(call =>
                    model.GetSymbolInfo(call).Symbol is IMethodSymbol m && !m.IsStatic
                    && (family.Has(m.ContainingType)
                        && (call.Expression is IdentifierNameSyntax || call.Expression is MemberAccessExpressionSyntax on && (Strip(on.Expression) is ThisExpressionSyntax || Strip(on.Expression) is BaseExpressionSyntax))
                        && FamilyMethodWrites(family, m, call.Expression is MemberAccessExpressionSyntax through && Strip(through.Expression) is BaseExpressionSyntax)
                        // What a field holds, changed by a method of its own: `Items.Enqueue(item)`, `clock.Step()`
                        || CalledWithin(call) is ExpressionSyntax held && (Field(held) || Root(held) is ThisExpressionSyntax && Strip(held) is not ThisExpressionSyntax) && Changes(m, held)));
        }

        // ---- The struct ----

        readonly HashSet<INamedTypeSymbol> familiesWritten = new HashSet<INamedTypeSymbol>(SymbolEqualityComparer.Default);

        void FamilyData(Family family)
        {
            if (!familiesWritten.Add(family.Root))
                return;
            var written = model;
            var rootSyntax = (BaseTypeDeclarationSyntax)family.Root.DeclaringSyntaxReferences[0].GetSyntax();
            model = ModelOf(rootSyntax);
            Declare(family.Root, rootSyntax, rootSyntax.Identifier);
            foreach (var member in family.Members)
                foreach (var changing in member.GetMembers().OfType<IFieldSymbol>().Where(f => f.IsStatic && !f.IsConst && !f.IsReadOnly && !f.IsImplicitlyDeclared))
                    Report(changing.Locations[0], "PCS0020", $"`{changing.Name}` is a mutable static field, which isn't supported in simulated code. Move it into an `ISingleton` struct.");
            Line(0, "struct " + family.Root.Name);
            Line(0, "{");
            // Which class the value is of, and every class's fields, none with a default: a maker sets its own
            // Views don't blend one class's fields into another's, and a build that numbers the classes otherwise, one
            // being new, carries a value over by its class's name
            Line(1, "[Kind(" + string.Join(", ", family.Kinds.Select(kind => "\"" + KindName(kind) + "\"")) + ")] int " + family.Tag + ";");
            foreach (var field in family.Fields)
            {
                model = ModelOf(field.DeclaringSyntaxReferences[0].SyntaxTree);
                FamilyField(field);
            }
            foreach (var type in family.Members.Where(t => t.TypeKind == TypeKind.Class))
                foreach (var part in PartsByPlace(type).Select(r => r.GetSyntax()).OfType<TypeDeclarationSyntax>())
                    foreach (var member in part.Members)
                    {
                        model = ModelOf(member.SyntaxTree);
                        if (member is MethodDeclarationSyntax syntax && (syntax.Body != null || syntax.ExpressionBody != null)
                            && model.GetDeclaredSymbol(syntax) is IMethodSymbol method && !method.IsStatic && !IsObjectOverride(method))
                        {
                            output.Append('\n');
                            FamilyMethod(family, syntax, method);
                        }
                        else if (member is PropertyDeclarationSyntax property && model.GetDeclaredSymbol(property) is IPropertySymbol declared && !declared.IsStatic && !IsAutoProperty(declared))
                        {
                            output.Append('\n');
                            Property(property);
                        }
                    }
            foreach (var slot in family.Slots)
            {
                output.Append('\n');
                Dispatch(family, slot);
            }
            model = written;
            Line(0, "}");
        }

        void FamilyField(ISymbol field)
        {
            var type = field is IFieldSymbol f ? f.Type : ((IPropertySymbol)field).Type;
            var syntax = field.DeclaringSyntaxReferences[0].GetSyntax();
            var at = syntax is VariableDeclaratorSyntax v ? v.Identifier : ((PropertyDeclarationSyntax)syntax).Identifier;
            Named(at, field.Name, "a field", declares: false);
            string written;
            namingField = true;
            try
            {
                written = TypeOf(field, type, syntax);
            }
            finally
            {
                namingField = false;
            }
            From(syntax);
            Line(1, SceneMark(type) + written + " " + Word(field.Name) + ";");
        }

        // A method of a class of the family: a body by its class's name, a plain one by its own
        void FamilyMethod(Family family, MethodDeclarationSyntax syntax, IMethodSymbol method)
        {
            Begin(syntax, "method");
            string mut = FamilyMethodWrites(family, method, viaBase: true) ? "mut " : "";
            var (wasViewed, wasName) = (viewed, viewedName);
            viewed = method.OriginalDefinition;
            viewedName = FamilyMethodName(family, method, body: true);
            try
            {
                Line(1, PassedAttributes(method) + mut + Signature(method, syntax));
            }
            finally
            {
                (viewed, viewedName) = (wasViewed, wasName);
            }
            Body(syntax, 1);
        }

        // A slot's method: the body of the value's kind, by a test of `kind`; nothing for 0 and a number no class has
        void Dispatch(Family family, IMethodSymbol slot)
        {
            var declaration = slot.DeclaringSyntaxReferences.Select(r => r.GetSyntax()).OfType<MethodDeclarationSyntax>().First();
            model = ModelOf(declaration);
            Begin(declaration, "method");
            var self = code;
            string mut = FamilyMethodWrites(family, slot, viaBase: false) ? "mut " : "";
            var (wasViewed, wasName) = (viewed, viewedName);
            viewed = slot;
            viewedName = slot.Name;
            try
            {
                Line(1, mut + Signature(slot, declaration));
            }
            finally
            {
                (viewed, viewedName) = (wasViewed, wasName);
            }
            Line(1, "{");
            bool first = true;
            foreach (var (body, kinds) in BodiesOf(family, slot))
            {
                string test = string.Join(" || ", kinds.Select(k => family.Tag + " == " + k.ToString(System.Globalization.CultureInfo.InvariantCulture)));
                var arguments = MemberArguments(Known(body), declaration);
                code = self;
                for (int i = 0; i < slot.Parameters.Length && i < body.Parameters.Length; i++)
                {
                    arguments.Add(slot.Parameters[i].Name);
                    // ...and beside a component, its entity, where the body uses it (Identity.Entities, Handed)
                    if (HandedParameter(body.Parameters[i]) != null)
                        arguments.Add(self != null && self.Aliases.TryGetValue(slot.Parameters[i], out var handed) && handed.EntityName != null ? handed.EntityName : "default");
                }
                string call = BodyName(family, body) + "(" + string.Join(", ", arguments) + ")";
                if (!slot.ReturnsVoid)
                    Line(2, "if (" + test + ") return " + call + ";");
                else
                    Line(2, (first ? "if (" : "else if (") + test + ") " + call + ";");
                first = false;
            }
            if (!slot.ReturnsVoid)
                Line(2, "return default;");
            Line(1, "}");
        }

        // ---- Values ----

        // `new Haul(3)`: its maker's call; `new Haul()` and `new Haul { trips = 2 }`, where no class of its lineage has a
        // constructor of its own, the value written out
        string FamilyMade(BaseObjectCreationExpressionSyntax creation, INamedTypeSymbol type, SeparatedSyntaxList<ArgumentSyntax> args, Family family)
        {
            if (!(model.GetSymbolInfo(creation).Symbol is IMethodSymbol constructor))
                return null;
            if (constructor.DeclaringSyntaxReferences.Length > 0)
            {
                if (creation.Initializer != null)
                {
                    Report(creation.Initializer, "PCS0109", $"`new {type.Name}(...)` can't also set fields in braces in simulated code. Set them after: `var made = new {type.Name}(...); made.field = value;`");
                    return "default";
                }
                if (FamilyMakerWhy(constructor, family) is string why)
                {
                    Report(creation, "PCS0109", $"The constructor of `{type.Name}` {why}. {MakerAdvice}");
                    return "default";
                }
                Reach(constructor);
                Reach(family.Root);
                var of = SpaceOf(family.Root);
                if (inDefault && HiddenParameters(Known(constructor)).Count > 0)
                    return RefuseAt(creation, "PCS0109", $"The constructor of `{type.Name}` reads another object, which a field's starting value can't do. Set the field in `[On<Events.Spawned>] void OnSpawned()`.");
                return MakerCall((of.Length == 0 || of == space ? "" : of + ".") + MakerName(constructor), constructor, args, creation);
            }
            if (FamilyLineageWhy(type, family) is string madeWhy)
            {
                Report(creation, "PCS0109", $"`new {type.Name}()` runs {madeWhy}, which isn't supported here. {MakerAdvice}");
                return "default";
            }
            var sets = new List<KeyValuePair<string, string>> { new KeyValuePair<string, string>(family.Tag, KindOf(family, type).ToString(System.Globalization.CultureInfo.InvariantCulture)) };
            sets.AddRange(Initialized(family, type));
            foreach (var given in creation.Initializer?.Expressions ?? default)
            {
                if (!(given is AssignmentExpressionSyntax set) || !(model.GetSymbolInfo(set.Left).Symbol is ISymbol field) || !(field is IFieldSymbol || field is IPropertySymbol))
                {
                    Report(given, "PCS0109", $"`{Brief(given)}` doesn't set a field. Set fields by name: `{family.Fields.FirstOrDefault()?.Name ?? "field"} = ...`.");
                    return "default";
                }
                sets.RemoveAll(s => s.Key == field.Name);
                sets.Add(new KeyValuePair<string, string>(field.Name, Expression(set.Right)));
            }
            Reach(family.Root);
            return Reference(family.Root) + " { " + string.Join(", ", sets.Select(s => s.Key + " = " + s.Value)) + " }";
        }

        // A class's name among its family's: with its namespace and the classes it is in, which another of its name isn't in
        static string KindName(INamedTypeSymbol type) =>
            (type.ContainingType != null ? KindName(type.ContainingType) + "."
                : type.ContainingNamespace.IsGlobalNamespace ? "" : type.ContainingNamespace.ToDisplayString() + ".") + type.Name;

        static int KindOf(Family family, INamedTypeSymbol type) => family.Kinds.FindIndex(k => Same(k, type.OriginalDefinition)) + 1;

        // The initializers of the fields of a class and the classes above it in the family, from the top, written as
        // the code being lowered names them
        List<KeyValuePair<string, string>> Initialized(Family family, INamedTypeSymbol type)
        {
            var lineage = new List<INamedTypeSymbol>();
            for (var at = type.OriginalDefinition; at != null && family.Has(at); at = at.BaseType?.OriginalDefinition)
                lineage.Insert(0, at);
            var sets = new List<KeyValuePair<string, string>>();
            foreach (var at in lineage)
                sets.AddRange(OwnInitialized(at));
            return sets;
        }

        List<KeyValuePair<string, string>> OwnInitialized(INamedTypeSymbol type)
        {
            var sets = new List<KeyValuePair<string, string>>();
            var saved = model;
            try
            {
                foreach (var member in MembersInOrder(type).Where(m => !m.IsStatic && (m is IFieldSymbol f && !f.IsConst && !f.IsImplicitlyDeclared || m is IPropertySymbol p && IsAutoProperty(p))))
                {
                    var syntax = member.DeclaringSyntaxReferences[0].GetSyntax();
                    var value = (syntax as VariableDeclaratorSyntax)?.Initializer?.Value ?? (syntax as PropertyDeclarationSyntax)?.Initializer?.Value;
                    if (value == null)
                        continue;
                    model = ModelOf(syntax);
                    ReachParts(value);
                    sets.Add(new KeyValuePair<string, string>(member.Name, Expression(value)));
                }
            }
            finally
            {
                model = saved;
            }
            return sets;
        }

        // Why a class with no constructor of its own makes no value written out: a class above it whose constructor
        // does more than set fields. Null where none does.
        static string FamilyLineageWhy(INamedTypeSymbol type, Family family)
        {
            for (var at = type.OriginalDefinition.BaseType?.OriginalDefinition; at != null && family.Has(at); at = at.BaseType?.OriginalDefinition)
                if (at.InstanceConstructors.Any(c => c.Parameters.Length == 0 && c.DeclaringSyntaxReferences.Length > 0))
                    return $"`{at.Name}`'s constructor";
            return null;
        }

        static string MakerName(IMethodSymbol constructor)
        {
            var type = constructor.ContainingType;
            var others = type.InstanceConstructors.Where(c => c.DeclaringSyntaxReferences.Length > 0)
                .OrderBy(c => c.DeclaringSyntaxReferences[0], ByPlace).ToList();
            int index = others.FindIndex(c => Same(c, constructor.OriginalDefinition));
            return type.Name + "_New" + (index <= 0 ? "" : (index + 1).ToString(System.Globalization.CultureInfo.InvariantCulture));
        }

        // Why a constructor of the family is no maker: it does more than set the value's fields from what it is handed,
        // and run a constructor above it (or another of its own) with what it is handed. Null where it is one.
        string FamilyMakerWhy(IMethodSymbol constructor, Family family)
        {
            constructor = constructor.OriginalDefinition;
            var syntax = constructor.DeclaringSyntaxReferences.Select(r => r.GetSyntax()).OfType<ConstructorDeclarationSyntax>().FirstOrDefault();
            if (syntax == null)
                return null;
            var m = ModelOf(syntax);
            if (constructor.Parameters.FirstOrDefault(p => p.RefKind != RefKind.None || p.IsParams) is IParameterSymbol odd)
                return $"takes `{odd.Name}` as `{(odd.IsParams ? "params" : odd.RefKind == RefKind.Out ? "out" : "ref")}`";
            foreach (var handed in syntax.Initializer?.ArgumentList.Arguments ?? default)
                if (FamilyNotHanded(handed.Expression, family, m) is string why)
                    return why;
            if (syntax.Initializer != null && m.GetSymbolInfo(syntax.Initializer).Symbol is IMethodSymbol above && FamilyMakerWhy(above, family) is string aboveWhy)
                return $"calls the constructor of `{above.ContainingType.Name}`, which {aboveWhy}";
            foreach (var (_, value) in FamilySets(syntax, family, m, out var refused))
                if (refused == null && FamilyNotHanded(value, family, m) is string why)
                    return why;
            return FamilySetsRefused(syntax, family, m);
        }

        string FamilySetsRefused(ConstructorDeclarationSyntax syntax, Family family, CachedModel m)
        {
            FamilySets(syntax, family, m, out var refused);
            return refused;
        }

        // What a constructor sets: each field of the value and what it is set to, or why it is no such list
        static List<(ISymbol Field, ExpressionSyntax Value)> FamilySets(ConstructorDeclarationSyntax syntax, Family family, CachedModel m, out string refused)
        {
            refused = null;
            var sets = new List<(ISymbol, ExpressionSyntax)>();
            var lines = new List<ExpressionSyntax>();
            if (syntax.ExpressionBody != null)
                lines.Add(syntax.ExpressionBody.Expression);
            foreach (var statement in syntax.Body?.Statements ?? default)
            {
                if (!(statement is ExpressionStatementSyntax line))
                {
                    refused = $"has a statement that doesn't set a field (`{Short(statement)}`)";
                    return sets;
                }
                lines.Add(line.Expression);
            }
            foreach (var line in lines)
            {
                if (!(line is AssignmentExpressionSyntax set) || !set.IsKind(SyntaxKind.SimpleAssignmentExpression))
                {
                    refused = $"has a statement that doesn't set a field (`{Short(line)}`)";
                    return sets;
                }
                var target = Strip(set.Left);
                var field = m.GetSymbolInfo(target).Symbol;
                bool own = field != null && !field.IsStatic && family.Has(field.ContainingType) && (field is IFieldSymbol || field is IPropertySymbol auto && IsAutoProperty(auto))
                    && (target is IdentifierNameSyntax || target is MemberAccessExpressionSyntax on && on.Expression is ThisExpressionSyntax);
                if (!own)
                {
                    refused = $"sets something that isn't its own field (`{Short(set.Left)}`)";
                    return sets;
                }
                sets.Add((field, set.Right));
            }
            return sets;
        }

        // Why what a constructor hands on is more than what it is handed: it reads the value being made, a field of any
        // class of the family, or the clock and a roll (NotHanded). Null where it is not.
        string FamilyNotHanded(ExpressionSyntax value, Family family, CachedModel m)
        {
            foreach (var id in value.DescendantNodesAndSelf().OfType<IdentifierNameSyntax>())
                if (!(id.Parent is MemberAccessExpressionSyntax of && of.Name == id) && m.GetSymbolInfo(id).Symbol is ISymbol named && !named.IsStatic
                    && family.Has(named.ContainingType) && (named is IFieldSymbol || named is IPropertySymbol || named is IMethodSymbol))
                    return $"reads its own `{named.Name}`";
            return NotHanded(value, family.Root, m);
        }

        // The function a constructor of the family is: the value its base's maker makes (or one written out), then its
        // kind, its class's initializers and what it sets.
        void FamilyMaker(ConstructorDeclarationSyntax syntax, IMethodSymbol constructor, Family family)
        {
            if (FamilyMakerWhy(constructor, family) != null)
                return;
            var type = constructor.ContainingType;
            var m = ModelOf(syntax);
            Begin(syntax, "function");
            From(syntax);
            Into(SpaceOf(family.Root), family.Root);
            if (output.Length > 0)
                output.Append('\n');
            string root = family.Root.Name;
            Line(0, root + " " + MakerName(constructor) + "(" + Parameters(constructor.Parameters, syntax) + ")" + Given(HiddenParameters(code)));
            Line(0, "{");
            bool chained = syntax.Initializer != null && syntax.Initializer.IsKind(SyntaxKind.ThisConstructorInitializer);
            string start;
            if (syntax.Initializer != null && m.GetSymbolInfo(syntax.Initializer).Symbol is IMethodSymbol above && above.DeclaringSyntaxReferences.Length > 0)
            {
                Reach(above);
                start = MakerCall(MakerName(above), above, syntax.Initializer.ArgumentList.Arguments, syntax.Initializer);
            }
            else
            {
                // A base with no constructor of its own: its initializers and those above it
                var baseType = type.BaseType?.OriginalDefinition;
                var sets = baseType != null && family.Has(baseType) ? Initialized(family, baseType) : new List<KeyValuePair<string, string>>();
                start = root + " { " + string.Join(", ", sets.Select(s => s.Key + " = " + s.Value)) + (sets.Count > 0 ? " " : "") + "}";
            }
            Line(1, "mut var made = " + start + ";");
            if (!chained)
            {
                if (!type.IsAbstract)
                    Line(1, "made." + family.Tag + " = " + KindOf(family, type).ToString(System.Globalization.CultureInfo.InvariantCulture) + ";");
                foreach (var initialized in OwnInitialized(type))
                    Line(1, "made." + initialized.Key + " = " + initialized.Value + ";");
            }
            var saved = model;
            model = m;
            foreach (var (field, value) in FamilySets(syntax, family, m, out _))
                Line(1, "made." + field.Name + " = " + Expression(value) + ";");
            model = saved;
            Line(1, "return made;");
            Line(0, "}");
        }

        // ---- What the code says of a value ----

        // `null`, a test of it, a type test, a cast, `?.`: what the family's value says of them. Null where `e` is none.
        string FamilyValue(ExpressionSyntax e)
        {
            switch (e)
            {
                case LiteralExpressionSyntax literal when (literal.IsKind(SyntaxKind.NullLiteralExpression) || literal.IsKind(SyntaxKind.DefaultLiteralExpression))
                    && KeptFamily(model.GetTypeInfo(e).ConvertedType) is Family none:
                    Reach(none.Root);
                    return NoneOf(none);
                case DefaultExpressionSyntax _ when KeptFamily(model.GetTypeInfo(e).Type) is Family none:
                    Reach(none.Root);
                    return NoneOf(none);
                case BinaryExpressionSyntax b when (b.IsKind(SyntaxKind.EqualsExpression) || b.IsKind(SyntaxKind.NotEqualsExpression)) && (IsNull(b.Left) || IsNull(b.Right)):
                {
                    var tested = IsNull(b.Left) ? b.Right : b.Left;
                    if (!(KeptFamily(model.GetTypeInfo(tested).Type) is Family family))
                        return null;
                    return Expression(tested) + "." + family.Tag + (b.IsKind(SyntaxKind.EqualsExpression) ? " == 0" : " != 0");
                }
                case BinaryExpressionSyntax b when b.IsKind(SyntaxKind.IsExpression) && KeptFamily(model.GetTypeInfo(b.Left).Type) is Family family
                    && model.GetTypeInfo(b.Right).Type is INamedTypeSymbol asked:
                    return KindTest(b.Left, asked, family, b);
                case BinaryExpressionSyntax b when b.IsKind(SyntaxKind.AsExpression) && KeptFamily(model.GetTypeInfo(b.Left).Type) is Family family:
                {
                    var from = model.GetTypeInfo(b.Left).Type;
                    if (model.GetTypeInfo(b.Right).Type is INamedTypeSymbol to && KindUnder(from as INamedTypeSymbol, to))
                        return Expression(b.Left);
                    if (SayCopies && model.GetTypeInfo(b.Right).Type is INamedTypeSymbol wanted)
                    {
                        string whose = FormLocal(b, "as");
                        return ValueOf(new List<string> { "mut " + TypeName(family.Root, b) + " " + whose + " = " + Expression(b.Left) + ";", "if (!" + KindTest(b.Left, wanted, family, b, whose) + ") " + whose + " = " + NoneOf(family) + ";" }, whose);
                    }
                    return RefuseAt(b, "PCS0130", $"`as` isn't supported on `{family.Root.Name}` in simulated code. Use `if ({b.Left} is {b.Right})` and read `(({b.Right}){b.Left}).field`.");
                }
                case BinaryExpressionSyntax b when !SayCopies && b.IsKind(SyntaxKind.CoalesceExpression) && KeptFamily(model.GetTypeInfo(b.Left).Type) is Family family:
                    return RefuseAt(b, "PCS0535", $"`??` isn't supported on `{family.Root.Name}` in simulated code. Use `{b.Left} != null ? {b.Left} : {b.Right}`.");
                case AssignmentExpressionSyntax a when !SayCopies && a.IsKind(SyntaxKind.CoalesceAssignmentExpression) && KeptFamily(model.GetTypeInfo(a.Left).Type) is Family family:
                    return RefuseAt(a, "PCS0535", $"`??=` isn't supported on `{family.Root.Name}` in simulated code. Use `if ({a.Left} == null) {a.Left} = {a.Right};`.");
                case IsPatternExpressionSyntax pattern when KeptFamily(model.GetTypeInfo(pattern.Expression).Type) is Family family:
                    return PatternTest(pattern.Expression, pattern.Pattern, family, pattern);
                case CastExpressionSyntax cast when KeptFamily(model.GetTypeInfo(cast.Expression).Type) is Family family && family.Has(model.GetTypeInfo(cast).Type):
                    return Expression(cast.Expression);
                case ConditionalAccessExpressionSyntax asked when !SayCopies && KeptFamily(model.GetTypeInfo(asked.Expression).Type) is Family family:
                {
                    // `effect?.Apply(...)` where what it gives is not used: a call on kind 0 does nothing
                    if (asked.WhenNotNull is InvocationExpressionSyntax call && call.Expression is MemberBindingExpressionSyntax
                        && model.GetSymbolInfo(call).Symbol is IMethodSymbol method && (method.ReturnsVoid || asked.Parent is ExpressionStatementSyntax))
                        return FamilyCallText(call, method, Expression(asked.Expression) + ".", family) ?? "default";
                    return RefuseAt(asked, "PCS0535", $"`?.` isn't supported here on `{family.Root.Name}`. Use `{asked.Expression} != null ? {asked.Expression}{asked.WhenNotNull} : ...`.");
                }
            }
            return null;
        }

        // `null`: a value of kind 0. Where two names are one object, no object, as a place nothing was put in has
        string NoneOf(Family family) => SayCopies ? "default" : Reference(family.Root) + " { }";

        static bool KindUnder(INamedTypeSymbol type, INamedTypeSymbol above)
        {
            if (type == null || above == null)
                return false;
            for (var at = type; at != null; at = at.BaseType)
                if (Same(at.OriginalDefinition, above.OriginalDefinition))
                    return true;
            return type.AllInterfaces.Any(i => Same(i.OriginalDefinition, above.OriginalDefinition));
        }

        // `x is Haul`: whether its kind is one of the classes under `Haul`. What is tested is written more than once, so
        // it is a name or a field, never a call.
        string KindTest(ExpressionSyntax tested, INamedTypeSymbol asked, Family family, SyntaxNode at, string named = null)
        {
            var kinds = Enumerable.Range(0, family.Kinds.Count).Where(i => KindUnder(family.Kinds[i], asked)).Select(i => i + 1).ToList();
            if (kinds.Count == family.Kinds.Count)
                return "(" + (named ?? Expression(tested)) + "." + family.Tag + " != 0)";
            if (kinds.Count == 0)
                return "false";
            if (kinds.Count > 1 && named == null && !TestedPlace(Strip(tested)))
                return RefuseAt(at, "PCS0130", $"Store `{tested}` in a local before testing it: `var value = {tested};`");
            string text = named ?? Expression(tested);
            return "(" + string.Join(" || ", kinds.Select(k => text + "." + family.Tag + " == " + k.ToString(System.Globalization.CultureInfo.InvariantCulture))) + ")";
        }

        static bool TestedPlace(ExpressionSyntax e) => e switch
        {
            IdentifierNameSyntax _ => true,
            ThisExpressionSyntax _ => true,
            MemberAccessExpressionSyntax access => TestedPlace(Strip(access.Expression)),
            ElementAccessExpressionSyntax element => TestedPlace(Strip(element.Expression)) && element.ArgumentList.Arguments.All(a => a.Expression is LiteralExpressionSyntax || a.Expression is IdentifierNameSyntax),
            _ => false,
        };

        string PatternTest(ExpressionSyntax tested, PatternSyntax pattern, Family family, SyntaxNode at)
        {
            switch (pattern)
            {
                case ConstantPatternSyntax constant when IsNull(constant.Expression):
                    return Expression(tested) + "." + family.Tag + " == 0";
                case UnaryPatternSyntax not when not.OperatorToken.IsKind(SyntaxKind.NotKeyword) && not.Pattern is ConstantPatternSyntax nothing && IsNull(nothing.Expression):
                    return Expression(tested) + "." + family.Tag + " != 0";
                case UnaryPatternSyntax not when not.OperatorToken.IsKind(SyntaxKind.NotKeyword) && not.Pattern is TypePatternSyntax type && model.GetTypeInfo(type.Type).Type is INamedTypeSymbol asked:
                    return "!" + KindTest(tested, asked, family, at);
                case TypePatternSyntax type when model.GetTypeInfo(type.Type).Type is INamedTypeSymbol asked:
                    return KindTest(tested, asked, family, at);
                case ConstantPatternSyntax constant when model.GetSymbolInfo(constant.Expression).Symbol is INamedTypeSymbol asked:
                    return KindTest(tested, asked, family, at);
                case ParenthesizedPatternSyntax inside:
                    return PatternTest(tested, inside.Pattern, family, at);
                // `m is Crafter or Chest`, `m is not (Crafter or Chest)`: each test of the one value
                case BinaryPatternSyntax _ when !TestedPlace(Strip(tested)):
                    return RefuseAt(at, "PCS0130", $"Store `{tested}` in a local before testing it: `var value = {tested};`");
                case BinaryPatternSyntax two:
                    return "((" + PatternTest(tested, two.Left, family, at) + (two.IsKind(SyntaxKind.AndPattern) ? ") && (" : ") || (") + PatternTest(tested, two.Right, family, at) + "))";
                case UnaryPatternSyntax not when not.OperatorToken.IsKind(SyntaxKind.NotKeyword) && not.Pattern is ParenthesizedPatternSyntax or ConstantPatternSyntax:
                    return "!(" + PatternTest(tested, not.Pattern, family, at) + ")";
                // (Where two names are one object, `d` is that object, given to it as it's tested: Lowerer.Sharing.cs)
                case DeclarationPatternSyntax { Designation: SingleVariableDesignationSyntax one } declared when SayCopies && ahead != null && model.GetTypeInfo(declared.Type).Type is INamedTypeSymbol asked && model.GetDeclaredSymbol(one) is ILocalSymbol local:
                    if (aheadMade.Add(declared.Type))
                        ahead.Add("mut " + TypeName(family.Root, at) + " " + local.Name + " = " + NoneOf(family) + ";");
                    return ValueOf(new List<string> { local.Name + " = " + Expression(tested) + ";" }, KindTest(tested, asked, family, at, local.Name));
                case DeclarationPatternSyntax declared:
                    return RefuseAt(at, "PCS0130", $"`{Brief(at)}` would make a copy. Use `is {declared.Type}` and read `(({declared.Type}){tested}).field`.");
            }
            return RefuseAt(at, "PCS0130", $"The pattern `{Brief(at)}` isn't supported on `{family.Root.Name}`. Use `== null` or `is` with a class name, then read its fields.");
        }

        // A call of a method of the family: the slot's method, which runs the body of the value's kind; `base.M()`, the
        // body it names; a plain method by its name
        string FamilyCall(InvocationExpressionSyntax call, IMethodSymbol method)
        {
            if (method.IsStatic || method.MethodKind != MethodKind.Ordinary && method.MethodKind != MethodKind.ExplicitInterfaceImplementation || !(KeptFamily(method.ContainingType) is Family family))
                return null;
            var receiver = CalledOn(call);
            string on = receiver == null || Strip(receiver) is ThisExpressionSyntax || Strip(receiver) is BaseExpressionSyntax ? "" : Expression(receiver) + ".";
            return FamilyCallText(call, method, on, family);
        }

        string FamilyCallText(InvocationExpressionSyntax call, IMethodSymbol method, string on, Family family)
        {
            var receiver = (call.Expression as MemberAccessExpressionSyntax)?.Expression;
            bool viaBase = receiver != null && Strip(receiver) is BaseExpressionSyntax;
            var original = method.OriginalDefinition;
            var target = !viaBase && family.SlotOf.TryGetValue(original, out var slot) ? slot : original;
            if (viaBase && !HasBody(target))
                return RefuseAt(call, "PCS0107", $"`base.{method.Name}` has no body in `{target.ContainingType.Name}`. Remove this call.");
            if (!viaBase && receiver != null && AlwaysNull(receiver))
                Report(call, "PCS0942", $"`{Brief(receiver)}` is always null here, so this call {NullCall(method)}. Assign it first, or check `if ({Brief(receiver)} != null)`.");
            var arguments = MemberArguments(Known(target), call);
            arguments.AddRange(CallArguments(call, target));
            return on + FamilyMethodName(family, target, body: viaBase) + "(" + string.Join(", ", arguments) + ")";
        }

        // What a call on a value that is null does: no class's body runs, and nothing throws, as a call on a data class
        // left null throws nothing (it answers from its fields' defaults)
        static string NullCall(IMethodSymbol method) =>
            method.ReturnsVoid ? "does nothing" : $"returns the default `{method.ReturnType.ToDisplayString(SymbolDisplayFormat.MinimallyQualifiedFormat)}`";

        // Whether what a call is on can be seen to be null wherever it is asked: `null` itself, or a local or a field
        // whose every value, where it is declared and wherever it is set, is `null` or `default`
        readonly Dictionary<ISymbol, bool> alwaysNull = new Dictionary<ISymbol, bool>(SymbolEqualityComparer.Default);

        bool AlwaysNull(ExpressionSyntax receiver)
        {
            var e = Strip(receiver);
            if (NoValue(e))
                return true;
            var symbol = model.GetSymbolInfo(e).Symbol;
            if (!(symbol is ILocalSymbol || symbol is IFieldSymbol))
                return false;
            if (alwaysNull.TryGetValue(symbol, out var known))
                return known;
            bool none = true;
            foreach (var reference in symbol.DeclaringSyntaxReferences)
                if (!(reference.GetSyntax() is VariableDeclaratorSyntax declared) || declared.Initializer != null && !NoValue(declared.Initializer.Value))
                    none = false;
            if (symbol.DeclaringSyntaxReferences.Length == 0)
                none = false;
            // One Unity fills is no `null` of the code's: it is refused as such (PCS0570, FilledByAsset)
            if ((symbol is IFieldSymbol || symbol is IPropertySymbol) && FilledBy(symbol, symbol.Name, new HashSet<INamedTypeSymbol>(SymbolEqualityComparer.Default)).Any())
                none = false;
            var scope = symbol is ILocalSymbol local
                ? new[] { local.DeclaringSyntaxReferences.FirstOrDefault()?.GetSyntax().Ancestors().FirstOrDefault(n => n is BaseMethodDeclarationSyntax || n is AccessorDeclarationSyntax || n is LocalFunctionStatementSyntax || n is AnonymousFunctionExpressionSyntax) }.Where(n => n != null)
                : GameTrees().Select(t => t.GetRoot());
            foreach (var root in scope)
            {
                if (!none)
                    break;
                var m = ModelOf(root.SyntaxTree);
                foreach (var node in root.DescendantNodes())
                {
                    if (node is AssignmentExpressionSyntax set && Same(m.GetSymbolInfo(Strip(set.Left)).Symbol, symbol) && (!set.IsKind(SyntaxKind.SimpleAssignmentExpression) || !NoValue(Strip(set.Right)))
                        || node is ArgumentSyntax handed && !handed.RefKindKeyword.IsKind(SyntaxKind.None) && Same(m.GetSymbolInfo(Strip(handed.Expression)).Symbol, symbol))
                    {
                        none = false;
                        break;
                    }
                }
            }
            alwaysNull[symbol] = none;
            return none;
        }

        static bool NoValue(ExpressionSyntax e) =>
            e.IsKind(SyntaxKind.NullLiteralExpression) || e.IsKind(SyntaxKind.DefaultLiteralExpression) || e is DefaultExpressionSyntax
            || e is CastExpressionSyntax cast && NoValue(Strip(cast.Expression));

        // ---- What the Inspector or an asset fills ----

        // A field Unity fills with an object by its class ([SerializeReference]), or with the fields of one class of a
        // family's: the bake writes no class yet, so the value is made in code. It is one of the simulation's own, or in
        // a class or a struct one of those holds. A field only plain C# reads (a MonoBehaviour's, a view's, an asset's
        // the simulation never names) is Unity's alone, and can be anything Unity saves.
        sealed class ByClass
        {
            public ISymbol Member;          // the field, or the property whose field Unity saves
            public string Path;             // it, from the field the simulation has: `plan.step`, `plans[i].step`
            public ITypeSymbol Type;
            public INamedTypeSymbol Class;  // what it holds, or a list or an array of it does
            public Family Family;           // null: a class of the game's data that is in no hierarchy
            public bool Referenced;
        }

        // A simulated class's are said where they are declared. (An asset's are said where the simulation reads the field,
        // with the rest of what a row can't hold: AssetLayout.)
        void FamilyFieldsFilled()
        {
            var said = new HashSet<ISymbol>(SymbolEqualityComparer.Default);
            foreach (var tree in GameTrees())
            {
                var m = ModelOf(tree);
                foreach (var declared in tree.Declared<ClassDeclarationSyntax>())
                {
                    if (!(m.GetDeclaredSymbol(declared) is INamedTypeSymbol type) || !IsIdentity(type))
                        continue;
                    foreach (var member in type.GetMembers())
                    {
                        // (data that only plain C# names is plain C#'s: DataFields)
                        var held = member is IFieldSymbol field ? field.Type : member is IPropertySymbol property ? property.Type : null;
                        if (held == null || (HoldsData(held) ? !dataFields.Contains(member) : IsLocalMember(member)))
                            continue;
                        foreach (var filled in FilledBy(member, member.Name, new HashSet<INamedTypeSymbol>(SymbolEqualityComparer.Default)))
                            if (said.Add(filled.Member))
                                Report(filled.Member.Locations[0], "PCS0570", $"Simulated code can't load `{filled.Path}` from the Inspector. {MadeInstead(filled)}");
                    }
                }
            }
        }

        static string MadeInstead(ByClass filled)
        {
            bool property = filled.Member is IPropertySymbol;
            string reference = property ? "[field: SerializeReference]" : "[SerializeReference]";
            // (an object with its own kind in it would be saved again in itself, ten deep)
            if (filled.Family == null && !HoldsOwnKind(filled.Class, filled.Class, new HashSet<INamedTypeSymbol>(SymbolEqualityComparer.Default)))
                return $"Remove {reference}{(property ? " and mark it [field: SerializeField]" : IsPublic(filled.Member) ? "" : " and mark it [SerializeField]")}: Unity saves a `{filled.Class.Name}` without it.";
            string kept = property ? $"Remove {(filled.Referenced ? reference : "[field: SerializeField]")}"
                : filled.Referenced ? $"Mark it [System.NonSerialized] instead of {reference}" : "Mark it [System.NonSerialized]";
            string made = $"new {(filled.Family == null ? filled.Class.Name : ExampleKind(filled))}(...)";
            string value = filled.Type is IArrayTypeSymbol ? $"new {filled.Class.Name}[] {{ {made} }}"
                : IsCollection(filled.Type, "List") ? $"new List<{filled.Class.Name}> {{ {made} }}" : made;
            return $"{kept} and create it in `[On<Events.EarlySpawned>] void OnEarlySpawned()`: `{filled.Path} = {value};`";
        }

        // Why a row of an asset can't hold a field; null where nothing in it is filled so
        static string FilledByAsset(IFieldSymbol field)
        {
            var filled = FilledBy(field, field.Name, new HashSet<INamedTypeSymbol>(SymbolEqualityComparer.Default)).FirstOrDefault();
            if (filled == null)
                return null;
            string can = $"`{filled.Path}` can't be loaded in simulated code";
            if (filled.Family == null)
                return $"{can}, because it's marked [SerializeReference]. {MadeInstead(filled).TrimEnd('.')}";
            string kind = ExampleKind(filled);
            var others = filled.Family.Kinds.Where(k => filled.Referenced || !Same(k.OriginalDefinition, filled.Class.OriginalDefinition)).ToList();
            string named = string.Join(", ", others.Take(3).Select(k => $"`{k.Name}`")) + (others.Count > 3 ? ", ..." : "");
            string why = filled.Referenced ? $"it can hold any `{filled.Class.Name}` ({named})"
                : Same(filled.Class.OriginalDefinition, filled.Family.Root.OriginalDefinition) ? $"`{filled.Class.Name}` has subclasses ({named})"
                : $"`{filled.Class.Name}` is one of several kinds of `{filled.Family.Root.Name}`";
            return $"{can}, because {why}. Save an enum and plain values in the asset instead, and create it from them in code: `case Kind.{kind}: return new {kind}(...);`";
        }

        static string ExampleKind(ByClass filled) =>
            (filled.Family.Kinds.FirstOrDefault(k => Same(k.OriginalDefinition, filled.Class.OriginalDefinition)) ?? filled.Family.Kinds.FirstOrDefault() ?? filled.Family.Root).Name;

        // (Unity's and .NET's attributes, by their class)
        static bool Marked(ISymbol symbol, string attribute) => symbol.GetAttributes().Any(a => a.AttributeClass?.Name == attribute);

        static bool IsPublic(ISymbol member) => member.DeclaredAccessibility == Accessibility.Public;

        static IEnumerable<ByClass> FilledBy(ISymbol member, string path, HashSet<INamedTypeSymbol> inside)
        {
            var saved = member as IFieldSymbol ?? member.ContainingType.GetMembers().OfType<IFieldSymbol>().FirstOrDefault(f => Same(f.AssociatedSymbol, member));
            if (saved == null || member.IsStatic || saved.IsConst || saved.IsReadOnly || Marked(saved, "NonSerializedAttribute"))
                yield break;
            bool referenced = Marked(saved, "SerializeReference");
            if (!referenced && !Serialized(member, saved))
                yield break;
            // Unity saves a list or an array of what it saves, and no other collection
            bool several = saved.Type is IArrayTypeSymbol || IsCollection(saved.Type, "List");
            var held = saved.Type is IArrayTypeSymbol array ? array.ElementType : several ? ((INamedTypeSymbol)saved.Type).TypeArguments[0] : saved.Type;
            if (!(held is INamedTypeSymbol type) || type.DeclaringSyntaxReferences.Length == 0)
                yield break;
            var family = KeptFamily(type);
            bool data = IsDataClass(type);
            bool written = Marked(type.OriginalDefinition, "SerializableAttribute");
            if (referenced ? data : family != null && !type.IsAbstract && type.TypeKind == TypeKind.Class && written)
            {
                yield return new ByClass { Member = member, Path = path, Type = saved.Type, Class = type, Family = family, Referenced = referenced };
                yield break;
            }
            if (referenced || family != null || !written || !data && type.TypeKind != TypeKind.Struct || !inside.Add(type.OriginalDefinition))
                yield break;
            foreach (var inner in type.GetMembers())
                if (inner is IFieldSymbol field && !field.IsImplicitlyDeclared || inner is IPropertySymbol)
                    foreach (var filled in FilledBy(inner, path + (several ? "[i]." : ".") + inner.Name, inside))
                        yield return filled;
            inside.Remove(type.OriginalDefinition);
        }
    }
}
