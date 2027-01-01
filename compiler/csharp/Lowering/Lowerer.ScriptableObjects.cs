// The game's ScriptableObjects: data the build bakes. Each class is a Purr `data` type and each of its assets a row:
// a field typed by one is simulation state that says which asset (`default` is none,
// `==` says whether two are the same), and a read of the asset's field is the build's constant. A method or a
// property with code is a function of the row, `ItemData_Worth(ItemData self)`. What the build can't hold of an
// asset (Unity's own objects, a class that is no data: Lowerer.Data.cs) is left out of the row and refused where the simulation's code reads it; a
// write is refused, as are making, copying and loading an asset at run time.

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
        // A ScriptableObject class of the game's: its assets are the rows of a data type.
        static bool IsAssetClass(ITypeSymbol type) =>
            type is INamedTypeSymbol named && named.TypeKind == TypeKind.Class && named.DeclaringSyntaxReferences.Length > 0 && !IsGenerated(named) && IsScriptable(named);

        // One field of a data type, as the build holds it: its Purr type, or why it isn't held (`Unity` where it is
        // Unity's own object, which a shown line reads).
        sealed class AssetField
        {
            public ISymbol Member; // A field, or in Godot an exported property too: `[Export] public int Cost { get; set; }`
            public string Type;
            public string Why;
            public bool Unity;
            public ITypeSymbol Holds => TypeHeld(Member);
        }

        // Whether the asset is one of Godot's: a class of the game's that extends `Resource`, whose files are its .tres
        static bool IsGodotAsset(INamedTypeSymbol type) => IsAssetClass(type) && NoNodeOf(type) != null;

        static bool HoldsGodotAsset(ITypeSymbol type) => type switch
        {
            IArrayTypeSymbol array => HoldsGodotAsset(array.ElementType),
            INamedTypeSymbol named => IsGodotAsset(named) || named.TypeArguments.Any(HoldsGodotAsset),
            _ => false,
        };

        // What Godot saves of a Resource: its exported fields and properties
        AssetField GodotAssetField(ISymbol member)
        {
            var entry = new AssetField { Member = member };
            string name = member.Name;
            var type = entry.Holds;
            if (!IsGodotExported(member))
                entry.Why = $"`{name}` isn't saved with the Resource. Mark it [Export]";
            else if (IsGodotCollections(type))
                entry.Why = type is INamedTypeSymbol { Name: "Array", TypeArguments: { Length: 1 } of }
                    ? $"`{name}` is a Godot.Collections.Array, which simulated code can't read. Export an array, which the Inspector shows the same: `{Describe(of[0])}[] {name}`"
                    : $"`{name}` is a Godot.Collections.{type.Name}, which simulated code can't read. Export an array, or an array of a Resource of your own that has a key and a value";
            else if (IsUnityOwn(type) && !prefabs.Contains(member))
            {
                entry.Unity = true;
                entry.Why = $"`{name}` is a {Describe(type)}, one of Godot's objects, which simulated code can't use";
            }
            else if ((type is IArrayTypeSymbol many ? many.ElementType : null) is INamedTypeSymbol each && !prefabs.Contains(member) && ListIn(each) is string within)
                entry.Why = within.Length > 0
                    ? $"`{name}` can't be read in simulated code, because each `{each.Name}` in it has {within}. Make `{each.Name}` a Resource of its own, and list those"
                    : $"`{name}` can't be read in simulated code, because it is a list of {Describe(each)}. Put each in a Resource of its own, and list those";
            else
                HeldType(entry);
            return entry;
        }

        // Its type, said where it is read rather than where it is declared: a field the simulation never reads can be anything
        // the engine saves
        void HeldType(AssetField entry)
        {
            int said = diagnostics.Count;
            var field = entry.Member;
            var type = entry.Holds;
            var at = field.DeclaringSyntaxReferences[0].GetSyntax();
            var element = type is IArrayTypeSymbol array ? array.ElementType : null;
            string text = element != null
                ? "List<" + (prefabs.Contains(field) ? PrefabType(element, field, at) : TypeName(element, at)) + ">"
                : prefabs.Contains(field) ? PrefabType(type, field, at) : TypeName(type, at);
            if (diagnostics.Count > said)
            {
                entry.Why = $"`{field.Name}` can't be read in simulated code. " + diagnostics[said].Message.TrimEnd('.');
                diagnostics.RemoveRange(said, diagnostics.Count - said);
                return;
            }
            entry.Type = text;
        }

        readonly Dictionary<INamedTypeSymbol, List<AssetField>> assetLayouts = new Dictionary<INamedTypeSymbol, List<AssetField>>(SymbolEqualityComparer.Default);

        // What Unity saves of an asset: its class's fields and its base classes' (public, or [SerializeField]), in
        // the order they are declared, the base's first.
        List<AssetField> AssetLayout(INamedTypeSymbol type)
        {
            if (assetLayouts.TryGetValue(type, out var known))
                return known;
            var layout = new List<AssetField>();
            assetLayouts[type] = layout;
            var chain = new List<INamedTypeSymbol>();
            for (var t = type; t != null && IsAssetClass(t); t = t.BaseType)
                chain.Insert(0, t);
            if (IsGodotAsset(type))
            {
                layout.AddRange(chain.SelectMany(owner => owner.GetMembers()).Where(m => !m.IsStatic && !m.IsImplicitlyDeclared
                    && (m is IFieldSymbol { IsConst: false } || m is IPropertySymbol property && IsAutoProperty(property))).Select(GodotAssetField));
                return layout;
            }
            foreach (var owner in chain)
                foreach (var field in MembersInOrder(owner).OfType<IFieldSymbol>().Where(f => !f.IsStatic && !f.IsConst && !f.IsImplicitlyDeclared))
                {
                    var entry = new AssetField { Member = field };
                    layout.Add(entry);
                    // (a class by its name, which the bake doesn't write yet: Lowerer.Values.Hierarchy.cs)
                    if (FilledByAsset(field) is string filled)
                    {
                        entry.Why = filled;
                        continue;
                    }
                    if (!Serialized(field, null))
                    {
                        entry.Why = $"`{field.Name}` isn't saved with the asset. Make it public or mark it [SerializeField]";
                        continue;
                    }
                    if (field.Type is INamedTypeSymbol unsaved && !IsCollection(unsaved, "List") && unsaved.ContainingNamespace?.ToDisplayString() == "System.Collections.Generic")
                    {
                        entry.Why = $"`{field.Name}` is a {Describe(field.Type)}, which Unity can't save with the asset. Use a List or an array";
                        continue;
                    }
                    if ((IsUnityOwn(field.Type) || HoldsTiles(field.Type) && !tileFields.Contains(field.OriginalDefinition)) && !prefabs.Contains(field))
                    {
                        entry.Unity = true;
                        entry.Why = $"`{field.Name}` is a {Describe(field.Type)}, a Unity object that simulated code can't use";
                        continue;
                    }
                    // (a row is of one size but for its lists, so a list in it can't be of things that have lists)
                    if ((field.Type is IArrayTypeSymbol many ? many.ElementType : IsCollection(field.Type, "List") ? ((INamedTypeSymbol)field.Type).TypeArguments[0] : null) is INamedTypeSymbol each && !prefabs.Contains(field) && ListIn(each) is string within)
                    {
                        entry.Why = within.Length > 0
                            ? $"`{field.Name}` can't be read in simulated code, because each `{each.Name}` in it has {within}. Make `{each.Name}` a ScriptableObject of its own, and list those"
                            : $"`{field.Name}` can't be read in simulated code, because it is a list of {Describe(each)}. Put each in a ScriptableObject of its own, and list those";
                        continue;
                    }
                    HeldType(entry);
                }
            return layout;
        }

        // The list a struct has, or a curve, which is a list of keys: "a list, `drops`". Empty where the type is one
        // itself, null where it has none.
        string ListIn(ITypeSymbol type)
        {
            if (type is IArrayTypeSymbol || type is INamedTypeSymbol own && (IsShared(own) || IsCurveValue(own)))
                return "";
            if (!(type is INamedTypeSymbol { TypeKind: TypeKind.Struct } holder) || holder.DeclaringSyntaxReferences.Length == 0)
                return null;
            foreach (var field in holder.GetMembers().OfType<IFieldSymbol>().Where(f => !f.IsStatic))
                if (ListIn(field.Type) is string found)
                    return found.Length > 0 ? found : (field.Type is INamedTypeSymbol curve && IsCurveValue(curve) ? "an " + curve.Name : "a list").Replace("an Gradient", "a Gradient") + $", `{(field.AssociatedSymbol ?? field).Name}`";
            return null;
        }

        AssetField AssetFieldOf(ISymbol field) =>
            field != null && IsAssetClass(field.ContainingType) ? AssetLayout(field.ContainingType).FirstOrDefault(f => Same(f.Member, field)) : null;

        // Why a data type has no rows the simulation can name: a generic class, an abstract one no asset is of, and a tile's class
        // derived from another's. Null where it has.
        string AssetClassRefusal(INamedTypeSymbol type)
        {
            if (IsGodotAsset(type))
                return GenericAsset(type) is INamedTypeSymbol generic
                    ? (Same(generic, type) ? $"`{type.Name}` is generic" : $"`{type.Name}` extends `{generic.Name}`, which is generic") + ", so simulated code can't use its files. Write a Resource class for each type instead."
                    : type.IsAbstract && AssetFamily(type) == null ? $"`{type.Name}` is abstract and no class extends it, so no file can be one. Remove `abstract`, or write a class that extends it." : null;
            if (!IsTileAsset(type))
                return GenericAsset(type) is INamedTypeSymbol open
                    ? (Same(open, type) ? $"`{type.Name}` is generic" : $"`{type.Name}` extends `{open.Name}`, which is generic") + ", so simulated code can't use its assets. Write a ScriptableObject class for each type instead."
                    : type.IsAbstract && AssetFamily(type) == null ? $"`{type.Name}` is abstract and no class extends it, so no asset can be one. Remove `abstract`, or write a class that extends it." : null;
            const string fix = "Give each kind of tile its own class that derives directly from Tile.";
            if (type.IsAbstract)
                return $"`{type.Name}` is abstract, so simulated code can't use its assets. {fix}";
            if (type.IsGenericType)
                return $"`{type.Name}` is generic, so simulated code can't use its assets. {fix}";
            if (type.BaseType is INamedTypeSymbol parent && IsAssetClass(parent))
                return $"`{type.Name}` derives from `{parent.Name}`, and simulated code doesn't support asset classes that inherit from each other. {fix}";
            var derived = compilation.GetSymbolsWithName(_ => true, SymbolFilter.Type).OfType<INamedTypeSymbol>()
                .FirstOrDefault(t => t.BaseType is INamedTypeSymbol b && Same(b.OriginalDefinition, type.OriginalDefinition) && IsAssetClass(t));
            if (derived != null)
                return $"`{derived.Name}` derives from `{type.Name}`, and simulated code doesn't support asset classes that inherit from each other. {fix}";
            return null;
        }

        // ---- The data type ----

        // `data ItemData { string name; int maxStack = 99; Prefab<Turret> prefab; }`: the asset's name, then each field
        // the build holds, with its C# initializer as the value a row that doesn't say one has.
        void AssetShape(ClassDeclarationSyntax syntax, INamedTypeSymbol symbol)
        {
            if (AssetClassRefusal(symbol) is string refused)
            {
                Report(syntax.Identifier, "PCS0565", refused);
                return;
            }
            var layout = RowLayout(symbol);
            assetTypes.Add(symbol);
            Declare(symbol, syntax, syntax.Identifier);
            Line(0, "data " + symbol.Name);
            Line(0, "{");
            // Object.name, which a game reads of an asset; the game's own `name` field is that
            if (!layout.Any(f => RowField(f.Member) == "name") && !IsGodotAsset(symbol))
                Line(1, "string name;");
            if (IsTileAsset(symbol)) // (Unity.Tilemaps, TileRow)
                Line(1, "Tiles.Tile " + TileOfRow + ";");
            if (AssetFamily(symbol) != null)
                Line(1, "int " + RowClass + ";");
            var saved = model;
            foreach (var field in layout.Where(f => f.Type != null))
            {
                var declared = field.Member.DeclaringSyntaxReferences[0].GetSyntax();
                bool listed = field.Holds is IArrayTypeSymbol;
                model = ModelOf(declared.SyntaxTree);
                From(declared);
                Named(declared is PropertyDeclarationSyntax exported ? exported.Identifier : ((VariableDeclaratorSyntax)declared).Identifier, field.Member.Name, "a field", declares: false);
                string value = null;
                if ((declared is PropertyDeclarationSyntax given ? given.Initializer : ((VariableDeclaratorSyntax)declared).Initializer)?.Value is ExpressionSyntax initial)
                    value = listed && Strip(initial) is ArrayCreationExpressionSyntax made && made.Initializer != null
                        ? "[" + string.Join(", ", made.Initializer.Expressions.Select(Expression)) + "]"
                        : listed && Strip(initial) is ImplicitArrayCreationExpressionSyntax implicitly
                        ? "[" + string.Join(", ", implicitly.Initializer.Expressions.Select(Expression)) + "]"
                        : listed && Strip(initial) is InitializerExpressionSyntax list
                        ? "[" + string.Join(", ", list.Expressions.Select(Expression)) + "]"
                        : listed ? null
                        : Expression(initial);
                Line(1, field.Type + " " + Word(RowField(field.Member)) + (value != null ? " = " + value : "") + ";");
            }
            model = saved;
            From(syntax);
            Line(0, "}");
            if (IsTileAsset(symbol)) // One that is no asset's, as a project may have none yet, and the rows are gone through
                Line(0, "data " + symbol.Name + " " + symbol.Name + "_None { }");
        }

        // The data types written, for the facts (AssetFacts)
        readonly List<INamedTypeSymbol> assetTypes = new List<INamedTypeSymbol>();

        // What the bake needs of each data type (`<assembly>.identities.json`'s "data"): its Purr name, its C# class,
        // the file Unity has it as a script of and the line, and each field a row holds, by its key in the asset's
        // YAML and its shape. In the order of their Purr names; null where the assembly writes none, so the facts of a
        // game with no ScriptableObject are as they were.
        string AssetFacts(Func<string, string> path, List<Shape> shapes, List<INamedTypeSymbol> enums)
        {
            if (assetTypes.Count == 0)
                return null;
            var json = new StringBuilder();
            bool first = true;
            foreach (var type in assetTypes.SelectMany(t => AssetFamily(t)?.Members ?? new List<INamedTypeSymbol> { t }).Distinct(SymbolEqualityComparer.Default).Cast<INamedTypeSymbol>().OrderBy(Qualified, StringComparer.Ordinal))
            {
                // The file Unity has the class as a script of: the one named after it, as an identity's
                var parts = type.DeclaringSyntaxReferences.Select(r => r.GetSyntax()).OfType<ClassDeclarationSyntax>().ToList();
                var script = parts.FirstOrDefault(d => System.IO.Path.GetFileNameWithoutExtension(d.SyntaxTree.FilePath) == type.Name) ?? parts[0];
                var span = script.Identifier.GetLocation().GetLineSpan();
                json.Append(first ? "\n" : ",\n");
                first = false;
                json.Append("    { \"name\": ").Append(Json(Qualified(type))).Append(", \"class\": ").Append(Json(MetadataName(type)))
                    .Append(IsTileAsset(type) ? ", \"tile\": true" : "").Append(DevKey(type)).Append(", \"file\": ").Append(Json(path(span.Path))).Append(", \"line\": ").Append(span.StartLinePosition.Line + 1)
                    .Append(RowClassFacts(type)).Append(type.IsAbstract && !IsGodotAsset(type) ? ", \"abstract\": true" : "").Append(",\n      \"fields\": [");
                var held = AssetLayout(type).Where(f => f.Type != null).ToList();
                for (int i = 0; i < held.Count; i++)
                {
                    var field = held[i].Member;
                    json.Append(i == 0 ? "\n" : ",\n").Append("        { \"name\": ").Append(Json(field.Name)).Append(", \"key\": ").Append(Json(field.Name));
                    if (RowField(field) is string said && said != field.Name)
                        json.Append(", \"said\": ").Append(Json(said));
                    if (!Same(field.ContainingType, type) && IsGodotAsset(type)) // (whose own field it is, as the prefabs' facts name it)
                        json.Append(", \"of\": ").Append(Json(Qualified(field.ContainingType)));
                    var formerly = FormerNames(field);
                    if (formerly.Count > 0)
                        json.Append(", \"formerly\": [").Append(string.Join(", ", formerly.Select(Json))).Append(']');
                    // The line that makes an entity from a prefab's field, as an identity's has it
                    if (prefabs.Contains(field) && prefabUses.TryGetValue(field, out var use))
                        json.Append(", \"spawned\": { \"file\": ").Append(Json(path(use.GetLocation().GetLineSpan().Path))).Append(", \"line\": ")
                            .Append(use.GetLocation().GetLineSpan().StartLinePosition.Line + 1).Append(" }");
                    json.Append(", \"shape\": ").Append(ShapeOf(held[i].Holds, field, shapes, enums, prefabs.Contains(field) ? field : null)).Append(StartsFact(field, held[i].Holds)).Append(" }");
                }
                json.Append(held.Count == 0 ? "] }" : "\n      ] }");
            }
            return json.ToString();
        }

        // ---- Its methods and properties: functions of the row ----

        // The parameter a data type's method or property is handed its row by: `ItemData self`.
        string RowParameter(ISymbol member) =>
            !member.IsStatic && IsAssetClass(member.ContainingType) ? Reference(member.ContainingType) + " self" : null;

        // `int ItemData_Total(ItemData self) { return ...; }`
        // (Its setter is plain C#'s: a write from the simulation's code is refused where it is written.)
        void AssetProperty(PropertyDeclarationSyntax syntax, IPropertySymbol property)
        {
            bool dispatched = RowProperty(syntax, property);
            var body = (SyntaxNode)syntax.ExpressionBody ?? syntax.AccessorList?.Accessors.FirstOrDefault(a => a.Keyword.IsKind(SyntaxKind.GetKeyword));
            if (body == null || property.IsAbstract || IsAutoProperty(property))
                return;
            Begin(syntax, "function");
            Declare(property, syntax, syntax.Identifier);
            Analyze(body);
            Line(0, TypeName(property.Type, syntax) + " " + PurrName(property) + (dispatched ? "_Own" : "") + "(" + RowParameter(property) + ")");
            Line(0, "{");
            WholeBody(body, 1, () =>
            {
                switch (body)
                {
                    case ArrowExpressionClauseSyntax arrow:
                        Line(1, "return " + Expression(arrow.Expression) + ";");
                        break;
                    case AccessorDeclarationSyntax get when get.ExpressionBody != null:
                        Line(1, "return " + Expression(get.ExpressionBody.Expression) + ";");
                        break;
                    case AccessorDeclarationSyntax get when get.Body != null:
                        Statements(get.Body.Statements, 1);
                        break;
                }
            });
            Line(0, "}");
        }

        // ---- Reads, calls and writes in the simulation's code ----

        // A name alone in a data type's method: the row's field, property or method, read through `self`.
        string AssetName(IdentifierNameSyntax id, ISymbol symbol)
        {
            // Object.name, which the build keeps as the row's (AssetMember has `item.name`)
            if (symbol is IPropertySymbol { Name: "name" } && IsUnity(symbol.ContainingType) && !(id.Parent is MemberAccessExpressionSyntax of && of.Name == id) && !(id.Parent is MemberBindingExpressionSyntax)
                && model.GetEnclosingSymbol(id.SpanStart)?.ContainingType is INamedTypeSymbol within && IsAssetClass(within))
                return WritesAsset(id) ? AssetWriteRefused(id, symbol, within) : "self.name";
            if (symbol == null || symbol.IsStatic || !(symbol is IFieldSymbol || symbol is IPropertySymbol) || !IsAsset(symbol.ContainingType)
                || id.Parent is MemberAccessExpressionSyntax through && through.Name == id || id.Parent is MemberBindingExpressionSyntax)
                return null;
            return IsAssetClass(symbol.ContainingType) ? AssetRead(id, symbol, "self") : TileMember(id, symbol, symbol.ContainingType, null, "self");
        }

        // `item.maxStack`, `this.maxStack`, `item.name`, `item.Total`: a read of the row. Null for any other member.
        string AssetMember(MemberAccessExpressionSyntax m, ISymbol symbol)
        {
            if (symbol.IsStatic || !(symbol is IFieldSymbol || symbol is IPropertySymbol))
                return null;
            var receiver = model.GetTypeInfo(m.Expression).Type;
            if (IsTileAsset(receiver)) // (Unity.Tilemaps)
                return m.Expression is ThisExpressionSyntax ? TileMember(m, symbol, (INamedTypeSymbol)receiver, null, "self") : TileMember(m, symbol, (INamedTypeSymbol)receiver, Expression(m.Expression), null);
            if (!IsAssetClass(receiver))
                return null;
            string row = IsThisOrBase(m.Expression) ? "self" : Expression(m.Expression);
            // The asset's name, which the build keeps as the row's
            if (symbol.Name == "name" && symbol is IPropertySymbol && IsUnity(symbol.ContainingType))
                return WritesAsset(m) ? AssetWriteRefused(m, symbol, (INamedTypeSymbol)receiver) : row + ".name";
            if (!IsAssetClass(symbol.ContainingType))
                return null;
            return AssetRead(m, symbol, row);
        }

        string AssetRead(ExpressionSyntax at, ISymbol symbol, string row)
        {
            var owner = symbol.ContainingType;
            bool viaBase = at is MemberAccessExpressionSyntax through && Strip(through.Expression) is BaseExpressionSyntax;
            if (symbol is IPropertySymbol property && (!viaBase && RowDispatched(RowSlot(property)) || !(IsGodotAsset(owner) && IsAutoProperty(property))))
            {
                if (IsAutoProperty(property) && !IsGodotAsset(owner))
                    return RefuseAt(at, "PCS0566", $"`{property.Name}` is an auto-property, which Unity doesn't save with the asset. Make it a field: `public {Describe(property.Type)} {property.Name};`");
                if (WritesAsset(at))
                    return AssetWriteRefused(at, symbol, owner);
                return RowFunction(property, viaBase) + "(" + row + ")";
            }
            var field = AssetFieldOf(symbol);
            if (WritesAsset(at))
                return AssetWriteRefused(at, symbol, owner);
            if (field?.Type == null)
                return RefuseAt(at, "PCS0566", (field?.Why ?? $"`{symbol.Name}` isn't saved with the asset") + (field != null && field.Unity ? ". " + PlainInstead : "."));
            return row + "." + RowField(symbol);
        }

        // ...of an asset whose class is known, a tile or any other
        string AssetReadOf(ExpressionSyntax at, ISymbol symbol, INamedTypeSymbol type, string asset) =>
            IsTileAsset(type) ? TileMember(at, symbol, type, asset, null) : !IsAssetClass(symbol.ContainingType) ? symbol.Name == "name" ? Primary(asset) + ".name"
                : RefuseAt(at, "PCS0533", $"`{type.Name}.{symbol.Name}` has no simulated version. {PlainInstead}") : AssetRead(at, symbol, asset);

        // `item.Worth(2)`: the row's function, `ItemData_Worth(item, 2)`. And what makes, copies or loads an asset at
        // run time, refused. Null for any other call.
        string AssetCall(InvocationExpressionSyntax call, IMethodSymbol method)
        {
            if (AssetCallRefused(call, method) is string refused)
                return refused;
            if (method.IsStatic || !IsAssetClass(method.ContainingType) || method.MethodKind != MethodKind.Ordinary)
                return null;
            var on = ReceiverOf(call);
            string row = on == null || IsThisOrBase(on) ? "self" : IsTileAsset(method.ContainingType) ? TileRow(method.ContainingType) + "(" + Expression(on) + ")" : Expression(on);
            var passed = new List<string> { row };
            bool viaBase = on != null && Strip(on) is BaseExpressionSyntax;
            Gives(Known((IMethodSymbol)(viaBase ? method.OriginalDefinition : RowSlot(method))), call);
            string function = RowFunction(method, viaBase);
            string arguments = Arguments(call);
            if (arguments.Length > 0)
                passed.Add(arguments);
            return function + "(" + string.Join(", ", passed) + ")";
        }

        // A field or a property of an asset that is no object of Unity's: the row's, read or refused by the lowering
        static bool ReadsAsset(ISymbol symbol) =>
            symbol != null && !symbol.IsStatic && IsAsset(symbol.ContainingType)
            && (symbol is IFieldSymbol f && !IsUnityOwn(f.Type) || symbol is IPropertySymbol p && !IsUnityOwn(p.Type));

        // A call of Unity's that makes, copies or loads an asset of the game's, which the build bakes once
        static bool AsksForAsset(IMethodSymbol method)
        {
            method = method.ReducedFrom ?? method;
            if (!(method.ContainingType is INamedTypeSymbol owner) || !IsUnity(owner))
                return false;
            if (owner.Name == "ScriptableObject" && method.Name == "CreateInstance")
                return true;
            var made = method.ReturnType is IArrayTypeSymbol array ? array.ElementType : method.ReturnType;
            return (owner.Name == "Resources" && (method.Name == "Load" || method.Name == "LoadAll" || method.Name == "LoadAsync")
                    || owner.Name == "Object" && (method.Name == "Instantiate" || method.Name == "InstantiateAsync"))
                && (IsAsset(made) || method.Parameters.Any(p => IsAsset(p.Type)));
        }

        string AssetCallRefused(InvocationExpressionSyntax call, IMethodSymbol method)
        {
            if (!AsksForAsset(method))
                return null;
            var made = method.ReturnType is IArrayTypeSymbol array ? array.ElementType : method.ReturnType;
            string type = IsAsset(made) ? made.Name : method.TypeArguments.FirstOrDefault()?.Name ?? "ScriptableObject";
            switch (method.Name)
            {
                case "CreateInstance":
                    return RefuseAt(call, "PCS0560", $"`CreateInstance` isn't available in simulated code. Create the asset in the Project window and use it through a field: `public {type} {Lower(type)};`");
                case "Load":
                case "LoadAsync":
                    return RefuseAt(call, "PCS0561", $"`Resources.{method.Name}` isn't available in simulated code. Use a field set in the Inspector: `public {type} {Lower(type)};`");
                case "LoadAll":
                    return RefuseAt(call, "PCS0562", $"`Resources.LoadAll` isn't available in simulated code. Use a list set in the Inspector: `public List<{type}> {Lower(type)}s;`");
                default:
                    return RefuseAt(call, "PCS0563", $"`{method.Name}` can't copy an asset in simulated code. Copy the values you change into a struct: `public struct {type}State {{ ... }}`.");
            }
        }

        static string Lower(string name) => name.Length == 0 ? name : char.ToLowerInvariant(name[0]) + name.Substring(1);

        // A name that is a data type's row inside its own method: `this`
        string AssetThis(ThisExpressionSyntax t) =>
            t.Ancestors().OfType<TypeDeclarationSyntax>().FirstOrDefault() is TypeDeclarationSyntax type && model.GetDeclaredSymbol(type) is INamedTypeSymbol owner && IsAssetClass(owner)
                ? IsTileAsset(owner) ? "self." + TileOfRow : "self" : null;

        // A row's value where a condition is wanted (`if (item)`, `!item`): whether there is one.
        string AssetValue(ExpressionSyntax e)
        {
            if (e is ParenthesizedExpressionSyntax || e is LiteralExpressionSyntax || e is DefaultExpressionSyntax || e is AssignmentExpressionSyntax || e is ConditionalExpressionSyntax)
                return null;
            var info = model.GetTypeInfo(e);
            if (!IsAsset(info.Type) || info.ConvertedType?.SpecialType != SpecialType.System_Boolean)
                return null;
            return "(" + Plain(e) + " != default)";
        }

        // `null` where a row goes, or compared with one: the row that is none
        bool AssetNull(LiteralExpressionSyntax literal) =>
            IsAsset(model.GetTypeInfo(literal).ConvertedType)
            || literal.Parent is BinaryExpressionSyntax compared && IsAsset(model.GetTypeInfo(compared.Left == literal ? compared.Right : compared.Left).Type);

        // Whether a place the code writes is reached through a row's field: `item.maxStack = 2`, `item.stats.hp++`,
        // `item.costs[0] = 1`, `item.tags.Add("x")`.
        static readonly HashSet<string> ListWriters = new HashSet<string>(StringComparer.Ordinal)
        {
            "Add", "AddRange", "Insert", "InsertRange", "Remove", "RemoveAt", "RemoveAll", "RemoveRange", "Clear", "Sort", "Reverse",
        };

        static bool WritesAsset(ExpressionSyntax e)
        {
            SyntaxNode at = e;
            while (true)
            {
                while (at.Parent is ParenthesizedExpressionSyntax)
                    at = at.Parent;
                if (IsWritten((ExpressionSyntax)at))
                    return true;
                switch (at.Parent)
                {
                    case MemberAccessExpressionSyntax m when m.Expression == at:
                        if (m.Parent is InvocationExpressionSyntax call && call.Expression == m && ListWriters.Contains(m.Name.Identifier.ValueText))
                            return true;
                        at = m;
                        continue;
                    case ElementAccessExpressionSyntax el when el.Expression == at:
                        at = el;
                        continue;
                }
                return false;
            }
        }

        // ...a write the lowering's own check of parameters leaves to these words
        bool ThroughAsset(ExpressionSyntax target)
        {
            for (var e = target; e != null; e = e is MemberAccessExpressionSyntax m ? m.Expression : e is ElementAccessExpressionSyntax el ? el.Expression : e is ParenthesizedExpressionSyntax p ? p.Expression : null)
                if (e is MemberAccessExpressionSyntax member && model.GetSymbolInfo(member).Symbol is ISymbol s && !s.IsStatic && (s is IFieldSymbol || s is IPropertySymbol)
                    && IsAsset(model.GetTypeInfo(member.Expression).Type))
                    return true;
            return false;
        }

        string AssetWriteRefused(SyntaxNode at, ISymbol symbol, INamedTypeSymbol owner) =>
            RefuseAt(at, "PCS0564", $"`{owner.Name}.{symbol.Name}` is an asset field, so it's read-only. Copy it to your own field first: `{symbol.Name} = {Lower(owner.Name)}.{symbol.Name};`");
    }
}
