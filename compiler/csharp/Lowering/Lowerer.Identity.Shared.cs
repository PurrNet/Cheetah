// Reads of a reference, once, over the statements of a block. `target.health` is `world.Get<Enemy>(target).health`,
// a lookup of the entity and a copy of its component each time it is written: a method that reads three fields of
// one reference in three lines would look it up three times. Lowerer.Identity.Once.cs makes the reads of one
// statement one; this makes the reads of several statements one, into a local written before the first of them, as
// a person writing Purr would (`var target = world.Get<Enemy>(tower.target);`).
//
// Only where nothing between the reads can change what they read. A block's statements are gone through in order,
// and a read is shared from the first statement in which it is sure to run (so nothing is read that would not have
// been) to the last statement before something that could change it:
//   - a statement that is no declaration, no assignment, no `return`, no `break` or `continue` and no `if` made of
//     those (a loop, a `switch`, a call that takes a block), or whose calls are not all ones that only work a value
//     out (Lowerer.Identity.Once.cs, OnlyReads), or that changes another entity (an Edit, a Spawn's lines, a
//     Transform's statements): after it every read is made again;
//   - an assignment to a field of a component of the read's own type (the code's own, where the reference may be
//     the code's own entity): after it the reads of that type are made again, but those of the tick's start;
//   - an assignment to what says which entity is read (`target = target.next;`, `cursor++` for `marked[cursor]`):
//     after it the reads that name it are made again.
// What an `if` holds counts as the `if`'s.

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
        // A read through the World as a statement wrote it
        sealed class Noted
        {
            public string Text, Wanted;
            public int Step;
            public bool Sure;
            // What it reads: a component of this type, or a Transform; `Before` as the tick started
            public ITypeSymbol Type;
            public bool Transform, Before;
        }

        // One statement of a block
        sealed class Step
        {
            // Its lines, [First, Last) of the block's
            public int First, Last;
            public StatementSyntax Syntax;
            // Nothing in it changes what a read through the World reads, but what it assigns
            public bool Quiet;
            // An `if`: what it assigns, it assigns somewhere inside it
            public bool Compound;
            // What it assigns: everything, or the components of these types (null: a Transform) and what has these names
            public bool ChangesAll;
            public readonly List<ITypeSymbol> Types = new List<ITypeSymbol>();
            public readonly List<string> Names = new List<string>();
        }

        // The statements of one block as they are lowered
        sealed class Region
        {
            public List<Captured> Lines;
            public int Depth;
            public readonly List<Step> Steps = new List<Step>();
            public readonly List<Noted> Reads = new List<Noted>();
            public Step Current;
        }

        // The blocks being lowered, the innermost last
        readonly List<Region> regions = new List<Region>();
        // A method's lines, held until its reads are settled, where no Edit's block holds them (Lowerer.Line)
        List<Captured> kept;
        // The locals written for reads that are shared: `var target = world.Get<Enemy>(tower.target);`
        readonly HashSet<string> sharedNames = new HashSet<string>(StringComparer.Ordinal);

        // A read of a component through the World, as it is written: noted for the statement (Identity.Once) and for
        // the blocks it is in.
        string Shared(string text, SyntaxNode at, Held held)
        {
            if (code == null || text == "default")
                return text;
            string wanted = ReadName(held);
            // What the read is of, for a test of the same that stands before it (Identity.Tested)
            Look(text, held, wanted);
            foreach (var region in regions)
            {
                if (region.Current == null || !region.Current.Quiet)
                    continue;
                region.Reads.Add(new Noted
                {
                    Text = text, Wanted = wanted, Step = region.Steps.Count - 1, Sure = SureIn(at, region.Current.Syntax),
                    Type = held.Transform ? null : held.Type, Transform = held.Transform, Before = held.Previous,
                });
            }
            return ReadOnce(text, at, wanted);
        }

        // A read of a place in the world's space (what is above an entity, its matrix, its Transform, and what is
        // worked out of them): it is changed by what changes a Transform, the code's own entity's among them, since
        // the entity read may be under it.
        string SharedPlace(string text, SyntaxNode at, string wanted)
        {
            if (code == null || text == "default")
                return text;
            foreach (var region in regions)
            {
                if (region.Current == null || !region.Current.Quiet)
                    continue;
                region.Reads.Add(new Noted { Text = text, Wanted = wanted, Step = region.Steps.Count - 1, Sure = SureIn(at, region.Current.Syntax), Transform = true });
            }
            return ReadOnce(text, at, wanted);
        }

        // The local a shared read is kept in: the reference's own name where that is free (`target`), then the
        // component's (`enemy`), as an Edit's block names it; with `Before` for the tick's start.
        string ReadName(Held held)
        {
            string type = held.Transform ? "Transform" : PhysicsName(held.Type);
            string camel = char.ToLowerInvariant(type[0]) + type.Substring(1);
            string last = held.Variable == null && Strip(held.Entity) is ExpressionSyntax named && (named is IdentifierNameSyntax || named is MemberAccessExpressionSyntax) ? LastName(named) : null;
            string end = held.Previous ? "Before" : "";
            if (held.Transform)
                return (last ?? "other") + "Transform" + end;
            if (last != null && !(model.GetSymbolInfo(Strip(held.Entity)).Symbol is ILocalSymbol) && !(model.GetSymbolInfo(Strip(held.Entity)).Symbol is IParameterSymbol)
                && Same(model.GetTypeInfo(Strip(held.Entity)).Type, held.Type) && Fresh(last + end) == last + end)
                return last + end;
            return camel + end;
        }

        // Whether `read` runs whenever the statement `within` does: not behind `&&`, `||`, `??`, in an arm of `?:`
        // or of a `switch` expression, in a lambda, or in what an `if` holds.
        static bool SureIn(SyntaxNode read, SyntaxNode within)
        {
            for (var at = read; at != null; at = at.Parent)
            {
                if (at == within)
                    return true;
                switch (at.Parent)
                {
                    case BinaryExpressionSyntax b when b.Right == at && (b.IsKind(SyntaxKind.LogicalAndExpression) || b.IsKind(SyntaxKind.LogicalOrExpression) || b.IsKind(SyntaxKind.CoalesceExpression)):
                    case ConditionalExpressionSyntax c when c.Condition != at:
                    case ConditionalAccessExpressionSyntax maybe when maybe.WhenNotNull == at:
                    case AnonymousFunctionExpressionSyntax _:
                    case SwitchExpressionArmSyntax _:
                    case IfStatementSyntax i when i.Condition != at:
                    case ElseClauseSyntax _:
                        return false;
                }
            }
            return false;
        }

        // Whether nothing in a statement changes what a read through the World reads, but what it assigns at its
        // top (which Changes notes as it is lowered).
        bool QuietStatement(StatementSyntax s)
        {
            switch (s)
            {
                case ExpressionStatementSyntax e:
                    return !IsBlockCall(e.Expression) && !IsIdentityStatement(e.Expression) && !IsReferenceWrite(e.Expression) && OnlyReads(e.Expression);
                case LocalDeclarationStatementSyntax d:
                    return !d.UsingKeyword.IsKind(SyntaxKind.UsingKeyword) && OnlyReads(d.Declaration);
                case ReturnStatementSyntax r:
                    return r.Expression == null || OnlyReads(r.Expression);
                case IfStatementSyntax i:
                    return !(Strip(i.Condition) is AssignmentExpressionSyntax) && OnlyReads(i.Condition) && QuietInside(i.Statement) && (i.Else == null || QuietInside(i.Else.Statement));
                case BreakStatementSyntax _:
                case ContinueStatementSyntax _:
                case EmptyStatementSyntax _:
                    return true;
            }
            return false;
        }

        bool QuietInside(StatementSyntax s) => s is BlockSyntax block ? block.Statements.All(QuietStatement) : QuietStatement(s);

        // An assignment as it is lowered: `text` is what it assigns to, as Purr has it; null where the lowering
        // writes it its own way (a Transform's members), which is taken to change anything.
        void Changes(ExpressionSyntax target, string text)
        {
            if (regions.Count == 0)
                return;
            // A property with code is set by its `set`, which may write any field of its component, one that says
            // which entity is read among them (`Index = 2;` for `marked[cursor]`): taken to change anything
            if (text != null && HasCode(model.GetSymbolInfo(Strip(target)).Symbol))
                text = null;
            var types = new List<ITypeSymbol>();
            bool transform = false;
            // The components the assigned field is of: each thing it is a member of, from the field outwards
            for (var e = Strip(target); e != null;)
            {
                var of = e is MemberAccessExpressionSyntax m ? m.Expression : e is ElementAccessExpressionSyntax x ? x.Expression : null;
                if (of == null || of is ThisExpressionSyntax || of is BaseExpressionSyntax)
                {
                    // A field of the code's own class, written with no `this.` or with it
                    var symbol = model.GetSymbolInfo(e).Symbol;
                    if ((symbol is IFieldSymbol || symbol is IPropertySymbol) && symbol.ContainingType is ITypeSymbol own && (IsIdentity(own) || IsComponent(own)))
                        types.Add(own);
                    break;
                }
                var type = model.GetTypeInfo(of).Type;
                if (type is INamedTypeSymbol unity && IsUnity(unity) && (type.Name == "Transform" || type.Name == "GameObject"))
                    transform = true;
                else if (type != null && (IsIdentity(type) || IsComponent(type)))
                    types.Add(type);
                e = Strip(of);
            }
            string name = text;
            if (name != null)
            {
                int cut = name.IndexOfAny(new[] { '[', '(' });
                if (cut >= 0)
                    name = name.Substring(0, cut);
                name = name.Trim();
                if (cut < 0)
                    name = WithoutParts(target, name);
            }
            foreach (var region in regions)
            {
                var step = region.Current;
                if (step == null || !step.Quiet)
                    continue;
                if (string.IsNullOrEmpty(name))
                    step.ChangesAll = true;
                else
                    step.Names.Add(name);
                step.Types.AddRange(types);
                if (transform)
                    step.Types.Add(null);
            }
        }

        // What an assignment to a part of a value changes is the value: `tower.aim.x` is `tower.aim`, which
        // `tower.aim.xy` and `Math.Length(tower.aim)` read too, and `tower.pair.left` is `tower.pair`, which
        // `tower.pair.Sum` reads. Decided by what the member is a member of (a vector of Unity's, a struct of the
        // game's), never by its letters: a field of the class named `a`, `b`, `bag` or `raw` is a field. Null where
        // the Purr does not end in the member as the C# names it (the lowering wrote it its own way), which is
        // taken to change anything.
        string WithoutParts(ExpressionSyntax target, string name)
        {
            for (var e = Strip(target); e is MemberAccessExpressionSyntax m; e = Strip(m.Expression))
            {
                var of = model.GetTypeInfo(m.Expression).Type;
                if (of == null || !of.IsValueType || IsIdentity(of) || IsComponent(of) || of.TypeKind == TypeKind.Enum)
                    break;
                int dot = name.LastIndexOf('.');
                if (dot <= 0)
                    break;
                // A part of Unity's own value has the lowering's name for it (a color's `r` is its `x`); a field
                // of the game's struct has its own
                if (!(of is INamedTypeSymbol unity && IsUnity(unity)) && name.Substring(dot + 1) != m.Name.Identifier.Text)
                    return null;
                name = name.Substring(0, dot);
            }
            return name;
        }

        static bool NameStart(char c) => char.IsLetterOrDigit(c) || c == '_';

        // Where `name` is in `text` as a name of its own: `tower.target` in `tower.target.x` and `(tower.target)`,
        // not in `tower.targets` or `other.tower.target`.
        static IEnumerable<int> NamePlaces(string text, string name)
        {
            for (int at = text.IndexOf(name, StringComparison.Ordinal); at >= 0; at = text.IndexOf(name, at + 1, StringComparison.Ordinal))
                if ((at == 0 || !NamePart(text[at - 1])) && (at + name.Length == text.Length || !NameStart(text[at + name.Length])))
                    yield return at;
        }

        static string Renamed(string text, string from, string to)
        {
            var places = NamePlaces(text, from).ToList();
            for (int i = places.Count - 1; i >= 0; i--)
                text = text.Substring(0, places[i]) + to + text.Substring(places[i] + from.Length);
            return text;
        }

        // Whether `text` takes what an assignment to `name` changes: the name itself (`tower.target` in
        // `tower.target.x`), or what it is a part of, taken whole (`tower` in `Tower_Current(tower)`, for an assignment
        // to `tower.cursor`: the called method may read it). A part of a value was made the value where the
        // assignment was noted (WithoutParts).
        static bool Takes(string text, string name)
        {
            if (NamePlaces(text, name).Any())
                return true;
            for (int dot = name.LastIndexOf('.'); dot > 0; dot = name.LastIndexOf('.', dot - 1))
            {
                string whole = name.Substring(0, dot);
                foreach (int at in NamePlaces(text, whole))
                    if (at + whole.Length == text.Length || text[at + whole.Length] != '.')
                        return true;
            }
            return false;
        }

        // The functions called so far that are given something, by the names they are called by (Identity.Given, `Called`)
        readonly HashSet<string> calledGiven = new HashSet<string>(StringComparer.Ordinal);

        bool CallsGiven(string text)
        {
            for (int open = text.IndexOf('('); open >= 0; open = text.IndexOf('(', open + 1))
            {
                int start = open;
                while (start > 0 && NameStart(text[start - 1]))
                    start--;
                if (start < open && calledGiven.Contains(text.Substring(start, open - start)))
                    return true;
            }
            return false;
        }

        // Whether what a statement assigns can change what `read` reads
        bool ChangedBy(Step step, Noted read)
        {
            if (step.ChangesAll)
                return true;
            if (step.Names.Any(name => Takes(read.Text, name)))
                return true;
            // A call in it says nothing of what its function reads (`Tower_Current()`): any component's field, or what a
            // static holds, may be that
            if ((step.Types.Count > 0 || step.Names.Any(name => name.Contains("."))) && CallsGiven(read.Text))
                return true;
            // The tick's start is not changed by anything
            if (read.Before)
                return false;
            return step.Types.Any(type => type == null ? read.Transform : !read.Transform && Same(type, read.Type));
        }

        // ---- A block's statements ----

        Region OpenRegion(int depth)
        {
            var region = new Region { Lines = capture ?? kept, Depth = depth };
            regions.Add(region);
            return region;
        }

        Step OpenStep(Region region, StatementSyntax s, bool quiet)
        {
            var step = new Step { First = region.Lines.Count, Last = region.Lines.Count, Syntax = s, Quiet = quiet, Compound = s is IfStatementSyntax };
            region.Steps.Add(step);
            region.Current = step;
            return step;
        }

        void CloseStep(Region region, Step step)
        {
            // Lines written elsewhere (an Edit's block that another list holds) are no part of it
            step.Last = Math.Max(step.First, region.Lines.Count);
            region.Current = null;
        }

        // The block is lowered: its reads are settled, each run of statements that change nothing on its own.
        void CloseRegion(Region region)
        {
            regions.Remove(region);
            var steps = region.Steps;
            for (int a = 0; a < steps.Count;)
            {
                if (!steps[a].Quiet)
                {
                    a++;
                    continue;
                }
                int b = a;
                while (b + 1 < steps.Count && steps[b + 1].Quiet)
                    b++;
                foreach (var text in region.Reads.Where(r => r.Step >= a && r.Step <= b).Select(r => r.Text).Distinct().OrderByDescending(t => t.Length).ToList())
                    Settle(region, text, a, b);
                a = b + 1;
            }
        }

        int PlacesIn(Region region, Step step, string text)
        {
            int count = 0;
            for (int i = step.First; i < step.Last && i < region.Lines.Count; i++)
                count += Places(region.Lines[i].Text, text).Count();
            return count;
        }

        void Settle(Region region, string text, int a, int b)
        {
            var read = region.Reads.First(r => r.Text == text);
            int from = -1, count = 0;
            for (int i = a; i <= b; i++)
            {
                var step = region.Steps[i];
                bool changed = ChangedBy(step, read);
                // What an `if` assigns, it may assign before what it reads: its reads are its own
                if (changed && step.Compound)
                {
                    Share(region, read, from, i - 1, count);
                    from = -1;
                    count = 0;
                    continue;
                }
                int places = PlacesIn(region, step, text);
                if (from >= 0)
                    count += places;
                else if (places > 0 && region.Reads.Any(r => r.Text == text && r.Step == i && r.Sure))
                {
                    from = i;
                    count = places;
                }
                // A statement's own assignment is made after all it reads
                if (changed)
                {
                    Share(region, read, from, i, count);
                    from = -1;
                    count = 0;
                }
            }
            Share(region, read, from, b, count);
        }

        // Whether a line from `first` on is an Edit whose block has its component under this name.
        static bool EditedAs(List<Captured> lines, int first, string name)
        {
            string end = ", " + name + ")";
            // A helper can edit several components together. Only the last binding ends the line.
            string middle = end + ", ";
            for (int i = first; i < lines.Count; i++)
                if (lines[i].Text.Contains(".Edit<") && (lines[i].Text.EndsWith(end, StringComparison.Ordinal) || lines[i].Text.Contains(middle)))
                    return true;
            return false;
        }

        // The read is written once, before statement `from`, for the statements from it to `to`.
        void Share(Region region, Noted read, int from, int to, int count)
        {
            if (from < 0 || to < from || count < 2)
                return;
            var lines = region.Lines;
            var steps = region.Steps;
            int first = steps[from].First, last = steps[to].Last;
            // A statement or a block inside that already has it in a local of its own gives that local up
            string end = " = " + read.Text + ";";
            var inside = new List<KeyValuePair<int, string>>();
            for (int i = first; i < last; i++)
            {
                string line = lines[i].Text;
                if (line.StartsWith("var ", StringComparison.Ordinal) && line.EndsWith(end, StringComparison.Ordinal)
                    && line.Length > 4 + end.Length && sharedNames.Contains(line.Substring(4, line.Length - 4 - end.Length)))
                    inside.Add(new KeyValuePair<int, string>(i, line.Substring(4, line.Length - 4 - end.Length)));
            }
            // The local is written in front of lines that are written already, and an Edit among them took its
            // block's name while this one was free (`a = next.x; b = next.y; next.x = 0;`, both the reference's own
            // name): purrc takes an Edit's name for a new one, so the local is given another
            string name = inside.Count > 0 ? inside[0].Value : Fresh(read.Wanted);
            for (int n = 2; inside.Count == 0 && (Fresh(name) != name || EditedAs(lines, first, name)); n++)
                name = read.Wanted + n;
            code.Taken.Add(name);
            sharedNames.Add(name);
            for (int k = inside.Count - 1; k >= 0; k--)
            {
                int at = inside[k].Key;
                lines.RemoveAt(at);
                last--;
                foreach (var step in steps)
                {
                    if (step.First > at) step.First--;
                    if (step.Last > at) step.Last--;
                }
            }
            for (int i = first; i < last; i++)
            {
                string line = Named(lines[i].Text, read.Text, name);
                foreach (var other in inside)
                    if (other.Value != name)
                        line = Renamed(line, other.Value, name);
                lines[i].Text = line;
            }
            lines.Insert(first, new Captured { Depth = region.Depth, Text = "var " + name + " = " + read.Text + ";", Here = steps[from].Syntax.GetLocation() });
            steps[from].Last++;
            for (int i = from + 1; i < steps.Count; i++)
            {
                steps[i].First++;
                steps[i].Last++;
            }
        }
    }
}
