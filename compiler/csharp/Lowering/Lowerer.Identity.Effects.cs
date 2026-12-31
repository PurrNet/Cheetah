// Effects: `Instantiate(explosionPrefab, transform.position, Quaternion.identity);` in the simulation's code, where
// what it makes is Unity's alone (particles, a sound, a decal). It is a shown line (Identity.Shown): the simulation
// sends its made event where it passes the line, and each machine that hears it runs the line as plain C#, handed the
// place and every other value of the simulation's it reads. The simulation makes no entity of it and keeps nothing of
// it, and the prefab stays Unity's object in the class's field, which the shown line reads from the object.
//
// What the compile can't see is what the prefab holds, which only the bake does: so an `Instantiate` is an effect by
// what its lines say, and the bake holds the Inspector to it. It is one where
//  - it is Unity's `Instantiate` on a line of the simulation's, in a simulated class's code;
//  - what it is handed first is a field of the class's own (`explosionPrefab`, `this.explosionPrefab`, a base's), typed
//    GameObject or as an object of Unity's that is no Transform and no physics (`ParticleSystem`, `AudioSource`, the
//    game's own MonoBehaviour that is no simulated class). A field typed as a simulated class is always a spawn
//    (Identity.Prefabs), and so is a Transform's, a list's element, a row's field, a parameter;
//  - what it makes is asked nothing of the simulation's: it is dropped, or asked Unity's alone where it is made
//    (`Instantiate(fx).GetComponent<ParticleSystem>().Play();`), or kept in a local every line after asks Unity's alone
//    of (`Destroy(fx, 2f)`, `fx.transform.SetParent(transform)`, `fx.GetComponent<ParticleSystem>().Play()`, a
//    component of Unity's it has kept in a local of its own), which are then shown lines of the same run;
//  - and every other line of the simulation's that names the field only tests whether it is set, in the condition of
//    an `if` with no `else` and nothing in it that leaves the method or a loop (`if (explosionPrefab != null)`, which
//    is then Unity's whole, a shown line).
// Where one of these fails for one `Instantiate`, none of that field's is an effect: each is what it was before
// (a spawn, or the refusal that says what to write). A GameObject's field tested on the simulation's own line
// (`if (explosionPrefab == null) return;`) is refused at the test, with the effect's line to write. The facts name
// an effect's field with its first line (`"effect"`), and the bake refuses a prefab there that holds an entity,
// saying the field to type as the class its root has (compiler/cli/unity_effects.inc).
//
// Where the code doesn't say which it is, the Inspector does (EITHER). A GameObject's or a
// Transform's field whose every `Instantiate` makes an object asked nothing, or only what a spawn and an effect both
// answer (Unity's `Destroy` of it on the lines right after, `Destroy(fx, 2f)`), is a prefab of the simulation's as
// any spawner's is, and each such line is written both ways: `if (gun.shot == UnityEngine.Effect) <its shown line>
// else <its spawn>`. The bake writes the prefab where the Inspector's holds the simulation's objects, the
// `UnityEngine.Effect` prefab (empty, made by no line) where it holds none, and nothing where the Inspector left the
// field empty; so `if (shot != null)` is the simulation's test on either path. A line that a shown line can't take
// (a parent that is another object, a value it can't be handed) leaves its field a spawner's, as it was; and so does
// a line of the simulation's that names the field otherwise than to test that it is set.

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
        // The `Instantiate`s that make an effect, the fields they make it from (each with its first such line), and
        // the locals that keep what one makes
        readonly HashSet<InvocationExpressionSyntax> effectCalls = new HashSet<InvocationExpressionSyntax>();
        readonly Dictionary<ISymbol, SyntaxNode> effectFields = new Dictionary<ISymbol, SyntaxNode>(SymbolEqualityComparer.Default);
        readonly HashSet<ISymbol> effectLocals = new HashSet<ISymbol>(SymbolEqualityComparer.Default);
        // ...and the fields a View's `Instantiate` makes an object from, each with its first such line: plain C# each
        // machine runs, and the bake refuses a prefab with an entity in such a field where it is Unity's alone
        readonly Dictionary<ISymbol, SyntaxNode> viewEffectFields = new Dictionary<ISymbol, SyntaxNode>(SymbolEqualityComparer.Default);
        // ...and a field that would be one but for a line, with that line and why (NoEffect), which a refusal names
        readonly Dictionary<ISymbol, (SyntaxNode At, EffectBar Why)> effectsNot = new Dictionary<ISymbol, (SyntaxNode, EffectBar)>(SymbolEqualityComparer.Default);
        enum EffectBar { Made, Named, Tested } // What is made of it is asked more; it is named otherwise; it is tested on the simulation's line
        bool effectsSought;

        // What is made is asked of the simulation; of Unity alone; nothing, or what a spawn and an effect both answer
        enum MadeUse { Simulation, Unity, Both }

        // The `Instantiate`s the Inspector decides (written both ways), their fields (each with its first such line),
        // the locals that keep what one makes, and each line's statements by its first (the `Instantiate`'s, then the
        // `Destroy`s of what it made right after); and the fields one of whose lines a shown line couldn't take
        readonly HashSet<InvocationExpressionSyntax> eitherCalls = new HashSet<InvocationExpressionSyntax>();
        readonly Dictionary<ISymbol, SyntaxNode> eitherFields = new Dictionary<ISymbol, SyntaxNode>(SymbolEqualityComparer.Default);
        readonly HashSet<ISymbol> eitherLocals = new HashSet<ISymbol>(SymbolEqualityComparer.Default);
        readonly Dictionary<StatementSyntax, (List<StatementSyntax> Statements, IFieldSymbol Field, InvocationExpressionSyntax Call)> eitherLines
            = new Dictionary<StatementSyntax, (List<StatementSyntax>, IFieldSymbol, InvocationExpressionSyntax)>();
        readonly HashSet<ISymbol> eitherDropped = new HashSet<ISymbol>(SymbolEqualityComparer.Default);
        // ...and each line's run once studied, by each of its statements, which the simulation's half writes
        readonly Dictionary<StatementSyntax, ShownRun> eitherRuns = new Dictionary<StatementSyntax, ShownRun>();
        bool eitherWriting;

        // The prefab the bake writes where the Inspector's holds none of the simulation's objects, which no line makes
        internal const string EffectPrefab = "UnityEngine.Effect";

        // Finds them, once, before the prefabs are (Identity.Prefabs), which an effect's field is none of.
        void Effects()
        {
            if (effectsSought)
                return;
            effectsSought = true;
            var made = new Dictionary<ISymbol, List<(InvocationExpressionSyntax Call, ILocalSymbol Kept, MadeUse Use, List<StatementSyntax> Statements)>>(SymbolEqualityComparer.Default);
            var not = new HashSet<ISymbol>(SymbolEqualityComparer.Default);
            var either = new HashSet<ISymbol>(SymbolEqualityComparer.Default);
            var handed = new HashSet<SyntaxNode>();
            foreach (var tree in GameTrees("Instantiate"))
            {
                CachedModel m = null;
                foreach (var call in tree.All<InvocationExpressionSyntax>())
                {
                    var arguments = call.ArgumentList.Arguments;
                    string called = (call.Expression as SimpleNameSyntax ?? (call.Expression as MemberAccessExpressionSyntax)?.Name)?.Identifier.ValueText;
                    if (called != "Instantiate" || arguments.Count == 0)
                        continue;
                    m ??= ModelOf(tree);
                    if (!(m.GetSymbolInfo(call).Symbol is IMethodSymbol method) || method.Name != "Instantiate" || !IsMaking(method))
                        continue;
                    if (!(EffectField(arguments[0].Expression, call, m) is IFieldSymbol field))
                        continue;
                    if (InViewLambda(call, m))
                    {
                        if (!viewEffectFields.ContainsKey(field))
                            viewEffectFields[field] = call;
                        continue;
                    }
                    if (!OnSimulation(call, m))
                        continue;
                    handed.Add(Strip(arguments[0].Expression));
                    var use = Made(call, m, out var kept, out var statements);
                    // (a line written both ways is one whose other arguments a shown line takes as a spawn does, in a
                    // method of its own of a class that takes a part, which its shown half is written back in)
                    if (use == MadeUse.Both && !(EitherShape(call, m) && EitherPlace(call, m)))
                        statements = null;
                    if (!made.TryGetValue(field, out var calls))
                        made[field] = calls = new List<(InvocationExpressionSyntax, ILocalSymbol, MadeUse, List<StatementSyntax>)>();
                    calls.Add((call, kept, use, statements));
                }
            }
            if (made.Count == 0)
                return;
            // Which each field is. One whose made object a line asks of the simulation is a spawner's, as it was. Of
            // Unity's own components (a ParticleSystem's object), the rest is an effect. A GameObject's whose object
            // a line asks of Unity alone (`fx.transform.localScale`) is an effect; one whose every line's object is
            // asked nothing, or what a spawn and an effect both answer, is the Inspector's to decide (a Transform's
            // too, which is otherwise a spawner's as it was)
            foreach (var field in made)
            {
                var asked = field.Value.FirstOrDefault(c => c.Use == MadeUse.Simulation);
                if (asked.Call != null)
                {
                    if (not.Add(field.Key) && IsEffectType(((IFieldSymbol)field.Key).Type))
                        effectsNot[field.Key] = (asked.Call, EffectBar.Made);
                    continue;
                }
                if (!IsEitherType(((IFieldSymbol)field.Key).Type))
                    continue;
                if (field.Value.Any(c => c.Use == MadeUse.Unity))
                {
                    if (!IsEffectType(((IFieldSymbol)field.Key).Type))
                        not.Add(field.Key);
                    continue;
                }
                if (field.Value.All(c => c.Statements != null))
                    either.Add(field.Key);
                else
                    not.Add(field.Key);
            }
            // Every other line of the simulation's that names the field tests whether it is set
            var spelled = new HashSet<string>(made.Keys.Select(f => f.Name), StringComparer.Ordinal);
            foreach (var tree in GameTrees(spelled))
            {
                CachedModel m = null;
                foreach (var name in tree.All<IdentifierNameSyntax>())
                {
                    if (!spelled.Contains(name.Identifier.ValueText))
                        continue;
                    m ??= ModelOf(tree);
                    if (!(m.GetSymbolInfo(name).Symbol is IFieldSymbol named) || !made.ContainsKey(named.OriginalDefinition) || not.Contains(named.OriginalDefinition))
                        continue;
                    ExpressionSyntax at = name.Parent is MemberAccessExpressionSyntax own && own.Name == name ? own : name;
                    if (handed.Contains(at) || !OnSimulation(at, m))
                        continue;
                    // The Inspector's to decide: the simulation keeps the prefab, and tests that it is set where it likes;
                    // a line that does anything else with it leaves it a spawner's (the bake's mark is no prefab to pass on)
                    if (either.Contains(named.OriginalDefinition))
                    {
                        if (!TestsSet(at, m))
                        {
                            either.Remove(named.OriginalDefinition);
                            not.Add(named.OriginalDefinition);
                        }
                        continue;
                    }
                    if (TestedWhereShown(at, m))
                        continue;
                    if (not.Add(named.OriginalDefinition))
                        effectsNot[named.OriginalDefinition] = (at, TestsSet(at, m) ? EffectBar.Tested : EffectBar.Named);
                }
            }
            // A GameObject's field tested on the simulation's line would be a prefab's, and its spawn's prefab the bake's
            // to refuse with words that can't say why: said here, at the test (one of Unity's components is said at its
            // `Instantiate`, NoEffect)
            foreach (var bar in effectsNot)
            {
                if (bar.Value.Why == EffectBar.Tested && made.TryGetValue(bar.Key, out var at) && ((IFieldSymbol)bar.Key).Type.Name == "GameObject")
                    Report(bar.Value.At, "PCS0523", Tested((IFieldSymbol)bar.Key, at[0].Call));
            }
            foreach (var field in made)
            {
                if (not.Contains(field.Key))
                    continue;
                if (either.Contains(field.Key))
                {
                    eitherFields[field.Key] = field.Value[0].Call;
                    foreach (var (call, kept, _, statements) in field.Value)
                    {
                        eitherCalls.Add(call);
                        if (kept != null)
                            eitherLocals.Add(kept);
                        eitherLines[statements[0]] = (statements, (IFieldSymbol)field.Key, call);
                    }
                    continue;
                }
                effectFields[field.Key] = field.Value[0].Call;
                foreach (var (call, kept, _, _) in field.Value)
                {
                    effectCalls.Add(call);
                    if (kept != null)
                        effectLocals.Add(kept);
                }
            }
        }

        // A field whose `Instantiate` the Inspector may decide: a GameObject's, a Transform's
        static bool IsEitherType(ITypeSymbol type) => type is INamedTypeSymbol named && IsEntityObject(named);

        // What a line asks of what an `Instantiate` makes, and where it is kept the local and the statements that
        // write the line both ways (the `Instantiate`'s, then the `Destroy`s of it right after it in its block; null
        // where that can't be written so). Unity's `Destroy` of it, now or after a time, is what both answer: the
        // entity's own destroy on the one path, Unity's of its object on the other.
        MadeUse Made(InvocationExpressionSyntax call, CachedModel m, out ILocalSymbol kept, out List<StatementSyntax> statements)
        {
            kept = null;
            statements = null;
            ExpressionSyntax made = call;
            while (made.Parent is ParenthesizedExpressionSyntax || made.Parent is CastExpressionSyntax
                   || made.Parent is BinaryExpressionSyntax b && b.IsKind(SyntaxKind.AsExpression) && b.Left == made)
                made = (ExpressionSyntax)made.Parent;
            if (made.Parent is ExpressionStatementSyntax dropped)
            {
                statements = new List<StatementSyntax> { dropped };
                return MadeUse.Both;
            }
            // (a method of no value written with `=>` is the statement, which has no statement to write twice)
            if (made.Parent is ArrowExpressionClauseSyntax arrow && arrow.Parent is MethodDeclarationSyntax method && m.GetDeclaredSymbol(method) is IMethodSymbol of && of.ReturnsVoid)
                return MadeUse.Both;
            if (made.Parent is EqualsValueClauseSyntax first && first.Parent is VariableDeclaratorSyntax declarator && declarator.Parent is VariableDeclarationSyntax declaration
                && declaration.Variables.Count == 1 && declaration.Parent is LocalDeclarationStatementSyntax statement && statement.Parent != null)
            {
                if (!(m.GetDeclaredSymbol(declarator) is ILocalSymbol local))
                    return MadeUse.Simulation;
                bool unity = false;
                var destroys = new List<StatementSyntax>();
                foreach (var name in statement.Parent.Under<IdentifierNameSyntax>())
                {
                    if (name.Identifier.ValueText != local.Name || !Same(m.GetSymbolInfo(name).Symbol, local))
                        continue;
                    if (Destroyed(name, m) || Placed(name, m))
                        destroys.Add(name.AncestorsAndSelf().OfType<StatementSyntax>().First());
                    else if (UnityAlone(name, m))
                        unity = true;
                    else
                        return MadeUse.Simulation;
                }
                kept = local;
                if (unity)
                    return MadeUse.Unity;
                if (statement.Parent is BlockSyntax block)
                {
                    int at = block.Statements.IndexOf(statement);
                    var after = block.Statements.Skip(at + 1).Take(destroys.Count).ToList();
                    if (after.Count == destroys.Count && after.All(destroys.Contains) && destroys.Distinct().Count() == destroys.Count)
                        statements = new List<StatementSyntax> { statement }.Concat(after).ToList();
                }
                // (placed by a line further on, it is an effect's, as anything else Unity's is)
                return statements == null && destroys.Any(line => line is ExpressionStatementSyntax { Expression: AssignmentExpressionSyntax }) ? MadeUse.Unity : MadeUse.Both;
            }
            if (Destroyed(made, m))
            {
                statements = new List<StatementSyntax> { made.AncestorsAndSelf().OfType<StatementSyntax>().First() };
                return MadeUse.Both;
            }
            return UnityAlone(made, m) ? MadeUse.Unity : MadeUse.Simulation;
        }

        // Unity's `Destroy` of what was made, a statement of its own: `Destroy(fx)`, `Destroy(fx, 2f)`,
        // `Destroy(fx.gameObject, 2f)`.
        static bool Destroyed(ExpressionSyntax value, CachedModel m)
        {
            ExpressionSyntax at = value;
            if (Up(at) is MemberAccessExpressionSyntax of && Strip(of.Expression) == at && of.Name.Identifier.ValueText == "gameObject"
                && m.GetSymbolInfo(of).Symbol is IPropertySymbol p && IsUnity(p.ContainingType))
                at = of;
            return Up(at) is ArgumentSyntax argument && argument.Parent is ArgumentListSyntax list && list.Arguments[0] == argument && list.Parent is InvocationExpressionSyntax destroy
                && m.GetSymbolInfo(destroy).Symbol is IMethodSymbol d && d.Name == "Destroy" && d.IsStatic && IsUnity(d.ContainingType) && d.ContainingType.Name == "Object"
                && Up(destroy) is ExpressionStatementSyntax;
        }

        // The place of what was made set, a statement of its own: `made.transform.position = muzzle;`, its `rotation` or
        // its `localScale`.
        static bool Placed(ExpressionSyntax value, CachedModel m)
        {
            if (Up(value) is MemberAccessExpressionSyntax through && Strip(through.Expression) == value && through.Name.Identifier.ValueText == "transform")
                value = through;
            return Up(value) is MemberAccessExpressionSyntax place && Strip(place.Expression) == value && place.Name.Identifier.ValueText is "position" or "rotation" or "localScale"
                && m.GetSymbolInfo(place).Symbol is IPropertySymbol p && p.ContainingType.Name == "Transform" && IsUnity(p.ContainingType)
                && Up(place) is AssignmentExpressionSyntax set && set.IsKind(SyntaxKind.SimpleAssignmentExpression) && Strip(set.Left) == place && set.Parent is ExpressionStatementSyntax;
        }

        // Whether an `Instantiate`'s other arguments are ones both ways take: a place and a rotation, and as the
        // parent the object's own Transform (another object's is an entity, which a shown line has no object of).
        static bool EitherShape(InvocationExpressionSyntax call, CachedModel m)
        {
            foreach (var argument in call.ArgumentList.Arguments.Skip(1))
                if (m.GetTypeInfo(argument.Expression).Type is INamedTypeSymbol type && type.Name == "Transform" && IsUnity(type) && !IsSimulated(argument.Expression, m))
                    return false;
            return true;
        }

        // Where a line written both ways can be: a method's own statements (no lambda's, no local function's), of a
        // method the simulation runs as its own (no generic one, no [View]'s or [Local]'s, which send nothing), in a
        // class that is `partial`, as what it is nested in is (the class without it is no shown line's, and stays the
        // spawner it was).
        bool EitherPlace(InvocationExpressionSyntax call, CachedModel m)
        {
            if (call.Ancestors().TakeWhile(a => !(a is MemberDeclarationSyntax)).Any(a => a is AnonymousFunctionExpressionSyntax || a is LocalFunctionStatementSyntax))
                return false;
            if (!(call.Ancestors().OfType<MemberDeclarationSyntax>().FirstOrDefault() is MethodDeclarationSyntax syntax) || syntax.Parent is InterfaceDeclarationSyntax
                || !(m.GetDeclaredSymbol(syntax) is IMethodSymbol method) || method.IsStatic || method.IsGenericMethod || method.ContainingType.IsGenericType
                || Has(method, "View") || Has(method, "On") && Has(method, "Local"))
                return false;
            return call.Ancestors().OfType<TypeDeclarationSyntax>().All(t => t.Modifiers.Any(SyntaxKind.PartialKeyword));
        }

        // ---- Written both ways ----

        // The line's shown half, studied as Sort studies a shown line, where the method is the simulation's (Sort):
        // the run its statements are, beside the simulation's own lines, which they also are. A statement a shown line
        // can't be (a value it can't be handed) leaves its field a spawner's, each of its lines (EitherSettle).
        void EitherStudy(Facts f)
        {
            if (eitherLines.Count == 0 || f.Syntax == null)
                return;
            foreach (var either in eitherLines)
            {
                var first = either.Key;
                var field = either.Value.Field;
                if (first.SyntaxTree != f.Syntax.SyntaxTree || !f.Syntax.Span.Contains(first.Span) || eitherDropped.Contains(field))
                    continue;
                var run = new ShownRun { Class = f.Identity, Method = f.Method, Syntax = f.Syntax, Either = field };
                foreach (var statement in either.Value.Statements)
                {
                    var line = new ShownLine { Node = statement, Run = run };
                    if (statement is LocalDeclarationStatementSyntax declaration)
                        foreach (var variable in declaration.Declaration.Variables)
                            if (f.Model.GetDeclaredSymbol(variable) is ILocalSymbol declared)
                                line.Declares.Add(declared);
                    ClassData(f, line);
                    if (!line.Refused)
                        Jumps(f, line);
                    if (!line.Refused)
                        Sets(f, line);
                    if (!line.Refused)
                        SimulationCalls(f, line);
                    if (!line.Refused)
                        Values(f, line);
                    if (!line.Refused)
                        Timing(f, line);
                    if (line.Refused)
                    {
                        eitherDropped.Add(field);
                        break;
                    }
                    run.Lines.Add(line);
                }
                if (!eitherDropped.Contains(field))
                    f.Runs.Add(run);
            }
        }

        // Before the shown lines settle: the runs of a field one of whose lines a shown line couldn't take are gone, as
        // each of its lines is a spawn alone.
        void EitherSettle()
        {
            if (eitherDropped.Count == 0)
                return;
            foreach (var f in facts.Values)
                f.Runs.RemoveAll(r => r.Either != null && eitherDropped.Contains(r.Either));
        }

        // ...and after: each statement's run, which the simulation's half writes.
        void EitherSettled(Facts f)
        {
            foreach (var run in f.Runs)
                if (run.Either != null && run.Once.Count > 0 && eitherLines.TryGetValue((StatementSyntax)run.Once[0].Node, out var either))
                    foreach (var statement in either.Statements)
                        eitherRuns[statement] = run;
        }

        // A field the Inspector decides, with every line of it written both ways
        bool IsEither(ISymbol field) => field != null && eitherFields.ContainsKey(field.OriginalDefinition) && !eitherDropped.Contains(field.OriginalDefinition);

        // A statement of a line written both ways, which the simulation's half writes whole at its first (EitherStatement)
        bool IsEitherLine(StatementSyntax s) => !eitherWriting && eitherLines.Count > 0 && code != null && eitherRuns.ContainsKey(s);

        // Part of a line written both ways, which its shown half plays as Unity's own: the `Instantiate`, and Unity's
        // `Destroy` of what it made (SimulationCalls).
        bool IsEitherPart(InvocationExpressionSyntax call, CachedModel m)
        {
            if (eitherCalls.Count == 0)
                return false;
            if (eitherCalls.Contains(call))
                return true;
            if (call.ArgumentList.Arguments.Count == 0 || !(m.GetSymbolInfo(call).Symbol is IMethodSymbol destroy) || destroy.Name != "Destroy" || !destroy.IsStatic)
                return false;
            if (call.ArgumentList.Arguments[0].Under<InvocationExpressionSyntax>().Any(eitherCalls.Contains))
                return true;
            return IsEitherMade(call.ArgumentList.Arguments[0].Expression, m);
        }

        // What such a line made, or something of it: `made`, `made.gameObject`, `made.transform.position`
        bool IsEitherMade(ExpressionSyntax value, CachedModel m)
        {
            var e = Strip(value);
            while (e is MemberAccessExpressionSyntax access)
                e = Strip(access.Expression);
            return m.GetSymbolInfo(e).Symbol is ILocalSymbol local && eitherLocals.Contains(local);
        }

        // The simulation's half of a line written both ways, at its first statement: its shown line's send where the
        // Inspector's prefab held none of the simulation's objects (the bake's mark), and its statements as the
        // simulation's own otherwise: `if (gun.shot == UnityEngine.Effect) { Send(...); } else { Spawn(...); }`. The
        // line's other statements are written there. False for every other statement.
        bool EitherStatement(StatementSyntax s, int depth)
        {
            if (!IsEitherLine(s))
                return false;
            var run = eitherRuns[s];
            var either = eitherLines[(StatementSyntax)run.Once[0].Node];
            if (either.Statements[0] != s)
                return Nothing("it's written with the line before it", true);
            string field = Expression(either.Call.ArgumentList.Arguments[0].Expression);
            Line(depth, "if (" + field + " == " + EffectPrefab + ")");
            Line(depth, "{");
            Line(depth + 1, ShownSend(run.Once[0]));
            Line(depth, "}");
            Line(depth, "else");
            Line(depth, "{");
            eitherWriting = true;
            try
            {
                for (int i = 0; i < either.Statements.Count; i++)
                {
                    if (Made(either.Statements, i, depth + 1) is int written && written > 0)
                        i += written - 1;
                    else
                        Statement(either.Statements[i], depth + 1);
                }
            }
            finally
            {
                eitherWriting = false;
            }
            Line(depth, "}");
            eitherWritten = true;
            return true;
        }

        bool eitherWritten;

        // What a line written both ways is, said once at its `Instantiate`'s statement
        void EitherHint(Facts f, ShownRun run, ShownLine line)
        {
            if (line != run.Lines[0])
                return;
            string name = run.Either.Name;
            Report(line.Node, "PCS0924", $"`{Brief(line.Node)}` spawns an entity if `{name}` holds a simulated prefab, and shows a local effect if it doesn't. "
                + $"To allow only one, type the field: `public Bullet {name};` for an entity, or `public ParticleSystem {name};` for an effect.");
        }

        // The mark the bake writes, where the C# is a folder's (a Unity project's bake declares it once, for every
        // assembly with a field the Inspector decides: unity_effects.inc). An empty prefab no line makes.
        string EitherDeclarations() => !eitherWritten ? "" : "\n// The prefab Unity's bake writes in a field the Inspector decides where it holds none of the simulation's objects\n"
            + "// (an effect, which each machine shows): no line makes it\nnamespace UnityEngine\n{\n    prefab Effect { }\n}\n";

        // The class's own field an `Instantiate` is handed, where it is of a type an effect can be made from or the
        // Inspector may decide (Either); null for anything else.
        IFieldSymbol EffectField(ExpressionSyntax given, SyntaxNode at, CachedModel m)
        {
            var e = Strip(given);
            if (!(e is IdentifierNameSyntax || e is MemberAccessExpressionSyntax own && Strip(own.Expression) is ThisExpressionSyntax))
                return null;
            if (!(m.GetSymbolInfo(e).Symbol is IFieldSymbol field) || field.IsStatic || !IsIdentity(field.ContainingType) || !IsEffectType(field.Type) && !IsEitherType(field.Type))
                return null;
            var inside = at.Ancestors().OfType<TypeDeclarationSyntax>().FirstOrDefault();
            if (inside == null || !(m.GetDeclaredSymbol(inside) is INamedTypeSymbol type))
                return null;
            for (var t = type; t != null; t = t.BaseType)
                if (Same(t.OriginalDefinition, field.ContainingType.OriginalDefinition))
                    return field.OriginalDefinition;
            return null;
        }

        // GameObject, and an object of Unity's that is no Transform (a place the simulation has), no physics (the
        // simulation's own), no other component of the packages' and no simulated class (a prefab of one is always a spawn).
        static bool IsEffectType(ITypeSymbol type) =>
            type is INamedTypeSymbol named && (named.Name == "GameObject" && IsUnity(named) || IsUnityObject(named) && !IsPrefabType(named) && !IsPhysics(named));

        // A use of what an effect made, in a statement of its own, that asks Unity's alone: Unity's `Destroy` of it
        // (`Destroy(fx)`, `Destroy(fx, 2f)`, `Destroy(fx.gameObject, 2f)`), or a member of Unity's read, set or called
        // on it (`fx.transform.SetParent(transform)`, `fx.GetComponent<ParticleSystem>().Play()`), or of the game's own
        // MonoBehaviour that is no simulated class (`fx.Boom(size)`), never a component of the simulation's.
        bool UnityAlone(ExpressionSyntax value, CachedModel m)
        {
            // (turned off or on, or asked whether it is: the entity's, as a pool's object is: Identity.Active.Pool)
            if (MadeTurned(value, m))
                return false;
            ExpressionSyntax at = value;
            while (Up(at) is MemberAccessExpressionSyntax access && Strip(access.Expression) == at)
            {
                var member = m.GetSymbolInfo(access).Symbol;
                // (Unity's, or the game's own MonoBehaviour's that is no simulated class: plain C#, as a shown line may call)
                if (member == null || member.IsStatic || !(member.ContainingType is INamedTypeSymbol owner) || !InUnity(owner) && !IsUnityObject(owner))
                    return false;
                if (member is IMethodSymbol asked && (asked.Name.StartsWith("GetComponent", StringComparison.Ordinal) || asked.Name == "TryGetComponent") && !AsksForUnity(asked))
                    return false;
                at = access.Parent is InvocationExpressionSyntax invoked && invoked.Expression == access ? invoked : (ExpressionSyntax)access;
            }
            var up = Up(at);
            if (at != value && (up is ExpressionStatementSyntax || up is AssignmentExpressionSyntax set && Strip(set.Left) == at && Up(set) is ExpressionStatementSyntax))
                return true;
            // ...or a component of Unity's it has, kept in a local of its own (`var particles = fx.GetComponent<ParticleSystem>();`),
            // which is Unity's object as any such local is: what the lines after do with it is a shown line's or refused
            if (at != value && up is EqualsValueClauseSyntax first && first.Parent is VariableDeclaratorSyntax declarator
                && m.GetDeclaredSymbol(declarator) is ILocalSymbol part && IsUnityObject(part.Type) && !IsPrefabType(part.Type) && !IsPhysics(part.Type))
                return true;
            return up is ArgumentSyntax argument && argument.Parent is ArgumentListSyntax list && list.Arguments[0] == argument && list.Parent is InvocationExpressionSyntax destroy
                && m.GetSymbolInfo(destroy).Symbol is IMethodSymbol d && d.Name == "Destroy" && d.IsStatic && IsUnity(d.ContainingType) && d.ContainingType.Name == "Object"
                && Up(destroy) is ExpressionStatementSyntax;
        }

        // A test of whether a field is set where it can be shown with what it guards: the condition of an `if` with no
        // `else`, nothing in it leaving the method or the loop. Elsewhere (`if (hitEffect == null) return;`, `bool has =
        // hitEffect != null;`) the test is the simulation's, which keeps no such field.
        static bool TestedWhereShown(ExpressionSyntax e, CachedModel m)
        {
            if (!TestsSet(e, m) || !(e.AncestorsAndSelf().OfType<StatementSyntax>().FirstOrDefault() is IfStatementSyntax test))
                return false;
            return test.Condition.Span.Contains(e.Span) && test.Else == null
                && !test.Statement.DescendantNodesAndSelf().Any(n => n is ReturnStatementSyntax || n is BreakStatementSyntax || n is ContinueStatementSyntax
                    || n is ThrowStatementSyntax || n is GotoStatementSyntax || n is YieldStatementSyntax);
        }

        // What a refusal says of a field tested on the simulation's line, which would make an effect at `made`
        string Tested(IFieldSymbol field, InvocationExpressionSyntax made)
        {
            SyntaxNode making = made.AncestorsAndSelf().OfType<StatementSyntax>().FirstOrDefault() ?? (SyntaxNode)made;
            // (a local's line is the first of a block, which an `if` with no braces can't hold)
            string fix = making is LocalDeclarationStatementSyntax local && local.Declaration.Variables.Count == 1
                ? "{ var " + local.Declaration.Variables[0].Identifier.ValueText + " = Instantiate(" + field.Name + ", ...); ... }"
                : Brief(making) + (making is ExpressionStatementSyntax ? ";" : "");
            return $"`{field.Name}` is a local effect, so simulated code can't test it. Test it in the View: `View(() => {{ if ({field.Name} != null) {fix} }});`. "
                + $"If its prefab has a simulated class, type the field as that class: `public Enemy {field.Name};`";
        }

        // A test of whether a field is set: `field != null`, `field == null`, `if (field)`, `!field`.
        static bool TestsSet(ExpressionSyntax e, CachedModel m)
        {
            if (Up(e) is BinaryExpressionSyntax b && (b.IsKind(SyntaxKind.EqualsExpression) || b.IsKind(SyntaxKind.NotEqualsExpression))
                && (Strip(b.Left) == e && IsNull(b.Right) || Strip(b.Right) == e && IsNull(b.Left)))
                return true;
            return m.GetTypeInfo(e).ConvertedType?.SpecialType == SpecialType.System_Boolean;
        }

        // Part of a line that makes an effect, which is a shown line, not what the lowering keeps as it is: the
        // `Instantiate`, and Unity's `Destroy` of what it made (Identity.Shown, KeptAsItIs).
        bool IsEffectPart(InvocationExpressionSyntax call, CachedModel m)
        {
            if (effectCalls.Count == 0)
                return false;
            if (effectCalls.Contains(call))
                return true;
            if (call.ArgumentList.Arguments.Count == 0 || !(m.GetSymbolInfo(call).Symbol is IMethodSymbol destroy) || destroy.Name != "Destroy" || !destroy.IsStatic)
                return false;
            if (call.ArgumentList.Arguments[0].Under<InvocationExpressionSyntax>().Any(effectCalls.Contains))
                return true;
            var e = Strip(call.ArgumentList.Arguments[0].Expression);
            while (e is MemberAccessExpressionSyntax || e is InvocationExpressionSyntax)
                e = Strip(e is MemberAccessExpressionSyntax access ? access.Expression : ((InvocationExpressionSyntax)e).Expression);
            return m.GetSymbolInfo(e).Symbol is ILocalSymbol local && effectLocals.Contains(local);
        }

        // Why what an `Instantiate` is handed is no effect, where it is a field of the class's own that would be one
        // but for a line: that line, as a refusal adds it. Empty for anything else.
        string NoEffect(ExpressionSyntax given, SyntaxNode at)
        {
            if (given == null || !(EffectField(given, at, model) is IFieldSymbol field) || !effectsNot.TryGetValue(field, out var why))
                return "";
            var line = why.At.GetLocation().GetLineSpan();
            string where = $"{System.IO.Path.GetFileName(line.Path)} line {line.StartLinePosition.Line + 1}";
            var statement = why.At.AncestorsAndSelf().OfType<StatementSyntax>().FirstOrDefault() ?? why.At;
            switch (why.Why)
            {
                case EffectBar.Made:
                    return $" `{field.Name}` can't be an effect here, because {where} does more with it than a View can (`{Brief(statement)}`).";
                case EffectBar.Tested:
                    return $" `{field.Name}` can't be an effect here, because {where} tests it in simulated code (`{Brief(statement)}`). Test it in the View instead.";
                default:
                    return $" `{field.Name}` can't be an effect here, because {where} uses it in simulated code (`{Brief(statement)}`).";
            }
        }

        // What makes an effect, as a refusal says it can be written
        const string EffectForms = "For a local effect, use a field set in the Inspector (`public GameObject hitEffect;`) and make it in a View: "
            + "`View(() => Instantiate(hitEffect, transform.position, Quaternion.identity));`.";

        // The facts' word for an effect's field: the line that makes the first effect of it, which the bake names
        // where the Inspector puts a prefab that holds an entity there
        string EffectFact(ISymbol member, string kind, Func<string, string> path)
        {
            // A prefab's field the Inspector decides: the bake writes its mark where the prefab holds none of the
            // simulation's objects (unity_effects.inc)
            if (IsEither(member))
                return ", \"either\": true";
            if (!effectFields.TryGetValue(member.OriginalDefinition, out var line) && !(kind == "unity" && viewEffectFields.TryGetValue(member.OriginalDefinition, out line)))
                return "";
            var span = line.GetLocation().GetLineSpan();
            return ", \"effect\": { \"file\": " + Json(path(span.Path)) + ", \"line\": " + (span.StartLinePosition.Line + 1).ToString(System.Globalization.CultureInfo.InvariantCulture) + " }";
        }
    }
}
