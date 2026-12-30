// ...and nothing in a line is lost either. A line can be written and a call inside it dropped: its text was made, and
// what was made of it left it out. So each expression that does something (a call, an assignment, `++`, an await) is held
// to account by itself. Its Purr carries a mark, which every line written is searched for and rid of (Line): an effect
// whose mark came out in none is lost, at its own line and column, unless what left it out said why (Because, LeftOut),
// or it is known to do nothing (OnlyAsks).

using System;
using System.Collections.Generic;
using System.Linq;
using System.Text;
using Microsoft.CodeAnalysis;
using Microsoft.CodeAnalysis.CSharp;
using Microsoft.CodeAnalysis.CSharp.Syntax;

namespace PurrNet.Cheetah.CSharp
{
    public sealed partial class Lowerer
    {
        // A mark is these two characters, of which the first is one no text has: Unicode has none there
        const char Witness = '\uFDD0';
        const int FirstMark = 0xE000, Marks = 0x1900;

        readonly List<ExpressionSyntax> witnessed = new List<ExpressionSyntax>();
        // The effects some line has, those an expression was made of, and what was left out for a reason, with all in it
        readonly HashSet<SyntaxNode> came = new HashSet<SyntaxNode>(), tried = new HashSet<SyntaxNode>(), excused = new HashSet<SyntaxNode>();
        // The bodies written, whose effects are to be in the match
        readonly HashSet<SyntaxNode> owing = new HashSet<SyntaxNode>();
        // Lines that the effects inside the one being made wrote
        int nestedEffects;

        static bool IsEffect(SyntaxNode node)
        {
            switch (node.Kind())
            {
                case SyntaxKind.InvocationExpression:
                case SyntaxKind.AwaitExpression:
                case SyntaxKind.PreIncrementExpression:
                case SyntaxKind.PreDecrementExpression:
                case SyntaxKind.PostIncrementExpression:
                case SyntaxKind.PostDecrementExpression:
                    return true;
                // (an initializer's `{ a = 1 }` is part of what it makes)
                case SyntaxKind.SimpleAssignmentExpression:
                    return !(node.Parent is InitializerExpressionSyntax);
                default:
                    return node is AssignmentExpressionSyntax;
            }
        }

        // The Purr `write` makes of an effect, with its mark in it. One with no place for a mark came where it wrote lines
        // of its own.
        string Effect(ExpressionSyntax e, Func<string> write)
        {
            int had = wrote, around = nestedEffects;
            nestedEffects = 0;
            string text = write();
            tried.Add(e);
            if (text != null && MarkAt(e, text) is int at && at >= 0)
            {
                text = text.Insert(at, new string(new[] { Witness, (char)(FirstMark + witnessed.Count % Marks) }));
                witnessed.Add(e);
            }
            // (a call that Purr has as no call: what it reads, of a call that isn't the game's own code)
            else if (wrote - had > nestedEffects || e is InvocationExpressionSyntax && model.GetSymbolInfo(e).Symbol is IMethodSymbol method && method.DeclaringSyntaxReferences.Length == 0)
                came.Add(e);
            nestedEffects = around + wrote - had;
            return text;
        }

        // Where a mark goes in the Purr of an effect: inside its parentheses, or at its operator, where it stands in no
        // name's way and at no end of the text
        static int MarkAt(ExpressionSyntax e, string text)
        {
            int at = text.LastIndexOf(')');
            if (at < 0 && !(e is InvocationExpressionSyntax))
                at = text.LastIndexOf(' ') is int space && space >= 0 ? space + 1 : Math.Max(text.IndexOf("++", StringComparison.Ordinal), text.IndexOf("--", StringComparison.Ordinal));
            return at;
        }

        // `text` without the marks in it, which came out
        string Unmarked(string text)
        {
            int at = text.IndexOf(Witness);
            if (at < 0)
                return text;
            var plain = new StringBuilder(text.Length);
            int from = 0;
            for (; at >= 0; at = text.IndexOf(Witness, from))
            {
                // Of those with this mark, the last one made
                int n = text[at + 1] - FirstMark;
                came.Add(witnessed[n + (witnessed.Count - 1 - n) / Marks * Marks]);
                plain.Append(text, from, at - from);
                from = at + 2;
            }
            return plain.Append(text, from, text.Length - from).ToString();
        }

        // `text` with no marks, which are still to come out
        static string Bare(string text)
        {
            for (int at; (at = text.IndexOf(Witness)) >= 0;)
                text = text.Remove(at, 2);
            return text;
        }

        // `node`, which the code that read it wrote by itself, with no text of its own to carry a mark
        void Came(SyntaxNode node) => came.Add(node);

        // The effect that a statement is: what it wrote is that one's, where no expression was made of it
        void CameWith(SyntaxNode statement)
        {
            // (a loop written another way, over a list or an object's children, has its count in it)
            if (statement is ForStatementSyntax loop)
                foreach (var step in loop.Incrementors.Where(step => !tried.Contains(step) && step is PostfixUnaryExpressionSyntax or PrefixUnaryExpressionSyntax or AssignmentExpressionSyntax))
                    Came(step);
            // (`var box = Scene.Instantiate<Box>();`: the engine's call, which the lines are of)
            if (statement is LocalDeclarationStatementSyntax local)
                foreach (var made in local.Declaration.Variables)
                    if (made.Initializer != null && Strip(made.Initializer.Value) is InvocationExpressionSyntax engine && !tried.Contains(engine)
                        && ModelOf(engine).GetSymbolInfo(engine).Symbol is IMethodSymbol { DeclaringSyntaxReferences: { Length: 0 } })
                        Came(engine);
            var e = statement is ExpressionStatementSyntax s ? s.Expression : statement as ExpressionSyntax;
            while (e != null)
            {
                e = Strip(e);
                if (IsEffect(e) && !tried.Contains(e))
                    Came(e);
                e = e is AwaitExpressionSyntax awaited ? awaited.Expression
                    : e is ConditionalAccessExpressionSyntax access ? access.WhenNotNull
                    : e is AssignmentExpressionSyntax { Left: IdentifierNameSyntax { Identifier: { ValueText: "_" } } } dropped ? dropped.Right : null;
            }
        }

        // The calls of the statement `of` that were written by code that reads them itself, with no text of their own to
        // carry a mark: each is in the statement's own lines by its name, as often as it's called
        void CameByName(SyntaxNode of)
        {
            if (own == null)
                return;
            Dictionary<string, int> named = null;
            foreach (var node in of.DescendantNodesAndSelf(n => n == of || !(n is StatementSyntax)))
            {
                if (!(node is InvocationExpressionSyntax call) || came.Contains(call) || tried.Contains(call) || !(CalledName(call) is string name))
                    continue;
                named ??= new Dictionary<string, int>();
                if (!named.TryGetValue(name, out int left))
                {
                    string purr = name == "Instantiate" ? "Spawn" : name;
                    left = own.Sum(line => Calls(line, purr));
                    foreach (var other in of.DescendantNodesAndSelf(n => n == of || !(n is StatementSyntax)))
                        if (other is InvocationExpressionSyntax its && came.Contains(its) && CalledName(its) == name)
                            left--;
                }
                if (left > 0)
                    Came(call);
                named[name] = left - 1;
            }
        }

        // How often `line` calls `name`
        static int Calls(string line, string name)
        {
            int count = 0;
            for (int at = line.IndexOf(name, StringComparison.Ordinal); at >= 0; at = line.IndexOf(name, at + name.Length, StringComparison.Ordinal))
                if ((at == 0 || !char.IsLetterOrDigit(line[at - 1])) // (`Body_Next(`: a method's name after its class's)
                    && at + name.Length < line.Length && (line[at + name.Length] == '(' || line[at + name.Length] == '<'))
                    count++;
            return count;
        }

        // Marks each effect of the bodies written that came to nothing
        void EffectsLost()
        {
            if (owing.Count == 0 || diagnostics.Any(d => !d.IsHint))
                return;
            var lost = new List<SyntaxNode>();
            foreach (var body in owing)
            {
                model = ModelOf(body);
                foreach (var node in body.DescendantNodesAndSelf(n => !excused.Contains(n)))
                    if (IsEffect(node) && !came.Contains(node) && !excused.Contains(node) && !OnlyAsks(node))
                        lost.Add(node);
            }
            if (lost.Count == 0)
                return;
            Into("");
            foreach (var node in lost.OrderBy(n => n.SyntaxTree.FilePath, StringComparer.Ordinal).ThenBy(n => n.SpanStart))
                MarkLost(node, 0);
        }

        // ...of the engine's and .NET's own: those that look something up, or give what's there another way. The first are
        // how their names begin
        static readonly string[] LookUps = { "Find", "Get", "Intersect" };
        static readonly HashSet<string> Asking = new HashSet<string>
        {
            "ReadValue", "ScreenPointToRay", "ScreenToWorldPoint", "CompareTo", "Create", "ConvertAll", "Parallel", "Indexed", "For", "Load",
            "CastMotion", "CreateTimer", "Rewind2D", "Rewind3D",
        };

        // A call that does nothing but work out a value, so that it's the same whether it's made or not
        bool OnlyAsks(SyntaxNode node)
        {
            if (!(node is InvocationExpressionSyntax call))
                return false;
            if (!(model.GetSymbolInfo(call).Symbol is IMethodSymbol method))
                return true; // `nameof(...)`
            if (IsQuiet(method) || method.Name == "TryGetComponent")
                return true;
            // (one that fills what it's given does something)
            if (method.DeclaringSyntaxReferences.Length > 0 || method.Parameters.Any(p => p.RefKind != RefKind.None || p.Type is IArrayTypeSymbol))
                return false;
            return method.ContainingType?.ToDisplayString() == "System.Linq.Enumerable" || Asking.Contains(method.Name)
                || LookUps.Any(name => method.Name.StartsWith(name, StringComparison.Ordinal));
        }
    }
}
