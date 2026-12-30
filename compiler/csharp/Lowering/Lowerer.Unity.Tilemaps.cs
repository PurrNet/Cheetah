// An engine's tiles in simulated code (Unity's Tilemap, Godot's TileMapLayer): their picture is each machine's own, and their
// colliders are the match's as the build has them (Unity's exported by the editor: compiler/cli/unity_physics2d.inc,
// physics2d_exported), which no code changes.

using System;
using System.Linq;
using Microsoft.CodeAnalysis;
using Microsoft.CodeAnalysis.CSharp.Syntax;

namespace PurrNet.Cheetah.CSharp
{
    public sealed partial class Lowerer
    {
        // What PCS0548 adds of a line that changes tiles (Identity.Apart): the View it advises shows the change and leaves
        // the colliders as they were, so players would stand on tiles they see gone. "" for any other line
        string TileWords(SyntaxNode line, CachedModel m) =>
            line.DescendantNodesAndSelf().OfType<InvocationExpressionSyntax>().Any(call => m.GetSymbolInfo(call).Symbol is IMethodSymbol method && ChangesTiles(method))
                ? (IsGodotHost
                    ? " If the tiles have collision, this changes only what players see: the match keeps their collision as it was built. Make each tile that can change a scene with a simulated class and a collision shape, and spawn or free it instead."
                    : " If the tilemap has a collider, this changes only what players see: the match keeps its colliders as they were built. Make each tile that can change a prefab with a simulated class and a collider, and spawn or destroy it instead.")
                : "";

        static bool ChangesTiles(IMethodSymbol method) =>
            method.ContainingType is INamedTypeSymbol type
            && (type.Name == "Tilemap" && NamespaceEquals(type.ContainingNamespace, "UnityEngine.Tilemaps") && Array.IndexOf(UnityTileChanges, method.Name) >= 0
                || type.Name is "TileMapLayer" or "TileMap" && NamespaceEquals(type.ContainingNamespace, "Godot") && Array.IndexOf(GodotTileChanges, method.Name) >= 0);

        static readonly string[] UnityTileChanges =
        {
            "SetTile", "SetTiles", "SetTilesBlock", "SwapTile", "ClearAllTiles", "BoxFill", "FloodFill", "InsertCells", "DeleteCells",
            "SetColliderType", "SetTransformMatrix",
        };

        static readonly string[] GodotTileChanges =
        {
            "SetCell", "EraseCell", "Clear", "ClearLayer", "SetPattern", "SetCellsTerrainConnect", "SetCellsTerrainPath",
        };
    }
}
