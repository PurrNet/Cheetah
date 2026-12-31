// A node's place on a plain one: a Node3D or a Node2D with no simulated script, moved, turned or scaled in the scene. The match
// has the node where it is in the world, and a PlainParents.Parent beside it that says where the plain one stands
// (packages/plainparents). As GDScript's (purr_lower_plain.gd):
//
//   Position, Quaternion, Rotation, Scale    PlainParents.GodotPosition(world, self, transform), and GodotPutPosition(...) of one set
//   Reparent(seat)                           PlainParents.GodotLeaves(world, self, seat, true); before its SetParent
//
// A game is compiled as if there were none. The bake finds which of the classes whose code asks (GodotPlacesAsked) have nodes
// under a plain one, and where any has the game is compiled once more, with them (purr-cs --plain-parents).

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
        HashSet<string> plainParents; // null in a game with no such node

        // Whose places on what they're under code asks for: the class whose code it is for its own, and what the code has it as for another's
        readonly List<(ITypeSymbol Of, Facts By)> godotLocals = new List<(ITypeSymbol, Facts)>();
        readonly HashSet<string> godotBeside = new HashSet<string>(StringComparer.Ordinal);

        static bool GodotOnParent(ISymbol place) => place.Name is "Position" or "Quaternion" or "Rotation" or "RotationDegrees" or "Scale" or "Basis" or "Transform";

        void NoteGodotLocal(ITypeSymbol of) => godotLocals.Add((of, code));

        // A node made beside another has its `place` in the world from the plain one the other is on, too
        string GodotBeside(GodotMadeWith above, SyntaxNode at, string place, string value) =>
            plainParents == null || !(above.By is "PutBeside" or "PutBesideOwner") ? value
                : "PlainParents.Godot" + place + "Beside(" + TheWorld(at) + ", "
                    + (above.By == "PutBeside" ? above.Text : $"Godot.OwnerOf({TheWorld(at)}, {above.Text}{(above.Parts ? ", true" : "")})") + ", " + value + ")";

        // A made node goes beside one of the type `beside`, on what that is on
        void NoteBeside(INamedTypeSymbol made, ITypeSymbol beside)
        {
            NoteGodotLocal(beside); // (null: any)
            for (var its = made; its != null && IsIdentity(its) && !IsPurrApi(its); its = its.BaseType)
                godotBeside.Add(Qualified(its));
        }

        // The manifest's "places" and "beside", null where no code asks. "" is any node: code that has one by a type of the engine's or of Cheetah's
        string GodotPlacesAsked()
        {
            string list(IEnumerable<string> names) => "[" + string.Join(", ", names.Distinct().OrderBy(name => name, StringComparer.Ordinal).Select(name => Json(name))) + "]";
            var places = godotLocals.Where(one => one.By.Match).Select(one => IsIdentity(one.Of) && !IsPurrApi(one.Of) ? Qualified(one.Of) : "").ToList();
            return places.Count == 0 ? null : ",\n  \"places\": " + list(places) + (godotBeside.Count == 0 ? "" : ",\n  \"beside\": " + list(godotBeside));
        }

        // Whether a node the code has as one of `type` may be on a plain one
        bool OnPlain(ITypeSymbol type) => plainParents != null && type != null && (!IsIdentity(type) || IsPurrApi(type) || plainParents.Contains(Qualified(type)));

        static string GodotPlainName(string place) => place == "localPosition" ? "Position" : place == "localRotation" ? "Turn" : "Scale";

        static string GodotPlainRead(string world, string entity, string transform, string place) =>
            "PlainParents.Godot" + GodotPlainName(place) + "(" + world + ", " + entity + ", " + transform + ")";

        static string GodotPlainPut(string world, string entity, string transform, string place, string value) =>
            "PlainParents.GodotPut" + GodotPlainName(place) + "(" + world + ", " + entity + ", " + transform + ", " + value + ")";

        // The code's own node's `place` of its Transform, on what it's under. `node`: what the code has it as, null for its own
        string GodotOwnPlace(ExpressionSyntax node, SyntaxNode at, string place) =>
            OnPlain(GodotReceiverType(code, node)) ? GodotPlainRead(TheWorld(at), OwnEntity(at), code.TransformName, place) : code.TransformName + "." + place;

        // ...another's
        string GodotItsPlace(ExpressionSyntax receiver, SyntaxNode at, string entity, string place)
        {
            string held = GodotTransformRead(receiver, at, entity);
            if (plainParents == null)
                return held + "." + place;
            if (!GodotDoes(receiver))
                return GodotPlainRead(TheWorld(at), entity, held, place);
            string name = GodotPlainName(place); // (asked for once)
            return Use("Godot" + name + "On",
                "// The " + (name == "Turn" ? "rotation" : name.ToLowerInvariant()) + " of a node that may be on a plain one, there\n" +
                (name == "Turn" ? "quaternion" : "float3") + " Godot" + name + "On(World world, Entity e)\n" +
                "{\n" +
                "    return " + GodotPlainRead("world", "e", "world.Get<Transform>(e)", place) + ";\n" +
                "}\n") + "(" + TheWorld(at) + ", " + entity + ")";
        }

        // `Position = v;`, `Rotation += v;` of the code's own node, which may be on a plain one. Null for anything else
        string GodotPlainAssignment(AssignmentExpressionSyntax a)
        {
            if (!IsGodotHost || code == null || plainParents == null || !(model.GetSymbolInfo(Strip(a.Left)).Symbol is IPropertySymbol p)
                || !IsGodot(p.ContainingType) || !(p.ContainingType.Name is "Node3D" or "Node2D") || !(p.Name is "Position" or "Quaternion" or "Scale"))
                return null; // (Rotation: GodotAnglesSet)
            var of = Strip(a.Left) is MemberAccessExpressionSyntax m ? m.Expression : null;
            if (!SelfEntity(of, code) || !(GodotReceiverType(code, of) is ITypeSymbol node) || !OnPlain(node) || GodotBodyKind(node) != "")
                return null;
            string value = Expression(a.Right);
            if (!a.IsKind(SyntaxKind.SimpleAssignmentExpression))
                value = GodotOwnProperty(a.Left, p.Name) + " " + a.OperatorToken.Text.TrimEnd('=') + " (" + value + ")";
            string place = p.Name == "Position" ? "localPosition" : p.Name == "Scale" ? "localScale" : "localRotation";
            return GodotPlainPut(TheWorld(a), OwnEntity(a), code.TransformName, place, value);
        }

        // A node that goes under another is on its plain one no more: said before the SetParent, which the tick's end does
        void GodotLeft(SyntaxNode at, string moved, string to, string keeps) =>
            ahead.Add("PlainParents.GodotLeaves(" + TheWorld(at) + ", " + moved + ", " + to + ", " + keeps + ");");
    }
}
