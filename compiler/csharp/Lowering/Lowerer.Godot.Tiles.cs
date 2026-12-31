// A TileMapLayer that a Godot .NET game's simulated C# reads and changes: `Ground.EraseCell(cell);`, `Ground` a [Export] field that
// holds one, one of a list, `GetNode<TileMapLayer>("Ground")` (Lowerer.Godot.Shapes.cs finds each by its path), or what a body met
// (`hit.GetCollider() as TileMapLayer`). GDScript's do the same (godot/addons/purr/build/purr_lower_tiles.gd): each is an entity of
// the match with a Godot.TileMapLayer and its cells (packages/godot/tiles.purr), and a tile's TileData is that tile, or none.
// What the TileSets say of a tile, the build writes a function for: the facts have which (GodotTileFacts).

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
        const string GodotLayer = "TileMapLayer";

        static bool IsGodotLayer(ITypeSymbol type) => type?.Name == GodotLayer && IsGodot(type);
        static bool IsGodotTileData(ITypeSymbol type) => type?.Name == "TileData" && IsGodot(type);
        static bool IsGodotTileSet(ITypeSymbol type) => type?.Name == "TileSet" && IsGodot(type);
        static bool IsGodotRectInt(ITypeSymbol type) => type?.Name == "Rect2I" && IsGodot(type);

        // `TileSet.CellNeighbor`, each member Godot's number for it
        static bool IsGodotCellNeighbor(ITypeSymbol type) => type?.Name == "CellNeighbor" && IsGodot(type);

        // What code calls of a layer: the Purr, {0} the World, {1} the layer and {2} on what it's given; and what each is where it's left out
        static readonly Dictionary<string, (string Purr, string[] Left)> GodotLayerCalls = new Dictionary<string, (string, string[])>(StringComparer.Ordinal)
        {
            ["SetCell"] = ("Godot.SetCell({0}, {1}, {2}, {3}, {4}, {5})", new[] { null, "-1", GodotNoAtlas, "0" }),
            ["EraseCell"] = ("Godot.EraseCell({0}, {1}, {2})", null),
            ["Clear"] = ("Godot.ClearCells({0}, {1})", null),
            ["GetCellSourceId"] = ("Godot.CellSource({0}, {1}, {2})", null),
            ["GetCellAtlasCoords"] = ("Godot.CellAtlas({0}, {1}, {2})", null),
            ["GetCellAlternativeTile"] = ("Godot.CellAlternative({0}, {1}, {2})", null),
            ["GetCellTileData"] = ("Godot.CellTile({0}, {1}, {2})", null),
            ["IsCellFlippedH"] = ("Godot.CellHas({0}, {1}, {2}, Godot.FLIP_H)", null),
            ["IsCellFlippedV"] = ("Godot.CellHas({0}, {1}, {2}, Godot.FLIP_V)", null),
            ["IsCellTransposed"] = ("Godot.CellHas({0}, {1}, {2}, Godot.TRANSPOSE)", null),
            ["GetUsedCells"] = ("Godot.UsedCells({0}, {1})", null),
            ["GetUsedCellsById"] = ("Godot.UsedCells({0}, {1}, {2}, {3}, {4})", new[] { "-1", GodotNoAtlas, "-1" }),
            ["GetUsedRect"] = ("Godot.UsedRect({0}, {1})", null),
            ["MapToLocal"] = ("Godot.MapToLocal({0}, {1}, {2})", null),
            ["LocalToMap"] = ("Godot.LocalToMap({0}, {1}, {2})", null),
            ["GetNeighborCell"] = ("Godot.NeighborCell({0}, {1}, {2}, {3})", null),
            ["GetSurroundingCells"] = ("Godot.SurroundingCells({0}, {1}, {2})", null),
        };

        const string GodotNoAtlas = "int2(-1, -1)";

        // What a layer has that simulated code reads and sets
        static readonly Dictionary<string, string> GodotLayerSettings = new Dictionary<string, string>(StringComparer.Ordinal)
        {
            ["Enabled"] = "enabled", ["CollisionEnabled"] = "collision_enabled",
        };

        // Its place, which its body has where it collides and its Transform where it doesn't
        static readonly Dictionary<string, string> GodotLayerPlaces = new Dictionary<string, string>(StringComparer.Ordinal)
        {
            ["Position"] = "LayerPosition", ["GlobalPosition"] = "LayerPlace", ["Rotation"] = "LayerRotation", ["GlobalRotation"] = "LayerAngle",
            ["RotationDegrees"] = "LayerRotation", ["GlobalRotationDegrees"] = "LayerAngle",
        };

        static bool GodotPlacesLayer(ISymbol symbol, ITypeSymbol of) => IsGodotLayer(of) && symbol is IPropertySymbol && GodotLayerPlaces.ContainsKey(symbol.Name);

        // How it looks, which any node of the screen has
        static readonly HashSet<string> GodotLooks = new HashSet<string>(StringComparer.Ordinal)
        {
            "Visible", "Modulate", "SelfModulate", "ZIndex", "Material", "Hide", "Show",
        };

        // `Ground.Visible = open;`, `Lid.Modulate = tint;` in this machine's own code: the match has none of it, so it's that code's to set
        bool GodotShows(ExpressionSyntax target, CachedModel m) =>
            IsGodotHost && Strip(target) is MemberAccessExpressionSyntax place && m.GetSymbolInfo(place).Symbol is IPropertySymbol { IsStatic: false } shown && IsGodot(shown.ContainingType)
            && GodotLooks.Contains(shown.Name);

        // A call that changes the cells of one, which the match's code alone may
        static bool ChangesLayer(IMethodSymbol method) => method.ReturnsVoid && IsGodotLayer(method.ContainingType) && GodotLayerCalls.ContainsKey(method.Name);

        // A field simulated code can't have, with what it can have in its place. Null for any other
        static string GodotKeptWords(ISymbol field, ITypeSymbol type) =>
            IsGodotTileData(type) ? $"`{field.Name}` can't keep a tile's data from one tick to another. Keep the cell it's in, a `Vector2I`, and ask the layer again: `Ground.GetCellTileData({field.Name})`."
            : IsGodotTileSet(type) ? $"`{field.Name}` is a TileSet, which the match has as the project does. Read what you need of it from the layer that has it: `Ground.TileSet.TileSize`."
            : IsCollection(type, "List") && IsGodotCollections(type) && ((INamedTypeSymbol)type).TypeArguments[0] is ITypeSymbol of && (of.SpecialType != SpecialType.None || GodotValueTypes.ContainsKey(of.Name))
                ? $"`{field.Name}` is Godot's own array, which simulated code can't keep in a field. Make it `List<{Describe(of)}> {field.Name}`, and fill it from one with `{field.Name}.AddRange(cells);`." : null;

        // What a tile's own TileData has that code may ask, and its type in Purr
        static readonly Dictionary<string, (string Name, string Type)> GodotTileOwn = new Dictionary<string, (string, string)>(StringComparer.Ordinal)
        {
            ["Terrain"] = ("terrain", "int"), ["TerrainSet"] = ("terrain_set", "int"), ["Probability"] = ("probability", "float"),
        };

        // ---- What code asks of a tile, which the build writes a function for (PurrBuildTiles.function names it alike) ----

        readonly SortedDictionary<string, (string How, string What, string Type, SyntaxNode At)> godotTileAsks =
            new SortedDictionary<string, (string, string, string, SyntaxNode)>(StringComparer.Ordinal);
        bool godotTilesUsed; // Simulated code has a layer, so every one of the scenes' that collides is the match's

        string GodotTileAsked(SyntaxNode at, string how, string what, string type, string tile)
        {
            var name = new StringBuilder("GodotTile_").Append(how).Append('_');
            for (int i = 0; i < what.Length; i += char.IsHighSurrogate(what[i]) && i + 1 < what.Length ? 2 : 1)
                if (what[i] == '_' || what[i] < 128 && char.IsLetterOrDigit(what[i]))
                    name.Append(what[i]);
                else
                    name.Append('_').Append((char.IsHighSurrogate(what[i]) && i + 1 < what.Length ? char.ConvertToUtf32(what, i) : what[i]).ToString("x", CultureInfo.InvariantCulture)).Append('_');
            name.Append('_').Append(type);
            godotTilesUsed = true;
            if (!godotTileAsks.ContainsKey(name.ToString()))
                godotTileAsks[name.ToString()] = (how, what, type, at);
            return name + "(" + tile + ")";
        }

        string GodotTileFacts(Func<string, string> path)
        {
            if (!godotTilesUsed)
                return "";
            var json = new StringBuilder(",\n  \"tiles\": [");
            json.Append(string.Join(",", godotTileAsks.Select(ask =>
            {
                var span = ask.Value.At.GetLocation().GetLineSpan();
                return "\n    { \"name\": " + Json(ask.Key) + ", \"how\": " + Json(ask.Value.How) + ", \"what\": " + Json(ask.Value.What) + ", \"type\": " + Json(ask.Value.Type)
                    + ", \"file\": " + Json(path(span.Path)) + ", \"line\": " + (span.StartLinePosition.Line + 1).ToString(CultureInfo.InvariantCulture) + " }";
            })));
            return json.Append(godotTileAsks.Count == 0 ? "]" : "\n  ]").ToString();
        }

        // ---- What's said of what the match hasn't got ----

        string GodotTilesRefused(SyntaxNode at, string message) => RefuseAt(at, "PGC0207", message);

        string GodotLayerUnknown(SyntaxNode at, string name, ExpressionSyntax layer)
        {
            string its = layer == null ? "Ground" : Brief(layer), bare = name.Replace("()", "");
            string more = bare is "GetCoordsForBodyRid" or "HasBodyRid"
                ? $" The match has no RIDs. Ask for the cell by a place a little inside what was hit: `{its}.LocalToMap({its}.ToLocal(point - normal))`."
                : bare.StartsWith("SetCellsTerrain", StringComparison.Ordinal) ? $" It doesn't pick tiles by their terrain. Give each cell its tile, those beside it too: `{its}.SetCell(cell, sourceId, atlasCoords);`."
                : bare is "GetPattern" or "SetPattern" ? " Keep the cells in a list of your own and `SetCell` each."
                : bare is "UpdateInternals" or "NotifyRuntimeTileDataUpdate" ? " It has the cells as they are at once, so leave this out."
                : bare == "TileSet" ? " A layer keeps the TileSet its scene gives it. Put what tiles it's to have in one TileSet, or use a layer for each."
                : GodotLooks.Contains(bare) ? " It's how the layer looks on each machine: set it in `_Process`, from what simulated code keeps in a field. For a layer that's out of play, set its `Enabled` here."
                : " Simulated code can call `" + string.Join("`, `", GodotLayerCalls.Keys) + "`, and set its `" + string.Join("` and `", GodotLayerSettings.Keys) + "`.";
            return GodotTilesRefused(at, $"`{name}` of a TileMapLayer isn't part of the match.{more}");
        }

        string GodotTileSetUnknown(SyntaxNode at, string name) => GodotTilesRefused(at,
            $"`{name}` of a TileSet isn't part of the match, which has each TileSet as the project does. Simulated code can read its `TileSize`, and what a tile has in it by the cell it's in: `Ground.GetCellTileData(cell).GetCustomData(\"name\")`.");

        string GodotTilePainted(SyntaxNode at, string name) => GodotTilesRefused(at,
            $"`{name}` is what the TileSet says of this tile wherever it is, so simulated code only reads it. To change one cell, give it another tile, or an alternative of this one: `Ground.SetCell(cell, sourceId, atlasCoords, alternative);`.");

        string GodotTileUnknown(SyntaxNode at, string name) =>
            name.StartsWith("Set", StringComparison.Ordinal) || name is "AddCollisionPolygon()" or "RemoveCollisionPolygon()" ? GodotTilePainted(at, name) : GodotTilesRefused(at,
            $"`{name}` of a TileData isn't part of the match, which has what a tile collides as and what the game made of it. Simulated code can read its `GetCustomData(\"name\")`, `HasCustomData(\"name\")`, `GetCollisionPolygonsCount(layer)`, `Terrain`, `TerrainSet` and `Probability`.");

        // `new TileMapLayer()`
        string GodotLayerCreated(SyntaxNode at) => GodotTilesRefused(at,
            "`new TileMapLayer` makes a node that the match hasn't got. Put the layer in a scene and make that: `GetParent().AddChild(RoomScene.Instantiate());`. Then change its tiles.");

        // ---- The facts of a member of one named, or of a method of one called ----

        // False for what any node has
        bool GodotLearnTiles(Facts f, ISymbol symbol, ExpressionSyntax receiver, SyntaxNode at)
        {
            var of = receiver == null ? null : f.Model.GetTypeInfo(receiver).Type;
            if (IsGodotTileData(symbol.ContainingType) || IsGodotRectInt(symbol.ContainingType))
                return true; // (a tile says it of itself)
            bool frame = IsGodotLayer(of) && symbol is IMethodSymbol { Name: "ToLocal" or "ToGlobal" };
            if (receiver == null || !IsGodotLayer(symbol.ContainingType) && !IsGodotTileSet(symbol.ContainingType) && !frame && !GodotPlacesLayer(symbol, of))
                return false;
            godotTilesUsed = true;
            f.World = Max(f.World, (symbol is IMethodSymbol method ? method.ReturnsVoid : IsWritten(at)) ? Access.Write : Access.Read);
            return true;
        }

        // ---- A layer's members ----

        // A member of a layer, or of its TileSet. A write that is no statement of its own ends here too. Null for what any node has
        string GodotTileRead(ExpressionSyntax m, ISymbol symbol)
        {
            var receiver = ReceiverOf(m);
            if (receiver == null || symbol.IsStatic || !(symbol is IPropertySymbol))
                return null;
            var of = model.GetTypeInfo(receiver).Type;
            if (IsGodotTileSet(symbol.ContainingType))
                return symbol.Name != "TileSize" || IsWritten(m) ? GodotTileSetUnknown(m, symbol.Name) : "Godot.TileSizeOf(" + TheWorld(m) + ", " + Expression(receiver) + ")";
            if (GodotPlacesLayer(symbol, of) && GodotOnParent(symbol))
                NoteGodotLocal(of);
            if (GodotPlacesLayer(symbol, of))
                return IsWritten(m) ? GodotLayerInLine(m) : !IsAngles(symbol.Name) ? "Godot." + GodotLayerPlaces[symbol.Name] + "(" + TheWorld(m) + ", " + EntityText(receiver) + ")"
                    : KeepsAngles(code, receiver) && GodotDoes(receiver) ? GodotLayerAngleFound(m, symbol.Name, receiver) : GodotLayerAngle(symbol.Name, TheWorld(m) + ", " + EntityText(receiver), KeepsAngles(code, receiver));
            if (IsGodotLayer(of) && GodotLooks.Contains(symbol.Name))
                return GodotLayerUnknown(m, symbol.Name, receiver);
            if (!IsGodotLayer(symbol.ContainingType))
                return null;
            if (symbol.Name == "TileSet" && !IsWritten(m))
                return EntityText(receiver); // (which its size is asked of)
            if (!GodotLayerSettings.TryGetValue(symbol.Name, out string field))
                return GodotLayerUnknown(m, symbol.Name, receiver);
            return IsWritten(m) ? GodotLayerInLine(m) : "Godot.LayerOf(" + TheWorld(m) + ", " + EntityText(receiver) + ")." + field;
        }

        // A layer's angle by Godot's name, `on` the World and the layer: the one code set where it's kept (Godot.Angles)
        static string GodotLayerAngle(string name, string on, bool kept) => GodotAngles(name, "Godot." + GodotLayerPlaces[name] + "(" + on + ")", true, true, kept ? on : null);

        // ...of a layer that is found once
        string GodotLayerAngleFound(ExpressionSyntax m, string name, ExpressionSyntax receiver)
        {
            string plain = AnglesInWorld(name) ? "GlobalRotation" : "Rotation", of = "GodotLayer" + plain;
            string read = Use(of, $"// The angle a layer has, as Godot keeps it\nfloat {of}(World world, Entity node)\n{{\n    return {GodotLayerAngle(plain, "world, node", true)};\n}}\n") + "(" + TheWorld(m) + ", " + EntityText(receiver) + ")";
            return AnglesInDegrees(name) ? "(" + read + " * 57.29578)" : read;
        }

        string GodotLayerInLine(ExpressionSyntax m) => GodotTilesRefused(m, $"Set `{m}` in its own statement: `{m} = ...;`");

        // `Ground.Enabled = open;`, `Ground.Position += step;`, each a statement of its own. False for any other assignment
        bool GodotTileWritten(AssignmentExpressionSyntax a, SyntaxNode at, int depth)
        {
            if (!(Strip(a.Left) is MemberAccessExpressionSyntax m) || !(model.GetSymbolInfo(m).Symbol is IPropertySymbol set))
                return false;
            var of = model.GetTypeInfo(m.Expression).Type;
            bool places = GodotPlacesLayer(set, of), looks = IsGodotLayer(of) && GodotLooks.Contains(set.Name);
            if (!places && !looks && !IsGodotLayer(set.ContainingType) && !IsGodotTileSet(set.ContainingType) && !IsGodotTileData(set.ContainingType))
                return false;
            string op = a.OperatorToken.Text, line = null, field = null;
            if (IsGodotTileData(set.ContainingType))
                line = (GodotTileOwn.ContainsKey(set.Name) ? GodotTilePainted(m, set.Name) : GodotTileUnknown(m, set.Name)) + ";";
            else if (IsGodotTileSet(set.ContainingType))
                line = GodotTileSetUnknown(m, set.Name) + ";";
            else if (!places && !GodotLayerSettings.TryGetValue(set.Name, out field))
                line = GodotLayerUnknown(m, set.Name, m.Expression) + ";";
            else if (places ? !(op is "=" or "+=" or "-=" or "*=" or "/=") : op != "=")
                line = GodotTilesRefused(a, $"Set all of `{m}` at once: `{m} = ...;`") + ";";
            if (line == null)
            {
                if (ParallelEditRefused(a, places ? "Transform" : "Godot.TileMapLayer"))
                    return true;
                string layer = EntityText(m.Expression), world = TheWorld(a), value = Expression(a.Right);
                if (places)
                    line = GodotLayerPlaced(a, m, set.Name, op.TrimEnd('='), value);
                else
                {
                    string edit = Fresh("purrEd"), before = "";
                    if (value.Contains("Godot.LayerOf(")) // (what's edited isn't asked in its Edit)
                    {
                        string given = Fresh("purrGiven");
                        (before, value) = ($"var {given} = {value}; ", given);
                    }
                    line = $"{world}.Edit<Godot.TileMapLayer>({layer}, {edit}) {{ {edit}.{field} = {value}; }}";
                    if (before != "")
                        line = "{ " + before + line + " }";
                }
            }
            From(at);
            Line(depth, line);
            return true;
        }

        // Its place set to `value`, or by it: a line of its own
        string GodotLayerPlaced(ExpressionSyntax a, MemberAccessExpressionSyntax m, string name, string op, string value)
        {
            bool angles = IsAngles(name), kept = angles && KeepsAngles(code, m.Expression), keeps = kept && !AnglesInWorld(name);
            if (GodotOnParent(model.GetSymbolInfo(m).Symbol))
                NoteGodotLocal(model.GetTypeInfo(m.Expression).Type);
            string found = EntityText(m.Expression), layer = found, world = TheWorld(a);
            if ((op != "" || keeps) && GodotDoes(m.Expression)) // (found once)
                layer = Fresh("purrOf");
            if (op != "")
                value = (angles ? GodotLayerAngle(name, world + ", " + layer, kept) : "Godot." + GodotLayerPlaces[name] + "(" + world + ", " + layer + ")") + " " + op + " (" + value + ")";
            value = GodotRadians(name, value);
            string line = $"Godot.Set{GodotLayerPlaces[name]}({world}, {layer}, {(keeps ? $"Godot.Faced({world}, {layer}, {value})" : value)});";
            return layer == found ? line : "{ Entity " + layer + " = " + found + "; " + line + " }";
        }

        // ---- A layer's methods, and a tile's ----

        // Null for a method any node has
        string GodotTileCall(InvocationExpressionSyntax call, IMethodSymbol method)
        {
            var receiver = ReceiverOf(call);
            if (receiver == null || code == null || method.IsStatic)
                return null;
            var of = model.GetTypeInfo(receiver).Type;
            if (IsGodotTileData(method.ContainingType))
                return GodotTileDataCall(call, method, receiver);
            if (IsGodotTileSet(method.ContainingType))
                return GodotTileSetUnknown(call, method.Name + "()");
            if (IsGodotLayer(of) && method.Name is "ToLocal" or "ToGlobal")
                return "Godot." + (method.Name == "ToGlobal" ? "OutOfLayer" : "IntoLayer") + "(" + TheWorld(call) + ", " + EntityText(receiver) + ", " + Expression(ArgumentFor(call, method, 0)) + ")";
            if (IsGodotLayer(of) && GodotLooks.Contains(method.Name))
                return GodotLayerUnknown(call, method.Name + "()", receiver);
            if (!IsGodotLayer(method.ContainingType))
                return null;
            if (!GodotLayerCalls.TryGetValue(method.Name, out var its))
                return GodotLayerUnknown(call, method.Name + "()", receiver);
            int count = method.Parameters.Length;
            // (`useProxies`, by which Godot asks its editor's own questions)
            if (count > 0 && method.Parameters[count - 1].Name == "useProxies" && ArgumentFor(call, method, --count) is ExpressionSyntax proxies
                && !(model.GetConstantValue(proxies) is { HasValue: true, Value: false }))
                return GodotTilesRefused(proxies, $"`{method.Name}()` in the match takes the cell alone: the match has each cell with the tile it shows.");
            if (method.ReturnsVoid && ParallelEditRefused(call, "Tiles.Tilemap"))
                return "";
            var given = new List<object> { TheWorld(call), EntityText(receiver) };
            for (int i = 0; i < count; i++)
                given.Add(GodotTileGiven(ArgumentFor(call, method, i), its.Left?[i]));
            return string.Format(CultureInfo.InvariantCulture, its.Purr, given.ToArray());
        }

        // What's given for a value, `rest` where none is. A `Vector2I?`'s value, or the rest where it has none
        string GodotTileGiven(ExpressionSyntax given, string rest)
        {
            if (given == null || IsNull(given) || Strip(given) is DefaultExpressionSyntax or LiteralExpressionSyntax { RawKind: (int)SyntaxKind.DefaultLiteralExpression } && rest == GodotNoAtlas)
                return rest;
            return IsNullable(model.GetTypeInfo(given).Type) ? "Godot.AtlasOr(" + Expression(given) + ")" : Expression(given);
        }

        string GodotTileDataCall(InvocationExpressionSyntax call, IMethodSymbol method, ExpressionSyntax receiver)
        {
            string name = method.Name;
            if (!(name is "GetCustomData" or "GetCustomDataByLayerId" or "HasCustomData" or "GetCollisionPolygonsCount"))
                return GodotTileUnknown(call, name + "()");
            if (name is "GetCustomData" or "GetCustomDataByLayerId")
                return GodotTilesRefused(call, $"Say what type `{Brief(call)}` is where you read it: `(int){Brief(call)}`, or `{Brief(call)}.AsInt32()`.");
            return GodotTileOf(call, method, receiver, name == "HasCustomData" ? "bool" : "int");
        }

        // ...with a type for what it gives
        string GodotTileOf(InvocationExpressionSyntax call, IMethodSymbol method, ExpressionSyntax receiver, string type)
        {
            var which = ArgumentFor(call, method, 0);
            var value = which == null ? default : model.GetConstantValue(which);
            bool named = method.Name.EndsWith("CustomData", StringComparison.Ordinal);
            string what = named ? value.Value as string : value.Value is int number && number >= 0 ? number.ToString(CultureInfo.InvariantCulture) : null;
            if (what == null)
                return GodotTilesRefused(which ?? (SyntaxNode)call, $"`{method.Name}()` takes {(named ? "the name of a custom data layer" : "a layer's number")}, written there: `{Brief(receiver)}.{method.Name}({(named ? "\"hardness\"" : "0")})`.");
            string how = method.Name switch { "HasCustomData" => "has", "GetCollisionPolygonsCount" => "polygons", "GetCustomData" => "data", _ => "layer" };
            return GodotTileAsked(call, how, what, type, Expression(receiver));
        }

        // `data.GetCustomData("hardness")`, which gives a Variant
        InvocationExpressionSyntax GodotCustomData(ExpressionSyntax e, out IMethodSymbol method)
        {
            method = null;
            return IsGodotHost && e != null && Strip(e) is InvocationExpressionSyntax call && (method = model.GetSymbolInfo(call).Symbol as IMethodSymbol) != null
                && method.Name is "GetCustomData" or "GetCustomDataByLayerId" && IsGodotTileData(method.ContainingType) ? call : null;
        }

        static readonly Dictionary<string, string> GodotCustomTypes = new Dictionary<string, string>(StringComparer.Ordinal)
        {
            ["Boolean"] = "bool", ["Int32"] = "int", ["Int64"] = "int", ["Byte"] = "int", ["Single"] = "float", ["Double"] = "float", ["String"] = "string", ["StringName"] = "string",
            ["Vector2"] = "float2", ["Vector2I"] = "int2", ["Vector3"] = "float3", ["Vector3I"] = "int3", ["Color"] = "Color",
        };

        // `(int)data.GetCustomData("hardness")`, `data.GetCustomData("hardness").AsInt32()`: what it gives, as that type. Null for any
        // other value
        string GodotCustomAs(ExpressionSyntax variant, ITypeSymbol wanted, SyntaxNode at)
        {
            if (!(GodotCustomData(variant, out var method) is InvocationExpressionSyntax call) || code == null)
                return null;
            if (wanted == null || !(wanted.SpecialType != SpecialType.None || IsGodot(wanted)) || !GodotCustomTypes.TryGetValue(wanted.Name, out string type))
                return GodotTilesRefused(at, $"Simulated code can't read a tile's custom data as `{(wanted == null ? "this" : Describe(wanted))}`. Read it as a bool, an int, a float, a string, a vector or a Color"
                    + (IsGodot(wanted) ? ", such as a number that a `switch` in your code picks the scene or the resource by." : "."));
            string asked = GodotTileOf(call, method, ReceiverOf(call), type);
            string held = wanted.SpecialType switch { SpecialType.System_Int64 => "long", SpecialType.System_Byte => "byte", SpecialType.System_Double => "double", _ => null };
            return held == null || asked == "default" ? asked : held + "(" + asked + ")";
        }

        // `Variant.AsInt32()` of one, and `Variant.As<int>()`
        string GodotCustomRead(InvocationExpressionSyntax call, IMethodSymbol method) =>
            method.ContainingType.Name == "Variant" && method.Name.StartsWith("As", StringComparison.Ordinal) && !method.IsStatic ? GodotCustomAs(ReceiverOf(call), method.ReturnType, call) : null;

        // `data.Terrain`: a member of a tile's data
        string GodotTileMember(ExpressionSyntax at, ISymbol symbol, string tile)
        {
            if (WritesAsset(at))
                return GodotTileOwn.ContainsKey(symbol.Name) ? GodotTilePainted(at, symbol.Name) : GodotTileUnknown(at, symbol.Name);
            return GodotTileOwn.TryGetValue(symbol.Name, out var own) ? GodotTileAsked(at, "own", own.Name, own.Type, tile) : GodotTileUnknown(at, symbol.Name);
        }

        // ---- `hit.GetCollider() as TileMapLayer` ----

        // One of Godot's own nodes that a component says an entity is. Null for any other test
        string GodotAsType(BinaryExpressionSyntax b)
        {
            if (!IsGodotHost || code == null || !b.IsKind(SyntaxKind.AsExpression) || !(model.GetTypeInfo(b.Right).Type is ITypeSymbol to) || !IsGodotEntityNode(to)
                || !(model.GetTypeInfo(b.Left).Type is ITypeSymbol from) || !IsGodotEntityNode(from) && !IsIdentity(from) || !(GodotNodeComponent(to) is string component))
                return null;
            return Use("GodotAs" + to.Name, $"// The node, where it's a {to.Name}\n" +
                $"Entity GodotAs{to.Name}(World world, Entity node) {{ return world.Has<{component}>(node) ? node : default; }}\n", said: to.Name) + "(" + TheWorld(b) + ", " + EntityText(b.Left) + ")";
        }

        // ---- Rect2I, which GetUsedRect gives ----

        string GodotRectMember(ISymbol symbol, Func<string> receiver) => !IsGodotRectInt(symbol.ContainingType) || symbol.IsStatic ? null : symbol.Name switch
        {
            "Position" => Primary(receiver()) + ".position", "Size" => Primary(receiver()) + ".size", "End" => "Godot.End(" + receiver() + ")", "Area" => "Godot.RectArea(" + receiver() + ")", _ => null,
        };

        static readonly Dictionary<string, string> GodotRectCalls = new Dictionary<string, string>(StringComparer.Ordinal)
        {
            ["GetCenter"] = "Center", ["HasArea"] = "HasArea", ["HasPoint"] = "HasPoint", ["Intersects"] = "Intersects", ["Encloses"] = "Encloses",
            ["Intersection"] = "Intersection", ["Merge"] = "Merge", ["Expand"] = "Expand", ["Grow"] = "Grow", ["Abs"] = "Upright",
        };

        string GodotRectCall(InvocationExpressionSyntax call, IMethodSymbol method) =>
            !IsGodotRectInt(method.ContainingType) || method.IsStatic || !GodotRectCalls.TryGetValue(method.Name, out string purr) ? null
                : "Godot." + purr + "(" + string.Join(", ", new[] { Expression(ReceiverOf(call)) }.Concat(method.Parameters.Select((_, i) => Expression(ArgumentFor(call, method, i))))) + ")";
    }
}
