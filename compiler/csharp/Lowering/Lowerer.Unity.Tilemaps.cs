// Unity's tilemaps in simulated code: a Tilemap is the Tiles package's, whose cells the match keeps, and a Grid what says where
// cells are, both reached as an agent is (Unity.Agents, by the words here). A tile asset (`TileBase` and every class under it) is
// a row of the package's `Tile`, which the editor exports; a class of the game's own under Tile has its fields in a data
// type of its own, as any ScriptableObject's (ScriptableObjects), found by the tile (TileRow). BoundsInt and TileChangeData
// are the package's `Block` and `TileChange`. What a Tilemap shows follows the match (PurrRunner.Tiles.cs).
// Godot's TileMapLayer is Godot.Tiles's.

using System;
using System.Collections.Generic;
using System.Globalization;
using System.Linq;
using Microsoft.CodeAnalysis;
using Microsoft.CodeAnalysis.CSharp;
using Microsoft.CodeAnalysis.CSharp.Syntax;

namespace PurrNet.Cheetah.CSharp
{
    public sealed partial class Lowerer
    {
        static bool InTilemaps(INamedTypeSymbol type) => type != null && NamespaceEquals(type.ContainingNamespace, "UnityEngine.Tilemaps");

        static bool IsTilemap(ITypeSymbol type) => type is INamedTypeSymbol { Name: "Tilemap" } n && InTilemaps(n);

        static bool IsTiles(ITypeSymbol type) => type is INamedTypeSymbol { Name: "Grid" } n && IsUnity(n) || IsTilemap(type);

        // What declares the members both have. Code that keeps one so is told to say which of them it is (GridLayoutWords)
        static bool IsGridLayout(ITypeSymbol type) => type is INamedTypeSymbol { Name: "GridLayout" } n && IsUnity(n);

        // Where cells are
        static readonly Dictionary<string, string> CellPlaces = new Dictionary<string, string>(StringComparer.Ordinal)
        {
            ["CellToLocal"] = "Tiles.CellToLocal({0}.layout, {2})", ["CellToLocalInterpolated"] = "Tiles.CellToLocal({0}.layout, {2})",
            ["LocalToCell"] = "Tiles.LocalToCell({0}.layout, {2})", ["CellToWorld"] = "Tiles.CellToWorld({0}.layout, {1}, {2})",
            ["WorldToCell"] = "Tiles.WorldToCell({0}.layout, {1}, {2})", ["LocalToWorld"] = "Tiles.LocalToWorld({1}, {2})",
            ["WorldToLocal"] = "Tiles.WorldToLocal({1}, {2})", ["GetLayoutCellCenter"] = "Tiles.MiddleOfCell({0}.layout)",
            ["GetCellCenterLocal"] = "Tiles.CellMiddle({0}.layout, {2})", ["GetCellCenterWorld"] = "Tiles.MiddleInWorld({0}.layout, {1}, {2})",
        };

        static readonly Dictionary<string, string> CellSizes = new Dictionary<string, string>(StringComparer.Ordinal)
        {
            ["cellSize"] = "{0}.layout.size", ["cellGap"] = "{0}.layout.gap",
        };

        const string TilesShown = "It only changes how the tilemap looks: set it in a `View(() => ...)`.";
        const string TilesLaid = "The match knows where each cell is: ask `CellToWorld` or `WorldToCell`.";
        const string TilesAsked = "Loop over the cells (`foreach (var cell in map.cellBounds.allPositionsWithin)`) and ask `HasTile` or `GetTile`.";

        static string GridLayoutWords(ExpressionSyntax layout) =>
            $"`{Strip(layout)}` is a `GridLayout`, which may be a Grid or a Tilemap. Say which it is: `public Grid grid;` or `public Tilemap map;`.";

        // The members of the two the match has none of, with what to do in their place
        static readonly Dictionary<string, string> TilesNot = new Dictionary<string, string>(StringComparer.Ordinal)
        {
            ["color"] = TilesShown, ["animationFrameRate"] = TilesShown, ["SetAnimationTime"] = TilesShown, ["SetTileAnimationFlags"] = TilesShown,
            ["cellLayout"] = TilesLaid, ["cellSwizzle"] = TilesLaid, ["tileAnchor"] = TilesLaid, ["orientation"] = TilesLaid, ["orientationMatrix"] = TilesLaid,
            ["localBounds"] = TilesLaid, ["GetBoundsLocal"] = TilesLaid, ["LocalToCellInterpolated"] = "Use `LocalToCell`.",
            ["layoutGrid"] = "The Tilemap has the Grid's methods: call `CellToWorld`, `WorldToCell` and the others on it.",
            ["GetSprite"] = "What a tile looks like is for a `View(() => ...)` or a [View] method.",
            ["GetInstantiatedObject"] = "Spawn a prefab for each tile that needs an object, and keep it in a field.",
            ["InsertCells"] = "Read the tiles with `GetTilesBlock` and put them where they go with `SetTilesBlock`.",
            ["DeleteCells"] = "Read the tiles with `GetTilesBlock` and put them where they go with `SetTilesBlock`.",
            ["GetTilesRangeCount"] = TilesAsked, ["GetTilesRangeNonAlloc"] = TilesAsked, ["GetUsedTilesNonAlloc"] = TilesAsked, ["GetUsedSpritesCount"] = TilesAsked,
            ["GetTilesBlockNonAlloc"] = "Use `GetTilesBlock`.", ["enabled"] = "Set `gameObject.SetActive(...)`, or change the tiles.",
        };

        static readonly Dictionary<string, AgentWords> TileMaps = new Dictionary<string, AgentWords>(StringComparer.Ordinal)
        {
            ["Tilemap"] = new AgentWords
            {
                Component = "Tiles.Tilemap", Made = "Tilemap", Not = TilesNot,
                Fields = new Dictionary<string, string>(StringComparer.Ordinal),
                Reads = new Dictionary<string, string>(CellSizes, StringComparer.Ordinal)
                {
                    ["cellBounds"] = "Tiles.BoundsOf({0})", ["origin"] = "{0}.least", ["size"] = "Tiles.BoundsOf({0}).size",
                },
                Sets = new Dictionary<string, string>(StringComparer.Ordinal) { ["origin"] = "Tiles.SetOrigin({0}, {2})", ["size"] = "Tiles.SetSize({0}, {2})" },
                Calls = new Dictionary<string, string>(CellPlaces, StringComparer.Ordinal)
                {
                    // (a tile is put as its asset has it, and one that's there already stays as it is, colored and turned as it was)
                    ["SetTile"] = "Tiles.SetTile({0}, {2}, {3})", ["SetTiles"] = "Tiles.SetTiles({0}, {2}, {3})", ["SetTilesBlock"] = "Tiles.SetBlock({0}, {2}, {3})",
                    ["SwapTile"] = "Tiles.Swap({0}, {2}, {3})", ["FloodFill"] = "Tiles.Flood({0}, {2}, {3})",
                    ["BoxFill"] = "Tiles.FillBox({0}, {2}, {3}, int2({4}, {5}), int2({6}, {7}))", ["ClearAllTiles"] = "Tiles.Clear({0})",
                    ["CompressBounds"] = "Tiles.CompressBounds({0})", ["ResizeBounds"] = "Tiles.KeepInBounds({0})",
                    ["RefreshTile"] = "Tiles.Refresh({0}, {2})", ["RefreshAllTiles"] = "Tiles.Refresh({0})",
                    ["SetColor"] = "Tiles.Paint({0}, {2}, {3})", ["SetTransformMatrix"] = "Tiles.Lay({0}, {2}, {3})",
                    ["SetTileFlags"] = "Tiles.SetFlags({0}, {2}, {3})", ["AddTileFlags"] = "Tiles.AddFlags({0}, {2}, {3})", ["RemoveTileFlags"] = "Tiles.RemoveFlags({0}, {2}, {3})",
                    ["SetColliderType"] = "Tiles.SetCollider({0}, {2}, Tiles.TileCollider({3}))",
                    ["GetTile"] = "Tiles.TileAt({0}, {2})", ["HasTile"] = "Tiles.HasTile({0}, {2})", ["GetTilesBlock"] = "Tiles.GetBlock({0}, {2})",
                    ["ContainsTile"] = "(Tiles.CountOf({0}, {2}) > 0)", ["GetUsedTilesCount"] = "Tiles.TilesOf({0}).count",
                    ["GetColor"] = "Tiles.ColorAt({0}, {2})", ["GetTransformMatrix"] = "Tiles.MatrixAt({0}, {2})", ["GetTileFlags"] = "Tiles.FlagsAt({0}, {2})",
                    ["GetColliderType"] = "Tiles.ColliderAt({0}, {2})",
                },
                Asks = CellPlaces.Keys.Concat(new[]
                {
                    "GetTile", "HasTile", "GetTilesBlock", "ContainsTile", "GetUsedTilesCount", "GetColor", "GetTransformMatrix", "GetTileFlags", "GetColliderType",
                }).ToArray(),
            },
            ["Grid"] = new AgentWords
            {
                Component = "Tiles.CellGrid", Made = "CellGrid", Not = TilesNot,
                Fields = new Dictionary<string, string>(StringComparer.Ordinal), Reads = CellSizes, Sets = new Dictionary<string, string>(StringComparer.Ordinal),
                Calls = CellPlaces, Asks = CellPlaces.Keys.ToArray(),
            },
        };

        bool asksForTiles; // The game's code uses tilemaps, so the match has those of its scenes and prefabs (NavigationFacts)

        // `map.GetTile<OreTile>(cell)`: the tile there where it is one
        string TileCallText(InvocationExpressionSyntax call, IMethodSymbol method, string text) =>
            IsTilemap(method.ContainingType) && method.Name == "GetTile" && method.TypeArguments.Length == 1 && TileClass(method.TypeArguments[0]) is string name
                ? "Tiles.As(" + text + ", " + Quote(name) + ")" : text;

        // ---- Tile assets: rows of the package's Tile ----

        static bool IsTileAsset(ITypeSymbol type)
        {
            if (!(type is INamedTypeSymbol { TypeKind: TypeKind.Class } named))
                return false;
            for (var t = named; t != null; t = t.BaseType)
                if (t.Name == "TileBase" && InTilemaps(t))
                    return true;
            return IsGodotTileData(type); // (Godot.Tiles)
        }

        // An asset the simulation has as a row: a tile, or a ScriptableObject of the game's
        static bool IsAsset(ITypeSymbol type) => IsTileAsset(type) || IsAssetClass(type);

        static bool HoldsTiles(ITypeSymbol type) => type switch
        {
            IArrayTypeSymbol array => HoldsTiles(array.ElementType),
            INamedTypeSymbol named => IsTileAsset(named) || named.TypeArguments.Any(HoldsTiles),
            _ => false,
        };

        // What Purr has a type of Unity's tilemaps as. Null for any other
        string TileTypeName(INamedTypeSymbol type)
        {
            if (IsTileAsset(type))
                return "Tiles.Tile";
            if (IsTileNumber(type))
                return "int";
            return type.Name == "TileChangeData" && InTilemaps(type) ? "Tiles.TileChange" : null;
        }

        // Unity's TileFlags and Tile.ColliderType, each member Unity's number for it
        static bool IsTileNumber(ITypeSymbol type) =>
            type is INamedTypeSymbol { TypeKind: TypeKind.Enum } n && InTilemaps(n) && (n.Name == "TileFlags" || n.Name == "ColliderType" && n.ContainingType?.Name == "Tile");

        // The class a tile is asked to be of, as the editor exports its tiles' classes. Null for TileBase, which each is of
        static string TileClass(ITypeSymbol type) => type is INamedTypeSymbol n && IsTileAsset(n) && !(n.Name == "TileBase" && InTilemaps(n)) && !IsGodotTileData(n) ? MetadataName(n) : null;

        // The fields that hold tiles which the simulation's code names: in the match, where any other stays Unity's own, so a
        // game that only shows its tiles has none exported
        readonly HashSet<ISymbol> tileFields = new HashSet<ISymbol>(SymbolEqualityComparer.Default);

        void TileFields()
        {
            var spelled = new HashSet<string>(StringComparer.Ordinal);
            static ITypeSymbol Held(ISymbol member) => member is IFieldSymbol field ? field.Type : member is IPropertySymbol auto && IsAutoProperty(auto) ? auto.Type : null;
            foreach (var tree in GameTrees())
            {
                var m = ModelOf(tree);
                foreach (var declared in tree.Declared<ClassDeclarationSyntax>())
                    if (m.GetDeclaredSymbol(declared) is INamedTypeSymbol type && (IsIdentity(type) || IsAssetClass(type)))
                        spelled.UnionWith(type.GetMembers().Where(member => !member.IsStatic && Held(member) is ITypeSymbol held && HoldsTiles(held)).Select(member => member.Name));
            }
            if (spelled.Count == 0)
                return;
            foreach (var tree in GameTrees(spelled))
            {
                var m = ModelOf(tree);
                foreach (var name in tree.All<SimpleNameSyntax>())
                    if (spelled.Contains(name.Identifier.ValueText) && !UnreachedMethod(name, m, ReachedOnce()) && m.GetSymbolInfo(name).Symbol is ISymbol symbol && !symbol.IsStatic
                        && Held(symbol) is ITypeSymbol held && HoldsTiles(held) && !name.Ancestors().OfType<InvocationExpressionSyntax>().Any(call => CalledName(call) == "View" && IsViewCall(call, m, out _)))
                        tileFields.Add(symbol.OriginalDefinition);
            }
        }

        // The row that has what a tile class of the game's says beside what a tile is: `ore.hardness` is `TileRow_OreTile(ore).hardness`
        string TileRow(INamedTypeSymbol type)
        {
            Reach(type);
            string data = Reference(type);
            return Use("TileRow_" + Qualified(type).Replace('.', '_'),
                $"// What the {type.Name} a tile is says of itself\n" +
                $"{data} TileRow_{Qualified(type).Replace('.', '_')}(Tiles.Tile tile)\n" +
                "{\n" +
                $"    foreach (var row in {data}.Values()) if (row.{TileOfRow} == tile) return row;\n" +
                "    return default;\n" +
                "}\n", said: type.Name);
        }

        const string TileOfRow = "tileItIs"; // The field that says which tile a row of such a class is, which the bake writes (unity_tilemaps.inc)

        // A member of a tile: its asset's name, what Unity's Tile says of it, a field or a property of the game's own. `itself`:
        // the tile, and `row` the game's class's row, each null where the other's known
        string TileMember(ExpressionSyntax at, ISymbol symbol, INamedTypeSymbol type, string itself, string row)
        {
            string tile() => itself ?? row + "." + TileOfRow;
            if (IsGodotTileData(type))
                return GodotTileMember(at, symbol, itself);
            if (IsAssetClass(symbol.ContainingType))
                return AssetRead(at, symbol, row ?? TileRow(symbol.ContainingType) + "(" + itself + ")");
            if (!(symbol is IPropertySymbol))
                return null;
            string read = symbol.Name switch
            {
                "name" when IsUnity(symbol.ContainingType) => Primary(tile()) + ".name",
                "color" => Primary(tile()) + ".color",
                "flags" => Primary(tile()) + ".flags",
                "colliderType" => "int(" + Primary(tile()) + ".collider)",
                "transform" => "Tiles.MatrixOf(" + tile() + ")",
                _ => null,
            };
            if (read == null)
                return RefuseAt(at, "PCS0533", $"`{type.Name}.{symbol.Name}` has no simulated version. {PlainInstead}");
            return WritesAsset(at) ? AssetWriteRefused(at, symbol, type) : read;
        }

        // `tile is OreTile`, `tile as OreTile`. Null for what is no tile
        string TileAs(BinaryExpressionSyntax b)
        {
            if (!IsTileAsset(model.GetTypeInfo(b.Left).Type) || !(model.GetTypeInfo(b.Right).Type is INamedTypeSymbol tested) || !IsTileAsset(tested))
                return null;
            string value = Expression(b.Left);
            return !b.IsKind(SyntaxKind.AsExpression) ? IsTiles(value, tested) : TileClass(tested) is string name ? "Tiles.As(" + value + ", " + Quote(name) + ")" : value;
        }

        // The test that a tile is of a class: that there is one, for TileBase
        static string IsTiles(string value, ITypeSymbol tested) => TileClass(tested) is string name ? "Tiles.Is(" + value + ", " + Quote(name) + ")" : OperandText(value) + " != default";

        // `map.GetTile(cell) is OreTile ore`, `tile is not RuleTile`, `tile is null`. Null for what is no tile
        string TilePattern(IsPatternExpressionSyntax pattern)
        {
            if (!IsTileAsset(model.GetTypeInfo(pattern.Expression).Type))
                return null;
            if (AsksForOne(pattern.Pattern) is bool there)
                return OperandText(Expression(pattern.Expression)) + (there ? " != default" : " == default");
            bool negated = pattern.Pattern is UnaryPatternSyntax not && not.IsKind(SyntaxKind.NotPattern);
            var inner = negated ? ((UnaryPatternSyntax)pattern.Pattern).Pattern : pattern.Pattern;
            var designation = (inner as DeclarationPatternSyntax)?.Designation;
            if (!(ClassOf(inner, model) is INamedTypeSymbol tested) || !IsTileAsset(tested) || !(designation is null or SingleVariableDesignationSyntax or DiscardDesignationSyntax))
                return null;
            string test(string value) => IsTiles(value, tested);
            if (!(designation is SingleVariableDesignationSyntax single))
                return negated ? "!(" + test(Expression(pattern.Expression)) + ")" : test(Expression(pattern.Expression));
            string local = single.Identifier.ValueText;
            if (negated || !NamesInCondition(pattern))
            {
                // (read where it's named, if it is what it was there)
                return model.GetDeclaredSymbol(single) is ILocalSymbol symbol && StaysForName(pattern, symbol, out _)
                    ? NamedAs(symbol, Expression(Strip(pattern.Expression)), test, negated)
                    : RefuseAt(pattern, "PCS0149", $"`{local}` can't be declared here. Declare it first: `var {local} = {pattern.Expression} as {tested.Name};`, then test `{local} {(negated ? "==" : "!=")} null`.");
            }
            string held = Expression(pattern.Expression), name = TileClass(tested);
            return (name == null ? "Tiles.Any(" + held + ")" : "Tiles.If(" + held + ", " + Quote(name) + ")") + " is Tiles.Tile " + local;
        }

        string NamedAs(ILocalSymbol local, string value, Func<string, string> test, bool negated)
        {
            borrows[local] = value;
            return negated ? "!(" + test(value) + ")" : test(value);
        }

        // ---- BoundsInt and TileChangeData ----

        static bool IsBlock(ITypeSymbol type) => type is INamedTypeSymbol { Name: "BoundsInt" } n && IsUnity(n);

        static bool IsTileChange(ITypeSymbol type) => type is INamedTypeSymbol { Name: "TileChangeData" } n && InTilemaps(n);

        // `new BoundsInt(0, 0, 0, 8, 8, 1)`, `new BoundsInt { position = corner, size = room }`, `new TileChangeData(cell, tile,
        // color, matrix)`. Null for any other type
        string TileValueCreation(BaseObjectCreationExpressionSyntax creation, INamedTypeSymbol type)
        {
            bool block = IsBlock(type);
            if (!block && !IsTileChange(type))
                return null;
            var fields = new List<string>();
            if (creation.ArgumentList?.Arguments.Count > 0 && model.GetSymbolInfo(creation).Symbol is IMethodSymbol made)
            {
                var args = made.Parameters.Select((p, i) => Expression((creation.ArgumentList.Arguments.FirstOrDefault(a => a.NameColon?.Name.Identifier.ValueText == p.Name)
                    ?? creation.ArgumentList.Arguments[i]).Expression)).ToArray();
                if (args.Length == 6)
                    args = new[] { "int3(" + string.Join(", ", args.Take(3)) + ")", "int3(" + string.Join(", ", args.Skip(3)) + ")" };
                fields.AddRange((block ? new[] { "position", "size" } : new[] { "at", "tile", "color", "matrix" }).Zip(args, (field, value) => field + " = " + value));
            }
            foreach (var init in creation.Initializer?.Expressions ?? default)
            {
                string field = init is AssignmentExpressionSyntax { Left: IdentifierNameSyntax id } ? block ? id.Identifier.ValueText is "position" or "size" ? id.Identifier.ValueText : null
                    : TileChangeFields.TryGetValue(id.Identifier.ValueText, out var known) ? known : null : null;
                if (field == null)
                    return RefuseAt(init, "PCS0141", block ? "Set a BoundsInt's `position` and `size` here, or its other members after it's made." : "Set a TileChangeData's fields by name: `new TileChangeData { position = cell, tile = tile }`.");
                fields.Add(field + " = " + Expression(((AssignmentExpressionSyntax)init).Right));
            }
            return (block ? "Tiles.Block" : "Tiles.TileChange") + (fields.Count == 0 ? " { }" : " { " + string.Join(", ", fields) + " }");
        }

        static readonly Dictionary<string, string> TileChangeFields = new Dictionary<string, string>(StringComparer.Ordinal)
        {
            ["position"] = "at", ["tile"] = "tile", ["color"] = "color", ["transform"] = "matrix",
        };

        static readonly Dictionary<string, string> BlockReads = new Dictionary<string, string>(StringComparer.Ordinal)
        {
            ["min"] = "Tiles.Least({0})", ["max"] = "Tiles.Most({0})", ["center"] = "Tiles.Middle({0})", ["allPositionsWithin"] = "Tiles.CellsIn({0})",
            ["xMin"] = "Tiles.Least({0}).x", ["yMin"] = "Tiles.Least({0}).y", ["zMin"] = "Tiles.Least({0}).z",
            ["xMax"] = "Tiles.Most({0}).x", ["yMax"] = "Tiles.Most({0}).y", ["zMax"] = "Tiles.Most({0}).z",
        };

        // `bounds.xMin`, `change.tile`, `TileFlags.LockColor`: read, or a field set where it is. Null for any other type's
        string TileValueMember(ExpressionSyntax m, ISymbol symbol, Func<string> receiver)
        {
            if (symbol is IFieldSymbol { HasConstantValue: true } number && IsTileNumber(number.ContainingType))
                return Convert.ToInt32(number.ConstantValue, CultureInfo.InvariantCulture).ToString(CultureInfo.InvariantCulture);
            if (IsTileChange(symbol.ContainingType))
                return TileChangeFields.TryGetValue(symbol.Name, out var field) ? Primary(receiver()) + "." + field : null;
            if (!IsBlock(symbol.ContainingType))
                return null;
            string name = symbol.Name;
            if (name is "position" or "size")
                return Primary(receiver()) + "." + name;
            if (name is "x" or "y" or "z")
                return Primary(receiver()) + ".position." + name;
            if (!BlockReads.TryGetValue(name, out var read))
                return RefuseAt(m, "PCS0533", $"`BoundsInt.{name}` has no simulated version.");
            return IsWritten(m) ? RefuseAt(m, "PCS0533", $"Set `{m}` in its own statement: `{m} = ...;`") : string.Format(read, receiver());
        }

        // `bounds.xMax++;`. Null for any other
        string BlockStep(ExpressionSyntax step)
        {
            var (at, by) = step switch
            {
                PrefixUnaryExpressionSyntax u when u.IsKind(SyntaxKind.PreIncrementExpression) => (u.Operand, " + 1"),
                PrefixUnaryExpressionSyntax u when u.IsKind(SyntaxKind.PreDecrementExpression) => (u.Operand, " - 1"),
                PostfixUnaryExpressionSyntax u when u.IsKind(SyntaxKind.PostIncrementExpression) => (u.Operand, " + 1"),
                PostfixUnaryExpressionSyntax u when u.IsKind(SyntaxKind.PostDecrementExpression) => (u.Operand, " - 1"),
                _ => (null, null),
            };
            return at != null && BlockSide(at) is IPropertySymbol side ? BlockMoved(step, at, side, block => string.Format(BlockReads[side.Name], block) + by) : null;
        }

        // The side of a box a place is, where it's one that is worked out. Null for any other
        IPropertySymbol BlockSide(ExpressionSyntax place) =>
            Strip(place) is MemberAccessExpressionSyntax m && model.GetSymbolInfo(m).Symbol is IPropertySymbol symbol && IsBlock(symbol.ContainingType)
                && symbol.Name is "min" or "max" or "xMin" or "yMin" or "zMin" or "xMax" or "yMax" or "zMax" ? symbol : null;

        string BlockMoved(ExpressionSyntax line, ExpressionSyntax place, IPropertySymbol side, Func<string, string> to)
        {
            if (!(AsStatement(line) || line is AssignmentExpressionSyntax a && IsStatementOfItsOwn(a)))
                return RefuseAt(line, "PCS0533", $"Set `{Strip(place)}` in its own statement: `{Strip(place)} = ...;`");
            string block = Expression(((MemberAccessExpressionSyntax)Strip(place)).Expression), value = to(block);
            bool least = side.Name.EndsWith("in", StringComparison.Ordinal);
            if (side.Name.Length == 4)
                value = "Tiles.With" + char.ToUpperInvariant(side.Name[0]) + "(" + (least ? "Tiles.Least(" : "Tiles.Most(") + block + "), " + value + ")";
            return block + " = Tiles." + (least ? "BlockFrom(" : "BlockUpTo(") + block + ", " + value + ")";
        }

        // `bounds.xMax = 4;`, `bounds.min -= Vector3Int.one;`: a side moved, the other staying where it is. Null for any other
        string BlockAssignment(AssignmentExpressionSyntax a) =>
            !(BlockSide(a.Left) is IPropertySymbol side) ? null : BlockMoved(a, a.Left, side, block =>
                a.IsKind(SyntaxKind.SimpleAssignmentExpression) ? Expression(a.Right) : string.Format(BlockReads[side.Name], block) + " " + CompoundOperator(a) + " " + Operand(a.Right));

        // `bounds.Contains(cell)`, `bounds.SetMinMax(from, to)`. Null for any other type's
        string BlockCall(InvocationExpressionSyntax call, IMethodSymbol method)
        {
            if (!IsBlock(method.ContainingType) || method.IsStatic)
                return null;
            string block = Expression(ReceiverOf(call));
            var args = method.Parameters.Select((_, i) => Expression(ArgumentFor(call, method, i))).ToArray();
            return method.Name switch
            {
                "Contains" => "Tiles.Holds(" + block + ", " + args[0] + ")",
                "Equals" when IsBlock(method.Parameters[0].Type) => "Tiles.Same(" + block + ", " + args[0] + ")",
                "SetMinMax" => block + " = Tiles.BlockBetween(" + args[0] + ", " + args[1] + ")",
                "ClampToBounds" => block + " = Tiles.HeldIn(" + block + ", " + args[0] + ")",
                _ => RefuseAt(call, "PCS0533", $"`BoundsInt.{method.Name}` has no simulated version."),
            };
        }

        static bool ChangesBlock(IMethodSymbol method) => IsBlock(method.ContainingType) && method.Name is "SetMinMax" or "ClampToBounds";

        // A field of one, as Unity saves it. Null for any other type
        int? BlockShape(ITypeSymbol type, List<Shape> shapes)
        {
            if (!IsBlock(type))
                return null;
            int cell = AddShape(new Shape { Form = "int3", Type = "int3", Cs = "UnityEngine.Vector3Int" }, shapes);
            return AddStruct("Tiles.Block", shapes, ("position", "m_Position", cell), ("size", "m_Size", cell));
        }

        // ---- Godot's ----

        // What PCS0548 adds of a line that changes the tiles of a TileMap, which Godot keeps for older projects (Identity.Apart): the
        // View it advises shows the change and leaves the colliders as they were, so players would stand on tiles they see gone. The
        // match has the layers of one that is made TileMapLayers (Godot.Tiles). "" for any other line
        string TileWords(SyntaxNode line, CachedModel m) =>
            IsGodotHost && line.DescendantNodesAndSelf().OfType<InvocationExpressionSyntax>().Any(call => m.GetSymbolInfo(call).Symbol is IMethodSymbol method && ChangesTiles(method))
                ? " If the tiles have collision, this changes only what players see: the match keeps their collision as it was built. Make its layers nodes of their own (select the TileMap, and in the TileMap panel choose Extract TileMap layers as individual TileMapLayer nodes), and set the cells of those here."
                : "";

        static bool ChangesTiles(IMethodSymbol method) =>
            method.ContainingType is INamedTypeSymbol type && type.Name == "TileMap" && NamespaceEquals(type.ContainingNamespace, "Godot") && Array.IndexOf(GodotTileChanges, method.Name) >= 0;

        static readonly string[] GodotTileChanges =
        {
            "SetCell", "EraseCell", "Clear", "ClearLayer", "SetPattern", "SetCellsTerrainConnect", "SetCellsTerrainPath",
        };
    }
}
