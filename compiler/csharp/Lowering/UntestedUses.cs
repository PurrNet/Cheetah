// The uses of a reference its developer didn't test (PCS0938), as purrc found them in the game's last build
// (compiler/src/untested.c): a line each of the file an IDE's analysis is handed
// (ScheduleHold.cs), `untested<TAB>file<TAB>method<TAB>its line<TAB>lines below it<TAB>mark<TAB>reference<TAB>message`,
// which purrc writes (`purr schedule --json`, `untested[].ide`). The code may have changed since: a use is said where its
// method still is as that build had it, from its first line to the use's, by a number for those lines (`mark`), whatever
// was typed above it. So it goes as soon as its test is written, and comes with the next build. The reference is said as
// the line writes it, which purrc has only in the Purr's words.

using System;
using System.Collections.Generic;
using System.Globalization;
using System.Linq;
using System.Text;
using System.Text.RegularExpressions;
using System.Threading;
using Microsoft.CodeAnalysis;
using Microsoft.CodeAnalysis.CSharp;
using Microsoft.CodeAnalysis.CSharp.Syntax;
using Microsoft.CodeAnalysis.Text;

namespace PurrNet.Cheetah.CSharp
{
    public sealed class UntestedUses
    {
        public const string Id = "PCS0938", Start = "untested\t";

        sealed class Use
        {
            public string File, Method, Name, Message;
            public int Line, Below; // The method's, from 1, and the use's from there
            public uint Mark;
        }

        readonly List<Use> uses = new List<Use>();

        public bool Any => uses.Count > 0;

        public static UntestedUses Read(IEnumerable<string> lines)
        {
            var read = new UntestedUses();
            foreach (var line in lines)
            {
                if (!line.StartsWith(Start, StringComparison.Ordinal))
                    continue;
                // (the link an agent got to, by the name it has in Godot: Lowerer.Touches.cs)
                var parts = line.TrimEnd('\r', '\n').Replace(".overLink.link", ".Owner").Split(new[] { '\t' }, 8);
                if (parts.Length == 8 && int.TryParse(parts[3], NumberStyles.None, CultureInfo.InvariantCulture, out int at)
                    && int.TryParse(parts[4], NumberStyles.None, CultureInfo.InvariantCulture, out int below)
                    && uint.TryParse(parts[5], NumberStyles.None, CultureInfo.InvariantCulture, out uint mark))
                    read.uses.Add(new Use { File = parts[1].Replace('\\', '/'), Method = parts[2], Line = at, Below = below, Mark = mark, Name = parts[6], Message = parts[7] });
            }
            return read;
        }

        // The hints of `trees`, each at its reference
        public IEnumerable<LoweringDiagnostic> In(IEnumerable<SyntaxTree> trees, CancellationToken cancel = default)
        {
            if (uses.Count == 0)
                yield break;
            var byFile = uses.ToLookup(u => u.File.Substring(u.File.LastIndexOf('/') + 1), StringComparer.OrdinalIgnoreCase);
            var said = new HashSet<(string, int, string)>();
            foreach (var tree in trees)
            {
                string path = (tree.FilePath ?? "").Replace('\\', '/');
                Lines lines = null;
                foreach (var use in byFile[path.Substring(path.LastIndexOf('/') + 1)])
                {
                    // (...nor one the build found by its path, or said it didn't: Lowerer.Godot.Shapes.cs)
                    if (!SameFile(path, use.File) || GodotPaths.Any(use.Name.Contains))
                        continue;
                    cancel.ThrowIfCancellationRequested();
                    lines ??= new Lines(tree.GetText(cancel));
                    int method = lines.Find(use);
                    if (method < 0 || !(At(tree.GetRoot(cancel), lines.Text, method + use.Below, use.Name, out bool named) is SyntaxNode at) || FoundByPath(at))
                        continue;
                    // (what Purr reads of a GameObject itself, its PurrAnimator, is asked of it in C#)
                    string of = null;
                    if (at.Parent is MemberAccessExpressionSyntax { Name: GenericNameSyntax { Identifier: { ValueText: "GetComponent" } } generic } && at.Parent.Parent is InvocationExpressionSyntax part
                        && !use.Message.Contains(" no object here"))
                        (at, of) = (part, generic.TypeArgumentList.Arguments.ToString());
                    string message = Fixed(use, at, named);
                    if (of != null)
                        message = Regex.Replace(message, @"(?<=' may have no )\S+(?= here\.)", of.Substring(of.LastIndexOf('.') + 1));
                    // (purrc has no words for an index that is the same as one before it)
                    if (!named || said.Add((path, method, at.ToString())))
                        yield return new LoweringDiagnostic(at.GetLocation(), Id, message);
                }
            }
        }

        // The fields of what a Godot build finds by its path, and a local a line got it into
        static readonly string[] GodotPaths = { "godot_ray_", "godot_shape_", "godot_obstacle_", "godot_region_", "godot_link_", "godot_tilemap_", "godot_node_", "godotReached.at_" };

        static bool FoundByPath(SyntaxNode at)
        {
            if (!(at is IdentifierNameSyntax { Identifier: { ValueText: string name } }))
                return false;
            var held = at.FirstAncestorOrSelf<MemberDeclarationSyntax>()?.DescendantNodes().OfType<VariableDeclaratorSyntax>().LastOrDefault(v => v.Identifier.ValueText == name && v.SpanStart < at.SpanStart);
            // (...or a field, by the class's _Ready)
            var value = held != null ? held.Initializer?.Value : at.FirstAncestorOrSelf<ClassDeclarationSyntax>()?.Members.OfType<MethodDeclarationSyntax>().Where(m => m.Identifier.ValueText == "_Ready")
                .SelectMany(m => m.DescendantNodes().OfType<AssignmentExpressionSyntax>()).FirstOrDefault(a => Bare(a.Left.ToString()) == name)?.Right;
            // (its type is said before it or after it too: `(RayCast3D)GetNode("Ground")`)
            string cast = "";
            for (; value is CastExpressionSyntax || value is ParenthesizedExpressionSyntax || value.IsKind(SyntaxKind.AsExpression); )
                (value, cast) = value is ParenthesizedExpressionSyntax inner ? (inner.Expression, cast) : value is CastExpressionSyntax to ? (to.Expression, "<" + to.Type + ">")
                    : (((BinaryExpressionSyntax)value).Left, "<" + ((BinaryExpressionSyntax)value).Right + ">");
            return value is InvocationExpressionSyntax { ArgumentList: { Arguments: { Count: 1 } given } } got && given[0].Expression is LiteralExpressionSyntax
                && Regex.IsMatch(got.Expression + cast, @"^(this\.)?GetNode<(Godot\.)?((RayCast|CollisionShape|NavigationObstacle|NavigationRegion|NavigationLink)[23]D|TileMapLayer)>$");
        }

        // A path a build named from the project's folder is the end of the whole one an IDE gives
        static bool SameFile(string path, string file) =>
            string.Equals(path, file, StringComparison.OrdinalIgnoreCase)
            || path.EndsWith("/" + file.TrimStart('.', '/'), StringComparison.OrdinalIgnoreCase) || file.EndsWith("/" + path.TrimStart('.', '/'), StringComparison.OrdinalIgnoreCase);

        // A file's lines as purrc marks them (compiler/src/schedule_text.c, lines_mark): FNV-1a of each with no space around it
        // and `\n` after it, in UTF-8
        sealed class Lines
        {
            public readonly SourceText Text;
            readonly byte[][] lines;

            public Lines(SourceText text)
            {
                Text = text;
                lines = text.Lines.Select(l => Encoding.UTF8.GetBytes(l.ToString().Trim(' ', '\t', '\r') + "\n")).ToArray();
            }

            // The first line, from 0, of the use's method, where its lines down to the use's have the mark: the one that
            // names it (a lambda's is no line that does) and is nearest to where the build had it. -1 for none
            public int Find(Use use)
            {
                int found = -1, far = int.MaxValue;
                for (int first = 0; first + use.Below < lines.Length; first++)
                {
                    int away = Math.Abs(first + 1 - use.Line) + (Text.Lines[first].ToString().Contains(use.Method) ? 0 : lines.Length);
                    if (away < far && Mark(first, first + use.Below) == use.Mark)
                        (found, far) = (first, away);
                }
                return found;
            }

            uint Mark(int from, int to)
            {
                uint mark = 2166136261u;
                for (int line = from; line <= to; line++)
                    foreach (byte b in lines[line])
                        mark = unchecked((mark ^ b) * 16777619u);
                return mark == 0 ? 1 : mark;
            }
        }

        // What names the reference in the statement at a line: the first there that reads as its name does. `named` is
        // whether one does: else it's the line's first expression, or the object a component is asked of
        static SyntaxNode At(SyntaxNode root, SourceText text, int line, string name, out bool named)
        {
            named = false;
            var span = text.Lines[line].Span;
            int start = span.Start;
            while (start < span.End && char.IsWhiteSpace(text[start]))
                start++;
            var token = root.FindToken(start);
            var whole = token.Parent?.AncestorsAndSelf().FirstOrDefault(n => n is StatementSyntax && !(n is BlockSyntax) || n is ArrowExpressionClauseSyntax || n is MemberDeclarationSyntax);
            if (whole == null)
                return null;
            var all = whole.DescendantNodesAndSelf().OfType<ExpressionSyntax>().Where(e => e.SpanStart >= start && !(e is TypeSyntax && !(e is SimpleNameSyntax))).ToList();
            var here = all.Where(e => e.SpanStart < span.End).Concat(all.Where(e => e.SpanStart >= span.End)).ToList();
            foreach (var written in Written(name))
            {
                var found = here.FirstOrDefault(e => written.IsMatch(Bare(e.ToString())));
                if (found != null)
                {
                    named = true;
                    return found;
                }
            }
            // (the one of two a line turns, `(raised ? up : down).SetActive(true)`, is a local the lowering named: Identity.Active)
            if (Regex.IsMatch(name, @"^turned\d*$") && here.OfType<MemberAccessExpressionSyntax>().FirstOrDefault(e => e.Name.Identifier.ValueText == "SetActive") is MemberAccessExpressionSyntax turns)
            {
                named = true;
                return turns.Expression;
            }
            var of = Regex.Match(name, @"^(.+)\.GetComponent<\w+>\(\)$");
            return of.Success && At(root, text, line, of.Groups[1].Value, out _) is SyntaxNode asked ? asked : here.FirstOrDefault() ?? (SyntaxNode)token.Parent;
        }

        // The ways C# may write what purrc names: as it does; with an array's Length for a Count; a local the lowering
        // gave another number (`u2`); an index purrc has no words for; a property, which Purr calls; and a static of the
        // code's own class
        static IEnumerable<Regex> Written(string name)
        {
            if (name.Length == 0)
                yield break;
            string text = Regex.Escape(Bare(name)).Replace("]", "\\]");
            Regex of(string pattern) => new Regex("^" + pattern + "$", RegexOptions.CultureInvariant);
            yield return of(text);
            string loose = Regex.Replace(text, @"(?<=[A-Za-z_])\d+(?![A-Za-z_])", @"\d*");
            loose = loose.Replace(@"\[\.\.\.\]", @"\[.+\]").Replace(@"\.Count", @"\.(Count|Length)");
            loose = Regex.Replace(loose, @"(?<!>)\\\(\\\)", @"(\(\))?");
            if (loose != text)
                yield return of(loose);
            int dot = loose.IndexOf(@"\.", StringComparison.Ordinal);
            if (dot > 0 && char.IsUpper(name[0]))
                yield return of(loose.Substring(dot + 2));
        }

        static string Bare(string text)
        {
            text = new string(text.Where(c => !char.IsWhiteSpace(c)).ToArray());
            text = text.StartsWith("this.", StringComparison.Ordinal) ? text.Substring(5) : text;
            return Regex.Replace(text, @"(^|\.)(transform|gameObject)\.", "$1");
        }

        // The message with the reference as the line writes it, and the test as the code there is to leave: Purr doesn't
        // tell a coroutine from an async method, nor an expression from a body
        static string Fixed(Use use, SyntaxNode at, bool named)
        {
            const string first = "Test it first: ", before = "Test it before this line.";
            string text = named ? string.Join(" ", at.ToString().Split(new[] { ' ', '\t', '\r', '\n' }, StringSplitOptions.RemoveEmptyEntries)) : use.Name;
            string message = use.Message;
            if (text != use.Name && message.StartsWith("'" + use.Name + "'", StringComparison.Ordinal))
                message = "'" + text + "'" + message.Substring(use.Name.Length + 2);
            // (an index purrc has no words for is one to write twice where working it out changes nothing)
            if (named && message.EndsWith(before, StringComparison.Ordinal) && !at.DescendantNodes().Any(n => n is InvocationExpressionSyntax || n is AssignmentExpressionSyntax
                || n is PostfixUnaryExpressionSyntax post && !post.IsKind(SyntaxKind.SuppressNullableWarningExpression) || n.IsKind(SyntaxKind.PreIncrementExpression) || n.IsKind(SyntaxKind.PreDecrementExpression)))
                message = message.Substring(0, message.Length - before.Length) + first + "if (" + text + " == null) return;";
            int from = message.LastIndexOf(first, StringComparison.Ordinal);
            if (from < 0)
                return message;
            string start = message.Substring(0, from + first.Length), has = Regex.Match(message.Substring(from), @"!?world\.Has<[^>]*>\(").Value.TrimStart('!');
            string there = has.Length > 0 ? has + text + ")" : text + " != null", gone = has.Length > 0 ? "!" + has + text + ")" : text + " == null";
            // (a constructor only sets fields, so its value is one or the other)
            if (at.FirstAncestorOrSelf<MemberDeclarationSyntax>() is ConstructorDeclarationSyntax)
                return start + there + " ? ... : ...";
            return at.FirstAncestorOrSelf<SyntaxNode>(n => n is AnonymousFunctionExpressionSyntax || n is StatementSyntax || n is MemberDeclarationSyntax) is LambdaExpressionSyntax lambda
                && lambda.Body is ExpressionSyntax gives && !(gives is InvocationExpressionSyntax || gives is AssignmentExpressionSyntax || gives is PostfixUnaryExpressionSyntax)
                ? start + there + " && ..." : start + "if (" + gone + ") " + LeaveAt(at) + ";";
        }

        // What the test does where it's missing: `continue` in a loop's body, `return` (with a value where the method gives
        // one) in a method's
        static string LeaveAt(SyntaxNode at)
        {
            for (var node = at; node != null; node = node.Parent)
                switch (node)
                {
                    case CommonForEachStatementSyntax _:
                    case ForStatementSyntax _:
                    case WhileStatementSyntax _:
                    case DoStatementSyntax _:
                        return "continue";
                    case AnonymousFunctionExpressionSyntax _:
                        return "return";
                    case LocalFunctionStatementSyntax local:
                        return Leave(local.ReturnType);
                    case MethodDeclarationSyntax method:
                        return Leave(method.ReturnType);
                    case MemberDeclarationSyntax _:
                        return "return default";
                }
            return "return";
        }

        static string Leave(TypeSyntax gives)
        {
            string type = gives.ToString();
            return type == "void" || type == "Task" || type == "ValueTask" || type == "Awaitable" || type == "UniTask" ? "return"
                : type == "IEnumerator" || type.EndsWith(".IEnumerator", StringComparison.Ordinal) ? "yield break" : "return default";
        }
    }
}
