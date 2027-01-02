// An object made in the code, stored, and used after by the name it was made with:
//
//     var it = items.Find(i => i.name == name);
//     if (it == null) { it = new Item { name = name }; items.Add(it); }
//     it.count++;
//
//     var it = new Item();  items.Add(it);  it.count = 5;
//
// In C# the name is the stored object still. The simulation stores a value, so from the next line on the name is read as
// the place it was stored at:
//
//     if (it == null) { Item itMade = new Item { name = name }; items.Add(itMade); it = items[items.Count - 1]; }
//
//     var it = new Item();  items.Add(it);  int itAt = items.Count - 1; var itIn = items[itAt];  itIn.count = 5;
//
// So is a name for an element whose number is worked out, or changes while the name is used: C# works it out once,
// `var it = items[Pick()];` is `var itAt = Pick(); var it = items[itAt];`.
//

using System;
using System.Collections.Generic;
using System.Linq;
using System.Threading;
using Microsoft.CodeAnalysis;
using Microsoft.CodeAnalysis.CSharp;
using Microsoft.CodeAnalysis.CSharp.Syntax;
using Microsoft.CodeAnalysis.Text;

namespace PurrNet.Cheetah.CSharp
{
    public sealed partial class Lowerer
    {
        static SentMessages StoredAndUsed(Reading reading) =>
            DataPass(reading, n => n is AssignmentExpressionSyntax || n is ArgumentSyntax { Expression: BaseObjectCreationExpressionSyntax } || n is VariableDeclaratorSyntax { Initializer: { Value: ElementAccessExpressionSyntax } } || n is MemberAccessExpressionSyntax { Name: { Identifier: { ValueText: "Add" or "Insert" } } }, (planner, member, change) => planner.StoredUses(member, change), changed: false);

        void StoredUses(MethodDeclarationSyntax member, Action<Rewrite> change)
        {
            // (Where two names are one object, the one stored is the one made: only a local that may have none is left, as the
            // match has no null of a class. Lowerer.Sharing.cs)
            if (!SayCopies)
            {
                foreach (var v in member.Under<VariableDeclaratorSyntax>())
                    NumberOnce(v, change);
                MadeAhead(member, change);
            }
            // (What is made is stored once: a second store of it is refused as it is written)
            var stored = new HashSet<SyntaxNode>();
            foreach (var s in member.Under<ExpressionStatementSyntax>())
            {
                if (!(StoredIn(s, out var list, out var place) is ExpressionSyntax value))
                    continue;
                var name = (value is AssignmentExpressionSyntax given ? Strip(given.Left) : value) as IdentifierNameSyntax;
                var changes = new List<Rewrite>();
                // (What a method is handed and stores: Lowerer.Data.Handed.cs)
                if (SayCopies && !(name != null && model.GetSymbolInfo(name).Symbol is ILocalSymbol none && Reassigned(none)))
                    continue;
                if (name != null && model.GetSymbolInfo(name).Symbol is IParameterSymbol handed && IsHandedOver(handed))
                {
                    if (MadeAndUsed(s, value, handed, list, place, changes) is SyntaxNode parameter && stored.Add(parameter))
                        foreach (var r in changes)
                            change(r);
                    continue;
                }
                if (name == null || !(model.GetSymbolInfo(name).Symbol is ILocalSymbol local) || !IsDataClass(local.Type))
                    continue;
                if ((Reassigned(local) ? MadeWhereNone(s, value, local, list, changes) : MadeAndUsed(s, value, local, list, place, changes)) is SyntaxNode made && stored.Add(made))
                    foreach (var r in changes)
                        change(r);
            }
        }

        // `var it = items[Pick()];`, `var it = items[items.Count - 1]; items.Add(other); it.count++;`, `items[^1]`.
        void NumberOnce(VariableDeclaratorSyntax v, Action<Rewrite> change)
        {
            if (v.Initializer == null || !(Strip(v.Initializer.Value) is ElementAccessExpressionSyntax place) || !(v.Parent is VariableDeclarationSyntax { Variables: { Count: 1 }, Parent: LocalDeclarationStatementSyntax line })
                || !(model.GetDeclaredSymbol(v) is ILocalSymbol local) || !IsChanged(local.Type) || Reassigned(local) || !IsPlace(place))
                return;
            var indexes = Chain(place).OfType<ElementAccessExpressionSyntax>().Where(e => e.ArgumentList.Arguments.Count == 1 && !(e.ArgumentList.Arguments[0].Expression is LiteralExpressionSyntax)).OrderBy(e => e.Span.End).ToList();
            bool end = indexes.Any(e => Strip(e.ArgumentList.Arguments[0].Expression).IsKind(SyntaxKind.IndexExpression));
            var member = v.Ancestors().OfType<MemberDeclarationSyntax>().First();
            if (indexes.Count == 0 || !end && (IsTakenOut(local) || Unsteady("it", "", NamesOf(local, v), v, place, DataEvents(member)) == null))
                return;
            // (Where the list itself moves, a number is no help: the lines are a swap, or are refused)
            bool moves = Unsteady("it", "", NamesOf(local, v), v, place.Expression, DataEvents(member)) != null;
            if (moves && !end)
                return;
            foreach (var element in indexes)
            {
                var index = element.ArgumentList.Arguments[0].Expression;
                string name = FoundName(v, local.Name + "At");
                var says = new Rewrite(new TextSpan(line.SpanStart, 0));
                if (Strip(index) is PrefixUnaryExpressionSyntax back && back.IsKind(SyntaxKind.IndexExpression))
                {
                    string by = back.Operand is LiteralExpressionSyntax || back.Operand is IdentifierNameSyntax ? back.Operand.ToString() : "(" + back.Operand + ")", length = element.Expression + (IsArray(element.Expression) ? ".Length" : ".Count");
                    string number = Calm(back.Operand) ? length + " - " + by : "-" + by + " + " + length; // (as CountedBack)
                    if (moves)
                    {
                        change(new Rewrite(index.Span).Write(number, index.Span));
                        continue;
                    }
                    says.Write("int " + name + " = ").Write(number, index.Span).Write("; ");
                }
                else if (moves)
                    continue;
                else
                    says.Write("var " + name + " = ").Copy(index.Span).Write("; ");
                change(says);
                change(new Rewrite(index.Span).Write(name, index.Span));
            }
        }

        // `bag.Take(new Item());` of a method that changes what it is handed: made in a local first.
        void MadeAhead(MethodDeclarationSyntax member, Action<Rewrite> change)
        {
            var done = new HashSet<SyntaxNode>();
            foreach (var argument in member.Under<ArgumentSyntax>())
            {
                if (!IsMade(argument.Expression) || !DataArgumentChanged(argument) || !(argument.FirstAncestorOrSelf<StatementSyntax>() is StatementSyntax s) || done.Contains(s) || argument.Ancestors().TakeWhile(a => a != s).Any(a => a is AnonymousFunctionExpressionSyntax))
                    continue;
                var changes = new List<Rewrite>();
                string type = Strip(argument.Expression) is ImplicitObjectCreationExpressionSyntax && model.GetTypeInfo(argument.Expression).Type is ITypeSymbol made ? made.ToMinimalDisplayString(model, s.SpanStart) : "var";
                if (!Kept(argument.Expression, s, FoundName(s, "made"), changes, type: type))
                    continue;
                done.Add(s);
                foreach (var r in changes)
                    change(r);
            }
        }

        // What a line stores, and where: a list's end (`list`), or a place that can be named.
        ExpressionSyntax StoredIn(ExpressionStatementSyntax s, out ExpressionSyntax list, out string place)
        {
            list = null;
            place = null;
            if (s.Expression is AssignmentExpressionSyntax set && set.IsKind(SyntaxKind.SimpleAssignmentExpression) && !(model.GetSymbolInfo(set.Left).Symbol is ILocalSymbol) && IsPlace(set.Left) && Calm(set.Left) && IsPlainIndex(set.Left))
            {
                place = set.Left.ToString();
                return Strip(set.Right);
            }
            if (!(s.Expression is InvocationExpressionSyntax { Expression: MemberAccessExpressionSyntax on } call) || !IsPlace(on.Expression) || !Calm(on.Expression) || !IsPlainIndex(on.Expression))
                return null;
            var type = model.GetTypeInfo(on.Expression).Type;
            var arguments = call.ArgumentList.Arguments;
            if (on.Name.Identifier.ValueText == "Add" && arguments.Count == 1 && IsCollection(type, "List"))
            {
                list = Strip(on.Expression);
                return Strip(arguments[0].Expression);
            }
            if (arguments.Count == 2 && Calm(arguments[0].Expression) && IsPlainIndex(arguments[0].Expression) && (on.Name.Identifier.ValueText == "Insert" && IsCollection(type, "List") || on.Name.Identifier.ValueText == "Add" && IsCollection(type, "Dictionary")))
            {
                place = on.Expression + "[" + arguments[0] + "]";
                return Strip(arguments[1].Expression);
            }
            return null;
        }

        // `it = new Item(); items.Add(it);` of a local that names one of the list's or none: made under a name of its own,
        // and `it` is the list's last after. Where it is made, null where it isn't read so.
        SyntaxNode MadeWhereNone(ExpressionStatementSyntax s, ExpressionSyntax value, ILocalSymbol local, ExpressionSyntax list, List<Rewrite> changes)
        {
            if (list == null)
                return null;
            string last = " " + local.Name + " = " + list + "[" + list + ".Count - 1];";
            if (value is AssignmentExpressionSyntax inside)
            {
                if (!inside.IsKind(SyntaxKind.SimpleAssignmentExpression) || !IsMade(inside.Right))
                    return null;
                bool alone = !(s.Parent is BlockSyntax || s.Parent is SwitchSectionSyntax);
                if (alone)
                    changes.Add(new Rewrite(new TextSpan(s.SpanStart, 0), "{ "));
                changes.Add(new Rewrite(TextSpan.FromBounds(inside.SpanStart, inside.Right.SpanStart), ""));
                changes.Add(new Rewrite(new TextSpan(s.Span.End, 0)).Write(last, s.Span).Write(alone ? " }" : ""));
                return inside;
            }
            if (!(s.Parent is BlockSyntax block))
                return null;
            var line = block.Statements.TakeWhile(before => before != s).OfType<ExpressionStatementSyntax>().LastOrDefault(before => before.Expression is AssignmentExpressionSyntax set && Strip(set.Left) is IdentifierNameSyntax to && Same(model.GetSymbolInfo(to).Symbol, local));
            if (!(line?.Expression is AssignmentExpressionSyntax made) || !made.IsKind(SyntaxKind.SimpleAssignmentExpression) || !IsMade(made.Right))
                return null;
            string name = FoundName(s, local.Name + "Made");
            changes.Add(new Rewrite(made.Left.Span).Write(local.Type.ToMinimalDisplayString(model, line.SpanStart) + " ").Write(name, made.Left.Span));
            foreach (var use in NamesOf(local, local.DeclaringSyntaxReferences[0].GetSyntax()).Where(use => use.SpanStart > line.Span.End && use.Span.End <= s.Span.End))
                changes.Add(new Rewrite(use.Span).Write(name, use.Span));
            changes.Add(new Rewrite(new TextSpan(s.Span.End, 0)).Write(last, s.Span));
            return line;
        }

        // `var it = new Item(); items.Add(it); it.count = 5;`: the lines after are of the stored one.
        SyntaxNode MadeAndUsed(ExpressionStatementSyntax s, ExpressionSyntax value, ISymbol local, ExpressionSyntax list, string place, List<Rewrite> changes)
        {
            var declared = local.DeclaringSyntaxReferences[0].GetSyntax();
            if (!(value is IdentifierNameSyntax id) || !(s.Parent is BlockSyntax block) || !Same(OwnedLocal(id), local) || HandedOver(id) || s.Ancestors().Any(loop => IsLoop(loop) && !loop.Span.Contains(declared.Span)) || UsedAfterStored(id, local) == null)
                return null;
            var after = NamesOf(local, declared).Where(use => use.SpanStart > s.Span.End).ToList();
            if (after.Any(use => !block.Span.Contains(use.Span)))
                return null;
            string said = "";
            if (list != null)
            {
                string number = FoundName(s, local.Name + "At");
                said = " int " + number + " = " + list + ".Count - 1;";
                place = list + "[" + number + "]";
            }
            string name = FoundName(s, local.Name + "In");
            changes.Add(new Rewrite(new TextSpan(s.Span.End, 0)).Write(said + " var " + name + " = ", s.Span).Write(place, list != null ? list.Span : s.Span).Write(";"));
            foreach (var use in after)
                changes.Add(new Rewrite(use.Span).Write(name, use.Span));
            return declared;
        }
    }
}
