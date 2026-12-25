// A body put somewhere and snapped: `rb.position = spawn; entity.Snap();`. What shows an
// entity is its Transform, which follows its body after each step (the packages' FollowTransform), and a snap is of one
// tick. A [Command] and an [On<T>] run where that tick's step is done: the body alone moved, its Transform came after
// it a tick later, with no snap of its own, and every view slid across the jump. So where a method Purr runs after the
// step snaps an entity, what it and what it calls write of a body's place is written of the Transform too, as
// FollowTransform will have it.
//
// - Only there: a method that snaps nothing writes the body alone, and takes no Transform for it. A [Simulate] is
//   before the step, which moves the Transform in the same tick, unless it says where it runs.
// - The code's own body, or another entity's, which an Edit changes: its Transform is an Edit of its own inside that
//   one, so an entity with none keeps the body's write.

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
        // `entity.Snap()`, `other.entity.Snap()`: an entity's, not a field's or a singleton's
        static bool IsEntitySnap(IMethodSymbol method) =>
            method.Name == "Snap" && method.ContainingType?.Name == "SnapOperations" && IsPurrApi(method) && (method.ReducedFrom ?? method).TypeParameters.Length == 0;

        // What a message calls the object's entity: `entity` on Unity's SimulatedIdentity, `Entity` on Godot's nodes
        string EntityWord => IsGodotHost ? "Entity" : "entity";

        // What a statement puts a body with: `rb.position = ...`, `rb.rotation *= ...`, `rb2d.SetRotation(...)`
        static bool PlacesBody(ExpressionSyntax e, CachedModel m, out ExpressionSyntax body, out bool turns, out bool flat)
        {
            e = Strip(e);
            body = null;
            turns = flat = false;
            ISymbol member;
            if (e is AssignmentExpressionSyntax set && Strip(set.Left) is MemberAccessExpressionSyntax place)
            {
                member = m.GetSymbolInfo(place).Symbol;
                if (!(member is IPropertySymbol) || member.Name != "position" && member.Name != "rotation")
                    return false;
                body = place.Expression;
            }
            else if (e is InvocationExpressionSyntax call && call.Expression is MemberAccessExpressionSyntax on)
            {
                member = m.GetSymbolInfo(call).Symbol;
                if (member?.Name != "SetRotation")
                    return false;
                body = on.Expression;
            }
            else
            {
                return false;
            }
            flat = IsRigidbody2D(member.ContainingType);
            turns = member.Name != "position";
            return flat || IsRigidbody(member.ContainingType);
        }

        // Whether it snaps an entity, or a method it calls does
        bool SnapsWithin(Facts f, HashSet<Facts> asked) =>
            f.Snaps || asked.Add(f) && f.Calls.Any(site => facts.TryGetValue(site.Callee, out var callee) && !callee.Entry && SnapsWithin(callee, asked));

        // Before what callers are handed is settled (Reach): the methods whose writes of a body's place are its
        // Transform's too, which are the ones that snap, themselves or by what they call, and all they call
        void SettleSnapped()
        {
            if (IsGodotHost)
                return;
            var next = new Stack<Facts>(facts.Values.Where(f => f.Entry && !StepsAfter(f.Method) && SnapsWithin(f, new HashSet<Facts>())));
            while (next.Count > 0)
            {
                var f = next.Pop();
                if (f.ShowsBody)
                    continue;
                f.ShowsBody = true;
                foreach (var e in Seen(f).OfType<ExpressionSyntax>())
                    if (PlacesBody(e, f.Model, out var body, out _, out _) && OwnBody(body, f))
                        f.Transform = Access.Write;
                foreach (var site in f.Calls)
                    if (facts.TryGetValue(site.Callee, out var callee) && !callee.Entry)
                        next.Push(callee);
            }
        }

        // A [Simulate] that says nothing of where it runs, which a change of a body puts before the step
        static bool StepsAfter(IMethodSymbol method) =>
            Has(method, "Simulate") && !method.GetAttributes().Any(a => a.AttributeClass != null && IsApiSpace(a.AttributeClass.ContainingNamespace)
                && (a.AttributeClass.Name.StartsWith("Stage", StringComparison.Ordinal) || a.AttributeClass.Name.StartsWith("Before", StringComparison.Ordinal) || a.AttributeClass.Name.StartsWith("After", StringComparison.Ordinal)));

        // The body the code's own entity has, which it is handed (a parameter the method declares may be any entity's)
        bool OwnBody(ExpressionSyntax body, Facts f) =>
            f.Self != null && BoundOf(body, f) is Bound bound && bound.Parameter == null && IsKeptBody(bound.Type);

        // Whether the statement is written with its Transform's, so as more than one line
        bool IsShownPlace(ExpressionSyntax e) =>
            code != null && code.ShowsBody && PlacesBody(e, model, out var body, out _, out _) && (OwnBody(body, code) || BodyEdited(body, out _) != null);

        // The body an Edit's block names, and its entity; null for any other
        string BodyEdited(ExpressionSyntax body, out string entity)
        {
            entity = null;
            if (!(HeldOf(body, code) is Held held) || held.Kind != Hold.Reference || !IsKeptBody(held.Type) || !(EditingOf(held) is Editing edit))
                return null;
            entity = edit.Entity;
            return edit.Name;
        }

        // ...and the Transform's own, after the line that put the body somewhere
        void ShowPlace(ExpressionSyntax e, int depth)
        {
            if (!IsShownPlace(e))
                return;
            PlacesBody(e, model, out var body, out bool turns, out bool flat);
            if (OwnBody(body, code))
            {
                Line(depth, Follows(code.TransformName, Expression(body), turns, flat));
                return;
            }
            string named = BodyEdited(body, out string entity);
            string transform = Fresh(named + "Transform");
            Line(depth, code.WorldName + ".Edit<Transform>(" + entity + ", " + transform + ")");
            Line(depth, "{");
            Line(depth + 1, Follows(transform, named, turns, flat));
            Line(depth, "}");
        }

        // A Transform put where a body is, as the packages' FollowTransform does: a 2D one keeps its z
        static string Follows(string transform, string body, bool turns, bool flat) =>
            turns ? transform + ".localRotation = " + (flat ? "quaternion.identity * quaternion.AxisAngle(float3(0, 0, 1), " + body + ".angle)" : body + ".rotation") + ";"
            : transform + ".position = " + (flat ? "float3(" + body + ".position.x, " + body + ".position.y, " + transform + ".position.z)" : body + ".position") + ";";
    }
}
