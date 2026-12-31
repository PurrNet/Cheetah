// The small forms a Unity script has: a struct's constructor that only sets fields (a function that makes the value),
// whether a float is still the infinity it was set to, Unity's log lines written with a format or handed the object
// they are about, and what to write for a `SendMessage` whose name is a constant. A parameter the code assigns to is
// in Lowerer.Code.cs (`Body`), a lambda that is a block of one `return` in Lowerer.Expressions.cs (`Lambda`), and
// `Time.timeScale` in Lowerer.Identity.Code.cs (`TimeMember`).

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
        // ---- A struct's constructor ----

        // What a constructor of a struct of the game's is to the simulation: a function that makes the value from
        // the fields it sets, or the reason it is none.
        sealed class MadeBy
        {
            public string Name;
            public readonly List<KeyValuePair<string, ExpressionSyntax>> Sets = new List<KeyValuePair<string, ExpressionSyntax>>();
            public string Why;
        }

        readonly Dictionary<ISymbol, MadeBy> makers = new Dictionary<ISymbol, MadeBy>(SymbolEqualityComparer.Default);

        // A constructor that sets fields from what it is handed, and nothing else, is the value written with those
        // fields: `public Wave(int count, float delay) { this.count = count; this.delay = delay; }` makes
        // `Wave { count = count, delay = delay }`, with what the fields it leaves start with (`Starting`, below).
        // Anything more (a statement of another kind, a field read back, a clock, a roll) has
        // no meaning in a value made in one expression, and says what to write.
        MadeBy MakerOf(IMethodSymbol constructor)
        {
            constructor = constructor.OriginalDefinition;
            if (makers.TryGetValue(constructor, out var known))
                return known;
            var made = new MadeBy();
            makers[constructor] = made;
            var type = constructor.ContainingType;
            var syntax = constructor.DeclaringSyntaxReferences.Select(r => r.GetSyntax()).OfType<ConstructorDeclarationSyntax>().FirstOrDefault();
            // The struct's constructors that take something, in the order they are written, are New, New2, ...
            var others = type.InstanceConstructors.Where(c => c.Parameters.Length > 0 && c.DeclaringSyntaxReferences.Length > 0)
                .OrderBy(c => PlaceOf(c.DeclaringSyntaxReferences[0].SyntaxTree)).ThenBy(c => c.DeclaringSyntaxReferences[0].Span.Start).ToList();
            int index = others.FindIndex(c => Same(c, constructor));
            made.Name = PurrName(type) + "_New" + (index <= 0 ? "" : (index + 1).ToString(System.Globalization.CultureInfo.InvariantCulture));
            made.Why = syntax == null ? "isn't in your game's code" : NotAMaker(syntax, constructor, type, made, ModelOf(syntax.SyntaxTree));
            return made;
        }

        string NotAMaker(ConstructorDeclarationSyntax syntax, IMethodSymbol constructor, INamedTypeSymbol type, MadeBy made, CachedModel m)
        {
            if (constructor.IsStatic)
                return "is static";
            if (constructor.Parameters.Length == 0)
                return "takes no parameters";
            if (type.IsGenericType)
                return "is in a generic struct";
            if (syntax.Initializer != null)
                return $"calls another constructor (`{Short(syntax.Initializer)}`)";
            if (constructor.Parameters.FirstOrDefault(p => p.RefKind != RefKind.None || p.IsParams) is IParameterSymbol odd)
                return $"takes `{odd.Name}` as `{(odd.IsParams ? "params" : odd.RefKind == RefKind.Out ? "out" : "ref")}`";
            var lines = new List<ExpressionSyntax>();
            if (syntax.ExpressionBody != null)
                lines.Add(syntax.ExpressionBody.Expression);
            foreach (var statement in syntax.Body?.Statements ?? default)
            {
                if (!(statement is ExpressionStatementSyntax line))
                    return $"has a statement that doesn't set a field (`{Short(statement)}`)";
                lines.Add(line.Expression);
            }
            foreach (var line in lines)
            {
                if (!(line is AssignmentExpressionSyntax set) || !set.IsKind(SyntaxKind.SimpleAssignmentExpression))
                    return $"has a statement that doesn't set a field (`{Short(line)}`)";
                // `(this.count, this.delay) = (count, delay);` sets each in turn
                var targets = set.Left is TupleExpressionSyntax left && set.Right is TupleExpressionSyntax right && left.Arguments.Count == right.Arguments.Count
                    ? left.Arguments.Select((a, i) => new KeyValuePair<ExpressionSyntax, ExpressionSyntax>(a.Expression, right.Arguments[i].Expression)).ToList()
                    : new List<KeyValuePair<ExpressionSyntax, ExpressionSyntax>> { new KeyValuePair<ExpressionSyntax, ExpressionSyntax>(set.Left, set.Right) };
                foreach (var pair in targets)
                {
                    var target = Strip(pair.Key);
                    var field = m.GetSymbolInfo(target).Symbol;
                    bool own = field != null && !field.IsStatic && Same(field.ContainingType, type) && (field is IFieldSymbol || field is IPropertySymbol auto && IsAutoProperty(auto))
                        && (target is IdentifierNameSyntax || target is MemberAccessExpressionSyntax on && on.Expression is ThisExpressionSyntax);
                    if (!own)
                        return $"sets something that isn't its own field (`{Short(pair.Key)}`)";
                    if (made.Sets.Any(s => s.Key == field.Name))
                        return $"sets `{field.Name}` twice";
                    if (NotHanded(pair.Value, type, m) is string why)
                        return why;
                    made.Sets.Add(new KeyValuePair<string, ExpressionSyntax>(field.Name, pair.Value));
                }
            }
            return null;
        }

        // Why a value a constructor sets a field to is more than what the constructor is handed: null where it is not.
        string NotHanded(ExpressionSyntax value, INamedTypeSymbol type, CachedModel m)
        {
            foreach (var node in value.DescendantNodesAndSelf())
            {
                switch (node)
                {
                    case ThisExpressionSyntax _:
                        return "uses `this`";
                    case AssignmentExpressionSyntax _:
                    case AwaitExpressionSyntax _:
                    case AnonymousFunctionExpressionSyntax _:
                    case PrefixUnaryExpressionSyntax up when up.IsKind(SyntaxKind.PreIncrementExpression) || up.IsKind(SyntaxKind.PreDecrementExpression):
                    case PostfixUnaryExpressionSyntax down when down.IsKind(SyntaxKind.PostIncrementExpression) || down.IsKind(SyntaxKind.PostDecrementExpression):
                        return $"does more than set a field (`{Short(value)}`)";
                    case IdentifierNameSyntax id when !(id.Parent is MemberAccessExpressionSyntax of && of.Name == id) && m.GetSymbolInfo(id).Symbol is ISymbol named
                        && !named.IsStatic && Same(named.ContainingType, type) && (named is IFieldSymbol || named is IPropertySymbol || named is IMethodSymbol):
                        return $"reads its own `{named.Name}`";
                    case InvocationExpressionSyntax call when m.GetSymbolInfo(call).Symbol is IMethodSymbol method:
                        if (method.ContainingType?.Name == "Random")
                            return $"uses a random value (`{Short(call)}`)";
                        // (one that only reads what it is handed is given what it reads it from, as the constructor is)
                        if (method.DeclaringSyntaxReferences.Length > 0 && !IsGenerated(method) && MoreThanReads(method) is string more)
                        {
                            Reach(method); // (simulated code all the same: nothing else is said of it)
                            return $"calls `{method.Name}`, which {more}";
                        }
                        break;
                    case MemberAccessExpressionSyntax member when m.GetSymbolInfo(member).Symbol is ISymbol reached && reached.IsStatic
                        && (IsMatchClock(reached) || (reached.ContainingType?.Name == "Time" || reached.ContainingType?.Name == "Random") && (IsUnity(reached.ContainingType) || IsPurrApi(reached))):
                        return $"reads `{reached.ContainingType.Name}.{reached.Name}`";
                }
            }
            return null;
        }

        // What a method a constructor calls does more than read what it is handed: null where it only does that
        string MoreThanReads(IMethodSymbol method)
        {
            var needs = HiddenParameters(Known(method.OriginalDefinition));
            return needs.Any(p => p.StartsWith("mut ", StringComparison.Ordinal)) ? "changes the match"
                : needs.Any(p => new[] { "Time ", "ViewTime ", "Devices ", "Screen " }.Any(of => p.StartsWith(of, StringComparison.Ordinal))) ? "needs the match time, input or the screen" : null;
        }

        // The code of a constructor that makes a value of the game's, which is learned as a method's is: what it asks of an
        // entity it is handed (`position = body.position;`) it asks the World. Null for any other method.
        SyntaxNode MakerDeclaration(IMethodSymbol method) =>
            method.MethodKind == MethodKind.Constructor && !IsIdentity(method.ContainingType) && (method.ContainingType.TypeKind == TypeKind.Struct || IsDataClass(method.ContainingType))
                ? method.DeclaringSyntaxReferences.Select(r => r.GetSyntax()).OfType<ConstructorDeclarationSyntax>().FirstOrDefault() : null;

        // `new Wave(3, 0.5f)`, and a constructor's `: base(...)`: a call of the function the constructor is
        void MakerSite(Facts f, SyntaxNode made)
        {
            if (f.Model.GetSymbolInfo(made).Symbol is IMethodSymbol constructor && MakerDeclaration(constructor.OriginalDefinition) != null)
                f.Calls.Add(new CallSite { Callee = constructor.OriginalDefinition });
        }

        // The call of that function
        string MakerCall(string name, IMethodSymbol constructor, SeparatedSyntaxList<ArgumentSyntax> args, SyntaxNode at) =>
            Called(name, Known(constructor), HandedArguments(args, constructor), at);

        // The first field a constructor of no parameters sets, as its declaration would say it: `public int bar = 1;`
        string StartingValue(ConstructorDeclarationSyntax syntax)
        {
            var m = ModelOf(syntax);
            foreach (var set in syntax.DescendantNodes().OfType<AssignmentExpressionSyntax>().Where(s => s.IsKind(SyntaxKind.SimpleAssignmentExpression)))
                if (m.GetSymbolInfo(set.Left).Symbol is IFieldSymbol field && field.DeclaringSyntaxReferences.Select(r => r.GetSyntax()).OfType<VariableDeclaratorSyntax>().FirstOrDefault()?.Parent is VariableDeclarationSyntax { Parent: FieldDeclarationSyntax declared } of)
                    return $"{declared.Modifiers} {of.Type} {field.Name} = {Short(set.Right)};".TrimStart();
            return "public int count = 1;";
        }

        const string MakerAdvice = "In simulated code, a constructor can only set fields from its parameters.";

        // The function a constructor is: `Wave Wave_New(int count, float delay) { return Wave { count = count, delay = delay }; }`
        void Maker(ConstructorDeclarationSyntax syntax, IMethodSymbol constructor)
        {
            // One of a closed hierarchy's makes its family's value (Lowerer.Values.Hierarchy.cs)
            if (KeptFamily(constructor.ContainingType) is Family family)
            {
                FamilyMaker(syntax, constructor, family);
                return;
            }
            var made = MakerOf(constructor);
            if (made.Why != null)
                return;
            var type = constructor.ContainingType;
            Begin(syntax, "function");
            From(syntax);
            Into(SpaceOf(type), type);
            if (output.Length > 0)
                output.Append('\n');
            string name = TypeName(type, syntax);
            Line(0, name + " " + made.Name + "(" + Parameters(constructor.Parameters, syntax) + ")" + Given(HiddenParameters(code)));
            Line(0, "{");
            var sets = Starting(type, constructor, set => made.Sets.Any(s => s.Key == set)).Concat(made.Sets.Select(s => Word(s.Key) + " = " + Expression(s.Value))).ToList();
            Line(1, "return " + name + " { " + string.Join(", ", sets) + (sets.Count > 0 ? " " : "") + "};");
            Line(0, "}");
        }

        // `new Wave(3, 0.5f)`: the call of the function its constructor is, or null where the type has none of the game's
        string Made(BaseObjectCreationExpressionSyntax creation, INamedTypeSymbol type, SeparatedSyntaxList<ArgumentSyntax> args)
        {
            // (one of a closed hierarchy makes its family's value: Lowerer.Values.Hierarchy.cs)
            if (KeptFamily(type) is Family family)
                return FamilyMade(creation, type, args, family);
            // (a class of the game's that is data is a struct here, and its constructor the same function: Lowerer.Data.cs)
            if (type.TypeKind != TypeKind.Struct && !IsDataClass(type) || IsGenerated(type) || !(model.GetSymbolInfo(creation).Symbol is IMethodSymbol constructor) || constructor.DeclaringSyntaxReferences.Length == 0)
                return null;
            var made = MakerOf(constructor);
            if (made.Why != null)
            {
                Report(creation, "PCS0109", $"The constructor of `{type.Name}` {made.Why}. {MakerAdvice} Use `new {type.Name} {{ field = value }}` instead.");
                return "default";
            }
            if (creation.Initializer != null)
            {
                Report(creation.Initializer, "PCS0109", $"`new {type.Name}(...)` can't also set fields in braces in simulated code. Set them after: `var made = new {type.Name}(...); made.field = value;`");
                return "default";
            }
            // (the struct and the function are written where the game's other declarations are)
            string name = TypeName(type, creation);
            if (inDefault)
            {
                if (HiddenParameters(Known(constructor)).Count > 0)
                    return RefuseAt(creation, "PCS0109", $"The constructor of `{type.Name}` reads another object, which a field's starting value can't do. Set the field in `[On<Events.Spawned>] void OnSpawned()`.");
                return MadeInPlace(name, constructor, made, args);
            }
            Reach(constructor);
            var of = SpaceOf(type);
            return MakerCall((of.Length == 0 || of == space ? "" : of + ".") + made.Name, constructor, args, creation);
        }

        // ---- What a struct's fields start with ----

        // `public int bar = 1;` in a struct is a line of its constructors, in C#: `new Foo()` runs it, and a Foo nobody made
        // (`default`, a field with no value, an array's element, a dictionary's answer for a key it hasn't) is all zeros. So
        // the struct is written without it, and each `new` with it. A class of the game's data is null until it is made, and
        // the match's own structs (a component, an event, an input) have starting values an editor shows and a scene leaves
        // out: those are declared, and their `default` says its zeros (`ZeroOf`).
        static bool StartsInConstructor(INamedTypeSymbol type) =>
            type != null && type.TypeKind == TypeKind.Struct && !IsGenerated(type) && Kind(type) == "struct";

        static ExpressionSyntax InitializerOf(ISymbol member)
        {
            var syntax = member.DeclaringSyntaxReferences.Length == 0 ? null : member.DeclaringSyntaxReferences[0].GetSyntax();
            return (syntax as VariableDeclaratorSyntax)?.Initializer?.Value ?? (syntax as PropertyDeclarationSyntax)?.Initializer?.Value;
        }

        // The fields of a struct of the game's with an initializer, in the order they are written, and that initializer
        IEnumerable<KeyValuePair<ISymbol, ExpressionSyntax>> Initialized(INamedTypeSymbol type)
        {
            if (type.TypeKind != TypeKind.Struct || IsGenerated(type))
                yield break;
            foreach (var member in MembersInOrder(type.OriginalDefinition).Where(m => !m.IsStatic && (m is IFieldSymbol || m is IPropertySymbol)))
            {
                if (InitializerOf(member) is ExpressionSyntax value)
                    yield return new KeyValuePair<ISymbol, ExpressionSyntax>(member, value);
            }
        }

        // What `new` by `constructor` starts a struct's fields with that nothing else sets (`set`), each `field = value`. A
        // struct whose constructors all take something has no `new Foo()` of its own: C#'s is all zeros, as `default` is.
        List<string> Starting(INamedTypeSymbol type, IMethodSymbol constructor, Func<string, bool> set)
        {
            var starts = new List<string>();
            bool runs = constructor != null && !constructor.IsImplicitlyDeclared, inConstructor = StartsInConstructor(type);
            if (type.TypeKind != TypeKind.Struct || runs != inConstructor)
                return starts;
            var saved = model;
            try
            {
                foreach (var field in Initialized(type).Where(f => !set(f.Key.Name)))
                {
                    model = ModelOf(field.Value.SyntaxTree);
                    starts.Add(Word(field.Key.Name) + " = " + (runs ? TagFieldDefault(field.Key, field.Value) ?? DefaultExpression(field.Value) : "default"));
                }
            }
            finally
            {
                model = saved;
            }
            return starts;
        }

        // `default` of one of the match's own structs that declares what its fields start with: its zeros. And of the one enum
        // whose 0 isn't Unity's. Null for any other.
        string ZeroOf(ITypeSymbol type, SyntaxNode at)
        {
            if (IsRigidbodyType2D(type))
                return NoType2D;
            if (!(type is INamedTypeSymbol named) || StartsInConstructor(named) || IsIdentity(named))
                return null;
            var fields = Initialized(named).Select(f => Word(f.Key.Name) + " = default").ToList();
            return fields.Count == 0 ? null : TypeName(named, at) + " { " + string.Join(", ", fields) + " }";
        }

        // What `public Stats stats = new Stats();` starts with, for the bake (`<assembly>.identities.json`): a scene saved
        // before Stats had one of its fields has none of it, and Unity's object keeps what the constructor set. Named from
        // outside every namespace. Nothing for a struct that starts as zeros, which is what one a scene leaves out is.
        string StartsFact(ISymbol field, ITypeSymbol type)
        {
            if (!StartsInConstructor(type as INamedTypeSymbol) || Attribute(field, "Default") != null || !(InitializerOf(field) is ExpressionSyntax value))
                return "";
            string text = "";
            var saved = model;
            HeldBack(() => // (what is wrong with it is said where the field is written)
            {
                model = ModelOf(value.SyntaxTree);
                // `= Presets.Heavy`: a `static readonly` one's own
                for (int i = 0; i < 8 && model.GetSymbolInfo(Strip(value)).Symbol is IFieldSymbol { IsStatic: true, IsReadOnly: true } preset && InitializerOf(preset) is ExpressionSyntax its; i++)
                    model = ModelOf((value = its).SyntaxTree);
                text = Outside(() => DefaultExpression(value));
            });
            model = saved;
            return text.Contains(" = ") ? ", \"starts\": " + Json(text) : "";
        }

        // ---- A constructor in a field's default ----

        // Whether what is lowered is a field's default or a `static readonly` value, a constant that runs no function
        bool inDefault;

        // What a constructor's parameters are, where its value is written in place
        readonly Dictionary<ISymbol, string> handed = new Dictionary<ISymbol, string>(SymbolEqualityComparer.Default);

        string DefaultExpression(ExpressionSyntax value)
        {
            bool outer = inDefault;
            inDefault = true;
            ReachParts(value);
            try
            {
                return Expression(value);
            }
            finally
            {
                inDefault = outer;
            }
        }

        // Refuses the value `member` starts with where something in it has to run: a method of the game's, or text that is
        // made (`"a,b".Split(',')`, `$"{n}x"`). Null where nothing does.
        string WorkedOut(ISymbol member, ExpressionSyntax value)
        {
            foreach (var e in value.DescendantNodesAndSelf(n => !(n is AnonymousFunctionExpressionSyntax)).OfType<ExpressionSyntax>())
            {
                if (!HasToRun(e) || model.GetConstantValue(e).HasValue)
                    continue;
                string code = OneLine(e.ToString(), 48), type = member.ContainingType.Name;
                return RefuseAt(e, "PCS0007", $"`{code}` has to run, and what `{member.Name}` starts with is a constant. Write its value out, or set it "
                    + (member.IsStatic ? "in a field that isn't static."
                        : IsIdentity(member.ContainingType) ? $"in `[On<Events.EarlySpawned>] void OnEarlySpawned() {{ {member.Name} = {OneLine(value.ToString(), 32)}; }}`."
                        : $"on what `new {type}` gives, after the line that makes it."));
            }
            return null;
        }

        bool HasToRun(ExpressionSyntax e)
        {
            bool isText(ExpressionSyntax of) => model.GetTypeInfo(of).Type?.SpecialType == SpecialType.System_String;
            switch (e)
            {
                case InvocationExpressionSyntax call:
                    return model.GetSymbolInfo(call).Symbol is IMethodSymbol method && method.Name != "ToString" && (IsGames(method) || method.ContainingType?.SpecialType == SpecialType.System_String);
                case BaseObjectCreationExpressionSyntax made:
                    return isText(made);
                case ElementAccessExpressionSyntax at:
                    return isText(at.Expression);
                default:
                    return e is InterpolatedStringExpressionSyntax;
            }
        }

        // `public Stat health = new Stat(20);`: the value with the fields its constructor sets, each parameter what
        // it is handed here: `Stat health = Stat { max = 20, current = 20 };`
        string MadeInPlace(string name, IMethodSymbol constructor, MadeBy made, SeparatedSyntaxList<ArgumentSyntax> args)
        {
            constructor = constructor.OriginalDefinition;
            var given = new Dictionary<IParameterSymbol, string>(SymbolEqualityComparer.Default);
            for (int i = 0; i < args.Count; i++)
            {
                var p = args[i].NameColon is NameColonSyntax named ? constructor.Parameters.FirstOrDefault(q => q.Name == named.Name.Identifier.ValueText) : i < constructor.Parameters.Length ? constructor.Parameters[i] : null;
                if (p != null)
                    given[p] = Handed(args[i].Expression, p.Type);
            }
            var saved = model;
            try
            {
                foreach (var p in constructor.Parameters.Where(q => !given.ContainsKey(q)))
                {
                    if (!(p.DeclaringSyntaxReferences.FirstOrDefault()?.GetSyntax() is ParameterSyntax { Default: EqualsValueClauseSyntax omitted }))
                        continue;
                    model = ModelOf(omitted.SyntaxTree);
                    given[p] = Handed(omitted.Value, p.Type);
                }
                foreach (var pair in given)
                    handed[pair.Key] = pair.Value;
                var sets = Starting(constructor.ContainingType, constructor, set => made.Sets.Any(s => s.Key == set));
                foreach (var set in made.Sets)
                {
                    model = ModelOf(set.Value.SyntaxTree);
                    ReachParts(set.Value);
                    sets.Add(Word(set.Key) + " = " + Expression(set.Value));
                }
                return name + " { " + string.Join(", ", sets) + (sets.Count > 0 ? " " : "") + "}";
            }
            finally
            {
                model = saved;
                foreach (var pair in given)
                    handed.Remove(pair.Key);
            }
        }

        // An argument as its parameter has it: a whole number handed to a `float` divides as a float does
        string Handed(ExpressionSyntax argument, ITypeSymbol to)
        {
            string text = Operand(argument);
            return AsNumber(text, argument, to) ?? text;
        }

        // An inlined value (`text`) converted to the numeric type C# gives it where it was declared. Null if it needs no
        // conversion.
        string AsNumber(string text, ExpressionSyntax value, ITypeSymbol to)
        {
            if (!IsNumber(to))
                return null;
            // Purr takes a `default`'s type from where it goes, which an operand doesn't have
            var bare = Strip(value);
            if (bare is DefaultExpressionSyntax || bare.IsKind(SyntaxKind.DefaultLiteralExpression))
                return TypeName(to, value) + "(0)";
            // Null for a conditional or switch that gets its type from its target (`rich ? someByte : someChar`)
            var from = model.GetTypeInfo(value).Type;
            if (from != null)
            {
                if (Same(from, to) || !IsNumber(from) && from.SpecialType != SpecialType.System_Char)
                    return null;
                // Expression has already converted this one
                if (from.SpecialType == SpecialType.System_Int64 && to.SpecialType == SpecialType.System_Single)
                    return null;
            }
            return TypeName(to, value) + "(" + text + ")";
        }

        // ---- Infinity, kept and asked for ----

        // Whether an expression is an infinity written as a constant (`Mathf.Infinity`, `-float.PositiveInfinity`)
        bool InfiniteConstant(ExpressionSyntax e, out bool negative)
        {
            negative = false;
            var value = model.GetConstantValue(e);
            if (!value.HasValue)
                return false;
            if (value.Value is float f && float.IsInfinity(f))
                negative = f < 0;
            else if (value.Value is double d && double.IsInfinity(d))
                negative = d < 0;
            else
                return false;
            return true;
        }

        // `best == Mathf.Infinity`: whether a float is still the infinity it was set to. An infinity is the largest
        // float here (Lowerer.Unity.Math.cs), and a kept one that was added to, taken from or doubled is that number
        // still or IEEE's own infinity, so the test is "at or past the largest float". `!=` is its `!`, which a
        // value that is no number answers as C#'s `!=` does.
        string AgainstInfinity(BinaryExpressionSyntax b)
        {
            bool left = InfiniteConstant(b.Left, out bool negative);
            if (left == InfiniteConstant(b.Right, out bool right))
                return null;
            if (!left)
                negative = right;
            var other = left ? b.Right : b.Left;
            if (model.GetTypeInfo(other).Type?.SpecialType != SpecialType.System_Single)
                return null;
            string test = Operand(other) + (negative ? " <= -" : " >= ") + LargestFloat;
            return b.IsKind(SyntaxKind.EqualsExpression) ? test : "!(" + test + ")";
        }

        // `float.IsInfinity(x)`, `float.IsPositiveInfinity(x)`, `float.IsNegativeInfinity(x)`, `float.IsNaN(x)`,
        // `float.IsFinite(x)`: null for any other name
        string InfinityTest(InvocationExpressionSyntax call, string name)
        {
            var of = call.ArgumentList.Arguments[0].Expression;
            switch (name)
            {
                case "IsPositiveInfinity": return "(" + Operand(of) + " >= " + LargestFloat + ")";
                case "IsNegativeInfinity": return "(" + Operand(of) + " <= -" + LargestFloat + ")";
                case "IsInfinity": return "(Math.Abs(" + Expression(of) + ") >= " + LargestFloat + ")";
                case "IsFinite": return "(Math.Abs(" + Expression(of) + ") < " + LargestFloat + ")";
                case "IsNaN":
                    // No number is the one value that is not itself: its test reads what it is asked of twice
                    if (!Calm(of))
                        return Refused(call, $"Store `{Short(of)}` in a local before calling `float.IsNaN`: `var value = {Short(of)};`");
                    return "(" + Operand(of) + " != " + Operand(of) + ")";
            }
            return null;
        }

        // ---- Unity's log lines ----

        // `Debug.Log(message, context)` and its warning and error: the object a line is about is the Console's to
        // show (a click on the line selects it), and the simulation's log is text, so the line is logged and the
        // object left out. `Debug.LogFormat("{0} of {1:F1}", a, b)`, with or without the object first: the format
        // with its values in their places (Lowerer.Text.cs). Null for the forms that take the message alone.
        string Logged(InvocationExpressionSyntax call, IMethodSymbol method)
        {
            string name = method.Name;
            var args = call.ArgumentList.Arguments;
            // What kind the line is, is said at its start: the simulation has one log
            string kind = name.StartsWith("LogWarning", StringComparison.Ordinal) ? "Warning: " : name.StartsWith("LogError", StringComparison.Ordinal) ? "Error: " : "";
            if ((name == "Log" || name == "LogWarning" || name == "LogError") && args.Count == 2)
            {
                var logged = Strip(args[0].Expression);
                string text = Expression(logged);
                bool isText = model.GetTypeInfo(logged).Type?.SpecialType == SpecialType.System_String;
                if (kind.Length == 0)
                    return "Debug.Log(" + (isText ? text : Logged(logged, text)) + ")";
                return "Debug.Log(\"" + kind + "\" + " + (!isText ? Logged(logged, text) : logged is InterpolatedStringExpressionSyntax ? text : Operand(logged, text)) + ")";
            }
            if (name == "LogFormat" || name == "LogWarningFormat" || name == "LogErrorFormat")
            {
                int formatAt = args.Count > 0 && model.GetTypeInfo(args[0].Expression).Type?.SpecialType == SpecialType.System_String ? 0 : 1;
                if (args.Count <= formatAt || model.GetTypeInfo(args[formatAt].Expression).Type?.SpecialType != SpecialType.System_String)
                    return null;
                var parts = new TextParts();
                if (!Formatted(parts, call, formatAt))
                    return "Debug.Log(\"\")";
                if (parts.Unheld)
                {
                    Unheld(call);
                    return "Debug.Log(\"\")";
                }
                return "Debug.Log(" + (kind.Length == 0 ? "" : "\"" + kind + "\" + ") + parts + ")";
            }
            return null;
        }

        // ---- SendMessage ----

        // `SendMessage("Heal", 5)`, `SendMessageUpwards`, `BroadcastMessage`: one by a constant name that can be called
        // directly was read as its calls before the lowering (Lowerer.Identity.Sent.cs); what reaches here is refused,
        // with the plan's words where it has some.
        string MessageAdvice(InvocationExpressionSyntax call, string name)
        {
            if (SendPlan(call, model, out _, out _, out _) is string why)
                return why;
            return $"`{name}` isn't supported here. Send an event instead (`Send(new Hit {{ ... }})`) and handle it in an [On<Hit>] method.";
        }
    }
}
