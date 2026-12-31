// ...and nothing is done twice, or before its turn. What Purr has for one of the engine's members may name what it's
// asked of more than once (`Pick().forward`: its parents' turn, then its own), or an argument before another
// (`a.DirectionTo(b)` is `b - a`). Where a call that does something is among them, each is worked out first, in C#'s
// order, in a local of its own. The marks of Lowerer.Lost.Effects.cs tell where that is needed.

using System;
using System.Collections.Generic;
using System.Linq;
using System.Text.RegularExpressions;
using Microsoft.CodeAnalysis;
using Microsoft.CodeAnalysis.CSharp;
using Microsoft.CodeAnalysis.CSharp.Syntax;

namespace PurrNet.Cheetah.CSharp
{
    public sealed partial class Lowerer
    {
        readonly Dictionary<IMethodSymbol, bool> looks = new Dictionary<IMethodSymbol, bool>(SymbolEqualityComparer.Default);

        // The Purr of `e`, which `write` makes, with what the engine's member is given worked out once and in C#'s order
        string InTurn(ExpressionSyntax e, Func<string> write)
        {
            int marks = witnessed.Count, said = diagnostics.Count;
            string text = null;
            if (!GivesOther(e, out var given))
            {
                text = write();
                if (text == null || text.IndexOf(Witness) < 0 || diagnostics.Skip(said).Any(d => !LoweringDiagnostic.IsHintId(d.Id)) || !OutOfTurn(e, text, marks, out given))
                    return text;
            }
            if (ahead == null || aheadIn == null || !IsFirstIn(e, aheadIn))
            {
                if (ByFunction(e, write) is string called)
                    return called;
                var first = given.First(value => !DoesNothing(value));
                Report(first, "PCS0132", $"Store `{first}` in a local before this line, then use the local.");
                return text;
            }
            bool made = !aheadMade.Add(e);
            var on = e is InvocationExpressionSyntax asked && ReceiverOf(asked) is ExpressionSyntax receiver ? Whose(receiver) : null;
            foreach (var value in given)
            {
                string name = FormLocal(value, value == given[0] && value.Parent is MemberAccessExpressionSyntax ? "whose" : "given");
                var type = model.GetTypeInfo(value).Type;
                // (`Way(Next()).Normalize();` changes the one it's asked of)
                bool changes = value == on && model.GetSymbolInfo(e).Symbol is IMethodSymbol { ReturnsVoid: true, IsStatic: false, ContainingType: { IsValueType: true } };
                if (!made)
                    ahead.Add((changes ? "mut " : "") + (type != null && type.IsValueType ? TypeName(type, value) : "var") + " " + name + " = " + AsGiven(value) + ";");
                chainKept[value] = name;
            }
            text = write();
            foreach (var value in given)
                chainKept.Remove(value);
            return text;
        }

        // `prices.GetValueOrDefault(id, Next())`: what is given for where there is none is worked out either way in C#, and only
        // where it's needed in Purr
        bool GivesOther(ExpressionSyntax e, out List<ExpressionSyntax> given)
        {
            given = null;
            if (!(e is InvocationExpressionSyntax { ArgumentList: { Arguments: { Count: > 0 } arguments } } call) || CalledName(call) != "GetValueOrDefault" || arguments.All(argument => DoesNothing(argument.Expression)))
                return false;
            var all = GivenTo(e);
            if (all == null)
                return false;
            all.RemoveRange(all.FindLastIndex(value => !DoesNothing(value)) + 1, all.Count - all.FindLastIndex(value => !DoesNothing(value)) - 1);
            PlaceStays(e, all);
            given = all.Select(Whose).Where(value => !IsSteady(value) && !chainKept.ContainsKey(value)).ToList();
            return given.Count > 0;
        }

        // Whether `value` may be named more than once, and where it isn't always worked out: it does nothing, or is in a local by now
        bool IsKept(ExpressionSyntax value) => chainKept.ContainsKey(Whose(value)) || Calm(value) || IsPlace(value) && FoundBy(value).All(IsKept);

        // (as Expression writes one, before it's what the member takes)
        string AsGiven(ExpressionSyntax value)
        {
            string write() => InTurn(value, () => Unconverted(value));
            return IsEffect(value) ? Effect(value, write) : write();
        }

        // ...where no line can go before it (`armed && Pick().forward.y > 0`): a function of what the member is given, which
        // is worked out as it's called. Null where the member needs more than that, what the match has one of and the code's own entity
        string ByFunction(ExpressionSyntax e, Func<string> write)
        {
            var info = model.GetTypeInfo(e);
            var given = GivenTo(e)?.Select(Whose).Where(value => !IsSteady(value) && !chainKept.ContainsKey(value)).ToList();
            var gives = ConvertedTo(info) ?? info.Type;
            if (code == null || given == null || given.Count == 0 || given.Count > 8 || gives == null || gives.SpecialType == SpecialType.System_Void || e is InvocationExpressionSyntax changing && IsPlaceChanged(changing))
                return null;
            for (int i = 0; i < given.Count; i++)
                chainKept[given[i]] = ((char)('a' + i)).ToString();
            string text = Bare(write());
            foreach (var value in given)
                chainKept.Remove(value);
            // What the match has one of, as this code names it, whether the member changes it, and the code's own entity
            bool changes = e is InvocationExpressionSyntax && !OnlyAsks(e);
            var handed = new List<(string Name, string As, string Type)>
            {
                (code.WorldName, "world", (changes && code.World == Access.Write ? "mut " : "") + "World"), (code.TimeName, "time", "Time"),
                (code.PhysicsName, "physics", "Box3D.Physics"), (code.Physics2DName, "physics2D", "Box2D.Physics"), ("this", "own", "Entity"),
            };
            var named = new HashSet<string>();
            // (a word that isn't a member, a call, a field given a value, or `out _`)
            foreach (Match word in Regex.Matches(text, @"(?<![\w.""])(?!out _)[A-Za-z_]\w*(?![\w(<]| = )"))
                if (handed.Any(one => one.Name == word.Value))
                    named.Add(word.Value);
                else if (!(word.Length == 1 && word.Value[0] - 'a' < given.Count && word.Value[0] >= 'a') && !char.IsUpper(word.Value[0])
                    && !(word.Value is "_" or "true" or "false" or "default" or "quaternion" or "float2" or "float3" or "float4"))
                    return null;
            handed.RemoveAll(one => !named.Contains(one.Name));
            foreach (var one in handed)
                text = Regex.Replace(text, @"(?<![\w.])" + one.Name + @"(?!\w)", one.As);
            string member = model.GetSymbolInfo(e).Symbol is ISymbol symbol && symbol.Name != ".ctor" ? symbol.Name : info.Type.Name, name = null;
            string takes = string.Join(", ", handed.Select(one => one.Type + " " + one.As).Concat(given.Select((value, i) => TypeName(model.GetTypeInfo(value).Type, value) + " " + (char)('a' + i))));
            for (int n = 1; name == null || helpers.TryGetValue(name, out string there) && there != Function(name); n++)
                name = "Once" + char.ToUpperInvariant(member[0]) + member.Substring(1) + (n > 1 ? n.ToString() : "");
            string Function(string called) =>
                "// `" + member + "` of what code works out once.\n" + TypeName(gives, e) + " " + called + "(" + takes + ")\n{\n    return " + text + ";\n}\n";
            return Use(name, Function(name)) + "(" + string.Join(", ", handed.Select(one => one.Name).Concat(given.Select(AsGiven))) + ")";
        }

        // Whether `text`, the Purr of one of the engine's members, does something twice, or in another order than C#
        // does. `given`: what it's asked of and its arguments, up to the last that does something
        bool OutOfTurn(ExpressionSyntax e, string text, int marks, out List<ExpressionSyntax> given)
        {
            given = null;
            var all = GivenTo(e);
            if (all == null)
                return false;
            int last = all.FindLastIndex(value => !DoesNothing(value));
            if (last < 0)
                return false;
            all.RemoveRange(last + 1, all.Count - last - 1);
            // Where each came: one that does something comes once, after what is before it in the C# and before what is after it
            bool wrong = false;
            int read = -1, done = -1;
            foreach (var value in all)
            {
                if (chainKept.ContainsKey(Whose(value)))
                    continue;
                var places = PlacesOf(value, text, marks);
                if (places.Count == 0)
                    continue;
                bool acts = !DoesNothing(value);
                wrong |= acts && places.Count > 1 || places[0] < (acts ? Math.Max(read, done) : done);
                read = Math.Max(read, places[places.Count - 1]);
                if (acts)
                    done = Math.Max(done, places[places.Count - 1]);
            }
            // (`(a, b) == (c, d)` asks no further than the first two that differ, after C# has worked all four out)
            if (!wrong && !(e is BinaryExpressionSyntax && last > 0))
                return false;
            PlaceStays(e, all);
            given = all.Select(Whose).Where(value => !IsSteady(value) && !chainKept.ContainsKey(value) && !(value is ThisExpressionSyntax || value is BaseExpressionSyntax)).ToList();
            return given.Count > 0;
        }

        // What one of the engine's members is given: what it's asked of, then its arguments. What two tuples that are compared
        // are made of. Null for anything else
        List<ExpressionSyntax> GivenTo(ExpressionSyntax e)
        {
            if (e is BinaryExpressionSyntax both && IsTupleComparison(both))
                return new[] { both.Left, both.Right }.SelectMany(side => Strip(side) is TupleExpressionSyntax made ? made.Arguments.Select(part => part.Expression) : new[] { side }).ToList();
            if (!(e is InvocationExpressionSyntax || e is MemberAccessExpressionSyntax || e is BaseObjectCreationExpressionSyntax { Initializer: null })
                || !(model.GetSymbolInfo(e).Symbol is ISymbol member) || member.DeclaringSyntaxReferences.Length > 0 || IsGenerated(member)
                || member is IMethodSymbol step && (IsLinq(step) || step.Name == "TryAdd")) // (in C#'s order as they are: a chain's one loop, and KeptToAdd)
                return null;
            var all = new List<ExpressionSyntax>();
            var on = e is InvocationExpressionSyntax { Expression: MemberAccessExpressionSyntax called } ? called.Expression : (e as MemberAccessExpressionSyntax)?.Expression;
            if (on != null && !(model.GetSymbolInfo(on).Symbol is INamespaceOrTypeSymbol))
                all.Add(on);
            var arguments = (e as InvocationExpressionSyntax)?.ArgumentList ?? (e as BaseObjectCreationExpressionSyntax)?.ArgumentList;
            if (arguments != null)
                foreach (var argument in arguments.Arguments)
                {
                    if (!argument.RefKindKeyword.IsKind(SyntaxKind.None))
                        continue;
                    if (argument.Expression is AnonymousFunctionExpressionSyntax)
                        return null;
                    all.Add(argument.Expression);
                }
            return all;
        }

        // `way.Set(Next(), way.x, 0)`, `list.IndexOf(list[^Next()])`: a copy of the place wouldn't be the place, which the call
        // changes, or has another in it by the time it's asked. So of what the member is given, what the place is found by is kept
        void PlaceStays(ExpressionSyntax e, List<ExpressionSyntax> given)
        {
            if (given.Count == 0 || !(e is InvocationExpressionSyntax call) || ReceiverOf(call) != given[0] || !(IsPlaceChanged(call) || IsPlace(given[0]) && IsHeld(model.GetTypeInfo(given[0]).Type)))
                return;
            var place = given[0];
            given.RemoveAt(0);
            given.InsertRange(0, FoundBy(place));
        }

        // A list, a map, an array or text that grows
        static bool IsHeld(ITypeSymbol type) =>
            type is IArrayTypeSymbol || IsBuilder(type) || type?.ContainingNamespace?.ToDisplayString() == "System.Collections.Generic";

        // Whether `call` changes the field, the element or the local it's asked of: `list.Insert(...)`, `way.Set(...)`
        bool IsPlaceChanged(InvocationExpressionSyntax call) =>
            model.GetSymbolInfo(call).Symbol is IMethodSymbol { IsStatic: false } method && ReceiverOf(call) is ExpressionSyntax on && IsPlace(on)
            && (Changes(method, on) || method is { ReturnsVoid: true, ContainingType: { IsValueType: true } });

        // The object a component or a Transform is asked of, which is what the Purr names: `Pick()` of `Pick().transform`
        ExpressionSyntax Whose(ExpressionSyntax value)
        {
            for (var e = Strip(value); ;)
                switch (e)
                {
                    case MemberAccessExpressionSyntax { Name: { Identifier: { ValueText: "transform" or "gameObject" } } } its when IsLibrary(model.GetSymbolInfo(its).Symbol):
                        e = Strip(its.Expression);
                        break;
                    case InvocationExpressionSyntax { Expression: MemberAccessExpressionSyntax { Name: GenericNameSyntax { Identifier: { ValueText: "GetComponent" } } } asked, ArgumentList: { Arguments: { Count: 0 } } }
                        when IsLibrary(model.GetSymbolInfo(asked).Symbol):
                        e = Strip(asked.Expression);
                        break;
                    default:
                        return e;
                }
        }

        // Where the Purr of `value` is in `text`: where the mark of the first effect in it is, of those made from `marks` on,
        // or as it's written where it has none
        List<int> PlacesOf(ExpressionSyntax value, string text, int marks)
        {
            var places = new List<int>();
            foreach (var node in value.DescendantNodesAndSelf())
                if (node is ExpressionSyntax effect && IsEffect(effect))
                {
                    for (int n = marks; n < witnessed.Count; n++)
                        if (witnessed[n] == effect)
                            for (int at = text.IndexOf(MarkOf(n), StringComparison.Ordinal); at >= 0; at = text.IndexOf(MarkOf(n), at + 1, StringComparison.Ordinal))
                            {
                                // (one call may carry more than one mark: it's one place)
                                int end = at + MarkLength;
                                while (end < text.Length && text[end] == Witness)
                                    end += MarkLength;
                                if (!places.Contains(end))
                                    places.Add(end);
                            }
                    if (places.Count > 0)
                    {
                        places.Sort();
                        return places;
                    }
                }
            if (IsSteady(value) || value is ThisExpressionSyntax)
                return places;
            string whole = Expression(value);
            if (whole.Length == 0 || whole.IndexOf(Witness) >= 0)
                return places;
            for (int at = text.IndexOf(whole, StringComparison.Ordinal); at >= 0; at = text.IndexOf(whole, at + whole.Length, StringComparison.Ordinal))
                if (!(at > 0 && IsNamePart(text[at - 1]) && IsNamePart(whole[0]))
                    && !(at + whole.Length < text.Length && IsNamePart(text[at + whole.Length]) && IsNamePart(whole[whole.Length - 1])))
                    places.Add(at);
            return places;
        }

        static bool IsNamePart(char c) => char.IsLetterOrDigit(c) || c == '_';

        // Whether `e` is worked out before anything else in the line, and always
        bool IsFirstIn(SyntaxNode e, SyntaxNode line)
        {
            for (var at = e; at != line;)
                switch (at.Parent)
                {
                    case null:
                        return false;
                    case ArgumentSyntax argument:
                        if (!(argument.Parent is ArgumentListSyntax { Parent: ExpressionSyntax of } list) || list.Arguments.TakeWhile(other => other != argument).Any(other => !IsSteady(other.Expression))
                            || of is InvocationExpressionSyntax call && ReceiverOf(call) is ExpressionSyntax on && !(on is ThisExpressionSyntax) && !(model.GetSymbolInfo(on).Symbol is INamespaceOrTypeSymbol))
                            return false;
                        at = of;
                        break;
                    case MemberAccessExpressionSyntax member when member.Expression == at:
                    case ElementAccessExpressionSyntax element when element.Expression == at:
                    case InvocationExpressionSyntax made when made.Expression == at:
                    case CastExpressionSyntax _:
                        at = at.Parent;
                        break;
                    default:
                        if (!ComesFirst(at, at.Parent))
                            return false;
                        at = at.Parent;
                        break;
                }
            return true;
        }

        // `Mathf.Max(Next(), 3);`: what it's given does something, and the statement leaves what the engine's member gives,
        // which is all the member does. `line`: its Purr, which may say so
        bool OnlyGives(ExpressionSyntax statement, string line)
        {
            if (!(Strip(statement) is InvocationExpressionSyntax call && model.GetSymbolInfo(call).Symbol is IMethodSymbol { ReturnsVoid: false, DeclaringSyntaxReferences: { Length: 0 } } method))
                return false;
            if (line.StartsWith("Random.", StringComparison.Ordinal)) // Its next one is another
                return true;
            bool gives = OnlyAsks(call)
                || line.StartsWith("Math.", StringComparison.Ordinal) || line[0] == '!' || line[line.Length - 1] != ')';
            // (one of LINQ's, or a list's with a lambda, in C#'s order as it is: what the lambda does counts)
            return gives && (GivenTo(call)?.Any(value => !DoesNothing(value)) ?? OnlyAsks(call) && !DoesNothing(call));
        }

        // `Pick().Translate(way);`, `Pick().GetParent<Node3D>().Rotation = way;`: whose member the statement is, where a call
        // of the game's own says it and does something, is worked out before the statement, whose lines may name it more
        // than once. What it kept, or null
        ExpressionSyntax WhoseFirst(SyntaxNode statement, int depth)
        {
            var e = statement is ExpressionStatementSyntax s ? s.Expression : statement as ExpressionSyntax;
            var place = e is AssignmentExpressionSyntax set ? set.Left : e is InvocationExpressionSyntax call ? call.Expression
                : e is PostfixUnaryExpressionSyntax post ? post.Operand : (e as PrefixUnaryExpressionSyntax)?.Operand;
            if (code == null || !(place is MemberAccessExpressionSyntax || place is ElementAccessExpressionSyntax))
                return null;
            if (statement is StatementSyntax line ? IsGodotSpawnLine(line) : IsGodotHost && GodotAddsNew(e, out _, out _) != null) // (which has an order of its own, with the lines before it)
                return null;
            var from = Whose(FoundFrom(place));
            // (`Pick().other.transform.Translate(way);`, `all[Next()].transform...`: up to what the engine's member is asked of)
            while (from.Parent is MemberAccessExpressionSyntax { Name: { } named } && model.GetSymbolInfo(named).Symbol is IFieldSymbol { DeclaringSyntaxReferences: { Length: > 0 } }
                || from.Parent is ElementAccessExpressionSyntax element && element.Expression == from)
            {
                if (from.Parent == place)
                    return null;
                from = (ExpressionSyntax)from.Parent;
            }
            // (a list there is no copy's, and is changed where it is: `Pick().marks.Add(3);`)
            if (IsPlace(from) && model.GetTypeInfo(from).Type is var of && !(IsIdentity(of) || IsEntityObject(of) || IsGodotObject(of)))
                return null;
            if (chainKept.ContainsKey(from) || !(from.AncestorsAndSelf().Skip(1).SkipWhile(at => at is ParenthesizedExpressionSyntax).FirstOrDefault() is MemberAccessExpressionSyntax member)
                || !(model.GetSymbolInfo(member).Symbol is ISymbol asked) || asked.DeclaringSyntaxReferences.Length > 0
                || !(from is InvocationExpressionSyntax whose ? model.GetSymbolInfo(whose).Symbol is IMethodSymbol method && (method.DeclaringSyntaxReferences.Length > 0 || OnlyAsks(whose)) : IsPlace(from) || LetsAnglesGo(e, from))
                || model.GetTypeInfo(from).Type?.IsReferenceType != true || DoesNothing(from))
                return null;
            // (purrc's hints say what a call or a place is by its own line, and one of several by no name: compiler/src/untested.c)
            string name = FormLocal(from, from is InvocationExpressionSyntax || IsPlace(from) ? "whose" : "purrWhose");
            From(statement);
            LineOf(depth, from, () => "var " + name + " = " + Expression(from) + ";");
            chainKept[from] = name;
            return from;
        }

        // `Pick().Translate(Next(), Space());`: the lines a change of another's component is written as aren't in the order of
        // what it's given, so where one after the first does something, each is worked out before them
        List<ExpressionSyntax> GivenFirst(ExpressionSyntax statement, int depth)
        {
            var kept = new List<ExpressionSyntax>();
            if (!(statement is InvocationExpressionSyntax call) || !(model.GetSymbolInfo(call).Symbol is IMethodSymbol method) || method.DeclaringSyntaxReferences.Length > 0)
                return kept;
            var given = call.ArgumentList.Arguments.Where(argument => argument.RefKindKeyword.IsKind(SyntaxKind.None)).Select(argument => Whose(argument.Expression)).Where(value => !IsSteady(value)).ToList();
            int last = given.FindLastIndex(value => !DoesNothing(value));
            if (last <= 0)
                return kept;
            // (`Other.transform.Translate(...)`: whose, which C# reads before them)
            var on = ReceiverOf(call) is ExpressionSyntax receiver ? Whose(receiver) : null;
            if (on != null && !chainKept.ContainsKey(on) && model.GetSymbolInfo(on).Symbol is IFieldSymbol or IPropertySymbol)
                given.Insert(0, on);
            last = given.FindLastIndex(value => !DoesNothing(value));
            for (int i = 0; i <= last; i++)
            {
                var type = model.GetTypeInfo(given[i]).Type;
                string name = FormLocal(given[i], given[i] == on ? "whose" : "given");
                LineOf(depth, given[i], () => (type != null && type.IsValueType ? TypeName(type, given[i]) : "var") + " " + name + " = " + Expression(given[i]) + ";");
                chainKept[given[i]] = name;
                kept.Add(given[i]);
            }
            return kept;
        }

        // Whether working `e` out does nothing: it only reads, however often it's done. The game's own methods are looked into
        bool DoesNothing(SyntaxNode e)
        {
            foreach (var node in e.DescendantNodesAndSelf())
                switch (node)
                {
                    case AssignmentExpressionSyntax set when !SetsMember(set) && !IsOwnLocal(set.Left, e):
                    case AwaitExpressionSyntax _:
                    case PrefixUnaryExpressionSyntax up when (up.IsKind(SyntaxKind.PreIncrementExpression) || up.IsKind(SyntaxKind.PreDecrementExpression)) && !IsOwnLocal(up.Operand, e):
                    case PostfixUnaryExpressionSyntax down when (down.IsKind(SyntaxKind.PostIncrementExpression) || down.IsKind(SyntaxKind.PostDecrementExpression)) && !IsOwnLocal(down.Operand, e):
                        return false;
                    case MemberAccessExpressionSyntax member when member.Name.Identifier.ValueText.IndexOf("andom", StringComparison.Ordinal) >= 0 || model.GetSymbolInfo(member).Symbol is IPropertySymbol { ContainingType: { Name: "Random" } }:
                        return false;
                    case InvocationExpressionSyntax call when !DoesNothingCalled(call):
                        return false;
                }
            return true;
        }

        // A local of the code looked at: no one else sees it changed
        bool IsOwnLocal(ExpressionSyntax place, SyntaxNode within) =>
            Strip(place) is IdentifierNameSyntax name && model.GetSymbolInfo(name).Symbol is ILocalSymbol local
            && local.DeclaringSyntaxReferences.Any(r => r.SyntaxTree == within.SyntaxTree && within.Span.Contains(r.Span));

        bool DoesNothingCalled(InvocationExpressionSyntax call)
        {
            if (!(model.GetSymbolInfo(call).Symbol is IMethodSymbol method))
                return true;
            method = (method.ReducedFrom ?? method).OriginalDefinition;
            if (IsQuiet(method) || method.DeclaringSyntaxReferences.Length == 0 && OnlyAsks(call))
                return true;
            if (method.DeclaringSyntaxReferences.Length == 0 || method.IsAbstract || method.IsVirtual || method.IsOverride)
                return false;
            if (looks.TryGetValue(method, out bool known))
                return known;
            looks[method] = false; // (one that calls itself)
            var was = model;
            bool only = true;
            foreach (var declared in method.DeclaringSyntaxReferences)
            {
                var body = declared.GetSyntax();
                model = ModelOf(body);
                only &= DoesNothing(body);
            }
            model = was;
            return looks[method] = only;
        }
    }
}
