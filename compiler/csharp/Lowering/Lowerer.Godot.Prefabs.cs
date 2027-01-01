// Godot's PackedScene as a value: what simulated code instantiates is a prefab, as a prefab's field is in Unity's C#
// (Identity.Prefabs, whose flow finds every name one goes through). The addon bakes each scene as a prefab and gives each
// field its own (`"prefabFields"` of the manifest); a scene code loads by a path it says is that prefab's name (`"loaded"`).
//
// `Prefab<Box>` where every `Instantiate<T>()`, cast and `as` of what the names it goes through hold asks for one class,
// or for classes with one in common, and `Prefab` otherwise. What `ChangeSceneToPacked` is given is one too (Godot.Scenes): the
// manifest says of each field and path whether it is only that, so the addon bakes no whole scene into the prefab a level's value is.
//
// Then what a node code has made is wherever it goes: `AddChild` of one puts it where its parent has it
// (`Godot.PutUnder`, and `Godot.PutBeside` for `AddSibling`: packages/godot/scenes.purr), whether the method made it itself (Godot.Nodes), a field or a list
// kept it or another method gave it.

using System;
using System.Collections.Generic;
using System.Globalization;
using System.Linq;
using System.Text;
using Microsoft.CodeAnalysis;
using Microsoft.CodeAnalysis.CSharp;
using Microsoft.CodeAnalysis.CSharp.Syntax;

namespace PurrNet.Cheetah.CSharp
{
    public sealed partial class Lowerer
    {
        // A `Scene.Instantiate<T>()` of the simulation's: the names its scene is read from, and the class asked of what it
        // makes (null: none of the game's)
        sealed class GodotInstantiation
        {
            public InvocationExpressionSyntax Call;
            public SyntaxNode Either;         // The whole `a ? X.Instantiate<T>() : Y.Instantiate<T>()` it is a side of
            public List<ISymbol> From;
            public string Path;               // ...or the path it is loaded by
            public INamedTypeSymbol Asked;
        }

        readonly List<GodotInstantiation> godotInstantiations = new List<GodotInstantiation>();
        // ...and each `ChangeSceneToPacked(scene)`, which makes no node
        readonly List<GodotInstantiation> godotLevelChanges = new List<GodotInstantiation>();
        // The names a map's `TryGetValue(key, out kept)` gives a scene, with the map's
        readonly List<(ISymbol To, ISymbol From)> prefabTaken = new List<(ISymbol, ISymbol)>();
        // The paths that names are given, where the code says them: `Next = GD.Load<PackedScene>("res://level_2.tscn");`
        readonly List<(string Path, ISymbol To)> godotNamedTo = new List<(string, ISymbol)>();
        // The paths code instantiates, and whether it may name any
        readonly SortedSet<string> godotLoaded = new SortedSet<string>(StringComparer.Ordinal);
        bool godotLoads;

        static bool IsGodotInstantiate(IMethodSymbol method) => method != null && method.Name == "Instantiate" && IsGodotPackedScene(method.ContainingType);

        static bool IsGodotInstantiate(ExpressionSyntax e, CachedModel m) => e is InvocationExpressionSyntax && IsGodotInstantiate(m.GetSymbolInfo(e).Symbol as IMethodSymbol);

        // Whether a value is a node a scene is instantiated into: `Scene.Instantiate<T>()`, `Scene.Instantiate() as T`,
        // `(T)Scene.Instantiate()`, and either side of a `?:`. `type`: what the code has it as
        static bool GodotInstantiates(ExpressionSyntax value, CachedModel m, out INamedTypeSymbol type)
        {
            type = null;
            if (value == null)
                return false;
            INamedTypeSymbol asked = null;
            var e = Strip(value);
            while (e is CastExpressionSyntax || e is BinaryExpressionSyntax b && b.IsKind(SyntaxKind.AsExpression))
            {
                asked ??= m.GetTypeInfo(e).Type as INamedTypeSymbol;
                e = Strip(e is CastExpressionSyntax cast ? cast.Expression : ((BinaryExpressionSyntax)e).Left);
            }
            if (e is ConditionalExpressionSyntax either)
            {
                if (!GodotInstantiates(either.WhenTrue, m, out var one) || !GodotInstantiates(either.WhenFalse, m, out var other))
                    return false;
                type = asked ?? (Same(one, other) ? one : m.GetTypeInfo(either).Type as INamedTypeSymbol ?? m.GetTypeInfo(either).ConvertedType as INamedTypeSymbol);
                return type != null;
            }
            if (!IsGodotInstantiate(e, m))
                return false;
            type = asked ?? (((IMethodSymbol)m.GetSymbolInfo(e).Symbol).TypeArguments is { Length: 1 } given ? given[0] : m.GetTypeInfo(e).Type) as INamedTypeSymbol;
            return type != null;
        }

        // A value with the casts around it
        static ExpressionSyntax WithCasts(ExpressionSyntax e)
        {
            while (e.Parent is ParenthesizedExpressionSyntax || e.Parent is CastExpressionSyntax || e.Parent is PostfixUnaryExpressionSyntax sure && sure.IsKind(SyntaxKind.SuppressNullableWarningExpression)
                || e.Parent is BinaryExpressionSyntax b && b.IsKind(SyntaxKind.AsExpression) && b.Left == e)
                e = (ExpressionSyntax)e.Parent;
            return e;
        }

        // What a scene is taken from: the queue of `Line.Dequeue()`, the map a loop's `pair.Value` is of. null for any other
        ExpressionSyntax GodotTakenFrom(ExpressionSyntax e, CachedModel m)
        {
            if (!IsGodotHost)
                return null;
            if (e is InvocationExpressionSyntax call && CalledName(call) is "Dequeue" or "Pop" or "Peek" && ReceiverOf(call) is ExpressionSyntax held
                && m.GetTypeInfo(held).Type is INamedTypeSymbol line && (IsQueue(line) || IsStack(line)) && PrefabOf(line) != null)
                return held;
            return e is MemberAccessExpressionSyntax { Name: { Identifier: { ValueText: "Value" } } } member && IsGodotPackedScene(m.GetTypeInfo(e).Type) ? GodotEntryOf(m.GetSymbolInfo(Strip(member.Expression)).Symbol) : null;
        }

        // The map a loop's variable is an entry of: `foreach (var pair in Scenes)`. null for any other name
        ExpressionSyntax GodotEntryOf(ISymbol name) => IsGodotHost && name is ILocalSymbol entry && IsCollection(entry.Type, "KeyValuePair") && IsGodotPackedScene(((INamedTypeSymbol)entry.Type).TypeArguments[1])
            && entry.DeclaringSyntaxReferences.FirstOrDefault()?.GetSyntax() is ForEachStatementSyntax loop ? loop.Expression : null;

        // The name a new collection is written into: `Line = new()`, `var line = new Queue<PackedScene>();`. null for any other place
        ISymbol GodotGoesTo(ExpressionSyntax e, CachedModel m)
        {
            if (!IsGodotHost)
                return null;
            var value = WithCasts(e);
            return value.Parent switch
            {
                EqualsValueClauseSyntax { Parent: SyntaxNode declared } => m.GetDeclaredSymbol(declared),
                AssignmentExpressionSyntax set when set.Right == value => m.GetSymbolInfo(Uncast(set.Left)).Symbol,
                ArgumentSyntax { Parent: { Parent: InvocationExpressionSyntax call } } argument when m.GetSymbolInfo(call).Symbol is IMethodSymbol method => ParameterOf(argument, method),
                _ => null,
            };
        }

        // The scenes a new list or map is written with: `{ Usual, Rare }`, `{ [3] = Rare }`, `{ { 3, Rare } }`
        static IEnumerable<ExpressionSyntax> GodotWritten(InitializerExpressionSyntax written) => written.Expressions.Select(one => one switch
        {
            AssignmentExpressionSyntax set => set.Right,
            InitializerExpressionSyntax pair => pair.Expressions.LastOrDefault() ?? one,
            _ => one,
        });

        // ...and the new list or map that has one of them
        static ExpressionSyntax GodotWrittenIn(ExpressionSyntax scene)
        {
            var at = scene.Parent is AssignmentExpressionSyntax { Left: ImplicitElementAccessSyntax _ } set && set.Right == scene ? set.Parent : scene.Parent;
            if (!(at is InitializerExpressionSyntax list))
                return null;
            while (list.Parent is InitializerExpressionSyntax outer)
                list = outer;
            return list.Parent as ExpressionSyntax ?? list;
        }

        // ---- Which names hold a scene the match instantiates ----

        void GodotScenes(Queue<ISymbol> work)
        {
            if (!IsGodotHost)
                return;
            godotLoads = GameTrees("Load").Any();
            godotListed = GameTrees("Scenes").Any();
            if (godotListed)
                foreach (var tree in GameTrees("Scenes"))
                {
                    CachedModel m = null;
                    foreach (var call in tree.All<InvocationExpressionSyntax>())
                        if (CalledName(call) == "Scenes" && GodotLists(call, m ??= ModelOf(tree), out _) && OnSimulation(call, m) && GodotGoesTo(call, m) is ISymbol kept)
                            Holds(kept, call, work);
                }
            foreach (var tree in GameTrees("Instantiate"))
            {
                CachedModel m = null;
                foreach (var call in tree.All<InvocationExpressionSyntax>())
                {
                    if (!(call.Expression is MemberAccessExpressionSyntax { Name: { Identifier: { ValueText: "Instantiate" } } } on))
                        continue;
                    m ??= ModelOf(tree);
                    if (!IsGodotInstantiate(call, m) || !OnSimulation(call, m))
                        continue;
                    var whole = WithCasts(call);
                    GodotInstantiates(whole, m, out var asked);
                    var made = new GodotInstantiation { Call = call, From = Sources(on.Expression, m).Select(Definition).ToList(), Path = GodotLoaded(on.Expression, m), Asked = IsIdentity(asked) ? asked : null };
                    for (var side = whole; side.Parent is ConditionalExpressionSyntax either && either.Condition != side; side = WithCasts(either))
                        made.Either = either;
                    godotInstantiations.Add(made);
                    foreach (var symbol in made.From)
                        Holds(symbol, call, work);
                }
            }
            foreach (var tree in GameTrees("ChangeSceneToPacked"))
                foreach (var call in tree.All<InvocationExpressionSyntax>())
                {
                    if (CalledName(call) != "ChangeSceneToPacked" || call.ArgumentList.Arguments.Count != 1 || !(ModelOf(tree) is CachedModel m) || !IsGodotSceneChange(m.GetSymbolInfo(call).Symbol as IMethodSymbol) || !OnSimulation(call, m))
                        continue;
                    var scene = call.ArgumentList.Arguments[0].Expression;
                    var change = new GodotInstantiation { Call = call, From = Sources(scene, m).Select(Definition).ToList(), Path = GodotLoaded(scene, m) };
                    godotLevelChanges.Add(change);
                    foreach (var symbol in change.From)
                        Holds(symbol, call, work);
                }
            GodotTestedScenes(work);
        }

        // One the code only tests or compares (`if (Rare != null)`, `Next == Usual`) is a value too
        void GodotTestedScenes(Queue<ISymbol> work)
        {
            var names = new HashSet<string>(StringComparer.Ordinal);
            foreach (var tree in GameTrees("PackedScene"))
                foreach (var name in tree.All<SimpleNameSyntax>())
                    if (name.Identifier.ValueText == "PackedScene")
                        foreach (var declared in name.Ancestors().Where(at => at is VariableDeclarationSyntax or ParameterSyntax or LocalFunctionStatementSyntax or MemberDeclarationSyntax).Take(1))
                            names.UnionWith(declared switch
                            {
                                VariableDeclarationSyntax of => of.Variables.Select(v => v.Identifier.ValueText),
                                ParameterSyntax parameter => new[] { parameter.Identifier.ValueText },
                                PropertyDeclarationSyntax property => new[] { property.Identifier.ValueText },
                                MethodDeclarationSyntax method => new[] { method.Identifier.ValueText },
                                LocalFunctionStatementSyntax within => new[] { within.Identifier.ValueText },
                                _ => Array.Empty<string>(),
                            });
            GodotTupledScenes(names, work);
            if (names.Count == 0)
                return;
            foreach (var tree in GameTrees(names))
            {
                CachedModel m = null;
                foreach (var test in tree.All<ExpressionSyntax>())
                    foreach (var value in test switch
                    {
                        BinaryExpressionSyntax two when two.IsKind(SyntaxKind.EqualsExpression) || two.IsKind(SyntaxKind.NotEqualsExpression) => new[] { two.Left, two.Right },
                        IsPatternExpressionSyntax pattern => new[] { pattern.Expression },
                        _ => Array.Empty<ExpressionSyntax>(),
                    })
                    {
                        if (value is LiteralExpressionSyntax)
                            continue;
                        m ??= ModelOf(tree);
                        if (!IsGodotPackedScene(m.GetTypeInfo(value).Type) || !OnSimulation(value, m))
                            continue;
                        foreach (var symbol in Sources(value, m))
                            Holds(symbol, test, work);
                    }
            }
        }

        // The names one value goes through, by the one that stands for them all
        readonly Dictionary<ISymbol, ISymbol> godotSceneOver = new Dictionary<ISymbol, ISymbol>(SymbolEqualityComparer.Default);

        ISymbol GodotSceneTop(ISymbol symbol)
        {
            while (godotSceneOver.TryGetValue(symbol, out var next))
                symbol = next;
            return symbol;
        }

        // The class each name's scenes have at their root: the names one value goes through hold one type
        void GodotSceneClasses()
        {
            if (!IsGodotHost)
                return;
            void join(ISymbol one, ISymbol other)
            {
                if (!prefabs.Contains(one) || !prefabs.Contains(other))
                    return;
                one = GodotSceneTop(one);
                other = GodotSceneTop(other);
                if (!Same(one, other))
                    godotSceneOver[one] = other;
            }
            foreach (var (value, m, to) in prefabHanded)
                foreach (var from in Sources(value, m))
                    join(Definition(from), Definition(to));
            foreach (var (to, from) in prefabTaken)
                join(Definition(from), Definition(to));
            foreach (var one in godotInstantiations.GroupBy(made => made.Either ?? made.Call))
            {
                var names = one.SelectMany(made => made.From).ToList();
                foreach (var name in names.Skip(1))
                    join(names[0], name);
            }
            var asked = new Dictionary<ISymbol, INamedTypeSymbol>(SymbolEqualityComparer.Default);
            foreach (var made in godotInstantiations)
                foreach (var name in made.From.Where(prefabs.Contains).Select(GodotSceneTop).Distinct<ISymbol>(SymbolEqualityComparer.Default))
                    asked[name] = asked.TryGetValue(name, out var before) ? InCommon(before, made.Asked) : made.Asked;
            foreach (var name in godotUntold)
                asked[GodotSceneTop(name)] = null;
            foreach (var symbol in prefabs)
                if (IsGodotPackedScene(PrefabOf(TypeHeld(symbol))) && asked.TryGetValue(GodotSceneTop(symbol), out var type) && type != null)
                    prefabClass[symbol] = type;
        }

        // The nearest class two are, or are under. null for none
        static INamedTypeSymbol InCommon(INamedTypeSymbol one, INamedTypeSymbol other) =>
            one == null || other == null ? null : Lineage(one).FirstOrDefault(type => IsUnder(other, type));

        // ---- A scene by its path ----

        // The prefab the build makes of the scene at a path: `res://enemies/ball-2.tscn` is `Scene_enemies__ball_x2d_2`. No two paths
        // have one name, as it reads back from the left: `__` is `/`, `_x` and a hex digit start a character's code, which ends at
        // the next `_`, and any other `_` is itself. So a `_` that would read as one of those is written by its code, as is anything
        // but a letter and a digit, and only a last `.tscn` is left out. The addon has the same rule (PurrLowerScene.prefab_of)
        internal static string GodotScenePrefab(string path) => GodotNameOf(path, "Scene_", ".tscn");

        // The same of any file (PurrLowerScene.name_of), whose usual ending `ends` is left out
        static string GodotNameOf(string path, string starts, string ends)
        {
            if (path.StartsWith("res://", StringComparison.Ordinal))
                path = path.Substring(6);
            if (path.EndsWith(ends, StringComparison.Ordinal))
                path = path.Substring(0, path.Length - ends.Length);
            bool plain(int at) => at >= 0 && at < path.Length && (path[at] >= 'a' && path[at] <= 'z' || path[at] >= 'A' && path[at] <= 'Z' || path[at] >= '0' && path[at] <= '9');
            bool hex(int at) => at < path.Length && (path[at] >= '0' && path[at] <= '9' || path[at] >= 'a' && path[at] <= 'f');
            var name = new StringBuilder(starts);
            for (int i = 0; i < path.Length; i++)
            {
                char c = path[i];
                if (plain(i) || c == '_' && plain(i - 1) && plain(i + 1) && !(path[i + 1] == 'x' && hex(i + 2)))
                    name.Append(c);
                else if (c == '/')
                    name.Append("__");
                else
                {
                    bool pair = char.IsHighSurrogate(c) && i + 1 < path.Length && char.IsLowSurrogate(path[i + 1]);
                    name.Append("_x").Append((pair ? char.ConvertToUtf32(c, path[++i]) : c).ToString("x", CultureInfo.InvariantCulture)).Append('_');
                }
            }
            return name.ToString();
        }

        string GodotLoadedName(string path)
        {
            godotLoaded.Add(path);
            return "GodotScenes." + GodotScenePrefab(path);
        }

        // `GD.Load(path)` and `ResourceLoader.Load(path)`, of whatever they load
        static bool IsGodotLoad(ExpressionSyntax e, CachedModel m, out ExpressionSyntax path)
        {
            path = null;
            if (!(e is InvocationExpressionSyntax call) || !(CalledName(call) is "Load") || !(m.GetSymbolInfo(call).Symbol is IMethodSymbol { Name: "Load" } method)
                || !IsGodot(method.ContainingType) || !(method.ContainingType.Name is "GD" or "ResourceLoader"))
                return false;
            path = ArgumentFor(call, method, "path");
            return path != null;
        }

        // The path of the scene a value is, where the code says it: `GD.Load<PackedScene>("res://ball.tscn")`, cast or not, and
        // a name that is one and nothing else (`static readonly PackedScene Ball = GD.Load<...>(...);`). null for any other
        string GodotLoaded(ExpressionSyntax e, CachedModel m)
        {
            if (!godotLoads || e == null)
                return null;
            var value = Uncast(e);
            if (IsGodotLoad(value, m, out var path))
                return IsGodotPackedScene(m.GetTypeInfo(Strip(e)).Type) && m.GetConstantValue(path) is { HasValue: true, Value: string said } && said.StartsWith("res://", StringComparison.Ordinal) ? said : null;
            if (!(value is IdentifierNameSyntax || value is MemberAccessExpressionSyntax || value is MemberBindingExpressionSyntax))
                return null;
            var symbol = Definition(m.GetSymbolInfo(value).Symbol);
            return symbol is IFieldSymbol || symbol is IPropertySymbol ? GodotLoadedBy(symbol) : null;
        }

        // ...and one by a path worked out as the game runs: `GD.Load<PackedScene>($"res://items/{id}.tscn")`. The addon bakes every
        // scene it may be (`"finds"` of the manifest), and `GodotScenes.Named` picks one, of no class its type says
        bool GodotFinds(ExpressionSyntax e, CachedModel m, out ExpressionSyntax path)
        {
            path = null;
            return godotLoads && e != null && IsGodotLoad(Uncast(e), m, out path) && IsGodotPackedScene(m.GetTypeInfo(Strip(e)).Type) && !m.GetConstantValue(path).HasValue;
        }

        bool godotFinds;

        string GodotFoundText(ExpressionSyntax path)
        {
            godotFinds = true;
            return GodotFoundName + Expression(path) + ")";
        }

        const string GodotFoundName = "GodotScenes.Named(";

        // Every scene with a class at its root: `Match.Scenes<Item>()`. The addon bakes each (`"lists"` of the manifest) and writes
        // the function that gives them, a list of prefabs of no class its type says
        bool GodotLists(ExpressionSyntax e, CachedModel m, out ITypeSymbol of)
        {
            of = null;
            if (!godotListed || !(e != null && Strip(e) is InvocationExpressionSyntax call) || CalledName(call) != "Scenes"
                || !(m.GetSymbolInfo(call).Symbol is IMethodSymbol { TypeArguments: { Length: 1 } asked } method) || !IsPurr(method.ContainingType, "Match"))
                return false;
            of = asked[0];
            return true;
        }

        // ...and one of them, by its place: `Match.Scenes<Item>()[i]`
        bool GodotListsOne(ExpressionSyntax e, CachedModel m) => godotListed && e != null && Strip(e) is ElementAccessExpressionSyntax element && GodotLists(element.Expression, m, out _);

        bool godotListed; // Whether code may ask for any
        readonly SortedSet<string> godotLists = new SortedSet<string>(StringComparer.Ordinal);

        const string GodotListedName = "GodotScenes.Every";

        string GodotListText(InvocationExpressionSyntax call)
        {
            if (!GodotLists(call, model, out var of))
                return null;
            if (!(of is INamedTypeSymbol type) || !IsIdentity(type))
                return NotAComponent(call, of, "Match.Scenes");
            godotLists.Add(Qualified(type));
            return GodotListedName + Qualified(type).Replace('.', '_') + "()";
        }

        readonly Dictionary<ISymbol, string> godotLoadedBy = new Dictionary<ISymbol, string>(SymbolEqualityComparer.Default);

        // ...by the field or the property: one declared with it that no line changes and the Inspector doesn't set
        string GodotLoadedBy(ISymbol symbol)
        {
            if (!IsGodotPackedScene(TypeHeld(symbol)) || symbol.DeclaringSyntaxReferences.Length != 1)
                return null;
            if (godotLoadedBy.TryGetValue(symbol, out var known))
                return known;
            godotLoadedBy[symbol] = null; // (one that names itself)
            var syntax = symbol.DeclaringSyntaxReferences[0].GetSyntax();
            var given = syntax is PropertyDeclarationSyntax property
                ? property.ExpressionBody?.Expression ?? property.Initializer?.Value ?? property.AccessorList?.Accessors.FirstOrDefault(a => a.IsKind(SyntaxKind.GetAccessorDeclaration))?.ExpressionBody?.Expression
                : InitializerOf(symbol);
            if (given == null || IsGodotExported(symbol) || !(GodotLoaded(given, ModelOf(syntax.SyntaxTree)) is string path) || GodotScenesGiven(symbol).Count > 0)
                return null;
            return godotLoadedBy[symbol] = path;
        }

        static bool IsGodotExported(ISymbol symbol) => symbol.GetAttributes().Any(a => a.AttributeClass?.Name == "ExportAttribute");

        // Whether a value's text names a prefab somewhere: a prefab's name is a value only where a Prefab is asked for
        bool GodotNamesLoaded(ExpressionSyntax e, CachedModel m) => godotLoads && GodotPicks(e, one => GodotLoaded(one, m) != null);

        // Whether a value is one that the test finds, or may be: a side of a `?:` or a `??`, an arm of a switch, what `other?.Scene` asks for
        static bool GodotPicks(ExpressionSyntax e, Func<ExpressionSyntax, bool> test)
        {
            if (e == null)
                return false;
            e = Strip(e);
            return test(e) || e switch
            {
                ConditionalExpressionSyntax either => GodotPicks(either.WhenTrue, test) || GodotPicks(either.WhenFalse, test),
                BinaryExpressionSyntax b when b.IsKind(SyntaxKind.CoalesceExpression) => GodotPicks(b.Left, test) || GodotPicks(b.Right, test),
                BinaryExpressionSyntax b when b.IsKind(SyntaxKind.AsExpression) => GodotPicks(b.Left, test),
                CastExpressionSyntax cast => GodotPicks(cast.Expression, test),
                ConditionalAccessExpressionSyntax maybe => GodotPicks(LastAsked(maybe).WhenNotNull, test),
                SwitchExpressionSyntax picks => picks.Arms.Any(arm => GodotPicks(arm.Expression, test)),
                _ => false,
            };
        }

        // ---- A scene tested by a pattern ----

        // `Rare is { }`, `Rare is PackedScene scene`, `Rare is not { } scene`: whether there is one, which `named` has then
        static bool GodotIsScene(IsPatternExpressionSyntax test, CachedModel m, out bool there, out SingleVariableDesignationSyntax named)
        {
            there = true;
            var asked = test.Pattern;
            for (; asked is UnaryPatternSyntax || asked is ParenthesizedPatternSyntax; asked = (asked as UnaryPatternSyntax)?.Pattern ?? ((ParenthesizedPatternSyntax)asked).Pattern)
                there ^= asked is UnaryPatternSyntax;
            named = (asked as RecursivePatternSyntax)?.Designation as SingleVariableDesignationSyntax ?? (asked as DeclarationPatternSyntax)?.Designation as SingleVariableDesignationSyntax;
            bool of(ExpressionSyntax type) => type == null || m.GetSymbolInfo(type).Symbol is INamedTypeSymbol its && IsGodotPackedScene(its);
            return asked switch
            {
                RecursivePatternSyntax parts => (parts.PropertyPatternClause?.Subpatterns.Count ?? 0) == 0 && parts.PositionalPatternClause == null && of(parts.Type),
                DeclarationPatternSyntax declared => of(declared.Type),
                TypePatternSyntax type => of(type.Type),
                ConstantPatternSyntax type => !IsNull(type.Expression) && of(type.Expression), // (`is not PackedScene`)
                _ => false,
            };
        }

        string GodotSceneTested(IsPatternExpressionSyntax test)
        {
            if (!IsGodotHost || !GodotIsScene(test, model, out bool there, out var named))
                return null;
            if (named == null)
                return PrefabSide(test.Expression, null) + (there ? " != default" : " == default");
            var root = GodotPickedClass(test.Expression, prefabClass.TryGetValue(model.GetDeclaredSymbol(named), out var its) ? its : null);
            return (there ? "" : "!") + GodotSceneThere(root) + "(" + Expression(test.Expression) + ", out var " + named.Identifier.ValueText + ")";
        }

        // The function that says whether there is a scene, and names it
        string GodotSceneThere(INamedTypeSymbol root)
        {
            string of = GodotPrefabOf(root, whole: true), name = GodotPrefabName("GodotSceneThere", root);
            return Use(name, "// Whether a PackedScene is there, and which: the left side of C#'s `??`, `is PackedScene scene`\n" + $"bool {name}({of} scene, out {of} kept) {{ kept = scene; return scene != default; }}\n");
        }

        // ---- A scene in a tuple ----

        // The names given a scene out of a tuple, whose Purr type says no class of it: `Prefab`, whatever is asked of them
        readonly HashSet<ISymbol> godotUntold = new HashSet<ISymbol>(SymbolEqualityComparer.Default);

        // `option.Scene` of a `(PackedScene Scene, int Weight)`
        static bool IsGodotTupleScene(ExpressionSyntax e, CachedModel m) =>
            e is MemberAccessExpressionSyntax && m.GetSymbolInfo(e).Symbol is IFieldSymbol { ContainingType: { IsTupleType: true } } field && IsGodotPackedScene(field.Type);

        // A tuple with a scene in it, or a list of them
        static bool HoldsGodotTuple(ITypeSymbol type) => type switch
        {
            IArrayTypeSymbol array => HoldsGodotTuple(array.ElementType),
            INamedTypeSymbol { IsTupleType: true } tuple => tuple.TupleElements.Any(e => IsGodotPackedScene(e.Type)),
            INamedTypeSymbol { TypeArguments: { Length: 1 } of } => HoldsGodotTuple(of[0]),
            _ => false,
        };

        // A list, a map or a tuple with a scene in it, however deep
        static bool HoldsGodotScene(ITypeSymbol type) =>
            IsGodotPackedScene(type) || type is IArrayTypeSymbol array && HoldsGodotScene(array.ElementType) || type is INamedTypeSymbol named && named.TypeArguments.Any(HoldsGodotScene);

        // What to keep scenes in, for a field that simulated code can't read them from. A line that names one: null for none
        static string GodotScenesHeldWords(ISymbol field, ITypeSymbol type) =>
            $"`{field.Name}` can't hold scenes for simulated code as {An(Describe(type))}. Use a `List<PackedScene>`, a `PackedScene[]`, a `Dictionary<int, PackedScene>`, or a list of a struct with a `PackedScene` field.";

        static string GodotScenesHeldWords(SyntaxNode line, CachedModel m) => line.DescendantNodesAndSelf().OfType<SimpleNameSyntax>().Select(name => m.GetSymbolInfo(name).Symbol)
            .Where(s => (s is IFieldSymbol || s is IPropertySymbol) && IsIdentity(s.ContainingType) && TypeHeld(s) is ITypeSymbol type && !IsGodotCollections(type) && HoldsGodotScene(type) && PrefabOf(type) == null)
            .Select(s => GodotScenesHeldWords(s, TypeHeld(s))).FirstOrDefault();

        // Whether simulated code changes a field's scene, which a view would read as the Inspector set it
        bool GodotSceneChanged(ISymbol symbol) => prefabs.Contains(Definition(symbol)) && (symbol is IFieldSymbol || symbol is IPropertySymbol) && GodotSceneSet(Definition(symbol));

        static string GodotSceneChangedWords(ISymbol symbol, string view) =>
            $"Simulated code changes `{symbol.Name}`, and {view} would read the scene the Inspector set. Use a separate `[Export] public PackedScene` field for a scene you only show.";

        // `(Usual, 3)`: the names a tuple's scenes are read from
        void GodotTupledScenes(HashSet<string> names, Queue<ISymbol> work)
        {
            foreach (var tree in GameTrees(new HashSet<string>(names, StringComparer.Ordinal) { "PackedScene" }))
            {
                CachedModel m = null;
                foreach (var tuple in tree.All<TupleExpressionSyntax>())
                    foreach (var one in tuple.Arguments)
                    {
                        if (one.Expression is DeclarationExpressionSyntax)
                            continue;
                        m ??= ModelOf(tree);
                        if (!IsGodotPackedScene(m.GetTypeInfo(one.Expression).Type) || !OnSimulation(tuple, m))
                            continue;
                        foreach (var symbol in Sources(one.Expression, m))
                        {
                            Holds(symbol, tuple, work);
                            if (tuple.Parent is AssignmentExpressionSyntax) // (`(First, Second) = (Second, First);`)
                                godotUntold.Add(symbol);
                        }
                    }
            }
        }

        // Each value that one is, or may be: the sides of a `?:` and of a `??`, the arms of a switch
        static IEnumerable<ExpressionSyntax> GodotSides(ExpressionSyntax e) => Uncast(e) switch
        {
            ConditionalExpressionSyntax either => GodotSides(either.WhenTrue).Concat(GodotSides(either.WhenFalse)),
            BinaryExpressionSyntax b when b.IsKind(SyntaxKind.CoalesceExpression) => GodotSides(b.Left).Concat(GodotSides(b.Right)),
            SwitchExpressionSyntax picks => picks.Arms.SelectMany(arm => GodotSides(arm.Expression)),
            ConditionalAccessExpressionSyntax maybe => GodotSides(LastAsked(maybe).WhenNotNull),
            var one => new[] { one },
        };

        // The class that a value's scenes have, where each that says what it holds says the one: a scene's name and `null` are
        // whatever is asked for. `asked`: what they are where none of them says
        INamedTypeSymbol GodotPickedClass(ExpressionSyntax e, INamedTypeSymbol asked = null) => GodotPickedClass(GodotSides(e), asked);

        INamedTypeSymbol GodotPickedClass(IEnumerable<ExpressionSyntax> sides, INamedTypeSymbol asked)
        {
            var said = sides.Where(one => !IsNull(one) && !(one.IsKind(SyntaxKind.ThrowExpression) || one.IsKind(SyntaxKind.DefaultLiteralExpression)) && GodotLoaded(one, model) == null).Select(one => PrefabClassOf(one, model)).ToList();
            return said.Count == 0 ? asked : said.All(type => type != null && Same(type, said[0])) ? said[0] : null;
        }

        // `whole`: for a function that is outside every namespace
        string GodotPrefabOf(INamedTypeSymbol root, bool whole = false) => root == null ? "Prefab" : "Prefab<" + (whole ? Qualified(root) : ComponentName(root)) + ">";
        static string GodotPrefabName(string name, INamedTypeSymbol root) => name + (root == null ? "" : "_" + Qualified(root).Replace(".", "_"));

        // `Rare ?? Usual`. C# works out the right side only where the left has none, so one that does something is written in a
        // `?:`, and a left side that does is kept by its test
        string GodotSceneOr(BinaryExpressionSyntax either)
        {
            if (GodotLoaded(either.Left, model) != null) // (always there)
                return Expression(either.Left);
            var root = GodotPickedClass(either);
            // `other?.Known ?? Usual`, whose `Known` is always one scene: the `?.` is all there is to ask
            if (Uncast(either.Left) is ConditionalAccessExpressionSyntax access && GodotNamesLoaded(access, model) && MaybeAccess(access) is Maybe { There: string asked } known)
            {
                string one = asked + " ? " + known.Read + " : " + Expression(either.Right);
                return GodotSides(either).All(side => IsNull(side) || GodotLoaded(side, model) != null) ? "(" + one + ")" : GodotPicked(one, root);
            }
            string of = GodotPrefabOf(root, whole: true);
            if (!GodotDoes(either.Right))
            {
                string name = GodotPrefabName("GodotSceneOr", root);
                return Use(name, "// C#'s `??` of two PackedScenes\n" + $"{of} {name}({of} scene, {of} otherwise) {{ return scene != default ? scene : otherwise; }}\n")
                    + "(" + Expression(either.Left) + ", " + Expression(either.Right) + ")";
            }
            string left = Expression(either.Left), picked;
            if (IsPlace(either.Left) && Calm(either.Left) && !GodotDoes(either.Left))
            {
                picked = left + " != default ? " + left;
            }
            else
            {
                string kept = FormLocal(either, "kept");
                picked = GodotSceneThere(root) + "(" + left + ", out var " + kept + ") ? " + kept;
            }
            picked += " : " + Expression(either.Right);
            return GodotNamesLoaded(either.Right, model) || GodotSides(either).Any(one => !IsNull(one) && !Same(PrefabClassOf(one, model), root)) ? GodotPicked(picked, root) : "(" + picked + ")";
        }

        // Whether what a scene's name is read from does something: `Nearest().Known`, whose `Known` is always one scene
        bool GodotLoadedDoes(ExpressionSyntax e) => Uncast(e) is MemberAccessExpressionSyntax of && GodotDoes(of.Expression);

        // A scene by its name, once what it is read from has run
        string GodotLoadedText(ExpressionSyntax e, string path)
        {
            string name = GodotLoadedName(path);
            if (!GodotLoadedDoes(e))
                return name;
            var of = ((MemberAccessExpressionSyntax)Uncast(e)).Expression;
            var type = model.GetTypeInfo(of).Type;
            if (!IsIdentity(type) && !IsGodotEntityNode(type))
                return RefuseAt(of, "PGC0003", $"Keep `{Short(of)}` in a local on a line before this one, then read `{LastName(e)}` from the local.");
            return "(" + EntityText(of) + " != default ? " + name + " : default)";
        }

        // The scene an `Instantiate` is called on, as the Spawn takes it. `root`: the class its value says it has at its root.
        // null, said, for what is no scene the match can make
        string GodotSceneText(ExpressionSyntax value, INamedTypeSymbol asked, out INamedTypeSymbol root)
        {
            root = null;
            var e = Uncast(value);
            if (e is ConditionalExpressionSyntax either)
            {
                string condition = Condition(either.Condition), one = GodotSceneText(either.WhenTrue, asked, out var its), other = GodotSceneText(either.WhenFalse, asked, out var others);
                if (one == null || other == null)
                    return null;
                bool named = GodotNamesLoaded(ReceiverOf(Uncast(either.WhenTrue)), model) || GodotNamesLoaded(ReceiverOf(Uncast(either.WhenFalse)), model);
                root = named ? GodotPickedClass(GodotSides(either).Select(side => ReceiverOf(side)).SelectMany(GodotSides), asked) : Same(its, others) ? its : null;
                string picked = condition + " ? " + one + " : " + other;
                return named ? GodotPicked(picked, root) : picked;
            }
            var scene = ReceiverOf(e) is ExpressionSyntax on ? Strip(on) : null;
            if (scene == null || !IsPrefabValue(scene, model))
            {
                NoPrefab(e, scene, null);
                return null;
            }
            Came(e); // (it's the Spawn that has this scene)
            if (GodotNamesLoaded(scene, model) && (GodotLoaded(scene, model) == null || GodotLoadedDoes(scene)))
                return GodotPicked(Expression(scene), root = GodotPickedClass(scene, asked));
            root = PrefabClassOf(scene, model);
            return Expression(scene);
        }

        // Whether the parenthesis at a place in a text closes at its end
        static bool WholeIn(string text, int from)
        {
            int depth = 0;
            for (int i = from; i < text.Length; i++)
                if (text[i] == '(')
                    depth++;
                else if (text[i] == ')' && --depth == 0)
                    return i == text.Length - 1;
                else if (i == from)
                    return false;
            return false;
        }

        // One of several scenes, some of them by their names: a value of the type they are asked for as
        string GodotPicked(string text, INamedTypeSymbol root)
        {
            string of = GodotPrefabOf(root, whole: true), name = GodotPrefabName("GodotScenePicked", root), bare = text;
            while (WholeIn(bare, 0))
                bare = bare.Substring(1, bare.Length - 2);
            if (bare.StartsWith(name + "(", StringComparison.Ordinal) && WholeIn(bare, name.Length)) // (it is one already)
                return bare;
            return Use(name, "// One of several scenes\n" + $"{of} {name}({of} scene) {{ return scene; }}\n") + "(" + text + ")";
        }

        // What is no scene the match can instantiate, and what to write. null for what is no PackedScene
        string GodotNoScene(SyntaxNode at, ExpressionSyntax given, ISymbol kept)
        {
            if (given != null && !IsGodotPackedScene(model.GetTypeInfo(given).Type))
                return null;
            const string fix = "Use an `[Export] public PackedScene` field, or say the scene's path in the code: `GD.Load<PackedScene>(\"res://enemies/ball.tscn\")`.";
            if (given == null)
                return RefuseAt(at, "PGC0003", "Simulated code can only instantiate a scene through a PackedScene. " + fix);
            string what = "`" + Short(given) + "`";
            // (a local that has one says what gave it)
            var from = Uncast(given);
            for (int i = 0; i < 8 && model.GetSymbolInfo(from).Symbol is ILocalSymbol local && local.DeclaringSyntaxReferences.FirstOrDefault()?.GetSyntax() is VariableDeclaratorSyntax { Initializer: { Value: var its } }; i++)
                from = Uncast(its);
            if (IsGodotLoad(from, model, out var path) && model.GetConstantValue(path) is { HasValue: true, Value: string said })
                return RefuseAt(at, "PGC0003", $"The build finds a scene by its `res://` path, and `{said}` isn't one. Write the scene's path: `GD.Load<PackedScene>(\"res://enemies/ball.tscn\")`.");
            for (var e = from; e != null; e = e is MemberAccessExpressionSyntax through ? Uncast(through.Expression) : e is ElementAccessExpressionSyntax element ? Uncast(element.Expression) : null)
            {
                var symbol = model.GetSymbolInfo(e).Symbol;
                if (IsGodotCollections(TypeHeld(symbol)))
                    return RefuseAt(at, "PGC0003", $"Simulated code can't read the scenes of `{symbol.Name}`, {An(Describe(TypeHeld(symbol)))}. " + (TypeHeld(symbol) is INamedTypeSymbol { TypeArguments: { Length: 2 } } map
                        ? $"Make it two arrays, one of its keys: `[Export] public {map.TypeArguments[0].ToDisplayString(SymbolDisplayFormat.MinimallyQualifiedFormat)}[] {symbol.Name}Keys;`, `[Export] public PackedScene[] {symbol.Name};`."
                        : $"Make it an array, which the Inspector shows the same: `[Export] public PackedScene[] {symbol.Name};`."));
                if (!(symbol is IFieldSymbol || symbol is IPropertySymbol { IsIndexer: false }))
                    continue;
                if (symbol.IsStatic)
                    return RefuseAt(at, "PGC0003", $"{what} is static, and simulated code can't read a scene from a static that code sets. Put `[Export] public PackedScene {symbol.Name};` on the simulated node that instantiates it, or say its scene where it's declared: `static readonly PackedScene {symbol.Name} = GD.Load<PackedScene>(\"res://enemies/ball.tscn\");`.");
                if (!KeepsPrefabs(symbol.ContainingType) && !IsGodot(symbol.ContainingType))
                    return RefuseAt(at, "PGC0003", $"{what} is read from `{symbol.ContainingType.Name}`, which isn't simulated. Put `[Export] public PackedScene {symbol.Name};` on the simulated node that instantiates it.");
            }
            return RefuseAt(at, "PGC0003", $"Simulated code can't {(kept == null ? "instantiate" : "keep")} {what}, which isn't a scene the build knows. " + fix);
        }

        // ---- A node code has made, as a value ----

        // `Scene.Instantiate<T>()` anywhere but where a local is declared with it or a call adds it, which Godot.Nodes writes with
        // the lines that say what it's made with: `Kept = Scene.Instantiate<Box>();`, `return ...;`, `Setup(...);`
        string GodotMadeValue(InvocationExpressionSyntax call)
        {
            if (code == null)
                return RefuseAt(call, "PGC0003", $"`{Short(call)}` makes a node of the match, which only a method can do. Move it into a [Simulate], [On<T>] or [Command] method.");
            var whole = WithCasts(call);
            if (!GodotInstantiates(whole, model, out var type) || !IsGodotSpawned(type))
                return RefuseAt(call, "PGC0003", GodotNotSpawned(type));
            if (whole.AncestorsAndSelf().TakeWhile(at => at is ExpressionSyntax).OfType<ConditionalAccessExpressionSyntax>().LastOrDefault(maybe => maybe.WhenNotNull.Span.Contains(whole.Span)) is ConditionalAccessExpressionSyntax asked)
                return RefuseAt(call, "PGC0003", $"`{Short(asked)}` makes no node where `{Short(asked.Expression)}` is null. Ask first: `if ({Short(asked.Expression)} != null)`, and instantiate in it.");
            switch (whole.Parent)
            {
                case ExpressionStatementSyntax _:
                case ArrowExpressionClauseSyntax { Parent: MethodDeclarationSyntax { ReturnType: PredefinedTypeSyntax { Keyword: { ValueText: "void" } } } }:
                    return RefuseAt(call, "PGC0003", $"The node `{Short(call)}` makes is never added to the scene. Add it: `AddChild({Short(call)});` or `AddSibling({Short(call)});`.");
                case ConditionalExpressionSyntax _:
                case BinaryExpressionSyntax _:
                case SwitchExpressionArmSyntax _:
                    return RefuseAt(call, "PGC0003", $"Simulated code can't instantiate `{Short(call)}` in the middle of an expression. Use an `if` with an `else`, and instantiate in each, or pick the scene first: `var scene = rare ? Rare : Usual;`.");
                case MemberAccessExpressionSyntax _:
                case ConditionalAccessExpressionSyntax _:
                case IsPatternExpressionSyntax _:
                    return RefuseAt(call, "PGC0003", $"Keep the node `{Short(call)}` makes in a local first: `var node = {Short(call)};`. Then use it, and add it to the scene.");
            }
            string name = whole.Parent is AssignmentExpressionSyntax given ? Short(given.Left) : whole.Parent is EqualsValueClauseSyntax { Parent: VariableDeclaratorSyntax declared } ? declared.Identifier.ValueText : null;
            if (!GodotGoesOn(whole, model))
                return RefuseAt(call, "PGC0003", GodotNeverAdded(name));
            if (whole.Parent is AssignmentExpressionSyntax { Parent: ExpressionStatementSyntax line } set && GodotSayLeft(call, model.GetSymbolInfo(Uncast(set.Left)).Symbol, line, model)
                || whole.Parent is EqualsValueClauseSyntax { Parent: VariableDeclaratorSyntax { Parent: { Parent: LocalDeclarationStatementSyntax decl } } one } && GodotSayLeft(call, model.GetDeclaredSymbol(one), decl, model))
                return "default";
            string scene = GodotSceneText(call, IsIdentity(type) ? type : null, out var root);
            return scene == null ? "default" : GodotAs(type, root, scene, "Spawn(" + scene + ")");
        }

        static string GodotNotSpawned(ITypeSymbol type) =>
            $"The match has no `{(type == null ? "node" : Describe(type))}`. Instantiate the scene as the simulated class on its root, or as a `Node3D` or a `Node2D`. To make one only to show, use `View(() => ...)`.";

        static string GodotNeverAdded(string name) => name == null
            ? "This node is never added to the scene in the tick that makes it. Keep it in a local, `var node = Scene.Instantiate<T>();`, and call `AddChild(node);` or `AddSibling(node);` after that, with no wait before it."
            : $"`{name}` is never added to the scene in the tick that makes it. Call `AddChild({name});` or `AddSibling({name});` after it, with no wait before that.";

        // A Spawn as the class its scene is instantiated as, where the scene's value doesn't say it. (One by its name does:
        // purrc knows what is at its root.)
        string GodotAs(INamedTypeSymbol type, INamedTypeSymbol root, string scene, string spawn) =>
            IsIdentity(type) && !Same(root, type) && (!scene.StartsWith("GodotScenes.", StringComparison.Ordinal) || scene.StartsWith(GodotFoundName, StringComparison.Ordinal) || scene.StartsWith(GodotListedName, StringComparison.Ordinal)) ? "Entity<" + ComponentName(type) + ">(" + spawn + ")" : spawn;

        // Whether a node instantiated as the type is one the match has: a simulated class's, one of Godot's own that a simulated
        // node is, or an interface of theirs
        bool IsGodotSpawned(INamedTypeSymbol type) => IsIdentity(type) || IsGodotEntityNode(type) || IsSimulatedInterface(type);

        // What an `Instantiate` reads to know its scene: what it's called on, and a `?:`'s condition with each side's
        static IEnumerable<ExpressionSyntax> GodotScenesOf(ExpressionSyntax made) => Uncast(made) is ConditionalExpressionSyntax either
            ? GodotScenesOf(either.WhenTrue).Concat(GodotScenesOf(either.WhenFalse)).Prepend(either.Condition) : new[] { ReceiverOf(Uncast(made)) };

        // Whether the scene an `Instantiate` is called on is the same on any line after it: one by its path, this node's own field
        // that only the Inspector sets, a local or a parameter given once
        bool GodotSceneSteady(ExpressionSyntax made)
        {
            if (!(Uncast(made) is InvocationExpressionSyntax call))
                return false;
            var e = Uncast(ReceiverOf(call));
            if (GodotLoaded(e, model) != null)
                return !GodotLoadedDoes(e);
            var symbol = Definition(model.GetSymbolInfo(e).Symbol);
            return (e is IdentifierNameSyntax || e is MemberAccessExpressionSyntax { Expression: ThisExpressionSyntax _ })
                && (symbol is ILocalSymbol || symbol is IParameterSymbol || symbol is IFieldSymbol || symbol is IPropertySymbol property && IsAutoProperty(property)) && !GodotSceneSet(symbol);
        }

        // Whether simulated code gives a name its scenes, past where it is declared
        bool GodotSceneSet(ISymbol symbol)
        {
            if (!godotSceneSet.TryGetValue(symbol, out bool set))
                godotSceneSet[symbol] = set = GodotScenesGiven(symbol).Any(given => given.Value == null || OnSimulation(given.Value, given.Model));
            return set;
        }

        // ...and whether the line that declares it gives it one: `PackedScene bomb = GD.Load<PackedScene>("res://bomb.tscn");`
        bool GodotSceneDeclared(ISymbol symbol) => symbol.DeclaringSyntaxReferences.Any(reference =>
        {
            var syntax = reference.GetSyntax();
            var given = new List<(ExpressionSyntax Value, CachedModel Model)>();
            if (((syntax as VariableDeclaratorSyntax)?.Initializer ?? (syntax as PropertyDeclarationSyntax)?.Initializer)?.Value is ExpressionSyntax first)
                GodotGivenIn(first, ModelOf(reference.SyntaxTree), given);
            return given.Any(one => !IsNull(one.Value) && !Strip(one.Value).IsKind(SyntaxKind.DefaultLiteralExpression) && !(Strip(one.Value) is DefaultExpressionSyntax));
        });

        readonly Dictionary<ISymbol, bool> godotSceneSet = new Dictionary<ISymbol, bool>(SymbolEqualityComparer.Default);

        // Whether a node is added to the scene in the tick that makes it or freed there, or goes where the code may do so. The match has it from
        // its Spawn on, and Godot from its `AddChild`: one added a tick later would do in the match what it doesn't in Godot
        bool GodotGoesOn(ExpressionSyntax made, CachedModel m) => GodotGoesOn(made, m, new Dictionary<(SyntaxNode, int, string), bool>());

        bool GodotGoesOn(ExpressionSyntax made, CachedModel m, Dictionary<(SyntaxNode, int, string), bool> seen)
        {
            var value = WithCasts(made);
            switch (value.Parent)
            {
                case ConditionalExpressionSyntax either:
                    return either.Condition != value && GodotGoesOn(either, m, seen);
                case BinaryExpressionSyntax either:
                    return either.IsKind(SyntaxKind.CoalesceExpression) && GodotGoesOn(either, m, seen);
                case ElementAccessExpressionSyntax element:
                    return GodotGoesOn(element, m, seen);
                case InitializerExpressionSyntax list:
                    return GodotGoesOn(list.Parent as ExpressionSyntax ?? list, m, seen);
                case EqualsValueClauseSyntax { Parent: VariableDeclaratorSyntax declared }:
                    return GodotGoesOn(m.GetDeclaredSymbol(declared), value, value.Span.End, m, seen);
                case AssignmentExpressionSyntax set:
                {
                    var place = Uncast(set.Left);
                    while (place is ElementAccessExpressionSyntax element)
                        place = Uncast(element.Expression);
                    // (`Kept = Held.Target = Scene.Instantiate<T>();`: by either)
                    return set.Right == value && (GodotGoesOn(m.GetSymbolInfo(place).Symbol, set, set.Span.End, m, seen)
                        || WithCasts(set).Parent is AssignmentExpressionSyntax or EqualsValueClauseSyntax or ArgumentSyntax or MemberAccessExpressionSyntax && GodotGoesOn(set, m, seen));
                }
                case IsPatternExpressionSyntax asks:
                    return GodotNamed(asks.Pattern) is SingleVariableDesignationSyntax named && GodotGoesOn(m.GetDeclaredSymbol(named), asks, asks.Span.End, m, seen);
                case SwitchExpressionArmSyntax arm:
                    return arm.Expression == value && GodotGoesOn((ExpressionSyntax)arm.Parent, m, seen);
                case ArgumentSyntax { Parent: TupleExpressionSyntax many } element:
                {
                    // `(Kept, count) = (Scene.Instantiate<T>(), 3);`. (Where one that is handed on goes isn't followed)
                    var to = many.Parent is AssignmentExpressionSyntax set && set.Right == many ? set.Left : null;
                    int index = many.Arguments.IndexOf(element);
                    var into = to is TupleExpressionSyntax places && index < places.Arguments.Count ? places.Arguments[index].Expression is DeclarationExpressionSyntax { Designation: SingleVariableDesignationSyntax its } ? m.GetDeclaredSymbol(its) : m.GetSymbolInfo(Uncast(places.Arguments[index].Expression)).Symbol
                        : to is DeclarationExpressionSyntax { Designation: ParenthesizedVariableDesignationSyntax names } && index < names.Variables.Count ? m.GetDeclaredSymbol(names.Variables[index]) : null;
                    return into == null || GodotGoesOn(into, many, many.Span.End, m, seen);
                }
                case CommonForEachStatementSyntax loop:
                    return loop.Expression == value && GodotGoesOn(loop is ForEachStatementSyntax each ? m.GetDeclaredSymbol(each) : null, loop, loop.Statement.SpanStart, m, seen);
                case ArgumentSyntax { Parent: { Parent: InvocationExpressionSyntax call } } argument when m.GetSymbolInfo(call).Symbol is IMethodSymbol method:
                    if (method.DeclaringSyntaxReferences.Length > 0) // (the game's: what it does with it, or with what it gives back)
                        return GodotParameter(argument, method) is IParameterSymbol parameter && (GodotGoesOn(parameter, method, seen) || GodotGivesBack(parameter, method) && GodotGoesOn(call, m, seen));
                    if (IsGodot(method.ContainingType) || IsChunksType(method.ContainingType)) // (a `CallDeferred` is refused for what it is)
                        return GodotAddedNode(call, method) == argument.Expression || method.Name is "CallDeferred" or "Call";
                    return !(method.Name is "Add" or "Insert" or "Enqueue" or "Push" && ReceiverOf(call) is ExpressionSyntax held)
                        || GodotGoesOn(m.GetSymbolInfo(Uncast(held)).Symbol, call, call.Span.End, m, seen);
                case ReturnStatementSyntax _:
                case ArrowExpressionClauseSyntax _:
                {
                    var calls = GodotCallsOf(BodyAround(value) is SyntaxNode of ? m.GetDeclaredSymbol(of) as IMethodSymbol : null);
                    return calls.Count == 0 || calls.All(back => GodotGoesOn(back.Call, back.Model, seen));
                }
                case MemberAccessExpressionSyntax of when of.Expression == value && of.Parent is InvocationExpressionSyntax call && call.Expression == of:
                    return GodotCalledGoesOn(call, m, seen);
                case MemberAccessExpressionSyntax { Name: { Identifier: { ValueText: "Value" or "Values" } } } of when of.Expression == value: // (a map's)
                    return GodotGoesOn(of, m, seen);
                case ConditionalAccessExpressionSyntax maybe when maybe.Expression == value && GodotFirstAsked(maybe) is InvocationExpressionSyntax call:
                    return GodotCalledGoesOn(call, m, seen);
            }
            return false;
        }

        // ...one that a method is called on: freed, it is no node Godot adds later, a method of its own may add it, and a list's gives
        // one of those it holds
        bool GodotCalledGoesOn(InvocationExpressionSyntax call, CachedModel m, Dictionary<(SyntaxNode, int, string), bool> seen)
        {
            if (!(m.GetSymbolInfo(call).Symbol is IMethodSymbol method))
                return false;
            if (IsGodot(method.ContainingType))
                return method.Name is "QueueFree" or "Free";
            if (method.DeclaringSyntaxReferences.Length == 0 && method.ReducedFrom?.DeclaringSyntaxReferences.Length is not > 0)
                return !method.ReturnsVoid && GodotGoesOn(call, m, seen)
                    || call.ArgumentList.Arguments.Any(argument => argument.Expression is DeclarationExpressionSyntax { Designation: SingleVariableDesignationSyntax its } && GodotGoesOn(m.GetDeclaredSymbol(its), call, call.Span.End, m, seen)); // (`TryGetValue(key, out var node)`)
            var on = GodotCalledOn(method);
            return GodotGoesOn(on, method, seen) || GodotGivesBack(on, method) && GodotGoesOn(call, m, seen);
        }

        // ...one a method of the game's has: as a parameter, or as the node it's called on, by the method's own symbol
        bool GodotGoesOn(ISymbol name, IMethodSymbol method, Dictionary<(SyntaxNode, int, string), bool> seen)
        {
            method = (method.ReducedFrom ?? method).OriginalDefinition;
            var runs = GodotRuns(method);
            return runs.All(run => run.IsAbstract) || runs.Any(run => run.DeclaringSyntaxReferences.Any(r => r.GetSyntax() is var of
                && GodotGoesOn(name is IMethodSymbol ? run : name is IParameterSymbol parameter ? run.Parameters[parameter.Ordinal] : name, of, 0, ModelOf(r.SyntaxTree), seen)));
        }

        bool GodotGoesOn(ISymbol name, SyntaxNode at, int from, CachedModel m) => GodotGoesOn(name, at, from, m, new Dictionary<(SyntaxNode, int, string), bool>());

        // ...of one a name is given: whether the lines after that, up to a wait, or those after each call of the method, have it go on
        bool GodotGoesOn(ISymbol name, SyntaxNode at, int from, CachedModel m, Dictionary<(SyntaxNode, int, string), bool> seen)
        {
            var body = BodyAround(at);
            if (name == null || body == null)
                return true;
            name = Definition(name);
            var key = (body, from, name is IMethodSymbol ? "this" : name.Name);
            if (godotGoes.TryGetValue(key, out bool goes) || seen.TryGetValue(key, out goes))
                return goes;
            bool first = seen.Count == 0;
            seen[key] = false; // (one asked of itself has the other ways to say)
            seen[key] = goes = GodotGoesOn(name, at, body, from, m, seen);
            if (goes || first) // (a `false` inside another's question may rest on that one)
                godotGoes[key] = goes;
            return goes;
        }

        readonly Dictionary<(SyntaxNode, int, string), bool> godotGoes = new Dictionary<(SyntaxNode, int, string), bool>();

        bool GodotGoesOn(ISymbol name, SyntaxNode at, SyntaxNode body, int from, CachedModel m, Dictionary<(SyntaxNode, int, string), bool> seen)
        {
            int wait = body.DescendantNodes().Where(node => node.SpanStart >= from && (node is AwaitExpressionSyntax || node is YieldStatementSyntax)).Select(node => node.SpanStart).DefaultIfEmpty(int.MaxValue).Min();
            bool itself = name is IMethodSymbol, own = itself || name is ILocalSymbol || name is IParameterSymbol;
            // (one that the method gives back is asked of by the call that has it: GodotGivesBack)
            bool goes(ExpressionSyntax use) => !((itself || name is IParameterSymbol) && GodotWhole(use).Parent is ReturnStatementSyntax or ArrowExpressionClauseSyntax) && GodotGoesOn(use, m, seen);
            if (itself && body.DescendantNodes().OfType<ThisExpressionSyntax>().Any(self => self.SpanStart < wait && goes(self)))
                return true;
            foreach (var id in body.DescendantNodes().OfType<SimpleNameSyntax>().Where(id => id.SpanStart >= from && id.SpanStart < wait))
            {
                if (!itself && id.Identifier.ValueText == name.Name && Same(Definition(m.GetSymbolInfo(id).Symbol), name) && goes(WithReceiver(id)))
                    return true;
                if (!(CallOf(id) is InvocationExpressionSyntax call) || !(m.GetSymbolInfo(id).Symbol is IMethodSymbol called))
                    continue;
                bool inside = called.MethodKind == MethodKind.LocalFunction;
                if (itself && !inside)
                {
                    if (call.Expression == id && !called.IsStatic && GodotCalledGoesOn(call, m, seen)) // (`Enter();`)
                        return true;
                }
                else if ((!own || inside) && Definition(called).DeclaringSyntaxReferences.Any(r => GodotGoesOn(name, r.GetSyntax(), 0, ModelOf(r.SyntaxTree), seen)))
                {
                    return true;
                }
            }
            bool handed = name is IParameterSymbol { RefKind: RefKind.Out or RefKind.Ref };
            if (own && !handed || wait != int.MaxValue)
                return false;
            var calls = GodotCallsOf(m.GetDeclaredSymbol(body) as IMethodSymbol);
            return calls.Count > 0 && calls.All(call => handed
                ? call.Call.ArgumentList.Arguments.FirstOrDefault(argument => Same(GodotParameter(argument, (IMethodSymbol)call.Model.GetSymbolInfo(call.Call).Symbol), name)) is ArgumentSyntax to
                    && GodotGoesOn(to.Expression is DeclarationExpressionSyntax { Designation: SingleVariableDesignationSyntax its } ? call.Model.GetDeclaredSymbol(its) : call.Model.GetSymbolInfo(Uncast(to.Expression)).Symbol, call.Call, call.Call.Span.End, call.Model, seen)
                : GodotGoesOn(name, call.Call, call.Call.Span.End, call.Model, seen));
        }

        // Every call of a method of the game's
        List<(InvocationExpressionSyntax Call, CachedModel Model)> GodotCallsOf(IMethodSymbol method)
        {
            if (method != null && godotCallsOf.TryGetValue(method, out var known))
                return known;
            var calls = new List<(InvocationExpressionSyntax, CachedModel)>();
            if (method == null)
                return calls;
            godotCallsOf[method] = calls;
            foreach (var tree in GameTrees(method.Name))
            {
                CachedModel m = null;
                foreach (var call in tree.All<InvocationExpressionSyntax>())
                    if (CalledName(call) == method.Name && Same(Definition((m ??= ModelOf(tree)).GetSymbolInfo(call).Symbol), Definition(method)))
                        calls.Add((call, m));
            }
            return calls;
        }

        readonly Dictionary<IMethodSymbol, List<(InvocationExpressionSyntax, CachedModel)>> godotCallsOf = new Dictionary<IMethodSymbol, List<(InvocationExpressionSyntax, CachedModel)>>(SymbolEqualityComparer.Default);

        // The lines that run after one, up to the end of the method or of the loop it is in
        static List<StatementSyntax> GodotRest(StatementSyntax line)
        {
            var rest = new List<StatementSyntax>();
            for (SyntaxNode at = line; at != null && !(at is MemberDeclarationSyntax || at is AnonymousFunctionExpressionSyntax || at is LocalFunctionStatementSyntax && at != line)
                && !(at is ForStatementSyntax || at is CommonForEachStatementSyntax || at is WhileStatementSyntax || at is DoStatementSyntax); at = at.Parent)
                if (at is StatementSyntax one && at.Parent is BlockSyntax or SwitchSectionSyntax)
                    rest.AddRange(StatementsIn(at.Parent).Where(next => next.SpanStart > one.SpanStart).TakeWhile(next => !(next is BreakStatementSyntax)));
            return rest;
        }

        // ---- Whether a node is one that code has made ----

        readonly Dictionary<ISymbol, GodotMade?> godotMadeNames = new Dictionary<ISymbol, GodotMade?>(SymbolEqualityComparer.Default);
        readonly HashSet<ISymbol> godotMadeAsked = new HashSet<ISymbol>(SymbolEqualityComparer.Default);

        // Whether a value is a node code instantiated: by the `Instantiate` itself, or by a name, a list or a method that is given
        // one. `AddChild` of one is what puts it in the scene; any other node is there already
        enum GodotMade { Never, Sometimes, Always }

        GodotMade GodotIsMade(ExpressionSyntax e, CachedModel m) => GodotMadeOf(e, m) ?? GodotMade.Never;

        static GodotMade? GodotEither(GodotMade? one, GodotMade? other) => one == null ? other : other == null || one == other ? one : GodotMade.Sometimes;

        // ...null for what says nothing: `null`, and a name given itself
        GodotMade? GodotMadeOf(ExpressionSyntax e, CachedModel m)
        {
            switch (e = e == null ? null : Uncast(e))
            {
                case null:
                    return GodotMade.Never;
                case LiteralExpressionSyntax _:
                case DefaultExpressionSyntax _:
                    return null;
                case ConditionalExpressionSyntax either:
                    return GodotEither(GodotMadeOf(either.WhenTrue, m), GodotMadeOf(either.WhenFalse, m));
                case BinaryExpressionSyntax either when either.IsKind(SyntaxKind.CoalesceExpression):
                    return GodotEither(GodotMadeOf(either.Left, m), GodotMadeOf(either.Right, m));
                case SwitchExpressionSyntax picks:
                    return picks.Arms.Select(arm => GodotMadeOf(arm.Expression, m)).Aggregate((GodotMade?)null, GodotEither);
                case AssignmentExpressionSyntax set:
                    return GodotMadeOf(set.Right, m);
                case ElementAccessExpressionSyntax element:
                    return m.GetSymbolInfo(element).Symbol is IPropertySymbol || m.GetTypeInfo(element.Expression).Type is IArrayTypeSymbol ? GodotMadeOf(element.Expression, m) : GodotMade.Never;
                case MemberAccessExpressionSyntax { Name: { Identifier: { ValueText: "Value" or "Values" } } } held when m.GetSymbolInfo(held).Symbol is IPropertySymbol { ContainingType: var map } && (IsCollection(map, "Dictionary") || IsCollection(map, "KeyValuePair") || map.Name is "ValueCollection"):
                    return GodotMadeOf(held.Expression, m);
            }
            if (IsGodotInstantiate(e, m))
                return GodotMade.Always;
            var symbol = Definition(m.GetSymbolInfo(e).Symbol);
            if (!(symbol is IMethodSymbol) || !(e is InvocationExpressionSyntax call) || !(m.GetSymbolInfo(call).Symbol is IMethodSymbol method))
                return symbol == null ? GodotMade.Never : GodotMadeName(symbol);
            // One of those a list has, or some of them: `Units.Last()`, `Units.Where(unit => unit.Hp > 0)`
            if (method.DeclaringSyntaxReferences.Length == 0 && method.ReducedFrom?.DeclaringSyntaxReferences.Length is not > 0)
                return !IsGodot(method.ContainingType) && !(method.Name is "Select" or "SelectMany") && ReceiverOf(call) is ExpressionSyntax held && HoldsOf(m.GetTypeInfo(held).Type, m.GetTypeInfo(call).Type) ? GodotMadeOf(held, m) : GodotMade.Never;
            // One that a method gives back: `node.With(3)`
            var back = GodotMadeName(symbol);
            if (GodotGivesBack(GodotCalledOn(method), method) && ReceiverOf(call) is ExpressionSyntax on)
                back = GodotEither(back, GodotMadeOf(on, m));
            foreach (var argument in call.ArgumentList.Arguments)
                if (GodotParameter(argument, method) is IParameterSymbol parameter && GodotGivesBack(parameter, method))
                    back = GodotEither(back, GodotMadeOf(argument.Expression, m));
            return back;
        }

        // Whether a list holds what a call of one of its methods gives, or gives more of
        static bool HoldsOf(ITypeSymbol list, ITypeSymbol given)
        {
            ITypeSymbol one(ITypeSymbol type) => type is IArrayTypeSymbol array ? array.ElementType : type is INamedTypeSymbol { TypeArguments: { Length: > 0 } of } ? of[of.Length - 1] : null;
            return one(list) is ITypeSymbol its && (Same(its, given) || Same(its, one(given)));
        }

        GodotMade? GodotMadeName(ISymbol name)
        {
            if (godotMadeNames.TryGetValue(name, out var known))
                return known;
            if (!(name is ILocalSymbol || name is IFieldSymbol { IsStatic: false } || name is IPropertySymbol { IsStatic: false } property && IsAutoProperty(property) || name is IParameterSymbol { IsThis: false }
                    || name is IMethodSymbol { MethodKind: MethodKind.Ordinary or MethodKind.LocalFunction }) || name.DeclaringSyntaxReferences.Length == 0 || IsGodotExported(name))
                return GodotMade.Never;
            if (!godotMadeAsked.Add(name))
                return null; // (a name given itself, by whatever way: the others say)
            GodotMade? made = null;
            foreach (var (value, m) in GodotGiven(name))
                // (what a method gives back of its own is the call's to say)
                if (!(name is IMethodSymbol of && value != null && (Uncast(value) is ThisExpressionSyntax || m.GetSymbolInfo(Uncast(value)).Symbol is IParameterSymbol its && Same(its.ContainingSymbol, of))))
                    made = GodotEither(made, GodotMadeOf(value, m));
            godotMadeAsked.Remove(name);
            // (what was asked inside another's question may rest on it, and is asked again)
            if (godotMadeAsked.Count == 0)
                godotMadeNames[name] = made;
            return made;
        }

        // Every value a name is given, or each of a list's: null for one the code doesn't say
        List<(ExpressionSyntax Value, CachedModel Model)> GodotGiven(ISymbol name)
        {
            var given = new List<(ExpressionSyntax, CachedModel)>();
            foreach (var reference in name.DeclaringSyntaxReferences)
            {
                var m = ModelOf(reference.SyntaxTree);
                switch (reference.GetSyntax())
                {
                    case SyntaxNode of when name is IMethodSymbol:
                        given.AddRange(Returned(of).Select(value => (value, m)));
                        return given;
                    case ParameterSyntax _ when name.ContainingSymbol is IMethodSymbol of:
                        if (Entries.Any(k => Has(of, k)) || Has(of, "Command") || !(of.MethodKind is MethodKind.Ordinary or MethodKind.LocalFunction))
                            given.Add((null, m));
                        foreach (var (call, its) in GodotCallsOf(of))
                            given.Add((call.ArgumentList.Arguments.FirstOrDefault(a => ParameterOf(a, (IMethodSymbol)its.GetSymbolInfo(call).Symbol)?.Name == name.Name)?.Expression, its));
                        break;
                    case VariableDeclaratorSyntax { Initializer: { Value: var first } }:
                        GodotGivenIn(first, m, given);
                        break;
                    case PropertyDeclarationSyntax { Initializer: { Value: var first } }:
                        GodotGivenIn(first, m, given);
                        break;
                    case ForEachStatementSyntax loop:
                        given.Add((loop.Expression, m));
                        break;
                    case SingleVariableDesignationSyntax named:
                        given.AddRange(GodotGivenBy(named, m));
                        break;
                }
            }
            given.AddRange(GodotScenesGiven(name));
            return given;
        }

        // ...one that is named where it's found: `x is Box node`, `Boxes.TryGetValue(3, out var node)`, `TryMake(out var node)`
        IEnumerable<(ExpressionSyntax Value, CachedModel Model)> GodotGivenBy(SingleVariableDesignationSyntax named, CachedModel m)
        {
            if (named.FirstAncestorOrSelf<IsPatternExpressionSyntax>() is IsPatternExpressionSyntax asks && GodotNamed(asks.Pattern) == named)
                return new[] { (asks.Expression, m) };
            if (!(named.Parent is DeclarationExpressionSyntax { Parent: ArgumentSyntax { Parent: { Parent: InvocationExpressionSyntax call } } argument }) || !(m.GetSymbolInfo(call).Symbol is IMethodSymbol method))
                return new[] { ((ExpressionSyntax)null, m) };
            return method.DeclaringSyntaxReferences.Length == 0 ? new[] { (IsGodot(method.ContainingType) ? null : ReceiverOf(call), m) } : GodotScenesGiven(GodotParameter(argument, method));
        }

        // A list written with its elements gives each; one made empty, none
        static void GodotGivenIn(ExpressionSyntax value, CachedModel m, List<(ExpressionSyntax, CachedModel)> given)
        {
            var e = Strip(value);
            var written = e as InitializerExpressionSyntax ?? (e as ArrayCreationExpressionSyntax)?.Initializer ?? (e as ImplicitArrayCreationExpressionSyntax)?.Initializer ?? (e as BaseObjectCreationExpressionSyntax)?.Initializer;
            if (written != null)
                given.AddRange(GodotWritten(written).Select(one => (one, m)));
            else if (!(e is ArrayCreationExpressionSyntax || e is BaseObjectCreationExpressionSyntax))
                given.Add((value, m));
        }

        readonly Dictionary<ISymbol, List<(ExpressionSyntax, CachedModel)>> godotScenesGiven = new Dictionary<ISymbol, List<(ExpressionSyntax, CachedModel)>>(SymbolEqualityComparer.Default);

        // What each line that changes a name gives it: `x = v`, `x[i] = v`, `x.Add(v)`. null for one that doesn't say (`out x`)
        List<(ExpressionSyntax Value, CachedModel Model)> GodotScenesGiven(ISymbol name)
        {
            if (godotScenesGiven.TryGetValue(name, out var known))
                return known;
            var given = godotScenesGiven[name] = new List<(ExpressionSyntax, CachedModel)>();
            foreach (var tree in GameTrees(name.Name))
            {
                CachedModel m = null;
                foreach (var id in tree.All<SimpleNameSyntax>())
                {
                    if (id.Identifier.ValueText != name.Name)
                        continue;
                    ExpressionSyntax place = id.Parent is MemberAccessExpressionSyntax through && through.Name == id ? (ExpressionSyntax)through : id;
                    while (place.Parent is ParenthesizedExpressionSyntax || place.Parent is ElementAccessExpressionSyntax element && element.Expression == place)
                        place = (ExpressionSyntax)place.Parent;
                    ExpressionSyntax value = null;
                    switch (place.Parent)
                    {
                        case AssignmentExpressionSyntax set when set.Left == place:
                            value = set.IsKind(SyntaxKind.SimpleAssignmentExpression) || set.IsKind(SyntaxKind.CoalesceAssignmentExpression) ? set.Right : null;
                            break;
                        case ArgumentSyntax argument when argument.RefKindKeyword.IsKind(SyntaxKind.RefKeyword) || argument.RefKindKeyword.IsKind(SyntaxKind.OutKeyword) || argument.Parent is TupleExpressionSyntax && IsWritten((SyntaxNode)place):
                            break;
                        case MemberAccessExpressionSyntax { Name: { Identifier: { ValueText: "Add" or "Insert" or "Enqueue" or "Push" } } } into when into.Expression == place && into.Parent is InvocationExpressionSyntax call && call.Expression == into:
                            value = call.ArgumentList.Arguments.LastOrDefault()?.Expression;
                            break;
                        default:
                            continue;
                    }
                    m ??= ModelOf(tree);
                    if (!Same(Definition(m.GetSymbolInfo(id).Symbol), name))
                        continue;
                    if (value == null)
                        given.Add((null, m));
                    else
                        GodotGivenIn(value, m, given);
                }
            }
            return given;
        }

        // `AddChild(node);` and `AddSibling(node);` of a node code has made that no Spawn's own lines add (Godot.Nodes): one a
        // field or a list keeps, a method gives, or a local is given in another line. One that is so only at times is put there the
        // same, but for a body, which can't be if the match has had it. null for any other
        INamedTypeSymbol GodotAddedMade(ExpressionSyntax line)
        {
            if (!(GodotAddsCall(line) is InvocationExpressionSyntax call) || !(CalledName(call) is "AddChild" or "AddSibling" or "CallDeferred") || !(GodotAddedNode(call) is ExpressionSyntax node)
                || IsInstantiatedLocal(node))
                return null;
            var type = GodotInstantiates(node, model, out var made) ? made : model.GetTypeInfo(node).Type as INamedTypeSymbol;
            return IsGodotSpawned(type) && GodotIsMade(node, model) is var its && (its == GodotMade.Always || its == GodotMade.Sometimes && !IsGodotBodyNode(type)) ? type : null;
        }

        // ...written: what it's added under has it. A body is under nothing in the match, where it is from its Spawn on
        bool GodotAddsMade(ExpressionSyntax line, int depth)
        {
            if (!(GodotAddedMade(line) is INamedTypeSymbol type))
                return false;
            GodotPutThere(GodotAddsCall(line), type, depth);
            return true;
        }

        // ---- What the addon's half of the build is told ----

        // ...the line that instantiates one
        static string GodotMadeAt(SyntaxNode call, Func<string, string> path)
        {
            var at = call.GetLocation().GetLineSpan();
            return ", \"made\": " + Json(Short(call)) + ", \"file\": " + Json(path(at.Path)) + ", \"line\": " + (at.StartLinePosition.Line + 1);
        }

        // The names a scene goes to from each name that has it (`Make(Rare)`, `var next = Rare;`), and whether it goes there only
        // where there is one: from a list by a loop over it, or by `TryDequeue(out var next)`. `At`: the value that is given
        Dictionary<ISymbol, List<(ISymbol To, bool Tried, SyntaxNode At)>> godotPassed;

        Dictionary<ISymbol, List<(ISymbol To, bool Tried, SyntaxNode At)>> GodotPassed()
        {
            if (godotPassed != null)
                return godotPassed;
            godotPassed = new Dictionary<ISymbol, List<(ISymbol, bool, SyntaxNode)>>(SymbolEqualityComparer.Default);
            void goes(ISymbol from, ISymbol to, bool tried, SyntaxNode at)
            {
                if (!godotPassed.TryGetValue(from, out var all))
                    godotPassed[from] = all = new List<(ISymbol, bool, SyntaxNode)>();
                all.Add((to, tried, at));
            }
            foreach (var (value, m, to) in prefabHanded)
            {
                var within = WithCasts(value).Parent;
                if (within is BinaryExpressionSyntax || within is ConditionalExpressionSyntax || within is SwitchExpressionArmSyntax
                    || within is ArgumentSyntax { Parent: { Parent: InvocationExpressionSyntax asks } } && CalledName(asks) is "Contains" or "Remove" or "IndexOf" or "ContainsValue")
                    continue; // (compared with, one of two of which the whole is given, or looked for)
                bool tried = GodotOfRound(value, m) || within is CommonForEachStatementSyntax || within is MemberAccessExpressionSyntax { Name: { Identifier: { ValueText: "TryGetValue" or "TryDequeue" or "TryPop" or "TryPeek" } } };
                foreach (var from in Sources(value, m))
                    goes(from, Definition(to), tried, value);
            }
            foreach (var (to, from) in prefabTaken)
                goes(Definition(from), Definition(to), !IsGodotPackedScene(TypeHeld(from)), null);
            return godotPassed;
        }

        // Whether a scene is one of a loop's over a map: `pair.Value`
        bool GodotOfRound(ExpressionSyntax scene, CachedModel m) => GodotTakenFrom(Uncast(scene), m)?.Parent is CommonForEachStatementSyntax;

        // A name and every one its scene goes to; `tried`: those it goes to only where there is one too
        HashSet<ISymbol> GodotPassedTo(ISymbol name, bool tried)
        {
            var reached = new HashSet<ISymbol>(SymbolEqualityComparer.Default) { name };
            var left = new Queue<ISymbol>(reached);
            while (left.Count > 0)
                if (GodotPassed().TryGetValue(left.Dequeue(), out var on))
                    foreach (var to in on)
                        if ((tried || !to.Tried) && reached.Add(to.To))
                            left.Enqueue(to.To);
            return reached;
        }

        // Whether simulated code asks if a field has a scene, by its name or one that its scene goes to from there on
        bool GodotMayBeNone(ISymbol field)
        {
            if (GodotAsked(field).Count > 0)
                return true;
            var reached = new HashSet<ISymbol>(SymbolEqualityComparer.Default) { field };
            var left = new Queue<ISymbol>(reached);
            while (left.Count > 0)
                if (GodotPassed().TryGetValue(left.Dequeue(), out var on))
                    foreach (var (to, tried, at) in on)
                    {
                        if (tried)
                            continue;
                        if (GodotAsked(to).Any(asks => at == null || !GodotAskedOfOther(asks, at, to)))
                            return true;
                        if (reached.Add(to))
                            left.Enqueue(to);
                    }
            return false;
        }

        // Whether a name that is asked isn't given the scene at `at` by then: `if (scene == null) scene = Usual;`, `Next ??= Usual`
        static bool GodotAskedOfOther(SyntaxNode asks, SyntaxNode at, ISymbol name)
        {
            foreach (var around in at.Ancestors())
                if (around is IfStatementSyntax test && test.Condition.Span.Contains(asks.Span) || around is AssignmentExpressionSyntax set && set.IsKind(SyntaxKind.CoalesceAssignmentExpression) && set.Left.Span.Contains(asks.Span)
                    || around is ConditionalExpressionSyntax either && either.Condition.Span.Contains(asks.Span))
                    return asks.SyntaxTree == at.SyntaxTree;
            return name is ILocalSymbol && asks.SpanStart < at.SpanStart && !at.Ancestors().Any(around => around is ForStatementSyntax or CommonForEachStatementSyntax or WhileStatementSyntax or DoStatementSyntax && around.Span.Contains(asks.Span));
        }

        readonly Dictionary<ISymbol, List<SyntaxNode>> godotAsked = new Dictionary<ISymbol, List<SyntaxNode>>(SymbolEqualityComparer.Default);

        // Where simulated code asks if a name has a scene: `Rare == null`, `Rare is null`, `Rare ?? Usual`, `Rare ??= Usual`; and
        // whether a list has any: `Waves.Count > 0`, `Waves.Any()`
        List<SyntaxNode> GodotAsked(ISymbol field)
        {
            if (godotAsked.TryGetValue(field, out var places))
                return places;
            places = godotAsked[field] = new List<SyntaxNode>();
            foreach (var tree in GameTrees(field.Name))
            {
                CachedModel m = null;
                foreach (var name in tree.All<SimpleNameSyntax>())
                {
                    if (name.Identifier.ValueText != field.Name)
                        continue;
                    ExpressionSyntax value = WithReceiver(name);
                    while (value.Parent is ElementAccessExpressionSyntax element && element.Expression == value || value.Parent is ParenthesizedExpressionSyntax || value.Parent is ConditionalAccessExpressionSyntax past && past.WhenNotNull == value
                        || field is IMethodSymbol && value.Parent is InvocationExpressionSyntax)
                        value = (ExpressionSyntax)value.Parent;
                    value = WithCasts(value);
                    bool any = value.Parent is MemberAccessExpressionSyntax { Name: { Identifier: { ValueText: "Any" or "FirstOrDefault" or "LastOrDefault" or "TryGetValue" } } } found && found.Expression == value;
                    bool many = value.Parent is MemberAccessExpressionSyntax { Name: { Identifier: { ValueText: "Count" or "Length" } } } counted && counted.Expression == value;
                    if (many)
                        value = WithCasts(value.Parent.Parent is InvocationExpressionSyntax counts && counts.Expression == value.Parent ? counts : (ExpressionSyntax)value.Parent);
                    bool asked = any || (many ? GodotCompared(value) || value.Parent is EqualsValueClauseSyntax { Parent: VariableDeclaratorSyntax kept } && GodotSpelledCompared(kept) : value.Parent switch
                    {
                        BinaryExpressionSyntax b => b.IsKind(SyntaxKind.CoalesceExpression) || b.IsKind(SyntaxKind.IsExpression) ? b.Left == value : (b.IsKind(SyntaxKind.EqualsExpression) || b.IsKind(SyntaxKind.NotEqualsExpression)) && IsNull(b.Left == value ? b.Right : b.Left),
                        AssignmentExpressionSyntax set => set.IsKind(SyntaxKind.CoalesceAssignmentExpression) && set.Left == value,
                        IsPatternExpressionSyntax _ => true,
                        ConditionalAccessExpressionSyntax maybe => maybe.Expression == value,
                        _ => false,
                    });
                    if (asked && Same(Definition((m ??= ModelOf(tree)).GetSymbolInfo(name).Symbol), field) && OnSimulation(name, m))
                        places.Add(name);
                }
            }
            return places;
        }

        static bool GodotCompared(ExpressionSyntax value) => value.Parent is IsPatternExpressionSyntax || value.Parent is BinaryExpressionSyntax b && b.Kind() is SyntaxKind.EqualsExpression or SyntaxKind.NotEqualsExpression
            or SyntaxKind.LessThanExpression or SyntaxKind.LessThanOrEqualExpression or SyntaxKind.GreaterThanExpression or SyntaxKind.GreaterThanOrEqualExpression;

        // `int count = Waves.Length;`, which a line after that compares
        static bool GodotSpelledCompared(VariableDeclaratorSyntax kept) =>
            BodyAround(kept)?.DescendantNodes().OfType<IdentifierNameSyntax>().Any(name => name.Identifier.ValueText == kept.Identifier.ValueText && GodotCompared(WithCasts(name))) == true;

        // The paths of scenes that code changes to as a value (`ChangeSceneToPacked(won ? Next : Level1)`), and which of them it
        // instantiates too
        (SortedSet<string> Levels, HashSet<string> Made) GodotLevelPaths()
        {
            var levels = new SortedSet<string>(StringComparer.Ordinal);
            var made = new HashSet<string>(StringComparer.Ordinal);
            IEnumerable<string> named(ExpressionSyntax value, CachedModel m) => GodotSides(value).Select(one => GodotLoaded(one, m)).Where(path => path != null);
            foreach (var one in godotLevelChanges)
                levels.UnionWith(named(one.Call.ArgumentList.Arguments[0].Expression, ModelOf(one.Call.SyntaxTree)));
            foreach (var one in godotInstantiations)
                made.UnionWith(named(ReceiverOf(one.Call), ModelOf(one.Call.SyntaxTree)));
            foreach (var (path, to) in godotNamedTo)
            {
                var reached = GodotPassedTo(Definition(to), true);
                if (godotLevelChanges.Any(one => one.From.Any(reached.Contains)))
                    levels.Add(path);
                if (godotInstantiations.Any(one => one.From.Any(reached.Contains)))
                    made.Add(path);
            }
            levels.IntersectWith(godotLoaded);
            return (levels, made);
        }

        // The manifest's `"prefabFields"` and `"loaded"`: each field that holds scenes the match instantiates, by its class's and its
        // own name, with the class each has at its root (`of`, "" for any), how it holds them, whether code gives it a scene
        // itself, whether it needs one (`needed`: code instantiates what it has, and never asks if it has any), and a line that
        // instantiates it; and every path code names, and each class one is instantiated as. A tuple's element is no field a node
        // can have one in. `level`: code changes the scene to what it has, "only" where it instantiates none of it, and `made` is
        // the line that does; `"levels"`: the paths it changes to, which `"loaded"` has too where it instantiates them
        string GodotPrefabsFile(Func<string, string> path)
        {
            // The first line that instantiates what one of some names has: the field's own name before any it goes to
            GodotInstantiation GodotFirst(List<GodotInstantiation> of, HashSet<ISymbol> names, bool tried) =>
                names.Select(name => of.FirstOrDefault(made => made.From.Contains(name, SymbolEqualityComparer.Default)
                    && (tried || !GodotOfRound(of == godotLevelChanges ? made.Call.ArgumentList.Arguments[0].Expression : ReceiverOf(made.Call), ModelOf(made.Call.SyntaxTree))))).FirstOrDefault(made => made != null);
            GodotInstantiation GodotMakes(HashSet<ISymbol> names, bool tried = true) => GodotFirst(godotInstantiations, names, tried);
            var json = new StringBuilder("\"prefabFields\": [");
            bool first = true;
            foreach (var field in prefabs.Where(s => (s is IFieldSymbol { ContainingType: { IsTupleType: false } } || s is IPropertySymbol property && IsAutoProperty(property)) && IsGodotPackedScene(PrefabOf(TypeHeld(s))))
                .OrderBy(s => Qualified(s.ContainingType), StringComparer.Ordinal).ThenBy(s => s.Locations[0].SourceSpan.Start))
            {
                var type = TypeHeld(field);
                string shape = IsGodotPackedScene(type) ? "one" : type is IArrayTypeSymbol ? Attribute(field, "Length") != null ? "array" : "list" : IsCollection(type, "Dictionary") ? "map" : "list";
                json.Append(first ? "\n" : ",\n").Append("    { \"class\": ").Append(Json(Qualified(field.ContainingType))).Append(", \"field\": ").Append(Json(field.Name))
                    .Append(", \"of\": ").Append(Json(prefabClass.TryGetValue(field, out var root) ? Qualified(root) : "")).Append(", \"shape\": ").Append(Json(shape));
                first = false;
                if (GodotSceneSet(field) || GodotSceneDeclared(field))
                    json.Append(", \"set\": true");
                var always = GodotPassedTo(field, false);
                var one = GodotMakes(always, false);
                var level = GodotFirst(godotLevelChanges, GodotPassedTo(field, true), true);
                if ((one ?? GodotFirst(godotLevelChanges, always, false)) != null && !GodotMayBeNone(field))
                    json.Append(", \"needed\": true");
                // (one that is only compared with a scene code instantiates is of that one's class)
                one ??= GodotMakes(GodotPassedTo(field, true)) ?? (level != null ? null : GodotMakes(new HashSet<ISymbol>(prefabs.Where(other => Same(GodotSceneTop(other), GodotSceneTop(field))), SymbolEqualityComparer.Default)));
                if (level != null)
                    json.Append(one == null ? ", \"level\": \"only\"" : ", \"level\": \"too\"");
                if ((one ?? level) != null)
                    json.Append(GodotMadeAt((one ?? level).Call, path));
                json.Append(" }");
            }
            var (levels, instantiated) = GodotLevelPaths();
            json.Append(first ? "],\n" : "\n  ],\n").Append("  \"loaded\": [").Append(string.Join(", ", godotLoaded.Where(loaded => !levels.Contains(loaded) || instantiated.Contains(loaded)).Select(Json))).Append("],\n");
            if (levels.Count > 0)
                json.Append("  \"levels\": [").Append(string.Join(", ", levels.Select(Json))).Append("],\n");
            // The classes that a scene found by its path may have at its root: each that code instantiates one as, "" for any
            if (godotLists.Count > 0)
                json.Append("  \"lists\": [").Append(string.Join(", ", godotLists.Select(Json))).Append("],\n");
            json.Append(ReachedKeyed(path)); // (Godot.Found)
            if (godotFinds)
                json.Append("  \"finds\": [").Append(string.Join(", ", new SortedSet<string>(godotInstantiations.Select(made => made.Asked == null ? "" : Qualified(made.Asked)), StringComparer.Ordinal).Select(Json))).Append("],\n");
            json.Append("  \"loadedAs\": [");
            first = true;
            foreach (var loaded in godotInstantiations.Where(made => made.Path != null && made.Asked != null).GroupBy(made => (made.Path, Of: Qualified(made.Asked)))
                .OrderBy(of => of.Key.Path, StringComparer.Ordinal).ThenBy(of => of.Key.Of, StringComparer.Ordinal))
            {
                json.Append(first ? "\n" : ",\n").Append("    { \"path\": ").Append(Json(loaded.Key.Path)).Append(", \"of\": ").Append(Json(loaded.Key.Of)).Append(GodotMadeAt(loaded.First().Call, path)).Append(" }");
                first = false;
            }
            json.Append(first ? "]" : "\n  ]").Append(GodotRowsFile(path));
            if (AnglesFile() is string angles)
                json.Append(",\n  \"angles\": ").Append(angles);
            return json.ToString();
        }
    }
}
