// No line is lost: a statement of simulated code ends as Purr, as an error, or as nothing for a reason said here
// (Because, LeftOut). One that ends as none of them is marked `//purr:lost`, which purrc makes an error of at its line, for
// every front end (PUR0001). Where there is an error already, no Purr is written, and the marks go with it.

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
        const string Lost = "//purr:lost";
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
        // Its own lines so far, without those of the statements in it (Lowerer.Lost.Effects.cs)
        List<string> own;

        // What the body being written had written of it, and what it left out for a reason
        HashSet<SyntaxNode> reached = new HashSet<SyntaxNode>(), outside = new HashSet<SyntaxNode>();

        readonly List<KeyValuePair<Location, string>> nothing = new List<KeyValuePair<Location, string>>();

        // Writes `node` by `write`, and holds it to the rule
        void Told(SyntaxNode node, int depth, Action write)
        {
            int had = wrote, around = nested;
            var (outer, said, lines) = (telling, because, own);
            reached.Add(node);
            (telling, because, nested, own) = (node, false, 0, null);
            var whose = WhoseFirst(node, depth); // (Lowerer.Lost.Order.cs)
            write();
            if (whose != null)
                chainKept.Remove(whose);
            if (wrote - had > nested)
                CameWith(node);
            else if (!because)
                MarkLost(node, depth);
            CameByName(node);
            (telling, because, nested, own) = (outer, said, around + wrote - had, lines);
        }

        // ...and several statements of a list from `i`, where `write` writes them as one thing: it gives how many, 0 for none
        int Together(IReadOnlyList<StatementSyntax> statements, int i, int depth, Func<int> write)
        {
            int had = wrote, around = nested;
            var (outer, said, lines) = (telling, because, own);
            (telling, because, own) = (statements[i], false, null);
            int written = write();
            if (written > 0)
            {
                if (wrote == had && !because)
                    MarkLost(statements[i], depth);
                nested = around + wrote - had;
                CameWith(statements[i]);
                reached.Add(statements[i]);
                for (int more = i + 1; more < i + written; more++)
                    WithTheLast(statements[more]);
                for (int each = i; each < i + written; each++)
                    CameByName(statements[each]);
            }
            (telling, because, own) = (outer, said, lines);
            return written;
        }

        // A line before or after a statement's own: with it alone the statement is lost all the same, and so is the one around it
        void Beside(int depth, string text)
        {
            var lines = own;
            own = null;
            Line(depth, text);
            own = lines;
            nested++;
        }

        // (what is in it is lost with it, and isn't said again)
        void MarkLost(SyntaxNode node, int depth)
        {
            excused.Add(node);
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
            CameWith(telling);
            if (whole)
            {
                outside.Add(telling);
                excused.Add(telling);
            }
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
            excused.Add(node);
            nothing.Add(new KeyValuePair<Location, string>(node.GetLocation(), why));
        }

        // A statement whose own effect is in the lines of the one before it. What its values do is still to come
        void WithTheLast(StatementSyntax statement)
        {
            foreach (var each in statement.DescendantNodesAndSelf().OfType<StatementSyntax>())
                CameWith(each);
            if (reached.Contains(statement) || !outside.Add(statement))
                return;
            nothing.Add(new KeyValuePair<Location, string>(statement.GetLocation(), "it's written with the line before it"));
        }

        // Writes the body `of` by `write`, then marks each statement of it that nothing came to
        void WholeBody(SyntaxNode of, int depth, Action write)
        {
            owing.Add(of);
            var (had, left) = (reached, outside);
            (reached, outside) = (new HashSet<SyntaxNode>(), new HashSet<SyntaxNode>());
            int from = output.Length;
            write();
            SayRead(of, depth, from); // (Lowerer.ReadAs.LeftOut.cs)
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
