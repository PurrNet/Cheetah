// What an object has of its own (its fields, another component of it, its transform), read after something else may have
// changed it: `me.Hit();`, `other.hp--;`, `onHit();` and then `hp` or `body.hp`, where `me`, `other` or the listener may be
// this very object. A method that only reads a component is handed a copy of it, which would go on saying what it was:
// such a method takes the component itself, as one that changes it does. It changes the World already, so it is on one
// thread either way.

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
        // In `Reach`: whether anything new is known of `f`
        bool ReachOwn(Facts f)
        {
            bool changed = false;
            foreach (var reached in f.Edited.Concat(f.FieldWrites).Concat(Bounds(f).Where(b => b.Use == Access.Write).Select(b => b.Type)).Concat(f.Lookups.Values.Where(l => l.Written).Select(l => l.Type)).ToList())
                changed |= f.Reaches.Add(reached);
            if (!f.Moves && (MovesOwn(f) || f.World == Access.Write && (f.MovesOthers ??= MovesOther(f))))
                f.Moves = changed = true;
            foreach (var callee in f.Calls.SelectMany(BodiesOf).Concat(RaisedFrom(f).Select(m => facts.TryGetValue(m, out var heard) ? heard : null)).Where(c => c != null && c != f).ToList())
            {
                foreach (var reached in callee.Reaches)
                    changed |= f.Reaches.Add(reached);
                if (callee.Moves && !f.Moves)
                    f.Moves = changed = true;
            }
            if (f.Code != null && (f.World == Access.Write || Handed(f).Any(b => b.Use == Access.Write)))
                changed |= TakeRead(f);
            foreach (var copy in f.Candidates.Where(c => c.Value.Declarator != null && c.Value.Type.TypeKind == TypeKind.Struct).ToList())
                if (f.Aliases.TryGetValue(copy.Key, out var taken) && taken.Use == Access.Write)
                {
                    // `var armor = GetComponent<Armor>();` of a struct is a copy in C#, and a local of its own where the
                    // method has the component itself
                    f.Aliases.Remove(copy.Key);
                    f.Inline[copy.Value.Call] = taken;
                    changed = true;
                }
            return changed;
        }

        bool TakeRead(Facts f)
        {
            bool changed = false;
            var stale = Bounds(f).Concat(Handed(f)).Distinct().Where(b => b.Use == Access.Read && !(b.Parameter != null && !IsIdentity(b.Type)) && f.Reaches.Contains(b.Type)).ToList();
            var looked = f.Lookups.Values.Where(l => !l.Written && !l.Again && l.Type.TypeKind != TypeKind.Struct && f.Reaches.Contains(l.Type)).ToList();
            bool placed = f.World == Access.Write && f.Moves && (f.Transform == Access.Read || GodotReads(f));
            if (stale.Count == 0 && looked.Count == 0 && !placed)
                return false;
            var edits = EditsElsewhere(f);
            if (edits.Count == 0)
                return false;
            foreach (var own in stale)
                if (ReadAfter(edits.Where(edit => MayChange(f, edit, own.Type)), ReadsOf(f, own)))
                    changed |= Raise(ref own.Use, Access.Write);
            // One looked up is a copy as its test found it: asked for again at each read
            foreach (var lookup in looked)
                if (ReadAfter(edits.Where(edit => MayChange(f, edit, lookup.Type)), f.Code.Under<IdentifierNameSyntax>().Where(name => Same(f.Model.GetSymbolInfo(name).Symbol, lookup.Variable) && (IsReadOf(f, name) || name.Parent is MemberAccessExpressionSyntax on && on.Parent is InvocationExpressionSyntax))))
                    lookup.Again = changed = true;
            if (placed && ReadAfter(edits.Where(edit => MayChange(f, edit, null)), PlaceReads(f)))
            {
                changed |= RaiseRead(ref f.Transform) | RaiseRead(ref f.GodotBody3D) | RaiseRead(ref f.GodotBody2D) | RaiseRead(ref f.GodotChar3D) | RaiseRead(ref f.GodotChar2D);
            }
            return changed;
        }

        static IEnumerable<Bound> Bounds(Facts f) => f.Self == null ? f.Components : f.Components.Concat(new[] { f.Self });

        // The components a helper is handed by its caller: any object's
        static IEnumerable<Bound> Handed(Facts f) => f.Entry ? Enumerable.Empty<Bound>() : f.Aliases.Where(a => a.Key is IParameterSymbol).Select(a => a.Value);

        static bool GodotReads(Facts f) =>
            f.GodotBody3D == Access.Read || f.GodotBody2D == Access.Read || f.GodotChar3D == Access.Read || f.GodotChar2D == Access.Read;

        static bool RaiseRead(ref Access use) => use == Access.Read && Raise(ref use, Access.Write);

        static bool MovesOwn(Facts f) =>
            f.Transform == Access.Write || f.GodotBody3D == Access.Write || f.GodotBody2D == Access.Write || f.GodotChar3D == Access.Write || f.GodotChar2D == Access.Write;

        // The bodies a call may run: one, or those of the classes its object may be of
        IEnumerable<Facts> BodiesOf(CallSite site)
        {
            if (openSites.TryGetValue(site, out var targets))
                return targets.Select(target => facts.TryGetValue(target, out var body) ? body : null).ToList();
            return facts.TryGetValue(site.Callee, out var callee) ? new[] { callee } : Array.Empty<Facts>();
        }

        // What an assignment, `++` or `--` changes, or null
        static ExpressionSyntax Assigned(SyntaxNode change) => change switch
        {
            AssignmentExpressionSyntax a => a.Left,
            PrefixUnaryExpressionSyntax u when u.IsKind(SyntaxKind.PreIncrementExpression) || u.IsKind(SyntaxKind.PreDecrementExpression) => u.Operand,
            PostfixUnaryExpressionSyntax u when u.IsKind(SyntaxKind.PostIncrementExpression) || u.IsKind(SyntaxKind.PostDecrementExpression) => u.Operand,
            _ => null,
        };

        // Whether a member is the engine's own of an object: where it is, how fast it goes
        static bool IsPlaceMember(ISymbol member) =>
            member != null && !member.IsStatic && member.ContainingType is INamedTypeSymbol owner
            && (IsUnity(owner) && owner.Name == "Transform" || IsGodot(owner) && !GodotValueTypes.ContainsKey(owner.Name));

        // Whether `named`, which is a component, is read there: a field of it that something writes, or the whole of it handed on
        bool IsReadOf(Facts f, ExpressionSyntax named) =>
            named.Parent is ArgumentSyntax || named.Parent is MemberAccessExpressionSyntax of && of.Expression == named && IsWrittenField(f, f.Model.GetSymbolInfo(of).Symbol);

        bool IsWrittenField(Facts f, ISymbol s) =>
            (s is IFieldSymbol || s is IPropertySymbol) && !s.IsStatic && (!IsIdentity(s.ContainingType) || f.Reaches.Contains(HandedField(s) ?? s) || s is IPropertySymbol p && IsFunctionProperty(p));

        // Whether the code itself moves an object it has by a reference
        bool MovesOther(Facts f) => f.Code != null && f.Code.DescendantNodes().Any(node =>
            Assigned(node) is ExpressionSyntax target && target.DescendantNodesAndSelf().OfType<MemberAccessExpressionSyntax>().Any(m => IsPlaceMember(f.Model.GetSymbolInfo(m).Symbol))
            || node is InvocationExpressionSyntax call && PlaceCall(f, call));

        static bool PlaceCall(Facts f, InvocationExpressionSyntax call) =>
            call.Expression is MemberAccessExpressionSyntax && f.Model.GetSymbolInfo(call).Symbol is IMethodSymbol method && IsPlaceMember(method)
            && (TransformWrites.Contains(method.Name) || method.Name.StartsWith("Apply", StringComparison.Ordinal) || method.Name.StartsWith("Set", StringComparison.Ordinal) || method.Name == "MoveAndSlide");

        // Where the code, or what it calls, may change an object some other way than by its own components
        List<SyntaxNode> EditsElsewhere(Facts f) =>
            f.Code.DescendantNodes().Where(node =>
            {
                if (node is InvocationExpressionSyntax call)
                {
                    var method = f.Model.GetSymbolInfo(call).Symbol as IMethodSymbol;
                    return method != null && (facts.TryGetValue(method.OriginalDefinition, out var callee) ? callee.World == Access.Write || method.IsVirtual || method.IsAbstract || method.IsOverride || ForAnother(f, call)
                        : method.MethodKind == MethodKind.DelegateInvoke || method.Name == "Invoke" || method.ContainingType?.TypeKind == TypeKind.Interface || PlaceCall(f, call) || ForAnother(f, call));
                }
                return Assigned(node) is ExpressionSyntax target && target.DescendantNodesAndSelf().OfType<MemberAccessExpressionSyntax>().Any(m =>
                    !(m.Expression is ThisExpressionSyntax) && (IsIdentity(f.Model.GetTypeInfo(m.Expression).Type) || Through(m, f) is Held { Kind: Hold.Reference }));
            }).ToList();

        // Whether an edit may be one of `type`, or of where an object is (null). What a delegate runs isn't known here: any
        bool MayChange(Facts f, SyntaxNode edit, INamedTypeSymbol type)
        {
            if (Assigned(edit) is ExpressionSyntax target)
            {
                bool place = target.DescendantNodesAndSelf().OfType<MemberAccessExpressionSyntax>().Any(m => IsPlaceMember(f.Model.GetSymbolInfo(m).Symbol));
                return type == null ? place : !place;
            }
            var call = (InvocationExpressionSyntax)edit;
            var bodies = f.Calls.Where(site => site.Node == call).SelectMany(BodiesOf).Where(c => c != null).ToList();
            if (bodies.Count > 0)
                return bodies.Any(c => type == null ? c.Moves : c.Reaches.Contains(type));
            return type == null || !PlaceCall(f, call);
        }

        // `kept.Hit(2)`: a call on an object the code has by a reference
        bool ForAnother(Facts f, InvocationExpressionSyntax call) =>
            call.Expression is MemberAccessExpressionSyntax on && (HeldOf(on.Expression, f) is Held { Kind: Hold.Reference } || BoundOf(on.Expression, f)?.Parameter != null);

        // Where the code reads what it was handed of a component: its fields that something writes, by their names or
        // through what names it (`body.hp`, `GetComponent<Body>().hp`), the whole of it handed on, and what a method called
        // for it reads
        IEnumerable<SyntaxNode> ReadsOf(Facts f, Bound own)
        {
            // (a struct's local is a copy, read where it is taken)
            bool value = own.Type.TypeKind == TypeKind.Struct;
            if (value)
                foreach (var copy in f.Candidates.Where(c => c.Value.Declarator != null && f.Aliases.TryGetValue(c.Key, out var named) && named == own))
                    yield return copy.Value.Call;
            foreach (var name in f.Code.Under<IdentifierNameSyntax>())
            {
                bool bare = !(name.Parent is MemberAccessExpressionSyntax m && m.Name == name) || ((MemberAccessExpressionSyntax)name.Parent).Expression is ThisExpressionSyntax;
                if (bare && f.Model.GetSymbolInfo(name).Symbol is ISymbol s && Same(s.ContainingType, own.Type) && IsWrittenField(f, s))
                    yield return name;
            }
            foreach (var named in f.Code.Under<ExpressionSyntax>().Where(e => e is ThisExpressionSyntax ? own == f.Self : (e is IdentifierNameSyntax && !value || e is InvocationExpressionSyntax) && BoundOf(e, f) == own))
                if (IsReadOf(f, named))
                    yield return named;
            foreach (var site in f.Calls.Where(site => site.Through == null || site.Receiver == own))
                foreach (var callee in BodiesOf(site).Where(c => c != null))
                    if (Bounds(callee).Any(b => b.Parameter == null && b.Use != Access.None && Same(b.Type, own.Type)) && (callee.Calls.Count > 0 || callee.FieldReads.Overlaps(f.Reaches)))
                    {
                        yield return site.Node;
                        break;
                    }
        }

        // ...and where it reads where its own object is
        IEnumerable<SyntaxNode> PlaceReads(Facts f) =>
            f.Code.Under<ExpressionSyntax>().Where(e =>
                    !(e.Parent is MemberAccessExpressionSyntax of && of.Name == e) && IsSelfTransform(e, f)
                    || e is IdentifierNameSyntax name && IsGodotHost && IsPlaceMember(f.Model.GetSymbolInfo(name).Symbol)
                        && (!(name.Parent is MemberAccessExpressionSyntax m && m.Name == name) || SelfEntity(m.Expression, f)))
                .Concat<SyntaxNode>(f.Calls.Where(site => site.Through == null && BodiesOf(site).Any(c => c != null && (c.Transform != Access.None || GodotReads(c) || MovesOwn(c)))).Select(site => site.Node));

        // Whether one of the reads comes after one of the edits, in the lines or round a loop
        static bool ReadAfter(IEnumerable<SyntaxNode> edits, IEnumerable<SyntaxNode> reads) =>
            reads.Any(read => read != null && edits.Any(edit => edit.Span.End <= read.SpanStart || edit.Ancestors().Any(loop => IsLoop(loop) && loop.Span.Contains(read.Span)
                // (what a `foreach` goes through is worked out once, before it)
                && !(loop is ForEachStatementSyntax each && each.Expression.Span.Contains(read.Span)))));
    }
}
