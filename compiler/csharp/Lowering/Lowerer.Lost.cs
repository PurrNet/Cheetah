// No line is lost: a statement of simulated code ends as Purr, as an error, or as nothing for a reason said here
// (Because, LeftOut). One that ends as none of them is marked `//lost`, which purrc makes an error of at its line, for
// every front end (PUR0001). Where there is an error already, no Purr is written, and the marks go with it.

using System;
using System.Collections.Generic;
using Microsoft.CodeAnalysis;
using Microsoft.CodeAnalysis.CSharp;
using Microsoft.CodeAnalysis.CSharp.Syntax;

namespace PurrNet.Cheetah.CSharp
{
    public sealed partial class Lowerer
    {
        const string Lost = "//lost";
        const string AnotherName = "it's another name for what the match already has";
        const string InItsSpawn = "it's in the Spawn, which is written where the node goes into the match";
        const string KeepsRoom = "the match keeps room for what it holds by itself";

        // Lines with something on them, written so far (Line)
        int wrote;
        // ...and how many of them the statements inside the one being written wrote, which aren't its own
        int nested;
        // The statement being written, and whether why it writes no line was said
        SyntaxNode telling;
        bool because;

        // What the body being written had written of it, and what it left out for a reason
        HashSet<SyntaxNode> reached = new HashSet<SyntaxNode>(), outside = new HashSet<SyntaxNode>();

        readonly List<KeyValuePair<Location, string>> nothing = new List<KeyValuePair<Location, string>>();

        // Writes `node` by `write`, and holds it to the rule
        void Told(SyntaxNode node, int depth, Action write)
        {
            int had = wrote, around = nested;
            var (outer, said) = (telling, because);
            reached.Add(node);
            (telling, because, nested) = (node, false, 0);
            write();
            if (wrote - had <= nested && !because)
                MarkLost(node, depth);
            (telling, because, nested) = (outer, said, around + wrote - had);
        }

        // ...and several statements of a list from `i`, where `write` writes them as one thing: it gives how many, 0 for none
        int Together(IReadOnlyList<StatementSyntax> statements, int i, int depth, Func<int> write)
        {
            int had = wrote, around = nested;
            var (outer, said) = (telling, because);
            (telling, because) = (statements[i], false);
            int written = write();
            if (written > 0)
            {
                if (wrote == had && !because)
                    MarkLost(statements[i], depth);
                nested = around + wrote - had;
                reached.Add(statements[i]);
                for (int more = i + 1; more < i + written; more++)
                    LeftOut(statements[more], "it's written with the line before it");
            }
            (telling, because) = (outer, said);
            return written;
        }

        void MarkLost(SyntaxNode node, int depth)
        {
            From(node);
            Line(depth, Lost);
        }

        // The statement being written gives no line of its own, and this is why. `whole`: nor does anything in it
        void Because(string why, bool whole = false)
        {
            because = true;
            if (telling == null)
                return;
            nothing.Add(new KeyValuePair<Location, string>(telling.GetLocation(), why));
            if (whole)
                outside.Add(telling);
        }

        // ...for those that end as it is said: `return Nothing(...)`
        bool Nothing(string why, bool whole = false)
        {
            Because(why, whole);
            return true;
        }

        // `node`, which isn't written, and why
        void LeftOut(SyntaxNode node, string why)
        {
            if (reached.Contains(node) || !outside.Add(node))
                return;
            nothing.Add(new KeyValuePair<Location, string>(node.GetLocation(), why));
        }

        // Writes the body `of` by `write`, then marks each statement of it that nothing came to
        void WholeBody(SyntaxNode of, int depth, Action write)
        {
            var (had, left) = (reached, outside);
            (reached, outside) = (new HashSet<SyntaxNode>(), new HashSet<SyntaxNode>());
            write();
            NeverReached(of, depth);
            (reached, outside) = (had, left);
        }

        void NeverReached(SyntaxNode node, int depth)
        {
            foreach (var child in node.ChildNodes())
            {
                if (outside.Contains(child))
                    continue;
                // A function in it is written on its own, but where its lines are part of this one's
                if ((child is AnonymousFunctionExpressionSyntax || child is LocalFunctionStatementSyntax) && !ReachedIn(child))
                    continue;
                if (child is StatementSyntax && !(child is BlockSyntax) && !(child is LocalFunctionStatementSyntax) && !reached.Contains(child))
                    MarkLost(child, depth);
                else
                    NeverReached(child, depth);
            }
        }

        // The C# of each line marked lost, which purrc makes an error of: the front end's own tests have none
        public static IEnumerable<Location> LostLines(LoweringResult result)
        {
            int number = 0;
            foreach (var line in result.Purr.Split('\n'))
            {
                number++;
                if (line.Trim() == Lost)
                    yield return result.SourceOf(number);
            }
        }

        bool ReachedIn(SyntaxNode function)
        {
            var body = function is AnonymousFunctionExpressionSyntax lambda ? lambda.Block : ((LocalFunctionStatementSyntax)function).Body;
            if (body != null)
                foreach (var s in body.Statements)
                    if (reached.Contains(s))
                        return true;
            return false;
        }
    }
}
