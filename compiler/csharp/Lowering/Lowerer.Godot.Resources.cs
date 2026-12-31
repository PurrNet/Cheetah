// The game's own Resources by their path. `GD.Load<WeaponData>("res://weapons/sword.tres")` is the row the build bakes of that
// file (Lowerer.ScriptableObjects.cs has the data type, purr_build_resources.gd the rows), and a path worked out as the game runs
// asks a function the addon writes: `GodotResources.Game_WeaponData(path)`.
using System;
using System.Collections.Generic;
using System.Linq;
using System.Text;
using Microsoft.CodeAnalysis;
using Microsoft.CodeAnalysis.CSharp.Syntax;

namespace PurrNet.Cheetah.CSharp
{
    public sealed partial class Lowerer
    {
        // Each path code loads a Resource of a class by, and the first line that does
        readonly SortedDictionary<(string Path, string Of), SyntaxNode> godotRows = new SortedDictionary<(string Path, string Of), SyntaxNode>(
            Comparer<(string Path, string Of)>.Create((a, b) => string.CompareOrdinal(a.Path, b.Path) is int at && at != 0 ? at : string.CompareOrdinal(a.Of, b.Of)));

        // The classes code loads Resources of by a path worked out as the game runs
        readonly SortedSet<string> godotRowsFound = new SortedSet<string>(StringComparer.Ordinal);

        static bool GodotLoadsRow(ExpressionSyntax e, CachedModel m, out ExpressionSyntax path, out INamedTypeSymbol type)
        {
            type = null;
            if (!IsGodotLoad(Uncast(e), m, out path) || !(m.GetTypeInfo(e).Type is INamedTypeSymbol loaded) || !IsAssetClass(loaded))
                return false;
            type = loaded;
            return true;
        }

        // The load, cast (`(WeaponData)GD.Load("...")`, `GD.Load("...") as WeaponData`) or not
        string GodotRowText(ExpressionSyntax e)
        {
            if (!GodotLoadsRow(e, model, out var path, out var type))
                return null;
            var call = Uncast(e);
            string of = TypeName(type, call);
            if (!(model.GetConstantValue(path) is { HasValue: true, Value: string said }))
            {
                godotRowsFound.Add(Qualified(type));
                return "GodotResources." + Qualified(type).Replace('.', '_') + "(" + Expression(path) + ")";
            }
            if (!said.StartsWith("res://", StringComparison.Ordinal))
                return RefuseAt(call, "PGC0003", $"The build finds a Resource by its `res://` path, and `{said}` isn't one. Write the file's path: `GD.Load<{type.Name}>(\"res://data/sword.tres\")`.");
            if (!godotRows.ContainsKey((said, Qualified(type))))
                godotRows[(said, Qualified(type))] = call;
            return of + "." + GodotNameOf(said, "Row_", ".tres");
        }

        // The manifest's `"rows"` and `"rowsFound"`, "" where code loads no Resource
        string GodotRowsFile(Func<string, string> path)
        {
            var json = new StringBuilder();
            if (godotRows.Count > 0)
                json.Append(",\n  \"rows\": [").Append(string.Join(",", godotRows.Select(row => "\n    { \"path\": " + Json(row.Key.Path) + ", \"of\": " + Json(row.Key.Of) + GodotMadeAt(row.Value, path) + " }"))).Append("\n  ]");
            if (godotRowsFound.Count > 0)
                json.Append(",\n  \"rowsFound\": [").Append(string.Join(", ", godotRowsFound.Select(Json))).Append(']');
            return json.ToString();
        }
    }
}
