// Endless worlds & chunk streaming (`Chunks`, `Chunk`, `PurrChunkViewer`, `Spawn(..., inChunk: chunk)`):
// lowers to packages/chunks (`Chunks.Viewer`, `Chunks.Streaming`, `Chunks.Chunk`, `Chunks.Loading`, `Chunks.Unloading`).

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
        const string ChunkViewerComponent = "Chunks.Viewer";

        static bool IsChunksType(ITypeSymbol type) =>
            type is INamedTypeSymbol n && n.Name == "Chunks" && IsPurrApi(n);

        static bool IsChunkStruct(ITypeSymbol type) =>
            type is INamedTypeSymbol n && n.Name == "Chunk" && IsPurrApi(n);

        static bool IsChunksEvent(ITypeSymbol type) =>
            type is INamedTypeSymbol n && (n.Name == "Loading" || n.Name == "Unloading")
            && n.ContainingType != null && IsChunksType(n.ContainingType);

        // An [On<Chunks.Loading>] of a class is every entity's that has it, so it hears the event the package says to the
        // match (`Chunks.ChunkLoading`), whose chunk is the parameter the method takes. A static one hears its chunk's own.
        string ChunkHanded(MethodDeclarationSyntax syntax, List<IParameterSymbol> parameters, ITypeSymbol heard, string trigger)
        {
            chunkHanded = null;
            if (code == null || !code.Each || !IsChunksEvent(heard))
                return trigger;
            var chunk = parameters.FirstOrDefault(p => IsChunkStruct(p.Type));
            if (chunk == null)
                return trigger;
            parameters.Remove(chunk);
            if (!Reads(syntax, chunk))
                return trigger;
            if (!trigger.Contains(" "))
                trigger += " purrHeard";
            chunkHanded = "Chunks.Chunk " + chunk.Name + " = Chunks.ChunkOf(" + trigger.Substring(trigger.IndexOf(' ') + 1) + ".chunk);";
            return trigger;
        }

        // The line that gives it to the body about to be written
        string chunkHanded;

        void ChunkPrelude(int depth)
        {
            if (chunkHanded != null)
                Line(depth, chunkHanded);
            chunkHanded = null;
        }

        static bool IsPurrChunkViewer(ITypeSymbol type) =>
            type is INamedTypeSymbol n && n.Name == "PurrChunkViewer" && IsPurrApi(n);

        string ChunksTypeName(INamedTypeSymbol named)
        {
            if (IsChunkStruct(named))
            {
                return "Chunks.Chunk";
            }
            if (IsChunksEvent(named))
            {
                return "Chunks." + named.Name;
            }
            if (IsPurrChunkViewer(named))
            {
                return "Entity<Chunks.Viewer>";
            }
            return null;
        }

        string ChunksCreation(BaseObjectCreationExpressionSyntax creation, INamedTypeSymbol type)
        {
            if (!IsPurrChunkViewer(type))
                return null;
            if (creation.Initializer == null || creation.Initializer.Expressions.Count == 0)
                return "Chunks.Viewer { }";
            var parts = new List<string>();
            foreach (var set in creation.Initializer.Expressions.OfType<AssignmentExpressionSyntax>())
            {
                string name = set.Left.ToString().Trim();
                string field = name switch
                {
                    "Player" or "player" => "player",
                    "Dimension" or "dimension" => "dimension",
                    "Radius" or "radius" => "radius",
                    _ => name,
                };
                parts.Add(field + " = " + Expression(set.Right));
            }
            return "Chunks.Viewer { " + string.Join(", ", parts) + " }";
        }

        void ChunksNoteAccess(Facts f, SyntaxNode node, ISymbol symbol, bool written)
        {
            if (f == null || symbol == null) return;
            if (IsChunksType(symbol.ContainingType) && (symbol.Name == "Size" || symbol.Name == "Linger"))
            {
                Raise(ref f.ChunksStreaming, written ? Access.Write : Access.Read);
            }
            else if (IsChunkStruct(symbol.ContainingType))
            {
                if (symbol.Name == "Center")
                    Raise(ref f.ChunksStreaming, Access.Read);
            }
        }

        void ChunksNoteCall(Facts f, InvocationExpressionSyntax call, IMethodSymbol method)
        {
            if (f == null || method == null || !IsChunksType(method.ContainingType)) return;
            if (method.Name == "Attach" && call.ArgumentList.Arguments.Count == 2 && !f.SetInSpawn.Contains(call))
            {
                if (SelfEntity(call.ArgumentList.Arguments[0].Expression, f))
                    f.Entity = true;
            }
        }

        string ChunksMember(ExpressionSyntax m, ISymbol symbol)
        {
            if (IsChunksType(symbol.ContainingType))
            {
                if (symbol.Name == "Size")
                    return "chunksStreaming.size";
                if (symbol.Name == "Linger")
                    return "chunksStreaming.linger";
            }
            if (IsChunkStruct(symbol.ContainingType))
            {
                string receiver = Expression(ReceiverOf(m));
                switch (symbol.Name)
                {
                    case "At": return receiver + ".at";
                    case "Dimension": return receiver + ".dimension";
                    case "Group": return receiver + ".group";
                    case "Audience": return receiver + ".audience";
                    case "Seen": return receiver + ".seen";
                    case "Unloading": return receiver + ".unloading";
                    case "Center":
                        return "((float3(" + receiver + ".at) + float3(0.5)) * chunksStreaming.size)";
                    case "Key":
                        return "Chunks.Key(" + receiver + ")";
                }
            }
            if (IsPurrChunkViewer(symbol.ContainingType))
            {
                string field = symbol.Name switch
                {
                    "Player" or "player" => "player",
                    "Dimension" or "dimension" => "dimension",
                    "Radius" or "radius" => "radius",
                    _ => null,
                };
                if (field != null)
                {
                    if (code != null && HeldOf(ReceiverOf(m), code) is Held held)
                    {
                        if (held.Kind == Hold.Reference)
                        {
                            var edit = EditingOf(held);
                            if (edit != null)
                            {
                                editNames++;
                                return edit.Name + "." + field;
                            }
                            return ReferenceComponent(held, m) + "." + field;
                        }
                        return ComponentText(held, ReceiverOf(m)) + "." + field;
                    }
                    return Expression(ReceiverOf(m)) + "." + field;
                }
            }
            return null;
        }

        string ChunksCall(InvocationExpressionSyntax call, IMethodSymbol method)
        {
            if (IsChunksType(method.ContainingType) && method.Name == "ChunkAt")
            {
                var args = call.ArgumentList.Arguments;
                return "Chunks.ChunkAt(" + string.Join(", ", args.Select(a => Expression(a.Expression))) + ")";
            }
            if (IsChunksType(method.ContainingType) && method.Name == "Attach" && call.ArgumentList.Arguments.Count == 2)
            {
                var target = call.ArgumentList.Arguments[0].Expression;
                var chunk = call.ArgumentList.Arguments[1].Expression;
                string ent = code != null && SelfEntity(target, code) ? OwnEntity(call) : EntityText(target);
                return ent + ".PatchVisibility(Visibility { group = " + Expression(chunk) + ".group })";
            }
            return null;
        }
    }
}
