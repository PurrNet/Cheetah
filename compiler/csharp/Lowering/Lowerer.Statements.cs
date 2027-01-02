// Statements, calls that take a block (a lambda as the last argument), and the collections rules: a C# program
// means what C# says, or doesn't compile.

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
        // Inside a list's Sort comparison, which C# writes as a number (negative: before) and Purr as a bool.
        bool sortComparison;

        void Statement(StatementSyntax s, int depth) => Told(s, depth, () => Written(s, depth)); // (Lowerer.Lost.cs)

        void Written(StatementSyntax s, int depth)
        {
            From(s);
            // A line of a scene that is being made, in a branch of one line (Godot.Nodes)
            if (GodotSpawnLine(s, depth))
                return;
            // The contacts a touch's handler reads, asked before the first statement that reads them (Lowerer.Touches.cs)
            TouchedAsk(s, depth);
            // A get-or-add form's `map[key] = list;`: the slot is the list already (Lowerer.Collections.Slots.cs)
            if (slotted.Contains(s))
            {
                Because("what it keeps was made in its place");
                return;
            }
            if (slotGiven.TryGetValue(s, out var slot))
            {
                Line(depth, borrows[slot.Local] + " = " + Expression(slot.Made) + ";");
                // (`rows[key] = row = new List<int>();`: the one line is both)
                for (var set = (s as ExpressionStatementSyntax)?.Expression as AssignmentExpressionSyntax; set != null; set = Strip(set.Right) as AssignmentExpressionSyntax)
                    Came(set);
                return;
            }
            // A shown line is no statement of the simulation's: its run's send, or nothing (Identity.Shown)
            if (ShownStatement(s, depth))
                return;
            // A local that names one of a list's elements or none, given one (Lowerer.Data.Found.cs)
            if (AnyData() && FoundStatement(s, depth))
                return;
            // ...and a line the Inspector decides is written both ways, the shown line's send and the simulation's own (Identity.Effects)
            if (EitherStatement(s, depth))
                return;
            // ...and a raise of an event the simulation's code subscribes to that is no shown line (Identity.Events)
            if (RaiseStatement(s, depth))
                return;
            // A class adding itself to its registry or removing itself, and a counted loop's name for its row, are
            // no statements of the simulation's (Identity.Statics); nor is a stop by a name that stops nothing (Identity.Stops)
            if (code != null && (registryAliases.Contains(s) || registries.Count > 0 && IsRegistryKeeping(s)))
            {
                Because("the match knows its objects by itself");
                return;
            }
            // `DontDestroyOnLoad(gameObject);`: the entity leaves its scene (Identity.Statics)
            if (s is ExpressionStatementSyntax keep && KeepsAcrossScenes(keep.Expression, depth))
                return;
            // A local that names one of the Input System's devices, and a test that a keyboard is there (Identity.Input)
            if (DevicesStatement(s))
                return;
            // A scene's load kept for its wait, and what's set of a load (Identity.Scenes)
            if (code != null && SceneStatement(s, depth))
                return;
            // A search of the scene the statement keeps whole: the loop it is, then the statement (Identity.Tags)
            if (SearchStatement(s, depth))
                return;
            // `transform.SetAsLastSibling();`: its parent read, then given again (Identity.Names)
            if (LastSiblingStatement(s, depth))
                return;
            // What changes a list's element in a way Purr makes of the whole element: the element taken out, changed
            // and put back (Lowerer.Data.Changed.cs)
            if (DataStatement(s, depth))
                return;
            if (code != null && IdentityStatement(s, depth))
                return;
            // A value that may be missing, kept as it is: Purr makes its `T?` with statements (Lowerer.Maybe.cs)
            if (MaybeStatement(s, depth))
                return;
            // C#'s forms the simulation's language writes another way: `do`, local functions, tuples, patterns (Lowerer.Forms.cs)
            if (FormStatement(s, depth))
                return;
            switch (s)
            {
                case BlockSyntax block:
                    Line(depth, "{");
                    Statements(block.Statements, depth + 1);
                    Line(depth, "}");
                    break;
                case ExpressionStatementSyntax e:
                    ExpressionStatement(e.Expression, depth);
                    break;
                // `var n = items.Count(...);`: the chain's loop counts into the local itself (Lowerer.Linq.cs)
                case LocalDeclarationStatementSyntax d when ChainDeclared(d, depth):
                    break;
                case LocalDeclarationStatementSyntax d:
                    var first = new List<string>();
                    var declared = WithAhead(d.Declaration, first, () => Declaration(d.Declaration, allowMut: true));
                    foreach (var read in first)
                        Line(depth, read);
                    if (declared != null)
                        Line(depth, declared + ";");
                    break;
                case IfStatementSyntax i:
                    var tested = new List<string>();
                    string condition = WithAhead(i.Condition, tested, () => Condition(i.Condition));
                    foreach (var read in tested)
                        Line(depth, read);
                    // A test of a component the code holds (the one an Edit's block names) is known
                    if (condition == "true" && i.Else == null)
                    {
                        Because("what it tests is always there");
                        Statement(i.Statement, depth);
                        break;
                    }
                    Embedded("if (" + condition + ")", i.Statement, depth);
                    for (var e = i.Else; e != null;)
                    {
                        // (`else if (gem is Ruby ruby)`: the name is a line before the test)
                        if (e.Statement is IfStatementSyntax naming && SayCopies && naming.Condition.DescendantNodesAndSelf().Any(n => n is IsPatternExpressionSyntax { Pattern: DeclarationPatternSyntax } test && KeptFamily(model.GetTypeInfo(test.Expression).Type) != null))
                        {
                            Line(depth, "else");
                            Line(depth, "{");
                            Statement(naming, depth + 1);
                            Line(depth, "}");
                            e = null;
                        }
                        else if (e.Statement is IfStatementSyntax elseIf)
                        {
                            reached.Add(elseIf);
                            DataElse(elseIf);
                            Embedded("else if (" + Condition(elseIf.Condition) + ")", elseIf.Statement, depth);
                            e = elseIf.Else;
                        }
                        else
                        {
                            Embedded("else", e.Statement, depth);
                            e = null;
                        }
                    }
                    break;
                case WhileStatementSyntax w:
                    Embedded("while (" + Condition(w.Condition) + ")", w.Statement, depth);
                    break;
                case ForStatementSyntax counted when code != null && registries.Count > 0 && FoundCounted(counted, depth):
                    break;
                // `for (int i = 0; i < transform.childCount; i++)` over `transform.GetChild(i)` (Identity.Children.Counted)
                case ForStatementSyntax f when ChildrenCounted(f, depth):
                    break;
                case ForStatementSyntax f:
                    // Its local is read-only in the body, as Purr's is, but where the body changes it (`list.RemoveAt(i); i--;`),
                    // or the condition (`i-- > 0`)
                    bool changed = f.Declaration != null && model.GetDeclaredSymbol(f.Declaration.Variables[0]) is ILocalSymbol stepped
                        && (AssignedIn(f.Statement, stepped, model) || f.Condition != null && AssignedIn(f.Condition, stepped, model));
                    string init = f.Declaration != null ? Declaration(f.Declaration, allowMut: changed) : string.Join(", ", f.Initializers.Select(Expression));
                    Embedded("for (" + init + "; " + (f.Condition != null ? Condition(f.Condition) : "") + "; " + string.Join(", ", f.Incrementors.Select(Expression)) + ")", f.Statement, depth);
                    break;
                // `foreach (Touch touch in Input.touches)`: a loop that counts the fingers (Identity.Touch)
                case ForEachStatementSyntax fe when FingerLoop(fe, depth):
                    break;
                // A loop that changes the game's data it goes through goes by number (Lowerer.Data.Changed.cs): before a chain's
                // loop and a collection's, which go over copies
                case ForEachStatementSyntax fe when AnyData() && DataLoop(fe, depth):
                    break;
                // One whose body puts another list in the place it goes over (Lowerer.Collections.cs)
                case ForEachStatementSyntax fe when LoopOverOld(fe, depth):
                    break;
                // A loop over a chain is the chain's own loop (Lowerer.Linq.cs)
                case ForEachStatementSyntax fe when !dataTaken.ContainsKey(Strip(fe.Expression)) && ChainOf(fe.Expression, model) is LinqChain chain && ChainLooped(chain):
                    ChainForeach(fe, chain, depth);
                    break;
                // `foreach (Transform child in transform)`: the entity's children, in the hierarchy's order (Identity.Children)
                case ForEachStatementSyntax fe when ChildrenLoop(fe, depth):
                    break;
                // A queue from its first, a stack from its top, a dictionary's keys and values (Lowerer.Collections.cs)
                case ForEachStatementSyntax fe when CollectionForeach(fe, depth):
                    break;
                // `foreach (GameObject enemy in GameObject.FindGameObjectsWithTag("Enemy"))` (Identity.Tags)
                case ForEachStatementSyntax fe when TagLoop(fe, depth):
                    break;
                case ForEachStatementSyntax fe when code != null && FoundSource(fe.Expression, model, out bool onThreads, out bool promised) != null:
                    Found(fe, onThreads, promised, depth);
                    break;
                case ForEachStatementSyntax fe when code != null && RegistryOf(fe.Expression, model) != null:
                    Found(fe, false, false, depth);
                    break;
                case ForEachStatementSyntax fe when NamedLoop(fe, depth): // (Lowerer.Sharing.cs)
                    break;
                case ForEachStatementSyntax fe:
                    var source = fe.Expression;
                    string loop = "foreach", by = "", offset = "";
                    if (source is InvocationExpressionSyntax parallel && parallel.Expression is MemberAccessExpressionSyntax pa && pa.Name.Identifier.ValueText == "Parallel"
                        && model.GetSymbolInfo(parallel).Symbol is IMethodSymbol pm && IsPurrApi(pm))
                    {
                        loop = "parallel";
                        foreach (var a in parallel.ArgumentList.Arguments)
                        {
                            var named = a.NameColon?.Name.Identifier.ValueText ?? (pm.ReducedFrom ?? pm).Parameters[parallel.ArgumentList.Arguments.IndexOf(a) + 1].Name;
                            if (named == "by") by = " by " + Expression(a.Expression);
                            else if (named == "offset") offset = " offset " + Expression(a.Expression);
                        }
                        source = pa.Expression;
                    }
                    string indexed = "";
                    if (IsIndexed(source, out var indexedSource))
                    {
                        indexed = "indexed ";
                        source = indexedSource;
                    }
                    // A wait inside a loop over a query's rows: the rows are the tick's the loop is in (purrc says so
                    // in its own words). The loop an identity writes over `FindAll<T>()` keeps its entities itself
                    // (Identity.Entities, `KeptLoop`); here the rows are written, and so is the list.
                    if (model.GetTypeInfo(source).Type is INamedTypeSymbol rows && rows.Name == "Query" && IsApiSpace(rows.ContainingNamespace) && WaitsInside(fe.Statement))
                    {
                        string row = fe.Identifier.ValueText;
                        Report(fe.Expression, "PCS0508", $"A loop over a query can't wait. Copy the entities first (`var kept = new List<Entity>(); foreach (var {row} in {source}) kept.Add({row}.entity);`), then loop over `kept` and read each with `world.TryGet`.");
                        break;
                    }
                    var variableType = fe.Type is RefTypeSyntax refType ? refType.Type : fe.Type;
                    // (A dictionary's entry has no type to write in Purr: `KeyValuePair<K, V>` is what `var` says)
                    var variable = variableType.IsVar || model.GetTypeInfo(variableType).Type is INamedTypeSymbol { Name: "KeyValuePair" } entry && InNamespaces(entry, "System.Collections.Generic") ? "var" : TypeOf(model.GetDeclaredSymbol(fe), model.GetTypeInfo(variableType).Type, variableType);
                    // A list made where the loop reads it: Purr's `[...]` takes its type from where it goes, and a loop
                    // gives it none. So it's a local of the loop's own first, in a block that ends with the loop.
                    var made = source;
                    while (made is ParenthesizedExpressionSyntax parenthesized)
                        made = parenthesized.Expression;
                    if (made is BaseObjectCreationExpressionSyntax && !dataTaken.ContainsKey(made) && model.GetTypeInfo(made).Type is ITypeSymbol madeType && IsShared(madeType))
                    {
                        string local = LoopLocal(fe);
                        Line(depth, "{");
                        Line(depth + 1, TypeName(madeType, made) + " " + local + " = " + Expression(made) + ";");
                        if (loop == "parallel")
                            atOnce++;
                        Embedded(indexed + loop + " (" + (loop == "parallel" ? "var" : variable) + " " + fe.Identifier.ValueText + " in " + local + by + offset + ")", fe.Statement, depth + 1);
                        if (loop == "parallel")
                            atOnce--;
                        Line(depth, "}");
                        break;
                    }
                    if (loop == "parallel")
                        atOnce++;
                    Embedded(indexed + loop + " (" + (loop == "parallel" ? "var" : variable) + " " + fe.Identifier.ValueText + " in " + Listed(source) + TouchLoop(source) + by + offset + ")", fe.Statement, depth);
                    if (loop == "parallel")
                        atOnce--;
                    break;
                case SwitchStatementSyntax sw:
                    Switch(sw, depth);
                    break;
                // A ForEach lambda's `return;`, the loop's `continue` (Lowerer.Collections.Methods.cs)
                case ReturnStatementSyntax r when LoopReturn(r, depth):
                    break;
                // An array made with its length and returned (Lowerer.Arrays.cs)
                case ReturnStatementSyntax r when ArrayReturned(r.Expression, depth):
                    break;
                case ReturnStatementSyntax r:
                    var given = new List<string>();
                    string returned = r.Expression == null ? "return;" : WithAhead(r.Expression, given, () => Return(r.Expression));
                    foreach (var read in given)
                        Line(depth, read);
                    Line(depth, returned);
                    break;
                case BreakStatementSyntax exit:
                    Line(depth, LeavesSpread(exit) ? OwnBreak : "break;"); // (Lowerer.Linq.Many.cs)
                    break;
                case ContinueStatementSyntax _:
                    Line(depth, "continue;");
                    break;
                case EmptyStatementSyntax _:
                    Because("it's empty");
                    break;
                case CheckedStatementSyntax c:
                    Because("the match's numbers do as C#'s without it");
                    Statement(c.Block, depth);
                    break;
                case ThrowStatementSyntax t:
                    Report(t, "PCS0110", "Exceptions aren't supported in simulated code. Return a `Result<T, E>` and use `return Fail(error);`.");
                    break;
                case TryStatementSyntax t:
                    Report(t.TryKeyword, "PCS0110", "`try` isn't supported in simulated code, because nothing throws. Handle a `Result<T, E>` with `.Or(...)`, `.TryGet(out var v)` or `.Try()`.");
                    break;
                case UsingStatementSyntax u:
                    Report(u.UsingKeyword, "PCS0113", "`using` isn't supported in simulated code. Remove it and keep the lines inside.");
                    break;
                case LockStatementSyntax l:
                    Report(l.LockKeyword, "PCS0114", "`lock` isn't needed in simulated code. Remove it and keep the lines inside.");
                    break;
                case GotoStatementSyntax g:
                    Report(g, "PCS0115", !g.IsKind(SyntaxKind.GotoStatement) ? GotoCaseAdvice : "`goto` isn't supported in simulated code. Use a loop with `break` or `continue`.");
                    break;
                case LabeledStatementSyntax l:
                    Report(l.Identifier, "PCS0115", "Labels and `goto` aren't supported in simulated code. Use a loop with `break` or `continue`.");
                    break;
                // A coroutine's wait (Lowerer.Identity.Clock.cs); in any other method, an iterator, which Purr has none of
                case YieldStatementSyntax y:
                    Yield(y, depth);
                    break;
                default:
                    Report(s, "PCS0100", NoFormOf(s)); // (Lowerer.Forms.cs)
                    break;
            }
        }

        // A statement as one line, or null when it needs more than one (or isn't one). `before` is given the lines
        // that go before it (Lowerer.Ahead.cs).
        string Simple(StatementSyntax s, List<string> before)
        {
            if (IsGodotSpawnLine(s)) // A Spawn, or nothing (Godot.Nodes)
                return null;
            if (IsRaise(s)) // A raise the simulation's code subscribes to is more than one line (Identity.Events)
                return null;
            if (IsShown(s))
            {
                excused.Add(s);
                return ShownSend(code.Out[s]);
            }
            if (IsEitherLine(s)) // Written both ways, more than one line (Identity.Effects)
                return null;
            if (s is ExpressionStatementSyntax placed && IsShownPlace(placed.Expression)) // Its Transform's line too (Unity.Physics.Snap)
                return null;
            if (MaybeSource(s) != null || MaybeStepped(s) != null)
                return null;
            if (AnyData() && (FoundGiven(s) != null || FoundRemoved(s) != null || FoundObjectRemoved(s) != null)) // (Lowerer.Data.Found.cs)
                return null;
            // An element taken out of its list, changed and put back is three lines
            if (DataTakes(s))
                return null;
            // `x ??= y;` and `x?.M();` are an `if` of their own, which under another's head would take its `else`
            if (s is ExpressionStatementSyntax tested && (Strip(tested.Expression) is ConditionalAccessExpressionSyntax
                || tested.Expression is AssignmentExpressionSyntax filled && filled.IsKind(SyntaxKind.CoalesceAssignmentExpression)))
                return null;
            // `a = b = 0;` is a line for each (Lowerer.Forms.Chained.cs)
            if (s is ExpressionStatementSyntax several && ChainedIn(several.Expression) != null
                || s is LocalDeclarationStatementSyntax local && local.Declaration.Variables.Any(v => v.Initializer != null && AssignmentIn(v.Initializer.Value) != null))
                return null;
            switch (s)
            {
                case ExpressionStatementSyntax e when KeptLine(e.Expression) is string kept: // (Identity.Statics)
                    return KeptParts(e.Expression) is string parts ? "{ " + kept + " " + parts + " }" : kept;
                case ExpressionStatementSyntax e when IsCollectionStatement(e.Expression) || IsCapacitySet(e.Expression) || Strip(e.Expression) is InvocationExpressionSyntax whole && IsWholeArrayCall(model.GetSymbolInfo(whole).Symbol as IMethodSymbol):
                    return null;
                case ReturnStatementSyntax r when IsLoopReturn(r):
                    return null;
                case ExpressionStatementSyntax e when !IsBlockCall(e.Expression) && !IsIdentityStatement(e.Expression) && !IsReferenceWrite(e.Expression) && !IsActiveStatement(e.Expression):
                    return WithAhead(e.Expression, before, () => ExpressionLine(e.Expression));
                // What an identity's code writes its own way (a component looked up, a name for one it is handed)
                case LocalDeclarationStatementSyntax d when code != null && d.Declaration.Variables.Count == 1 && model.GetDeclaredSymbol(d.Declaration.Variables[0]) is ILocalSymbol named
                    && (code.Aliases.ContainsKey(named) || code.TransformAliases.Contains(named) || code.Lookups.ContainsKey(named)):
                    return null;
                case LocalDeclarationStatementSyntax d:
                    var declared = WithAhead(d.Declaration, before, () => Declaration(d.Declaration, allowMut: true));
                    return declared == null ? null : declared + ";";
                case ReturnStatementSyntax r:
                    return r.Expression == null ? "return;" : WithAhead(r.Expression, before, () => Return(r.Expression));
                case BreakStatementSyntax exit:
                    return LeavesSpread(exit) ? null : "break;";
                case ContinueStatementSyntax _:
                    return "continue;";
                // A coroutine's wait that is one line: `if (done) yield break;`, `while (busy) yield return null;`
                case YieldStatementSyntax y when Yielded(y) is List<string> lines:
                    return lines.Count == 1 && (y.IsKind(SyntaxKind.YieldBreakStatement) || StoppedCheck() == null) ? lines[0] : null;
            }
            return null;
        }

        void Embedded(string head, StatementSyntax body, int depth)
        {
            if (body is BlockSyntax block)
            {
                Line(depth, head);
                Statement(block, depth);
                return;
            }
            // A statement written with an element out of its list is a block of its own, and so is one written with
            // the loop of its search. Not one that declares a name, which is a few lines
            if (DataTakes(body) || ArrayMakes(body) || SearchKept(body, out _) != null || LastSiblingCall(body) != null)
            {
                bool one = !NamesOut(body) && TakenIn(body)?.Under<SingleVariableDesignationSyntax>().Any() != true;
                Line(depth, head);
                if (!one)
                    Line(depth, "{");
                Statement(body, one ? depth : depth + 1);
                if (!one)
                    Line(depth, "}");
                return;
            }
            if (GodotWrites(body))
            {
                Line(depth, head);
                Line(depth, "{");
                var alone = new[] { body };
                var whose = WhoseFirst(body, depth + 1); // (Lowerer.Lost.Order.cs)
                LetAnglesGo(body, depth + 1, false);
                if (Together(alone, 0, depth + 1, () => GodotPhysicsQueryStatement(alone, 0, depth + 1)) == 0)
                    Statement(body, depth + 1);
                LetAnglesGo(body, depth + 1, true);
                if (whose != null)
                    chainKept.Remove(whose);
                Line(depth, "}");
                return;
            }
            var before = new List<string>();
            var inline = Simple(body, before);
            if (inline != null)
                reached.Add(body);
            if (inline != null && before.Count == 0)
            {
                Line(depth, head + " " + inline);
                CameWith(body);
                CameByName(body);
                return;
            }
            if (inline != null)
            {
                Line(depth, head);
                Line(depth, "{");
                foreach (var read in before)
                    Line(depth + 1, read);
                Line(depth + 1, inline);
                Line(depth, "}");
                CameWith(body);
                CameByName(body);
                return;
            }
            Line(depth, head);
            Line(depth, "{");
            Statement(body, depth + 1);
            Line(depth, "}");
        }

        // A name for the list a foreach makes and reads: the loop's variable's, with `Items`
        string LoopLocal(CommonForEachStatementSyntax fe) => FreshName(fe, (fe is ForEachStatementSyntax one ? one.Identifier.ValueText : LoopNames(fe).FirstOrDefault()?.Name ?? "loop") + "Items");

        void Switch(SwitchStatementSyntax sw, int depth)
        {
            Line(depth, "switch (" + Expression(sw.Expression) + ")");
            Line(depth, "{");
            foreach (var section in sw.Sections)
            {
                foreach (var label in section.Labels)
                {
                    switch (label)
                    {
                        case CaseSwitchLabelSyntax c:
                            Line(depth + 1, "case " + Expression(c.Value) + ":");
                            break;
                        case DefaultSwitchLabelSyntax _:
                            Line(depth + 1, "default:");
                            break;
                        case CasePatternSwitchLabelSyntax p when p.Pattern is ConstantPatternSyntax constant && p.WhenClause == null:
                            Line(depth + 1, "case " + Expression(constant.Expression) + ":");
                            break;
                        default:
                            Report(label, "PCS0117", "Switch cases must be constants here, like `case Phase.Playing:`. Use `if` for other tests.");
                            break;
                    }
                }
                Statements(section.Statements, depth + 2);
            }
            Line(depth, "}");
        }

        // ---- Statements that are expressions ----

        void ExpressionStatement(ExpressionSyntax e, int depth)
        {
            int had = wrote;
            ExpressionLines(e, depth);
            if (wrote > had)
                CameWith(e); // (Lowerer.Lost.Effects.cs)
        }

        void ExpressionLines(ExpressionSyntax e, int depth)
        {
            if (ChainedStatement(e, depth)) // `a = b = 0;` (Lowerer.Forms.Chained.cs)
                return;
            if (CoalesceStatement(e, depth)) // `lanes[Next()] ??= first;` (Lowerer.Maybe.cs)
                return;
            if (GodotWritten(e, e, depth)) // `=> Other.LinearVelocity = v;` (a statement's is written before: StatementsAsWritten)
                return;
            if (ArrayAssigned(e, depth))
                return;
            if (TakenOut(e, depth))
                return;
            // `Array.Sort(...)`, and a list's `Sort` in an order that is no lambda (Lowerer.Linq.Compare.cs)
            if (SortStatement(e, depth))
                return;
            // `Array.Clear(...)`, `Fill`, `Reverse`, `Copy` (Lowerer.Arrays.Whole.cs)
            if (WholeArrayStatement(e, depth))
                return;
            if (e is InvocationExpressionSyntax call && BlockCall(call, depth))
                return;
            // A list's AddRange, RemoveAll, Reverse and Sort(), a set's UnionWith: the loop each is (Lowerer.Collections.cs)
            if (CollectionStatement(e, depth))
                return;
            if (IdentityExpressionStatement(e, depth))
                return;
            if (ActiveStatement(e, depth)) // `x.SetActive(false);` (Identity.Active)
                return;
            if (ReferenceWrite(e, depth))
                return;
            // `var (a, b) = ...;`, `(x, y) = (y, x);` (Lowerer.Forms.Tuples.cs)
            if (TupleStatement(e, depth))
                return;
            var before = new List<string>();
            var line = WithAhead(e, before, () => ExpressionLine(e));
            foreach (var read in before)
                Line(depth, read);
            if (line != null)
                Line(depth, line);
            ShowPlace(e, depth); // `rb.position = spawn;` where the method snaps the entity (Unity.Physics.Snap)
        }

        string ExpressionLine(ExpressionSyntax e)
        {
            if (e is AssignmentExpressionSyntax assignment)
            {
                if (!SayCopies)
                    SharesCollection(assignment);
            }
            // `_ = new List<int> { Next() };`, `new List<int> { Next() };`
            var dropped = e is AssignmentExpressionSyntax { Left: IdentifierNameSyntax { Identifier: { ValueText: "_" } } unnamed } given && model.GetSymbolInfo(unnamed).Symbol is IDiscardSymbol ? given.Right : e as BaseObjectCreationExpressionSyntax;
            if (dropped != null && (SaysNoType(dropped) || dropped == e && model.GetTypeInfo(e).Type is { IsValueType: true, DeclaringSyntaxReferences: { Length: > 0 } }))
                return Dropped(dropped);
            if (OnlyNames(e)) // (Identity.TestedNames)
            {
                Because(AnotherName);
                return null;
            }
            // `sb.Append(a).AppendLine(b);`: text that grows (Lowerer.Text.cs)
            if (BuilderLine(e) is string grown)
                return grown;
            if (BuilderLetter(e) is string letter)
                return letter;
            if (BuilderCut(e) is string cut)
                return cut;
            if (e is InvocationExpressionSyntax call && call.Expression is MemberAccessExpressionSyntax access && model.GetSymbolInfo(call).Symbol is IMethodSymbol m)
            {
                // A failable call as a statement: `try F();` or `F()!;`.
                if (IsResultType(m.ContainingType) && m.Name == "Try")
                    return "try " + Expression(access.Expression) + ";";
                if (IsResultType(m.ContainingType) && m.Name == "OrDefault")
                    return Expression(access.Expression) + "!;";
                // C#'s Dictionary.Add(key, value) adds; Purr's map[key] = value adds (or replaces).
                if (IsCollection(m.ContainingType, "Dictionary") && m.Name == "Add" && call.ArgumentList.Arguments.Count == 2 && Hinted(call, m))
                    return Expression(access.Expression) + "[" + Expression(call.ArgumentList.Arguments[0].Expression) + "] = " + Expression(call.ArgumentList.Arguments[1].Expression) + ";";
            }
            string line = Expression(e);
            if (e is ConditionalAccessExpressionSyntax && line.EndsWith("}", StringComparison.Ordinal)) // (`b?.transform.SetParent(p);`, two lines of its own: ChainedCall)
                return line;
            return (OnlyGives(e, line) ? "_ = " : "") + line + ";";
        }

        string Return(ExpressionSyntax value)
        {
            // `return Fail(error);` is `fail error;`, and a Result<E>'s `Ok` is a plain `return;`.
            if (value is InvocationExpressionSyntax call && model.GetSymbolInfo(call).Symbol is IMethodSymbol m && m.Name == "Fail" && IsPurrApi(m))
            {
                Came(call);
                return "fail " + Expression(call.ArgumentList.Arguments[0].Expression) + ";";
            }
            if (model.GetSymbolInfo(value).Symbol is IPropertySymbol ok && ok.Name == "Ok" && IsResultType(ok.ContainingType))
                return "return;";
            if (sortComparison)
                return "return " + Comparison(value) + ";";
            return "return " + Expression(value) + ";";
        }

        // ---- Locals ----

        // `one`: which of several locals the statement declares is written (Lowerer.Forms.cs)
        string Declaration(VariableDeclarationSyntax d, bool allowMut, int one = -1)
        {
            if (d.Variables.Count > 1 && one < 0)
            {
                Report(d, "PCS0101", "Declare one local per statement in simulated code.");
                return null;
            }
            var v = d.Variables[one < 0 ? 0 : one];
            var local = (ILocalSymbol)model.GetDeclaredSymbol(v);
            var type = local.Type;
            if (IsEnumerator(type))
            {
                RefuseAt(d, "PCS0508", $"`{v.Identifier.ValueText}` can't store a coroutine that hasn't started. Use `Coroutine {v.Identifier.ValueText} = StartCoroutine(M());`.");
                return null;
            }
            // One of Unity's own bodies or joints, given none here (`Rigidbody held = null;`): said of its type; given
            // one, of what gives it (Unity.Physics.Own)
            if (UnitysOwn(type) is INamedTypeSymbol unitys && (v.Initializer == null || UnitysOwn(model.GetTypeInfo(v.Initializer.Value).Type) == null))
            {
                OwnRefused(v, "PCS0533", UnitysOwnWords(unitys));
                return null;
            }
            // A local of a data class code changes names the place it is declared with (Lowerer.Data.Changed.cs)
            if (AnyData() && DataLocal(v, local) is string named)
            {
                Because(AnotherName);
                return null;
            }

            // `var items = bag.items;` in C# is bag's own list: Purr names bag.items wherever items is read.
            if (!SaysNames(type) && allowMut && v.Initializer != null && IsShared(type) && IsLastingPlace(v.Initializer.Value))
            {
                if (Reassigned(local))
                {
                    Report(v.Identifier, "PCS0400", $"`{v.Identifier.ValueText}` can't refer to {Describe(v.Initializer.Value)} and also be reassigned later. Use {Describe(v.Initializer.Value)} directly, or copy it: `{CopyOf(type, v.Initializer.Value.ToString())}`.");
                    return null;
                }
                if (BorrowOf(v, local, out bool copied) is string place) // (Lowerer.Collections.Shared.cs)
                    borrows[local] = place;
                if (!copied)
                {
                    Because(AnotherName);
                    return null;
                }
            }
            // An array a NonAlloc query fills: the list the query's call fills (Unity.Physics.Buffers)
            if (BufferLocal(v) is string held)
                return held;
            // An array made here: the simulation's fixed array where it is written out and only read by index, a
            // list otherwise (Lowerer.Arrays.cs)
            if (ArrayLocal(d, v, local, allowMut) is string array)
                return array;
            // A local nothing reads: only what its value does, which an empty list or map does nothing of
            if (allowMut && v.Initializer != null && d.Parent is LocalDeclarationStatementSyntax && NeverNamed(v, local))
            {
                if (IsNoValue(v.Initializer.Value))
                {
                    Because("nothing reads it");
                    return null;
                }
                return SaysNoType(v.Initializer.Value) ? TypedAndLeft(v.Initializer.Value, v.Identifier.ValueText) : "_ = " + Expression(v.Initializer.Value);
            }
            // `var pick = c ? xs : ys;` changed after: one of two lists in C# (Lowerer.Collections.Methods.cs)
            if (!SaysNames(type) && ChosenCollection(v.Initializer?.Value, local, v))
                return null;
            if (!SayCopies)
                CopyChanged(v, local);
            if (type is INamedTypeSymbol func && func.ContainingNamespace?.ToDisplayString() == "System" && (func.Name == "Func" || func.Name == "Action") && IsMatchCode() && CodeOfPlace(local) == null)
                Report(v.Identifier, "PCS0404", $"`{v.Identifier.ValueText}` can't store a {func.Name} in simulated code. Call the function directly, or move this to a [View] method.");

            bool mut = allowMut && mutableLocals.Contains(local);
            // Purr's `[]` takes its type from where it goes, so a `var` holding a new list says its type.
            // (`Gem[] seats = all;` of an array of a fixed length, or a pick between it and a new one: its type in Purr isn't a list's)
            bool fixedLength = v.Initializer != null && GivesFixed(v.Initializer.Value);
            bool newCollection = v.Initializer != null && !fixedLength && MakesCollection(v.Initializer.Value) && IsShared(type) && !IsBuilder(type);
            // ...and so does one of an interface, which any class that implements it is (Identity.Interfaces)
            // ...and so does one given a scene by its path, which names a prefab only where its type is said (Godot.Prefabs)
            // ...and so does one of a class that can be `null`, where its value may be that
            bool none = SayCopies && v.Initializer != null && NoneTag(type) != null && SaysNoType(v.Initializer.Value);
            string typeName = (d.Type.IsVar || fixedLength) && !newCollection && !none && !(v.Initializer?.Value is DefaultExpressionSyntax) && !IsSimulatedInterface(type) && !GodotNamesLoaded(v.Initializer?.Value, model) ? "var" : TypeOf(local, type, d.Type);
            string text = (mut ? "mut " : "") + typeName + " " + v.Identifier.ValueText;
            if (v.Initializer != null)
                text += " = " + Expression(v.Initializer.Value);
            return text;
        }

        // `null`, `default`
        static bool IsNoValue(ExpressionSyntax e) => IsNull(Strip(e)) || Strip(e) is DefaultExpressionSyntax || Strip(e).IsKind(SyntaxKind.DefaultLiteralExpression);

        // Whether Purr gives `e` its type from where it goes, as `null` and a new list have, or one of two that are picked
        bool SaysNoType(ExpressionSyntax e) => Strip(e) switch
        {
            ConditionalExpressionSyntax either => SaysNoType(either.WhenTrue) || SaysNoType(either.WhenFalse),
            SwitchExpressionSyntax picks => picks.Arms.Any(arm => SaysNoType(arm.Expression)),
            BinaryExpressionSyntax both when both.IsKind(SyntaxKind.CoalesceExpression) => SaysNoType(both.Right),
            ArrayCreationExpressionSyntax _ => true,
            ImplicitArrayCreationExpressionSyntax _ => true,
            ExpressionSyntax value => NeedsItsType(value),
        };

        // A value that nothing takes, for what working it out does
        string Dropped(ExpressionSyntax value)
        {
            if (IsNoValue(value))
            {
                Because("nothing reads it");
                return null;
            }
            return (SaysNoType(value) ? TypedAndLeft(value, FormLocal(value, "unused")) : "_ = " + Expression(value)) is string line ? line + ";" : null;
        }

        // ...of one that a local gives its type. An empty list or map does nothing
        string TypedAndLeft(ExpressionSyntax value, string local)
        {
            var info = model.GetTypeInfo(value);
            string made = Expression(value);
            if (made == "[]")
            {
                Because("nothing reads it");
                return null;
            }
            return (GivesFixed(value) ? "var" : TypeName(info.ConvertedType ?? info.Type, value)) + " " + local + " = " + made + "; _ = " + local;
        }

        // `e` writes a new collection, or picks one (`c ? new List<int> { 1 } : new List<int>()`): Purr's `[1]`, which
        // says no type of its own.
        bool MakesCollection(ExpressionSyntax e) => Strip(e) switch
        {
            BaseObjectCreationExpressionSyntax _ => true,
            ConditionalExpressionSyntax either => MakesCollection(either.WhenTrue) || MakesCollection(either.WhenFalse),
            SwitchExpressionSyntax picks => picks.Arms.Any(arm => MakesCollection(arm.Expression)),
            CastExpressionSyntax cast => EveryValue(cast.Expression, model) != null,
            _ => false,
        };

        // Code that runs as the match: systems, match handlers, commands, and the functions and constants they reach.
        bool IsMatchCode() => !localCode && (context == "system" || context == "event" || context == "command");

        bool Reassigned(ILocalSymbol local) => Reassigned(local, model);

        static bool Reassigned(ILocalSymbol local, CachedModel m) =>
            local.DeclaringSyntaxReferences[0].GetSyntax().Ancestors().OfType<MemberDeclarationSyntax>().First().Under<AssignmentExpressionSyntax>().Any(a => a.Left is IdentifierNameSyntax id && Same(m.GetSymbolInfo(id).Symbol, local));

        // A struct copied out of a place, then changed through a list it holds: C# changes both, Purr the copy.
        void CopyChanged(VariableDeclaratorSyntax v, ILocalSymbol local)
        {
            if (v.Initializer == null || !IsPlace(v.Initializer.Value) || local.Type.TypeKind != TypeKind.Struct)
                return;
            var shared = local.Type.GetMembers().OfType<IFieldSymbol>().Where(f => !f.IsStatic && IsShared(f.Type)).ToList();
            if (shared.Count == 0)
                return;
            var scope = v.Ancestors().OfType<MemberDeclarationSyntax>().First();
            foreach (var (node, place, set) in ChangedPlaces(scope))
                if (!IsHanded(place) && ReachOf(place, set, local) >= 0 && Chain(place).OfType<MemberAccessExpressionSyntax>().LastOrDefault() is MemberAccessExpressionSyntax field && !PutBackNext(node, v, local))
                    Report(node, "PCS0401", $"`{v.Identifier.ValueText}` is a copy, so this doesn't change {Describe(v.Initializer.Value)}. Change `{v.Initializer.Value}.{field.Name}` directly.");
            // ...and its list handed to a method that changes it (Lowerer.Collections.Methods.cs)
            CopyHanded(v, local, scope);
        }

        // `a.items = b.items;`: C# makes two places share one list. Purr copies; so it's refused, with the copy as the fix.
        void SharesCollection(AssignmentExpressionSyntax assignment)
        {
            if (!assignment.IsKind(SyntaxKind.SimpleAssignmentExpression))
                return;
            var type = model.GetTypeInfo(assignment.Right).Type;
            // `pick = c ? xs : ys;` changed after (Lowerer.Collections.Methods.cs)
            if (Strip(assignment.Left) is IdentifierNameSyntax chosen && model.GetSymbolInfo(chosen).Symbol is ILocalSymbol picked && ChosenCollection(assignment.Right, picked, assignment))
                return;
            if (!IsShared(type) || !IsPlace(assignment.Right) || assignment.Right is IdentifierNameSyntax id && model.GetSymbolInfo(id).Symbol is ILocalSymbol)
                return;
            // A list of the game's data that code changes has no copy that means the same: PCS0534 says so
            if (AnyData() && HoldsChanged(type))
                return;
            // `last = hand; hand = new List<int>();`: the one list goes from one place to the other (Lowerer.Data.Moved.cs)
            if (HandedOver(assignment.Right))
                return;
            // (One StringBuilder that nothing adds to can be in both)
            if (IsBuilder(type) && ReachAnywhere(KeptAt(Strip(assignment.Left)).Of) < 0 && ReachAnywhere(KeptAt(Strip(assignment.Right)).Of) < 0)
                return;
            // A local taken from a place and pointed at another is reported where it's declared (PCS0400).
            if (assignment.Left is IdentifierNameSyntax left && model.GetSymbolInfo(left).Symbol is ILocalSymbol local
                && local.DeclaringSyntaxReferences.FirstOrDefault()?.GetSyntax() is VariableDeclaratorSyntax declarator
                && declarator.Initializer != null && IsPlace(declarator.Initializer.Value))
                return;
            Report(assignment, "PCS0402", $"{Describe(assignment.Left)} and {Describe(assignment.Right)} can't share one {CollectionKind(type)} in simulated code" + Unshared(assignment, type));
        }

        // ...and what to write. An element's property is given nothing that can hold the array its element is in, no copy of
        // that array either, as purrc goes by its type (handed_its_own, compiler/src/check.c)
        string Unshared(AssignmentExpressionSyntax assignment, ITypeSymbol type)
        {
            var (left, copy) = (assignment.Left, CopyOf(type, assignment.Right.ToString()));
            if (!IsSetByCode(left) || !(Chain(left).OfType<ElementAccessExpressionSyntax>().FirstOrDefault() is ElementAccessExpressionSyntax element) || IsFixedArray(element.Expression)
                    || !(model.GetTypeInfo(element).Type is ITypeSymbol own) || !Same(type is IArrayTypeSymbol array ? array.ElementType : ((INamedTypeSymbol)type).TypeArguments.Last(), own))
                return $". Copy it: `{left} = {copy};`";
            // (Written out where the element can be named twice: no call in its index, and no brackets around it)
            return ", and an element's property takes no copy of it either. " + (own.TypeKind != TypeKind.Struct ? $"Give it only what it needs of {Describe(assignment.Right)}."
                : element.SpanStart != left.SpanStart || !IsPlainIndex(element) ? "Set it on a copy of the element, and put that back."
                : $"Set it on a copy of the element: `var one = {element}; one{left.ToString().Substring(element.Span.Length)} = {copy}; {element} = one;`");
        }

        // Is `e` a place that holds a value (a field, an element, a parameter, a local), not a value made here?
        bool IsPlace(ExpressionSyntax e) => e switch
        {
            IdentifierNameSyntax id => model.GetSymbolInfo(id).Symbol is ILocalSymbol || model.GetSymbolInfo(id).Symbol is IParameterSymbol || model.GetSymbolInfo(id).Symbol is IFieldSymbol,
            MemberAccessExpressionSyntax m => model.GetSymbolInfo(m).Symbol is IFieldSymbol || model.GetSymbolInfo(m).Symbol is IPropertySymbol,
            ElementAccessExpressionSyntax el => !(el.ArgumentList.Arguments.Count == 1 && Strip(el.ArgumentList.Arguments[0].Expression) is RangeExpressionSyntax), // (`all[1..3]` is a new array)
            ParenthesizedExpressionSyntax p => IsPlace(p.Expression),
            _ => false,
        };

        static string Describe(ExpressionSyntax e) => "`" + e + "`";

        // C#'s reference types that Purr holds as values: lists, maps, sets, arrays, and a StringBuilder, which is text.
        static bool IsShared(ITypeSymbol type) =>
            IsBuilder(type) || type is IArrayTypeSymbol || IsCollection(type, "List") || IsCollection(type, "Dictionary") || IsCollection(type, "HashSet") || IsQueue(type) || IsStack(type);

        static string CollectionKind(ITypeSymbol type) =>
            type is IArrayTypeSymbol ? "array" : IsBuilder(type) ? "StringBuilder" : IsCollection(type, "Dictionary") ? "map" : IsCollection(type, "HashSet") ? "set" : IsQueue(type) ? "queue" : IsStack(type) ? "stack" : "list";

        // (Godot's own `Array<T>`, which its nodes give, is a List in the match; of scenes it stays refused, with what to write)
        static bool IsCollection(ITypeSymbol type, string name) =>
            type is INamedTypeSymbol n && (n.Name == name && NamespaceEquals(n.ContainingNamespace, "System.Collections.Generic")
                || name == "List" && n.Name == "Array" && n.TypeArguments.Length == 1 && IsGodotCollections(n) && !IsGodotPackedScene(n.TypeArguments[0]));

        // ---- Calls that take a block ----

        // (A deconstruction is lines of its own too, Lowerer.Forms.Tuples.cs)
        bool IsBlockCall(ExpressionSyntax e) =>
            IsDeconstruction(e) || e is InvocationExpressionSyntax call && call.ArgumentList.Arguments.Count > 0 && call.ArgumentList.Arguments.Any(a => a.Expression is LambdaExpressionSyntax)
            && model.GetSymbolInfo(call).Symbol is IMethodSymbol m && (TakesBlock(m) && !KeepsCode(m) || IsPurr(m.ContainingType, "World") && m.Name == "Edit"
                || IsPurr(m.ContainingType, "Parallel") || IsCollection(m.ContainingType, "List") && m.Name == "Sort");

        static bool TakesBlock(IMethodSymbol m) =>
            m.Parameters.Length > 0 && m.Parameters.Last().Type is INamedTypeSymbol last && last.Name == "Action" && NamespaceEquals(last.ContainingNamespace, "System") && last.TypeArguments.Length == 0;

        // A method of the game's whose `Action` the simulation keeps as a value: handed one, not a block (Identity.Events.Code)
        bool KeepsCode(IMethodSymbol m) => CodeOfPlace((m.ReducedFrom ?? m).OriginalDefinition.Parameters.Last()) != null;

        // Writes a call whose last argument is a lambda as Purr's call with a block after it. False when it isn't one.
        bool BlockCall(InvocationExpressionSyntax call, int depth)
        {
            if (!IsBlockCall(call))
                return false;
            var m = (IMethodSymbol)model.GetSymbolInfo(call).Symbol;
            var args = call.ArgumentList.Arguments;
            var receiver = (call.Expression as MemberAccessExpressionSyntax)?.Expression;

            if (IsPurr(m.ContainingType, "World") && m.Name == "Edit")
            {
                // world.Edit(target, (ref Health health) => { ... }) is world.Edit<Health>(target, health) { ... }
                var lambda = args[1].Expression as ParenthesizedLambdaExpressionSyntax;
                var parameter = lambda?.ParameterList.Parameters.FirstOrDefault();
                if (parameter == null)
                {
                    Report(args[1], "PCS0120", "Name the component in the lambda: `world.Edit(target, (ref Health health) => { ... })`.");
                    return true;
                }
                string editedType = IsIdentity(m.TypeArguments[0]) ? ComponentName(m.TypeArguments[0]) : TypeName(m.TypeArguments[0], call);
                if (ParallelEditRefused(call, editedType))
                    return true;
                Line(depth, Expression(receiver) + ".Edit<" + editedType + ">(" + Expression(args[0].Expression) + ", " + parameter.Identifier.ValueText + ")");
                Block(lambda, depth);
                return true;
            }
            if (IsPurr(m.ContainingType, "Parallel"))
            {
                var lambda = args.Select(a => a.Expression).OfType<LambdaExpressionSyntax>().First();
                string name = lambda is SimpleLambdaExpressionSyntax simple ? simple.Parameter.Identifier.ValueText : ((ParenthesizedLambdaExpressionSyntax)lambda).ParameterList.Parameters[0].Identifier.ValueText;
                var source = args[0].Expression;
                string indexed = "";
                if (IsIndexed(source, out var inner))
                {
                    indexed = "indexed ";
                    source = inner;
                }
                string by = "", offset = "";
                foreach (var a in args)
                {
                    if (a.NameColon?.Name.Identifier.ValueText == "by")
                        by = " by " + Expression(a.Expression);
                    else if (a.NameColon?.Name.Identifier.ValueText == "offset")
                        offset = " offset " + Expression(a.Expression);
                }
                Line(depth, indexed + "parallel (var " + name + " in " + Expression(source) + by + offset + ")");
                atOnce++;
                Block(lambda, depth);
                atOnce--;
                return true;
            }
            if (IsCollection(m.ContainingType, "List") && m.Name == "Sort")
            {
                // items.Sort((a, b) => a.x.CompareTo(b.x)) is items.Sort(a, b) { return a.x < b.x; }
                if (!(args[0].Expression is ParenthesizedLambdaExpressionSyntax lambda) || lambda.ParameterList.Parameters.Count != 2)
                {
                    Report(args[0], "PCS0121", "`Sort` needs a lambda with two parameters: `items.Sort((a, b) => a.x.CompareTo(b.x))`.");
                    return true;
                }
                var compared = lambda.ParameterList.Parameters;
                SortBlock(Expression(receiver), SortName(compared[0]), SortName(compared[1]), lambda.Body, depth); // (Lowerer.Linq.Compare.cs)
                return true;
            }
            // A function whose last parameter is an Action: Section("Audio", () => { ... }) is Section("Audio") { ... }
            var last = args.Last().Expression as LambdaExpressionSyntax;
            if (last == null)
            {
                Report(args.Last(), "PCS0122", "The last argument must be a lambda: `Section(\"Audio\", () => { ... })`.");
                return true;
            }
            var before = string.Join(", ", args.Take(args.Count - 1).Select(Argument));
            Line(depth, Callee(call, m) + "(" + before + ")");
            Block(last, depth);
            return true;
        }

        void Block(LambdaExpressionSyntax lambda, int depth)
        {
            Line(depth, "{");
            if (lambda.Body is BlockSyntax block)
                Statements(block.Statements, depth + 1);
            else
                Told(lambda.Body, depth + 1, () => ExpressionStatement((ExpressionSyntax)lambda.Body, depth + 1));
            Line(depth, "}");
        }

        // C#'s comparison is negative when a goes first; Purr's says whether it does.
        string Comparison(ExpressionSyntax e)
        {
            if (e is InvocationExpressionSyntax call && call.Expression is MemberAccessExpressionSyntax access && access.Name.Identifier.ValueText == "CompareTo" && call.ArgumentList.Arguments.Count == 1
                && !IsGames(model.GetSymbolInfo(call).Symbol as IMethodSymbol))
                // (Text's is Purr's CompareTo too, which `<` is not: Lowerer.Linq.Order.cs)
                return IsText(model.GetTypeInfo(access.Expression).Type) ? Expression(e) + " < 0"
                    : Expression(access.Expression) + " < " + Expression(call.ArgumentList.Arguments[0].Expression);
            return "(" + Expression(e) + ") < 0";
        }

        // `q.Indexed()` in a foreach or a parallel loop: `indexed foreach (... in q)`.
        bool IsIndexed(ExpressionSyntax e, out ExpressionSyntax inner)
        {
            inner = null;
            if (e is InvocationExpressionSyntax call && call.Expression is MemberAccessExpressionSyntax access && access.Name.Identifier.ValueText == "Indexed"
                && model.GetSymbolInfo(call).Symbol is IMethodSymbol m && IsPurrApi(m))
            {
                inner = access.Expression;
                return true;
            }
            return false;
        }
    }
}
