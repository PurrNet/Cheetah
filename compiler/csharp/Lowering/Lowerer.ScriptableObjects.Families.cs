// Asset classes that extend one another: `class Sword : Weapon`. A field of the base's type holds an asset of any class under
// it, so the classes are one Purr `data` type, named for the class at the root (Lowerer.ScriptableObjects.cs):
//
//  - `purrClass` is which class a row is of. The classes are numbered from the root down, each before those under it, so a class
//    and every class under it are one range; 0 is no asset.
//  - The root's fields keep their names; one a class under it declares has its class's before it, `Sword_Edge`.
//  - A method or a property a class overrides runs by the row's class: the root's function (`Weapon_Hit`) tests the number and
//    calls the class's own (`Sword_Hit`); its own code, where it has some, is `Weapon_Hit_Own`, which `base.Hit()` calls.
//  - `is` and `as` ask the number.
using System;
using System.Collections.Generic;
using System.Globalization;
using System.Linq;
using System.Runtime.CompilerServices;
using Microsoft.CodeAnalysis;
using Microsoft.CodeAnalysis.CSharp.Syntax;

namespace PurrNet.Cheetah.CSharp
{
    public sealed partial class Lowerer
    {
        const string RowClass = "purrClass";

        static readonly ConditionalWeakTable<IAssemblySymbol, Families> assetFamilies = new ConditionalWeakTable<IAssemblySymbol, Families>();

        // The classes an asset class is one data type with; null for one that has none, or that has no rows (AssetClassRefusal)
        static Family AssetFamily(ITypeSymbol type)
        {
            if (!(type is INamedTypeSymbol named) || named.ContainingAssembly == null || !IsAssetClass(named))
                return null;
            return assetFamilies.GetValue(named.ContainingAssembly, FindAssetFamilies).Of.TryGetValue(named.OriginalDefinition, out var family) ? family : null;
        }

        static Families FindAssetFamilies(IAssemblySymbol assembly)
        {
            var under = new Dictionary<INamedTypeSymbol, List<INamedTypeSymbol>>(SymbolEqualityComparer.Default);
            var roots = new List<INamedTypeSymbol>();
            void walk(INamespaceOrTypeSymbol container)
            {
                foreach (var member in container.GetMembers())
                {
                    if (member is INamespaceSymbol space)
                        walk(space);
                    if (!(member is INamedTypeSymbol type))
                        continue;
                    walk(type);
                    if (!IsAssetClass(type) || IsTileAsset(type) || GenericAsset(type) != null) // (a tile's row is the package's too: Unity.Tilemaps)
                        continue;
                    if (type.BaseType is INamedTypeSymbol above && IsAssetClass(above))
                    {
                        if (!under.TryGetValue(above, out var beneath))
                            under[above] = beneath = new List<INamedTypeSymbol>();
                        beneath.Add(type);
                    }
                    else
                        roots.Add(type);
                }
            }
            walk(assembly.GlobalNamespace);
            var found = new Families();
            foreach (var root in roots.Where(under.ContainsKey))
            {
                var family = new Family { Root = root, Tag = RowClass };
                void add(INamedTypeSymbol type)
                {
                    family.Members.Add(type);
                    found.Of[type] = family;
                    if (under.TryGetValue(type, out var beneath))
                        foreach (var each in beneath.OrderBy(Qualified, StringComparer.Ordinal))
                            add(each);
                }
                add(root);
                family.Kinds.AddRange(family.Members);
                FamilyShape(family);
            }
            return found;
        }

        // The class with type parameters an asset class is, or extends
        static INamedTypeSymbol GenericAsset(INamedTypeSymbol type)
        {
            for (var at = type; at != null && IsAssetClass(at); at = at.BaseType)
                if (at.IsGenericType)
                    return at;
            return null;
        }

        // The class whose data type an asset's row is of
        static INamedTypeSymbol AssetRoot(INamedTypeSymbol type) => AssetFamily(type)?.Root ?? type;

        // The family of the game's data or of its assets: what a call of its methods can run is asked of either alike
        static Family RunFamily(ITypeSymbol type) => KeptFamily(type) ?? AssetFamily(type);

        // The first and the last number of a class and those under it
        static (int First, int Last) RowClasses(Family family, INamedTypeSymbol type)
        {
            int first = KindOf(family, type), last = first;
            while (last < family.Members.Count && KindUnder(family.Members[last], type))
                last++;
            return (first, last);
        }

        static string RowClassTest(Family family, INamedTypeSymbol type, string row)
        {
            var (first, last) = RowClasses(family, type);
            string number(int n) => n.ToString(CultureInfo.InvariantCulture);
            return row + "." + RowClass + (first == last ? " == " + number(first) : " >= " + number(first) + " && " + row + "." + RowClass + " <= " + number(last));
        }

        // A class's name in the names its family's fields have: another class of the family may have it in its own namespace
        static string RowClassName(Family family, INamedTypeSymbol type) =>
            family.Members.Count(m => m.Name == type.Name) > 1 ? Qualified(type).Replace('.', '_') : type.Name;

        // What a field of an asset is called in its row
        static string RowField(ISymbol member) =>
            AssetFamily(member.ContainingType) is Family family && !Same(member.ContainingType.OriginalDefinition, family.Root)
                ? RowClassName(family, member.ContainingType) + "_" + member.Name : member.Name;

        // The fields of a data type: its class's, and those of each class under it
        List<AssetField> RowLayout(INamedTypeSymbol root) =>
            AssetFamily(root) is Family family ? family.Members.SelectMany(type => AssetLayout(type).Where(f => Same(f.Member.ContainingType, type))).ToList() : AssetLayout(root);

        // The manifest's: the data type a class's rows are of, and its number and the last of those under it. "" for a class alone
        static string RowClassFacts(INamedTypeSymbol type)
        {
            if (!(AssetFamily(type) is Family family))
                return "";
            var (first, last) = RowClasses(family, type);
            return ", \"row\": " + Json(Qualified(family.Root)) + ", \"number\": " + first.ToString(CultureInfo.InvariantCulture) + ", \"last\": " + last.ToString(CultureInfo.InvariantCulture);
        }

        // ---- Which class one is of ----

        // `held is Sword`, by one reading of `row`: whether there is one, where every value of its type is of that class
        string AssetIs(ITypeSymbol from, INamedTypeSymbol to, string row)
        {
            if (!(AssetFamily(to) is Family family) || KindUnder(from as INamedTypeSymbol, to))
                return OperandText(row) + " != default";
            string name = Qualified(to).Replace('.', '_');
            return Use("RowIs_" + name, "// `is " + to.Name + "`\nbool RowIs_" + name + "(" + Qualified(family.Root) + " row) { return " + RowClassTest(family, to, "row") + "; }\n") + "(" + row + ")";
        }

        // `held as Sword`, `(Sword)held`: the one there is, or none where it is of another class
        string AssetAs(ITypeSymbol from, INamedTypeSymbol to, string row)
        {
            if (!(AssetFamily(to) is Family family) || KindUnder(from as INamedTypeSymbol, to))
                return row;
            string name = Qualified(to).Replace('.', '_'), root = Qualified(family.Root);
            return Use("RowAs_" + name, "// `as " + to.Name + "`\n" + root + " RowAs_" + name + "(" + root + " row) { return " + RowClassTest(family, to, "row") + " ? row : default; }\n") + "(" + row + ")";
        }

        static bool AssetsAlike(ITypeSymbol a, ITypeSymbol b) => AssetFamily(a) is Family family && family.Has(b);

        // Null for what is no asset, or tests one for a class it can't be of
        string AssetAsked(BinaryExpressionSyntax b)
        {
            var from = model.GetTypeInfo(b.Left).Type;
            if (!(model.GetTypeInfo(b.Right).Type is INamedTypeSymbol to) || !AssetsAlike(from, to))
                return null;
            return b.IsKind(Microsoft.CodeAnalysis.CSharp.SyntaxKind.AsExpression) ? AssetAs(from, to, Expression(b.Left)) : AssetIs(from, to, Expression(b.Left));
        }

        // `held is Sword`, `held is Sword sword`, `held is not Sword sword`
        string AssetPattern(IsPatternExpressionSyntax pattern)
        {
            var from = model.GetTypeInfo(pattern.Expression).Type;
            if (AssetFamily(from) == null)
                return null;
            bool negated = pattern.Pattern is UnaryPatternSyntax;
            var inner = negated ? ((UnaryPatternSyntax)pattern.Pattern).Pattern : pattern.Pattern;
            if (!(ClassOf(inner, model) is INamedTypeSymbol to) || !AssetsAlike(from, to))
                return null;
            var designation = (inner as DeclarationPatternSyntax)?.Designation;
            string test;
            if (designation is SingleVariableDesignationSyntax single && model.GetDeclaredSymbol(single) is ILocalSymbol local && !NeverNamed(local))
            {
                string name = Qualified(to).Replace('.', '_'), root = Qualified(AssetRoot(to));
                test = Use("RowNamed_" + name, "// `is " + to.Name + " x`\nbool RowNamed_" + name + "(" + root + " row, out " + root + " named)\n{\n    named = row;\n    return "
                    + (KindUnder(from as INamedTypeSymbol, to) ? "row != default" : RowClassTest(AssetFamily(to), to, "row")) + ";\n}\n")
                    + "(" + Expression(pattern.Expression) + ", out " + (OutMut(local) ? "mut " : "") + TypeOf(local, local.Type, single) + " " + RowName(local) + ")";
            }
            else if (designation == null || designation is SingleVariableDesignationSyntax || designation is DiscardDesignationSyntax)
                test = AssetIs(from, to, Expression(pattern.Expression));
            else
                return null;
            return negated ? Negated(test) : test;
        }

        // ---- What a class overrides ----

        // The method or the property at the top of the overrides an asset's is one of: itself for any other
        static ISymbol RowSlot(ISymbol member)
        {
            member = member.OriginalDefinition;
            if (!(AssetFamily(member.ContainingType) is Family family))
                return member;
            while ((member is IMethodSymbol method ? (ISymbol)method.OverriddenMethod : (member as IPropertySymbol)?.OverriddenProperty) is ISymbol above && family.Has(above.ContainingType))
                member = above.OriginalDefinition;
            return member;
        }

        // What classes under its own answer a method or a property with, those furthest from the root first
        static List<ISymbol> RowOverrides(ISymbol slot) =>
            AssetFamily(slot.ContainingType) is Family family && (slot.IsVirtual || slot.IsAbstract || slot.IsOverride)
                ? family.Members.AsEnumerable().Reverse().SelectMany(type => type.GetMembers(slot.Name))
                    .Where(m => !m.IsAbstract && !Same(m, slot) && Same(RowSlot(m), slot)).ToList()
                : new List<ISymbol>();

        static bool RowDispatched(ISymbol slot) => slot.IsAbstract || RowOverrides(slot).Count > 0;

        // The function a call runs: the root's, which asks the row's class, and for `base.Hit()` the code it names
        string RowFunction(ISymbol member, bool viaBase)
        {
            var target = viaBase ? member.OriginalDefinition : RowSlot(member);
            Reach(target);
            return Reference(target) + (viaBase && Same(RowSlot(target), target) && RowDispatched(target) ? "_Own" : "");
        }

        // `int Weapon_Hit(Weapon self, int level)`: the row's class's own
        void AssetMethod(MethodDeclarationSyntax syntax, IMethodSymbol method)
        {
            if (!Same(RowSlot(method), method) || !RowDispatched(method))
            {
                Function(syntax, method);
                return;
            }
            Begin(syntax, "function");
            Declare(method, syntax, syntax.Identifier);
            Line(0, Signature(method, syntax));
            Line(0, "{");
            string passed(IMethodSymbol body)
            {
                var self = code;
                Known(body);
                code = self;
                var arguments = new List<string> { "self" };
                for (int i = 0; i < method.Parameters.Length; i++)
                {
                    arguments.Add((method.Parameters[i].RefKind == RefKind.Out ? "out " : "") + method.Parameters[i].Name);
                    // ...and beside a component, its entity, where the body uses it (Identity.Entities, Handed)
                    if (HandedParameter(body.Parameters[i]) != null)
                        arguments.Add(self != null && self.Aliases.TryGetValue(method.Parameters[i], out var handed) && handed.EntityName != null ? handed.EntityName : "default");
                }
                return "(" + string.Join(", ", arguments) + ")";
            }
            RowDispatch(method, method.ReturnsVoid, body => Reference(body) + passed((IMethodSymbol)body), PurrName(method) + "_Own" + passed(method));
            Line(0, "}");
            if (method.IsAbstract)
                return;
            var (wasViewed, wasName) = (viewed, viewedName);
            viewed = method.OriginalDefinition;
            viewedName = PurrName(method) + "_Own";
            try
            {
                Function(syntax, method);
            }
            finally
            {
                (viewed, viewedName) = (wasViewed, wasName);
            }
        }

        void RowDispatch(ISymbol slot, bool nothing, Func<ISymbol, string> run, string own)
        {
            var family = AssetFamily(slot.ContainingType);
            foreach (var body in RowOverrides(slot))
            {
                string test = "if (" + RowClassTest(family, body.ContainingType, "self") + ") ";
                if (!(body is IPropertySymbol auto && IsAutoProperty(auto)))
                    Reach(body);
                if (nothing)
                {
                    Line(1, test.TrimEnd());
                    Line(1, "{");
                    Line(2, run(body) + ";");
                    Line(2, "return;");
                    Line(1, "}");
                }
                else
                    Line(1, test + "return " + run(body) + ";");
            }
            if (!slot.IsAbstract)
                Line(1, (nothing ? "" : "return ") + own + ";");
            else if (!nothing)
                Line(1, "return default;");
        }

        // The same of a property: false where it is none that a class overrides
        bool RowProperty(PropertyDeclarationSyntax syntax, IPropertySymbol property)
        {
            if (!Same(RowSlot(property), property) || !RowDispatched(property))
                return false;
            Begin(syntax, "function");
            Declare(property, syntax, syntax.Identifier);
            Line(0, TypeName(property.Type, syntax) + " " + PurrName(property) + "(" + RowParameter(property) + ")");
            Line(0, "{");
            string read(ISymbol body, string named)
            {
                if (!IsAutoProperty((IPropertySymbol)body))
                    return named + "(self)";
                if (AssetFieldOf(body)?.Type != null)
                    return "self." + RowField(body);
                Report(body.Locations[0], "PCS0566", (AssetFieldOf(body)?.Why ?? $"`{body.Name}` isn't saved with the asset") + ".");
                return "default";
            }
            RowDispatch(property, false, body => read(body, Reference(body)), read(property, PurrName(property) + "_Own"));
            Line(0, "}");
            return true;
        }
    }
}
