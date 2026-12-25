// Reads through the World, once. purrc makes several equal calls of a pure function one,
// and nothing that takes the World is pure, so each read through a reference is a lookup of its own in the generated
// C: `target.transform.forward + target.transform.up` would go up the target's parents twice. Where one statement
// makes the same read more than once, the lowering makes it once, into a local written before the statement, as a
// careful person would. Only where nothing between the reads can change what they read: the statement's calls only
// read, it assigns nothing but at its top (whose value is worked out first), and one of the reads is sure to run
// (not behind `&&`, `||`, `??` or `?:`), so a statement never reads what it would not have.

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
        sealed class Gathered
        {
            public string Text, Wanted;
            public int Count;
            public bool Sure;
        }

        // The reads of the statement being lowered; null where none are gathered
        List<Gathered> gathering;
        SyntaxNode gatheringIn;

        // A read through the World as it is written into a statement: counted, and given back as it is.
        string ReadOnce(string text, SyntaxNode read, string wanted)
        {
            if (gathering == null || text == "default")
                return text;
            var known = gathering.FirstOrDefault(g => g.Text == text);
            if (known == null)
                gathering.Add(known = new Gathered { Text = text, Wanted = wanted });
            known.Count++;
            known.Sure |= SureToRun(read, gatheringIn);
            return text;
        }

        // Whether `read` runs whenever the statement it is in does.
        static bool SureToRun(SyntaxNode read, SyntaxNode within)
        {
            for (var at = read; at != null && at != within; at = at.Parent)
            {
                switch (at.Parent)
                {
                    case BinaryExpressionSyntax b when b.Right == at && (b.IsKind(SyntaxKind.LogicalAndExpression) || b.IsKind(SyntaxKind.LogicalOrExpression) || b.IsKind(SyntaxKind.CoalesceExpression)):
                    case ConditionalExpressionSyntax c when c.Condition != at:
                    case ConditionalAccessExpressionSyntax maybe when maybe.WhenNotNull == at:
                    case AnonymousFunctionExpressionSyntax _:
                    case SwitchExpressionArmSyntax _:
                        return false;
                }
            }
            return true;
        }

        // Whether nothing in a statement can change what it reads through the World: its calls only read, and it
        // assigns at its top alone.
        bool OnlyReads(SyntaxNode root)
        {
            foreach (var node in root.DescendantNodesAndSelf())
            {
                switch (node)
                {
                    // The statement's own assignment writes after all of it is read; one inside it may not
                    case AssignmentExpressionSyntax _:
                    case PrefixUnaryExpressionSyntax up when up.IsKind(SyntaxKind.PreIncrementExpression) || up.IsKind(SyntaxKind.PreDecrementExpression):
                    case PostfixUnaryExpressionSyntax down when down.IsKind(SyntaxKind.PostIncrementExpression) || down.IsKind(SyntaxKind.PostDecrementExpression):
                        if (node != root)
                            return false;
                        break;
                    case AwaitExpressionSyntax _:
                    case AnonymousFunctionExpressionSyntax _:
                        return false;
                    case ArgumentSyntax argument when !argument.RefKindKeyword.IsKind(SyntaxKind.None) && !argument.RefKindKeyword.IsKind(SyntaxKind.InKeyword):
                        return false;
                    case InvocationExpressionSyntax call:
                    {
                        if (!(model.GetSymbolInfo(call).Symbol is IMethodSymbol method))
                            return false;
                        if (IsQuiet(method))
                            break;
                        if (IsUnity(method.ContainingType) && method.ContainingType.Name == "Transform" && !TransformWrites.Contains(method.Name))
                            break;
                        // A log writes nothing the simulation reads
                        if (method.ContainingType.Name == "Debug" && method.Name.StartsWith("Log", StringComparison.Ordinal)
                            && (IsUnity(method.ContainingType) || IsApiSpace(method.ContainingType.ContainingNamespace)))
                            break;
                        // A method of the game's that changes nothing it is handed
                        var original = (method.ReducedFrom ?? method).OriginalDefinition;
                        if (original.DeclaringSyntaxReferences.Length == 0 || IsGenerated(original) || !(Known(original) is Facts callee))
                            return false;
                        if (callee.World == Access.Write || callee.Transform == Access.Write || callee.Self != null && callee.Self.Use == Access.Write
                            || callee.Components.Any(b => b.Use == Access.Write) || callee.Entity)
                            return false;
                        break;
                    }
                }
            }
            return true;
        }

        static bool NamePart(char c) => char.IsLetterOrDigit(c) || c == '_' || c == '.';

        // Where `text` is in `line` as an expression of its own: not the end of a longer name.
        static IEnumerable<int> Places(string line, string text)
        {
            for (int at = line.IndexOf(text, StringComparison.Ordinal); at >= 0; at = line.IndexOf(text, at + text.Length, StringComparison.Ordinal))
                if (at == 0 || !NamePart(line[at - 1]))
                    yield return at;
        }

        static string Named(string line, string text, string name)
        {
            var places = Places(line, text).ToList();
            for (int i = places.Count - 1; i >= 0; i--)
                line = line.Substring(0, places[i]) + name + line.Substring(places[i] + text.Length);
            return line;
        }

        // A statement's line as `lower` writes it, with what it reads more than once through the World read once:
        // `before` is given the lines that go before it. `root` is what is lowered: a statement's expression, a
        // declaration, an `if`'s condition.
        string Once(SyntaxNode root, List<string> before, Func<string> lower)
        {
            // What the statement puts before itself whatever its code is: a chain's loop (Lowerer.Linq.cs)
            var outerAhead = ahead;
            var outerIn = aheadIn;
            var outerMade = aheadMade;
            ahead = new List<string>();
            aheadMade = new HashSet<SyntaxNode>();
            aheadIn = root;
            try
            {
                return OnceRead(root, before, lower);
            }
            finally
            {
                before.AddRange(ahead);
                ahead = outerAhead;
                aheadIn = outerIn;
                aheadMade = outerMade;
            }
        }

        string OnceRead(SyntaxNode root, List<string> before, Func<string> lower)
        {
            if (code == null || gathering != null)
                return lower();
            gathering = new List<Gathered>();
            gatheringIn = root;
            keptFirst = new List<string>();
            string line;
            List<Gathered> read;
            try
            {
                line = lower();
            }
            finally
            {
                read = gathering;
                gathering = null;
                gatheringIn = null;
                // A chain's loop, and what may be missing and is kept before the statement (Lowerer.Maybe.cs)
                before.AddRange(ahead);
                ahead.Clear();
                before.AddRange(keptFirst);
                keptFirst = null;
            }
            if (line == null || read.Count == 0 || !OnlyReads(root))
                return line;
            // The longest first: a read made of another (the matrix of what a reference's field names) is named
            // before the one inside it
            foreach (var g in read.Where(g => g.Count > 1 && g.Sure).OrderByDescending(g => g.Text.Length))
            {
                if (Places(line, g.Text).Count() + before.Sum(b => Places(b, g.Text).Count()) < 2)
                    continue;
                string name = Fresh(g.Wanted);
                code.Taken.Add(name);
                // The statements around may read the same: they take this local over (Identity.Shared)
                sharedNames.Add(name);
                line = Named(line, g.Text, name);
                for (int i = 0; i < before.Count; i++)
                    before[i] = Named(before[i], g.Text, name);
                before.Insert(0, "var " + name + " = " + g.Text + ";");
            }
            // A test of a reference and the read it guards are one look (Identity.Tested)
            return TestedOnce(line, read);
        }
    }
}
