// Procedural geometry (`Geometry.Mesh`, `Geometry.Bounds`) and runtime mesh collider (`PurrMeshCollider`) lowering:
// lowers to packages/geometry (`Geometry.Mesh`, `Geometry.Bounds`) and Box3D.MeshCollider.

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
        const string MeshColliderComponent = "Box3D.MeshCollider";

        bool usesPurrMeshCollider;

        static bool IsGeometryType(ITypeSymbol type) =>
            type is INamedTypeSymbol n && n.Name == "Geometry" && IsPurrApi(n);

        static bool IsGeometryMesh(ITypeSymbol type) =>
            type is INamedTypeSymbol n && n.Name == "Mesh" && n.ContainingType != null && IsGeometryType(n.ContainingType);

        static bool IsGeometryBounds(ITypeSymbol type) =>
            type is INamedTypeSymbol n && n.Name == "Bounds" && n.ContainingType != null && IsGeometryType(n.ContainingType);

        static bool IsPurrMeshCollider(ITypeSymbol type) =>
            type is INamedTypeSymbol n && n.Name == "PurrMeshCollider" && IsPurrApi(n);

        static bool ChangesGeometryMesh(IMethodSymbol method) =>
            method != null && !method.IsStatic && IsGeometryMesh(method.ContainingType)
            && method.Name is "Clear" or "AddBox" or "AddGrid" or "AddSphere" or "AddCylinder"
                or "Append" or "Weld" or "RecalculateNormals" or "RecalculateTangents" or "Transform" or "FlipWinding";

        string GeometryTypeName(INamedTypeSymbol named)
        {
            if (IsGeometryMesh(named))
            {
                return "Geometry.Mesh";
            }
            if (IsGeometryBounds(named))
            {
                return "Geometry.Bounds";
            }
            if (IsPurrMeshCollider(named))
            {
                usesPurrMeshCollider = true;
                return "Entity<Box3D.MeshCollider>";
            }
            return null;
        }

        string GeometryCreation(BaseObjectCreationExpressionSyntax creation, INamedTypeSymbol type)
        {
            if (IsGeometryMesh(type))
            {
                var inits = creation.Initializer?.Expressions ?? default;
                if (inits.Count == 0)
                    return "Geometry.Mesh { }";
                var fields = new List<string>();
                foreach (var init in inits)
                {
                    if (init is AssignmentExpressionSyntax a && a.Left is IdentifierNameSyntax id)
                    {
                        string mapped = id.Identifier.ValueText switch
                        {
                            "Vertices" or "vertices" => "vertices",
                            "Normals" or "normals" => "normals",
                            "Tangents" or "tangents" => "tangents",
                            "Uvs" or "uvs" => "uvs",
                            "Indices" or "indices" => "indices",
                            _ => id.Identifier.ValueText,
                        };
                        fields.Add(mapped + " = " + Expression(a.Right));
                    }
                    else
                    {
                        Report(init, "PCS0142", "Set fields by name here: `field = value`.");
                    }
                }
                return fields.Count == 0 ? "Geometry.Mesh { }" : "Geometry.Mesh { " + string.Join(", ", fields) + " }";
            }
            if (IsGeometryBounds(type))
            {
                var inits = creation.Initializer?.Expressions ?? default;
                if (inits.Count == 0)
                    return "Geometry.Bounds { }";
                var fields = new List<string>();
                foreach (var init in inits)
                {
                    if (init is AssignmentExpressionSyntax a && a.Left is IdentifierNameSyntax id)
                    {
                        string mapped = id.Identifier.ValueText switch
                        {
                            "Min" or "min" => "min",
                            "Max" or "max" => "max",
                            "Empty" or "empty" => "empty",
                            _ => id.Identifier.ValueText,
                        };
                        fields.Add(mapped + " = " + Expression(a.Right));
                    }
                    else
                    {
                        Report(init, "PCS0142", "Set fields by name here: `field = value`.");
                    }
                }
                return fields.Count == 0 ? "Geometry.Bounds { }" : "Geometry.Bounds { " + string.Join(", ", fields) + " }";
            }
            if (IsPurrMeshCollider(type))
            {
                usesPurrMeshCollider = true;
                return "Box3D.MeshCollider { }";
            }
            return null;
        }

        string GeometryMember(MemberAccessExpressionSyntax m, ISymbol symbol)
        {
            if (IsGeometryMesh(symbol.ContainingType))
            {
                string field = symbol.Name switch
                {
                    "Vertices" or "vertices" => "vertices",
                    "Normals" or "normals" => "normals",
                    "Tangents" or "tangents" => "tangents",
                    "Uvs" or "uvs" => "uvs",
                    "Indices" or "indices" => "indices",
                    _ => null,
                };
                if (field != null)
                    return Expression(m.Expression) + "." + field;
            }
            if (IsGeometryBounds(symbol.ContainingType))
            {
                string field = symbol.Name switch
                {
                    "Min" or "min" => "min",
                    "Max" or "max" => "max",
                    "Empty" or "empty" => "empty",
                    _ => null,
                };
                if (field != null)
                    return Expression(m.Expression) + "." + field;
            }
            return null;
        }

        string GeometryCall(InvocationExpressionSyntax call, IMethodSymbol method)
        {
            var owner = method.ContainingType;
            if (IsGeometryMesh(owner) && call.Expression is MemberAccessExpressionSyntax onMesh)
            {
                string receiver = Expression(onMesh.Expression);
                var args = call.ArgumentList.Arguments;
                if (method.Name == "AddGrid")
                {
                    var lowered = new List<string>();
                    for (int i = 0; i < args.Count; i++)
                    {
                        if (i == 3 && Strip(args[i].Expression).IsKind(SyntaxKind.NullLiteralExpression))
                            lowered.Add("default");
                        else
                            lowered.Add(Expression(args[i].Expression));
                    }
                    if (lowered.Count == 3)
                        lowered.Add("default");
                    return receiver + ".AddGrid(" + string.Join(", ", lowered) + ")";
                }
                if (method.Name == "Weld")
                {
                    string tol = args.Count > 0 ? Expression(args[0].Expression) : "0.0";
                    return receiver + ".Weld(" + tol + ")";
                }
                return receiver + "." + method.Name + "(" + string.Join(", ", args.Select(a => Expression(a.Expression))) + ")";
            }
            if (IsGeometryBounds(owner) && call.Expression is MemberAccessExpressionSyntax onBounds)
            {
                return Expression(onBounds.Expression) + "." + method.Name + "()";
            }
            if (IsPurrMeshCollider(owner) && call.Expression is MemberAccessExpressionSyntax onCollider)
            {
                usesPurrMeshCollider = true;
                return EmitMeshColliderCall(call, method, Expression(onCollider.Expression));
            }
            return null;
        }

        string EmitMeshColliderCall(InvocationExpressionSyntax call, IMethodSymbol method, string target)
        {
            var args = call.ArgumentList.Arguments;
            if (method.Name == "Set" && args.Count == 1)
            {
                string helper = Use("PurrSetMeshCollider",
                    "void PurrSetMeshCollider(mut Box3D.MeshCollider mc, Geometry.Mesh mesh)\n{\n" +
                    "    mc.vertices = mesh.vertices;\n" +
                    "    mc.indices = mesh.indices;\n" +
                    "}\n");
                return helper + "(" + target + ", " + Expression(args[0].Expression) + ")";
            }
            if (method.Name == "Set" && args.Count == 2)
            {
                string helper = Use("PurrSetMeshColliderLists",
                    "void PurrSetMeshColliderLists(mut Box3D.MeshCollider mc, List<float3> vertices, List<int> indices)\n{\n" +
                    "    mc.vertices = vertices;\n" +
                    "    mc.indices = indices;\n" +
                    "}\n");
                return helper + "(" + target + ", " + Expression(args[0].Expression) + ", " + Expression(args[1].Expression) + ")";
            }
            if (method.Name == "Clear")
            {
                string helper = Use("PurrClearMeshCollider",
                    "void PurrClearMeshCollider(mut Box3D.MeshCollider mc)\n{\n" +
                    "    mc.vertices.Clear();\n" +
                    "    mc.indices.Clear();\n" +
                    "}\n");
                return helper + "(" + target + ")";
            }
            return null;
        }

        // `otherEntity.GetComponent<PurrMeshCollider>().Set(mesh);` or `col.Set(mesh);` on a reference to another
        // entity's PurrMeshCollider: lowered as `world.Edit<Box3D.MeshCollider>(entity, purrMc) { ... }`.
        bool MeshColliderStatement(ExpressionSyntax e, int depth)
        {
            if (code == null || !(e is InvocationExpressionSyntax call)
                || !(call.Expression is MemberAccessExpressionSyntax onCollider)
                || !(model.GetSymbolInfo(call).Symbol is IMethodSymbol method)
                || !IsPurrMeshCollider(method.ContainingType)
                || !(method.Name is "Set" or "Clear"))
                return false;
            if (!(HeldOf(onCollider.Expression, code) is Held held) || held.Kind != Hold.Reference)
                return false;
            usesPurrMeshCollider = true;
            string ent = EntityOf(held, call);
            string editVar = Fresh("purrMc");
            string body = EmitMeshColliderCall(call, method, editVar);
            if (body == null)
                return false;
            From(e);
            Line(depth, $"{TheWorld(call)}.Edit<Box3D.MeshCollider>({ent}, {editVar}) {{ {body}; }}");
            return true;
        }
    }
}
