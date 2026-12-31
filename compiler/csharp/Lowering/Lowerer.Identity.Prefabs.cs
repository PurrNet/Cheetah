// A prefab as a value: what `Instantiate` and `Spawn` make an entity from. A name holds a prefab by what the lines
// ask of it, as a GameObject's field is the simulation's by what they do (Identity.Objects): the field, the
// parameter, the local, the element or the method's result that is handed to `Instantiate` or `Spawn`, and every
// name that value comes from or goes to. It lowers as Purr's `Prefab<Enemy>` where its C# type is a simulated class,
// or a component of the packages' (`public PurrRigidbody puckPrefab;`, a `Prefab<Box3D.Body>`), and as `Prefab` where
// it is a GameObject, a Transform or a collider (`Prefab<Bullet>` where every object made from the field is
// asked for its Bullet with no test: purrc writes a Spawn through a `Prefab` for every prefab of the game, and
// through a `Prefab<Bullet>` for those whose root has one). The bake writes the prefab the Inspector's field names
// and holds it to what the code asks (compiler/cli/unity_assets.c): a scene's object in a field the code spawns from,
// and a prefab asset in one it reads as an entity, are errors there.
//
// `Instantiate(prefab)`, `(prefab, position, rotation)`, `(prefab, parent)`, `(prefab, parent, worldPositionStays)`
// and `(prefab, position, rotation, parent)` are a `Spawn` of the value with a `Transform { ... }` and a `SetParent`;
// what the lines right after set of the new object is what it is made with (Identity.Entities), over what the prefab
// has. A prefab is no entity: nothing of it is read or changed (PCS0529), and what names no prefab the simulation
// keeps makes none (PCS0523).
//
// Godot's PackedScene is one too, by what `Scene.Instantiate<T>()` is called on (Godot.Prefabs).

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
        // The fields, auto-properties, locals, parameters and methods (by what they return) that hold a prefab, or a
        // list, an array or a map of them; and for each, the line that made it one.
        readonly HashSet<ISymbol> prefabs = new HashSet<ISymbol>(SymbolEqualityComparer.Default);
        readonly Dictionary<ISymbol, SyntaxNode> prefabUses = new Dictionary<ISymbol, SyntaxNode>(SymbolEqualityComparer.Default);
        // A GameObject's field every object made from which is asked for one simulated class: a `Prefab<ThatClass>`
        readonly Dictionary<ISymbol, INamedTypeSymbol> prefabClass = new Dictionary<ISymbol, INamedTypeSymbol>(SymbolEqualityComparer.Default);
        // A value handed to a name that holds a prefab, which can be none: said where it is lowered
        readonly Dictionary<ExpressionSyntax, ISymbol> prefabRefused = new Dictionary<ExpressionSyntax, ISymbol>();
        // Every value handed to such a name, judged once the names are settled
        readonly List<(ExpressionSyntax Value, CachedModel Model, ISymbol To)> prefabHanded = new List<(ExpressionSyntax, CachedModel, ISymbol)>();
        // A local that is given an entity where it is declared (`out Enemy found`, a loop over `FindAll<Enemy>()`,
        // `var found = GetComponent<Enemy>();`): never a prefab, whatever it is handed to
        readonly HashSet<ISymbol> prefabNever = new HashSet<ISymbol>(SymbolEqualityComparer.Default);

        HashSet<ISymbol> reachedOnce;

        HashSet<ISymbol> ReachedOnce() => reachedOnce ??= basis == null ? Reached() : TakeReached();

        // ---- What holds a prefab ----

        // What a prefab is held as: a simulated class (the one its root has), a GameObject, a Transform, or a part.
        // (...or Godot's PackedScene, which says nothing of its root)
        static bool IsPrefabType(ITypeSymbol type) => type is INamedTypeSymbol named && (IsIdentity(named) || IsEntityObject(named) || IsPrefabPart(named) || IsGodotPackedScene(named));

        // ...a component of the packages' on its root (`public PurrRigidbody puckPrefab;`): Unity makes the whole prefab
        // from it, and gives the new object's. A body, an agent, an animator and their like are a component in Purr too
        // (`Prefab<Box3D.Body>`); a collider and a joint are named by their entity
        static bool IsPrefabPart(ITypeSymbol type) => IsPrefabComponent(type) || IsColliderPart(type) || IsAnyJoint(type);

        static bool IsPrefabComponent(ITypeSymbol type) => IsKeptBody(type) || IsPurrMeshCollider(type) || IsPurrChunkViewer(type);

        // ...and as a list's, an array's or a map's values. Null for any other type.
        static ITypeSymbol PrefabOf(ITypeSymbol type)
        {
            switch (type)
            {
                case IArrayTypeSymbol array:
                    return IsPrefabType(array.ElementType) ? array.ElementType : null;
                case INamedTypeSymbol named:
                    if (IsPrefabType(named))
                        return named;
                    if (IsCollection(named, "List") && IsPrefabType(named.TypeArguments[0]))
                        return named.TypeArguments[0];
                    if (IsCollection(named, "Dictionary") && IsPrefabType(named.TypeArguments[1]))
                        return named.TypeArguments[1];
                    if ((IsQueue(named) || IsStack(named)) && IsGodotPackedScene(named.TypeArguments[0]))
                        return named.TypeArguments[0];
                    break;
            }
            return null;
        }

        static ITypeSymbol TypeHeld(ISymbol symbol) => symbol switch
        {
            IFieldSymbol field => field.Type,
            IPropertySymbol property => property.Type,
            ILocalSymbol local => local.Type,
            IParameterSymbol parameter => parameter.Type,
            IMethodSymbol method => method.ReturnType,
            _ => null,
        };

        static ISymbol Definition(ISymbol symbol) => symbol is IMethodSymbol method ? (method.ReducedFrom ?? method).OriginalDefinition : symbol?.OriginalDefinition;

        // Where the simulation keeps a prefab: a field of an identity, of a struct of the game's, of a class of its
        // own data (`[Serializable] class BuildOption { public Unit prefab; }`, kept as a struct is: Lowerer.Data.cs)
        // or of a ScriptableObject of the game's (a row's, which the build bakes: Lowerer.ScriptableObjects.cs), a
        // local, a parameter of a function or a command and the result of a method of the game's. (A static is this
        // machine's own.)
        static bool MayHold(ISymbol symbol)
        {
            switch (symbol)
            {
                case IFieldSymbol field:
                    return !field.IsStatic && !field.IsConst && KeepsPrefabs(field.ContainingType) && PrefabOf(field.Type) != null;
                case IPropertySymbol property:
                    return (IsAutoProperty(property) || IsGodotPackedScene(property.Type) && !property.IsStatic && GetterOf(property) != null) && KeepsPrefabs(property.ContainingType) && PrefabOf(property.Type) != null;
                case ILocalSymbol local:
                    return PrefabOf(local.Type) != null;
                // (`this` is the entity the code runs on; what a system or a handler is handed is that entity's.)
                case IParameterSymbol parameter:
                    return !parameter.IsThis && PrefabOf(parameter.Type) != null && parameter.ContainingSymbol is IMethodSymbol of && of.DeclaringSyntaxReferences.Length > 0
                        && !IsGenerated(of) && !Has(of, "Simulate") && !Has(of, "On") && !Has(of, "View");
                case IMethodSymbol method:
                    return PrefabOf(method.ReturnType) != null && (method.MethodKind == MethodKind.Ordinary || method.MethodKind == MethodKind.LocalFunction && IsGodotPackedScene(PrefabOf(method.ReturnType)))
                        && method.DeclaringSyntaxReferences.Length > 0 && !IsGenerated(method);
            }
            return false;
        }

        static bool KeepsPrefabs(INamedTypeSymbol type) =>
            type != null && (IsIdentity(type) || type.TypeKind == TypeKind.Struct && type.DeclaringSyntaxReferences.Length > 0 || IsDataClass(type) || IsAssetClass(type));

        // Whether a making call takes a prefab: Unity's `Instantiate`, and a `Spawn` whose first argument is no
        // component made where it's written.
        static bool TakesPrefab(InvocationExpressionSyntax spawn, IMethodSymbol method) =>
            method.Name == "Instantiate" || spawn.ArgumentList.Arguments.Count > 0 && !(Strip(spawn.ArgumentList.Arguments[0].Expression) is BaseObjectCreationExpressionSyntax);

        // The names that hold a prefab. An identity's (`public Enemy enemyPrefab;`) is one wherever a line of the
        // assembly makes an object from it, in the simulation's code or plain C#; a GameObject's or a Transform's
        // where a line of the simulation's does, as such a field is the simulation's by those lines alone. From
        // there every name the value comes from and goes to holds one: an assignment's two sides, a call's argument
        // and the parameter it is for, what a method returns, a list and its elements. (A use from another assembly
        // isn't seen.)
        void Prefabs()
        {
            Effects(); // What makes an effect makes no prefab of its field (Identity.Effects)
            var work = new Queue<ISymbol>();
            GodotScenes(work); // What `Scene.Instantiate<T>()` is called on (Godot.Prefabs)
            foreach (var tree in GameTrees("Instantiate", "Spawn"))
            {
                CachedModel m = null;
                foreach (var call in tree.All<InvocationExpressionSyntax>())
                {
                    var arguments = call.ArgumentList.Arguments;
                    string called = (call.Expression as SimpleNameSyntax ?? (call.Expression as MemberAccessExpressionSyntax)?.Name)?.Identifier.ValueText;
                    if (arguments.Count == 0 || called != "Instantiate" && called != "Spawn")
                        continue;
                    m ??= ModelOf(tree);
                    if (!(m.GetSymbolInfo(call).Symbol is IMethodSymbol method) || !IsMaking(method) || !TakesPrefab(call, method) || effectCalls.Contains(call))
                        continue;
                    var given = arguments[0].Expression;
                    var type = m.GetTypeInfo(given).Type;
                    if (!IsPrefabType(type) || !IsIdentity(type) && !OnSimulation(call, m))
                        continue;
                    foreach (var from in Sources(given, m))
                        Holds(from, call, work);
                }
            }
            if (prefabs.Count == 0)
                return;
            Flow(work);
            // What is handed to a name that holds a prefab and is read from none: an entity, said where it is lowered
            foreach (var handed in prefabHanded)
            {
                if (!prefabs.Contains(handed.To) || Sources(handed.Value, handed.Model).Count > 0)
                    continue;
                if (IsPrefabType(handed.Model.GetTypeInfo(handed.Value).Type) && !(handed.Model.GetSymbolInfo(handed.Value).Symbol is INamedTypeSymbol))
                    prefabRefused[handed.Value] = handed.To;
            }
            Classes();
            GodotSceneClasses();
            GodotLearnHanded();
        }

        // Whether a line is the simulation's: in a method it can reach, and in no class that is plain C#'s (a
        // MonoBehaviour that is no identity), and not in a `View(...)`'s lambda, which is this machine's plain C# as
        // Reached takes it (Identity.Objects): an effect's prefab made there is no prefab of the simulation's, and a tag
        // found there none it searches. A statement that makes an object is never a shown line (Identity.Shown).
        bool OnSimulation(SyntaxNode at, CachedModel m)
        {
            if (InViewLambda(at, m))
                return false;
            var inside = at.Ancestors().OfType<TypeDeclarationSyntax>().FirstOrDefault();
            if (inside != null && m.GetDeclaredSymbol(inside) is INamedTypeSymbol owner && !IsIdentity(owner) && IsUnityOwn(owner))
                return false;
            var syntax = at.Ancestors().OfType<MethodDeclarationSyntax>().FirstOrDefault();
            if (syntax == null || !(m.GetDeclaredSymbol(syntax) is IMethodSymbol method))
                return true;
            return ReachedOnce().Contains(method.OriginalDefinition);
        }

        void Holds(ISymbol symbol, SyntaxNode at, Queue<ISymbol> work)
        {
            symbol = Definition(symbol);
            if (symbol == null || !MayHold(symbol) || prefabNever.Contains(symbol) || !prefabs.Add(symbol))
                return;
            prefabUses[symbol] = at;
            work.Enqueue(symbol);
        }

        void Never(ISymbol symbol)
        {
            prefabs.Remove(symbol);
            prefabUses.Remove(symbol);
            prefabNever.Add(symbol);
        }

        // The names a value is read from, where they can hold a prefab: `x`, `this.x`, `row.x`, `list[i]`,
        // `map.Values`, `(GameObject)x`, `x as GameObject`, `x.gameObject`, either side of `?:` and `??`, `Pick(...)`.
        List<ISymbol> Sources(ExpressionSyntax e, CachedModel m)
        {
            var found = new List<ISymbol>();
            Sources(e, m, found);
            return found;
        }

        void Sources(ExpressionSyntax e, CachedModel m, List<ISymbol> found)
        {
            if (e == null)
                return;
            e = Strip(e);
            switch (e)
            {
                case CastExpressionSyntax cast:
                    Sources(cast.Expression, m, found);
                    return;
                case BinaryExpressionSyntax b when b.IsKind(SyntaxKind.AsExpression):
                    Sources(b.Left, m, found);
                    return;
                case BinaryExpressionSyntax b when b.IsKind(SyntaxKind.CoalesceExpression):
                    Sources(b.Left, m, found);
                    Sources(b.Right, m, found);
                    return;
                case ConditionalExpressionSyntax either:
                    Sources(either.WhenTrue, m, found);
                    Sources(either.WhenFalse, m, found);
                    return;
                case ElementAccessExpressionSyntax element:
                    Sources(element.Expression, m, found);
                    return;
                case ConditionalAccessExpressionSyntax maybe: // (`other?.prefab`)
                    Sources(LastAsked(maybe).WhenNotNull, m, found);
                    return;
                case SwitchExpressionSyntax picks when IsGodotHost:
                    foreach (var arm in picks.Arms)
                        Sources(arm.Expression, m, found);
                    return;
                // `TryPick(out var scene)`
                case DeclarationExpressionSyntax { Designation: SingleVariableDesignationSyntax given } when IsGodotHost:
                    if (m.GetDeclaredSymbol(given) is ILocalSymbol filled && MayHold(filled) && !prefabNever.Contains(filled))
                        found.Add(filled);
                    return;
            }
            if (GodotFinds(e, m, out _) || GodotLists(e, m, out _) || GodotLoaded(e, m) != null)
                return; // (a scene named by its path, whatever name keeps it: Godot.Prefabs)
            if (GodotTakenFrom(e, m) is ExpressionSyntax held)
            {
                Sources(held, m, found);
                return;
            }
            var symbol = m.GetSymbolInfo(e).Symbol;
            if (symbol is IPropertySymbol through && (IsUnity(through.ContainingType) && (through.Name == "gameObject" || through.Name == "transform")
                || through.Name == "Values" && IsCollection(through.ContainingType, "Dictionary")))
            {
                Sources(ReceiverOf(e), m, found);
                return;
            }
            symbol = Definition(symbol);
            if (symbol != null && MayHold(symbol) && !prefabNever.Contains(symbol))
                found.Add(symbol);
        }

        // A value handed to a name that holds a prefab: where it is read from holds one too. What can hold none (an
        // entity, a ScriptableObject's field) is said where the value is lowered. False where it is read from no
        // name that can hold one.
        bool Given(ExpressionSyntax value, CachedModel m, SyntaxNode at, ISymbol to, Queue<ISymbol> work)
        {
            if (value == null)
                return true;
            var e = Strip(value);
            if (IsGodotHost && e is BaseObjectCreationExpressionSyntax { Initializer: { } scenes })
                foreach (var scene in GodotWritten(scenes))
                    Given(scene, m, at, to, work);
            if (IsNull(e) || e is DefaultExpressionSyntax || e.IsKind(SyntaxKind.DefaultLiteralExpression) || e is BaseObjectCreationExpressionSyntax)
                return true;
            // An array written with its elements (`Unit[] pair = { soldierPrefab, first.prefab };`, `new[] { a, b }`,
            // `new Unit[] { a, b }`): each element is handed to the name; one made empty (`new Unit[n]`) hands none
            var written = e as InitializerExpressionSyntax ?? (e as ArrayCreationExpressionSyntax)?.Initializer ?? (e as ImplicitArrayCreationExpressionSyntax)?.Initializer;
            if (written != null || e is ArrayCreationExpressionSyntax)
            {
                bool any = written == null || written.Expressions.Count == 0;
                foreach (var element in written?.Expressions ?? default)
                    any |= Given(element, m, at, to, work);
                return any;
            }
            var from = Sources(e, m);
            foreach (var symbol in from)
                Holds(symbol, at, work);
            if (godotLoads)
                foreach (var one in GodotSides(e))
                    if (GodotLoaded(one, m) is string path)
                        godotNamedTo.Add((path, to));
            bool untold = IsGodotHost && GodotPicks(e, one => IsGodotTupleScene(one, m) || GodotFinds(one, m, out _) || GodotLists(one, m, out _) || GodotListsOne(one, m));
            if (untold)
                godotUntold.Add(Definition(to));
            if (from.Count == 0 && (untold || GodotNamesLoaded(e, m)))
                return true;
            prefabHanded.Add((e, m, to));
            return from.Count > 0;
        }

        void Flow(Queue<ISymbol> work)
        {
            while (work.Count > 0)
            {
                // A round: the names found so far, by how they are spelled, and the methods whose calls hand one
                var round = new HashSet<ISymbol>(SymbolEqualityComparer.Default);
                var names = new HashSet<string>(StringComparer.Ordinal);
                var called = new Dictionary<ISymbol, List<IParameterSymbol>>(SymbolEqualityComparer.Default);
                while (work.Count > 0)
                {
                    var symbol = work.Dequeue();
                    round.Add(symbol);
                    names.Add(symbol.Name);
                    if (symbol is IParameterSymbol parameter && parameter.ContainingSymbol is IMethodSymbol of && (of.MethodKind == MethodKind.Ordinary || IsGodotHost && of.MethodKind == MethodKind.LocalFunction))
                    {
                        if (!called.TryGetValue(of, out var list))
                            called[of] = list = new List<IParameterSymbol>();
                        list.Add(parameter);
                        names.Add(of.Name);
                    }
                }
                foreach (var symbol in round)
                    Declared(symbol, work);
                foreach (var tree in GameTrees(names))
                {
                    CachedModel m = null;
                    foreach (var name in tree.All<SimpleNameSyntax>())
                    {
                        if (!names.Contains(name.Identifier.ValueText))
                            continue;
                        m ??= ModelOf(tree);
                        var symbol = Definition(m.GetSymbolInfo(name).Symbol);
                        if (symbol == null)
                            continue;
                        // A call of a method that takes a prefab: what it is handed is one
                        if (symbol is IMethodSymbol method && called.TryGetValue(method, out var parameters) && CallOf(name) is InvocationExpressionSyntax call
                            && m.GetSymbolInfo(call).Symbol is IMethodSymbol target)
                        {
                            foreach (var argument in call.ArgumentList.Arguments)
                                if (ParameterOf(argument, target) is IParameterSymbol handed && parameters.FirstOrDefault(p => p.Name == handed.Name) is IParameterSymbol takes)
                                    Given(argument.Expression, m, call, takes, work);
                        }
                        if (round.Contains(symbol) && prefabs.Contains(symbol))
                            Used(name, symbol, m, work);
                    }
                }
            }
        }

        static InvocationExpressionSyntax CallOf(SimpleNameSyntax name)
        {
            var callee = WithReceiver(name);
            return callee.Parent is InvocationExpressionSyntax call && call.Expression == callee ? call : null;
        }

        // A name with what it is read from: `prefab`, `other.prefab`, and the `.prefab` of `other?.prefab`
        static ExpressionSyntax WithReceiver(SimpleNameSyntax name) =>
            name.Parent is MemberAccessExpressionSyntax through && through.Name == name ? through : name.Parent is MemberBindingExpressionSyntax asked ? asked : (ExpressionSyntax)name;

        // What a name that holds a prefab is given where it is declared: a local's first value, the list a loop's
        // variable is read from, the map a `TryGetValue` takes it out of, what a method returns.
        void Declared(ISymbol symbol, Queue<ISymbol> work)
        {
            foreach (var reference in symbol.DeclaringSyntaxReferences)
            {
                var syntax = reference.GetSyntax();
                if (IsShownTree(syntax.SyntaxTree))
                    continue;
                var m = ModelOf(syntax.SyntaxTree);
                switch (syntax)
                {
                    // A local given an entity where it is declared is one, whatever it is handed to afterwards
                    case VariableDeclaratorSyntax declarator when symbol is ILocalSymbol && declarator.Initializer != null:
                        if (!Given(declarator.Initializer.Value, m, declarator, symbol, work))
                            Never(symbol);
                        break;
                    case ForEachStatementSyntax loop:
                        if (!Given(loop.Expression, m, loop, symbol, work))
                            Never(symbol);
                        break;
                    case SingleVariableDesignationSyntax taken when taken.Parent is DeclarationExpressionSyntax && taken.Parent.Parent is ArgumentSyntax argument
                        && argument.Parent?.Parent is InvocationExpressionSyntax asked && asked.Expression is MemberAccessExpressionSyntax of && of.Name.Identifier.ValueText is "TryGetValue" or "TryDequeue" or "TryPop" or "TryPeek":
                        if (!Given(of.Expression, m, asked, symbol, work))
                            Never(symbol);
                        break;
                    // `foreach (var (name, scene) in Scenes)`
                    case SingleVariableDesignationSyntax { Parent: ParenthesizedVariableDesignationSyntax { Parent: DeclarationExpressionSyntax { Parent: ForEachVariableStatementSyntax over } } } when IsGodotHost && IsCollection(m.GetTypeInfo(over.Expression).Type, "Dictionary"):
                        if (!Given(over.Expression, m, over, symbol, work))
                            Never(symbol);
                        break;
                    // `TryPick(out var scene)`: the method's own parameter gives it
                    case SingleVariableDesignationSyntax { Parent: DeclarationExpressionSyntax { Parent: ArgumentSyntax { Parent: { Parent: InvocationExpressionSyntax fills } } filled } }
                        when IsGodotHost && m.GetSymbolInfo(fills).Symbol is IMethodSymbol filler && Definition(ParameterOf(filled, filler)) is IParameterSymbol into && MayHold(into):
                        Holds(into, fills, work);
                        prefabTaken.Add((symbol, into));
                        break;
                    // `var (scene, weight) = option;`
                    case SingleVariableDesignationSyntax { Parent: ParenthesizedVariableDesignationSyntax _ } when IsGodotPackedScene(TypeHeld(symbol)):
                    case SingleVariableDesignationSyntax { Parent: DeclarationExpressionSyntax { Parent: ArgumentSyntax { Parent: TupleExpressionSyntax _ } } } when IsGodotPackedScene(TypeHeld(symbol)):
                        godotUntold.Add(symbol);
                        break;
                    // `Rare is PackedScene scene`, `Rare is { } scene`
                    case SingleVariableDesignationSyntax tested when IsGodotHost && tested.FirstAncestorOrSelf<IsPatternExpressionSyntax>() is IsPatternExpressionSyntax test && GodotIsScene(test, m, out _, out var its) && its == tested:
                        if (!Given(test.Expression, m, test, symbol, work))
                            Never(symbol);
                        break;
                    // `TryGetComponent(out Enemy found)`, `x is Enemy found`
                    case SingleVariableDesignationSyntax _ when symbol is ILocalSymbol:
                        Never(symbol);
                        break;
                    case MethodDeclarationSyntax _ when symbol is IMethodSymbol:
                    case LocalFunctionStatementSyntax _ when symbol is IMethodSymbol:
                        foreach (var returned in Returned(syntax))
                            Given(returned, m, returned, symbol, work);
                        break;
                    case PropertyDeclarationSyntax _ when symbol is IPropertySymbol read && !IsAutoProperty(read):
                        foreach (var returned in Returned(GetterOf(read)))
                            Given(returned, m, returned, symbol, work);
                        break;
                }
            }
        }

        // What a method, a function in one or a property's `get` returns
        static IEnumerable<ExpressionSyntax> Returned(SyntaxNode of)
        {
            var (arrow, body) = of switch
            {
                BaseMethodDeclarationSyntax method => (method.ExpressionBody, method.Body),
                LocalFunctionStatementSyntax local => (local.ExpressionBody, local.Body),
                AccessorDeclarationSyntax accessor => (accessor.ExpressionBody, accessor.Body),
                _ => (of as ArrowExpressionClauseSyntax, null),
            };
            if (arrow != null)
                return new[] { arrow.Expression };
            if (body == null)
                return Enumerable.Empty<ExpressionSyntax>();
            return body.DescendantNodes(n => !(n is AnonymousFunctionExpressionSyntax || n is LocalFunctionStatementSyntax)).OfType<ReturnStatementSyntax>()
                .Where(r => r.Expression != null).Select(r => r.Expression);
        }

        // The value a name is part of while it still is a prefab: `x`, `(x)`, `(GameObject)x`, `x as GameObject`,
        // `x.gameObject`, an element of a list (`several`: the name holds many), a map's `Values`, and a `?:` or a
        // `??` it is one side of (`other` is handed the other side).
        ExpressionSyntax PrefabReach(ExpressionSyntax value, CachedModel m, ref bool several, Action<ExpressionSyntax> other)
        {
            while (true)
            {
                switch (value.Parent)
                {
                    case ParenthesizedExpressionSyntax parenthesized:
                        value = parenthesized;
                        continue;
                    case PostfixUnaryExpressionSyntax sure when sure.IsKind(SyntaxKind.SuppressNullableWarningExpression):
                        value = sure;
                        continue;
                    case CastExpressionSyntax cast when cast.Expression == value:
                        value = cast;
                        continue;
                    case BinaryExpressionSyntax b when b.IsKind(SyntaxKind.AsExpression) && b.Left == value:
                        value = b;
                        continue;
                    case BinaryExpressionSyntax b when b.IsKind(SyntaxKind.CoalesceExpression) && !several:
                        other?.Invoke(b.Left == value ? b.Right : b.Left);
                        value = b;
                        continue;
                    case ConditionalExpressionSyntax either when either.WhenTrue == value || either.WhenFalse == value:
                        other?.Invoke(either.WhenTrue == value ? either.WhenFalse : either.WhenTrue);
                        value = either;
                        continue;
                    case ElementAccessExpressionSyntax element when several && element.Expression == value:
                        several = false;
                        value = element;
                        continue;
                    case ConditionalAccessExpressionSyntax maybe when maybe.WhenNotNull == value:
                        value = maybe;
                        continue;
                    case SwitchExpressionArmSyntax arm when IsGodotHost && arm.Expression == value && arm.Parent is SwitchExpressionSyntax picks:
                        foreach (var side in picks.Arms)
                            if (side != arm)
                                other?.Invoke(side.Expression);
                        value = picks;
                        continue;
                    case MemberAccessExpressionSyntax { Parent: InvocationExpressionSyntax taken } when several && GodotTakenFrom(taken, m) == value:
                        several = false;
                        value = taken;
                        continue;
                    case MemberAccessExpressionSyntax member when member.Expression == value:
                        if (several ? member.Name.Identifier.ValueText == "Values"
                            : m.GetSymbolInfo(member).Symbol is IPropertySymbol of && IsUnity(of.ContainingType) && (of.Name == "gameObject" || of.Name == "transform"))
                        {
                            value = member;
                            continue;
                        }
                        break;
                }
                return value;
            }
        }

        // Where a use of a name that holds a prefab hands the value on.
        void Used(SimpleNameSyntax name, ISymbol symbol, CachedModel m, Queue<ISymbol> work)
        {
            ExpressionSyntax value = WithReceiver(name);
            if (symbol is IMethodSymbol)
            {
                if (!(value.Parent is InvocationExpressionSyntax result) || result.Expression != value)
                    return;
                value = result;
            }
            Used(value, !IsPrefabType(TypeHeld(symbol)), name, symbol, m, work);
        }

        void Used(ExpressionSyntax value, bool several, SimpleNameSyntax name, ISymbol symbol, CachedModel m, Queue<ISymbol> work)
        {
            value = PrefabReach(value, m, ref several, other => Given(other, m, name, symbol, work));
            // `new List<PackedScene> { Usual, Rare }`: the name the list is given to
            if (IsGodotHost && !several && GodotWrittenIn(value) is ExpressionSyntax list)
            {
                Holds(GodotGoesTo(list, m), name, work);
                return;
            }
            switch (value.Parent)
            {
                case EqualsValueClauseSyntax first when first.Parent is VariableDeclaratorSyntax declarator && m.GetDeclaredSymbol(declarator) is ISymbol declared:
                    Holds(declared, name, work);
                    break;
                case AssignmentExpressionSyntax set when set.IsKind(SyntaxKind.SimpleAssignmentExpression) || IsGodotHost && set.IsKind(SyntaxKind.CoalesceAssignmentExpression):
                    if (set.Right == value)
                        foreach (var to in Sources(set.Left, m))
                            Holds(to, name, work);
                    else
                        Given(set.Right, m, name, symbol, work);
                    break;
                case ArgumentSyntax argument when argument.Parent?.Parent is InvocationExpressionSyntax call && m.GetSymbolInfo(call).Symbol is IMethodSymbol target:
                {
                    var original = (target.ReducedFrom ?? target).OriginalDefinition;
                    if (original.DeclaringSyntaxReferences.Length > 0 && !IsGenerated(original) && ParameterOf(argument, target) is IParameterSymbol handed
                        && original.Parameters.FirstOrDefault(p => p.Name == handed.Name) is IParameterSymbol takes)
                        Holds(takes, name, work);
                    break;
                }
                case ReturnStatementSyntax _:
                case ArrowExpressionClauseSyntax _:
                {
                    var within = value.Ancestors().FirstOrDefault(n => n is MethodDeclarationSyntax || n is AnonymousFunctionExpressionSyntax || n is LocalFunctionStatementSyntax
                        || n is BasePropertyDeclarationSyntax || n is AccessorDeclarationSyntax);
                    if ((within is MethodDeclarationSyntax || IsGodotHost && within is LocalFunctionStatementSyntax) && m.GetDeclaredSymbol(within) is IMethodSymbol gives)
                        Holds(gives, name, work);
                    else if (IsGodotHost && within?.FirstAncestorOrSelf<PropertyDeclarationSyntax>() is PropertyDeclarationSyntax property)
                        Holds(m.GetDeclaredSymbol(property), name, work);
                    break;
                }
                case IsPatternExpressionSyntax test when IsGodotHost && !several && GodotIsScene(test, m, out _, out var tested) && tested != null:
                    Holds(m.GetDeclaredSymbol(tested), name, work);
                    break;
                case BinaryExpressionSyntax same when (same.IsKind(SyntaxKind.EqualsExpression) || same.IsKind(SyntaxKind.NotEqualsExpression)) && !several:
                    Given(same.Left == value ? same.Right : same.Left, m, name, symbol, work);
                    break;
                case ForEachStatementSyntax loop when several && loop.Expression == value && m.GetDeclaredSymbol(loop) is ILocalSymbol each:
                    Holds(each, name, work);
                    // (a map's entry gives its scene as its `Value`)
                    if (IsGodotHost && IsCollection(each.Type, "KeyValuePair"))
                        foreach (var id in loop.Statement.Under<IdentifierNameSyntax>())
                            if (id.Identifier.ValueText == each.Name && id.Parent is MemberAccessExpressionSyntax entry && Same(m.GetSymbolInfo(id).Symbol, each) && GodotTakenFrom(entry, m) != null)
                                Used(entry, false, name, symbol, m, work);
                    break;
                // `foreach (var (name, scene) in Scenes)`
                case ForEachVariableStatementSyntax { Variable: DeclarationExpressionSyntax { Designation: ParenthesizedVariableDesignationSyntax parts } } loop when IsGodotHost && several && loop.Expression == value:
                    if (parts.Variables.LastOrDefault() is SingleVariableDesignationSyntax its)
                        Holds(m.GetDeclaredSymbol(its), name, work);
                    break;
                // `prefabs.Add(x)`, `prefabs.Insert(0, x)`, `byName.Add(key, x)`, `byName.TryGetValue(key, out var x)`
                case MemberAccessExpressionSyntax member when several && member.Expression == value && member.Parent is InvocationExpressionSyntax asked && asked.Expression == member
                    && asked.ArgumentList.Arguments.LastOrDefault()?.Expression is ExpressionSyntax last:
                    switch (member.Name.Identifier.ValueText)
                    {
                        case "Add": case "Insert": case "Contains": case "Remove": case "IndexOf": case "Enqueue": case "Push":
                            Given(last, m, name, symbol, work);
                            break;
                        case "TryGetValue": case "TryDequeue": case "TryPop": case "TryPeek":
                            if (last is DeclarationExpressionSyntax taken && taken.Designation is SingleVariableDesignationSyntax single && m.GetDeclaredSymbol(single) is ISymbol got)
                                Holds(got, name, work);
                            else
                                foreach (var to in Sources(last, m))
                                {
                                    Holds(to, name, work);
                                    prefabTaken.Add((to, symbol));
                                }
                            break;
                    }
                    break;
            }
        }

        // ---- A GameObject's field that is one class's ----

        // A `Prefab` can name any prefab of the game, so purrc writes each Spawn through one for every prefab there
        // is. Where the field goes nowhere but into `Instantiate`, and every object made from it is asked for one
        // simulated class with no test of whether it has one (`Instantiate(bulletPrefab).GetComponent<Bullet>()`,
        // which in Unity fails for a prefab without a Bullet), the field is a `Prefab<Bullet>`: its Spawns are
        // written for the prefabs whose root has a Bullet alone, and the bake refuses any other in the field.
        void Classes()
        {
            var fields = prefabs.Where(s => (s is IFieldSymbol || s is IPropertySymbol) && IsIdentity(s.ContainingType) && IsEntityObject(PrefabOf(TypeHeld(s)))).ToList();
            if (fields.Count == 0)
                return;
            var names = new HashSet<string>(fields.Select(f => f.Name), StringComparer.Ordinal);
            var asked = new Dictionary<ISymbol, INamedTypeSymbol>(SymbolEqualityComparer.Default);
            var mixed = new HashSet<ISymbol>(SymbolEqualityComparer.Default);
            foreach (var tree in GameTrees(names))
            {
                CachedModel m = null;
                foreach (var name in tree.All<SimpleNameSyntax>())
                {
                    if (!names.Contains(name.Identifier.ValueText))
                        continue;
                    m ??= ModelOf(tree);
                    var symbol = m.GetSymbolInfo(name).Symbol;
                    if (symbol == null || !prefabs.Contains(symbol) || !fields.Contains(symbol, SymbolEqualityComparer.Default) || mixed.Contains(symbol))
                        continue;
                    var type = AskedOfMade(name, symbol, m, out bool nothing);
                    if (nothing)
                        continue;
                    if (type == null || asked.TryGetValue(symbol, out var before) && !Same(before, type))
                        mixed.Add(symbol);
                    else
                        asked[symbol] = type;
                }
            }
            foreach (var field in asked.Where(a => !mixed.Contains(a.Key)))
                prefabClass[field.Key] = field.Value;
        }

        // What a use of a GameObject's prefab field says of its class: the class the object made from it is asked
        // for with no test, where the use is an `Instantiate` of it; `nothing` for a use that says nothing (a test
        // of whether there is one, a list's count); null for any other use, after which it is a plain `Prefab`.
        INamedTypeSymbol AskedOfMade(SimpleNameSyntax name, ISymbol symbol, CachedModel m, out bool nothing)
        {
            nothing = false;
            ExpressionSyntax value = WithReceiver(name);
            bool several = !IsPrefabType(TypeHeld(symbol));
            bool either = false;
            value = PrefabReach(value, m, ref several, _ => either = true);
            if (either)
                return null;
            if (several)
            {
                nothing = value.Parent is MemberAccessExpressionSyntax count && count.Expression == value && (count.Name.Identifier.ValueText == "Count" || count.Name.Identifier.ValueText == "Length");
                return null;
            }
            if (IsTested(value, m))
            {
                nothing = true;
                return null;
            }
            if (value.Parent is ArgumentSyntax argument && argument.Parent?.Parent is InvocationExpressionSyntax call && call.ArgumentList.Arguments[0] == argument
                && m.GetSymbolInfo(call).Symbol is IMethodSymbol method && IsMaking(method))
                return AskedOf(call, m);
            return null;
        }

        // The simulated class the object a making call gives is asked for with no test: `Instantiate(x).GetComponent<T>()`,
        // or `var made = Instantiate(x);` and a `made.GetComponent<T>()` in the lines after.
        INamedTypeSymbol AskedOf(InvocationExpressionSyntax call, CachedModel m)
        {
            ExpressionSyntax made = call;
            while (made.Parent is ParenthesizedExpressionSyntax || made.Parent is CastExpressionSyntax || made.Parent is BinaryExpressionSyntax b && b.IsKind(SyntaxKind.AsExpression) && b.Left == made)
                made = (ExpressionSyntax)made.Parent;
            switch (made.Parent)
            {
                case MemberAccessExpressionSyntax get when get.Expression == made && get.Parent is InvocationExpressionSyntax asked && asked.Expression == get:
                    return Untested(asked, m);
                case EqualsValueClauseSyntax first when first.Parent is VariableDeclaratorSyntax declarator && m.GetDeclaredSymbol(declarator) is ILocalSymbol local:
                {
                    var scope = declarator.Ancestors().OfType<BlockSyntax>().FirstOrDefault();
                    if (scope == null)
                        return null;
                    foreach (var id in scope.Under<IdentifierNameSyntax>())
                        if (id.Identifier.ValueText == local.Name && Same(m.GetSymbolInfo(id).Symbol, local) && id.Parent is MemberAccessExpressionSyntax get && get.Expression == id
                            && get.Parent is InvocationExpressionSyntax asked && asked.Expression == get && Untested(asked, m) is INamedTypeSymbol type)
                            return type;
                    return null;
                }
            }
            return null;
        }

        // `x.GetComponent<Bullet>()` of a simulated class, used with nothing asking whether there is one: its member
        // named where it is written, or kept in a local nothing tests but a guard in the simulation's code
        // (`if (bullet != null) ...`, with no else: a made object always has the class, so the guard always holds and
        // changes nothing; plain C#'s guard says some prefabs have none, which is Unity's to keep). (Any other use is
        // no such ask: `== null`, `?.`, `??`, another condition, an argument.)
        INamedTypeSymbol Untested(InvocationExpressionSyntax asked, CachedModel m)
        {
            if (!(m.GetSymbolInfo(asked).Symbol is IMethodSymbol get) || ApiOf(get) != Api.GetComponent || !(get.TypeArguments[0] is INamedTypeSymbol type) || !IsIdentity(type))
                return null;
            ExpressionSyntax value = asked;
            while (value.Parent is ParenthesizedExpressionSyntax parenthesized)
                value = parenthesized;
            switch (value.Parent)
            {
                case MemberAccessExpressionSyntax member when member.Expression == value:
                    return type;
                case EqualsValueClauseSyntax first when first.Parent is VariableDeclaratorSyntax declarator && m.GetDeclaredSymbol(declarator) is ILocalSymbol kept:
                {
                    var scope = declarator.Ancestors().OfType<BlockSyntax>().FirstOrDefault();
                    if (scope == null)
                        return null;
                    foreach (var id in scope.Under<IdentifierNameSyntax>())
                        if (id.Identifier.ValueText == kept.Name && Same(m.GetSymbolInfo(id).Symbol, kept) && IsTested(id, m) && !Guards(id, m))
                            return null;
                    return type;
                }
            }
            return null;
        }

        // Whether a name is the whole test of an `if` with no else that it is there, in a simulated class's code:
        // `if (bullet != null) ...`, `if (bullet) ...`
        bool Guards(IdentifierNameSyntax id, CachedModel m)
        {
            if (!(id.Ancestors().OfType<TypeDeclarationSyntax>().FirstOrDefault() is TypeDeclarationSyntax type) || !IsIdentity(m.GetDeclaredSymbol(type)))
                return false;
            ExpressionSyntax test = id;
            while (test.Parent is ParenthesizedExpressionSyntax || test.Parent is BinaryExpressionSyntax b && b.IsKind(SyntaxKind.NotEqualsExpression))
                test = (ExpressionSyntax)test.Parent;
            return test.Parent is IfStatementSyntax guard && guard.Condition == test && guard.Else == null && MadeTested(test) is ExpressionSyntax tested && Strip(tested) == id;
        }

        // Whether a value is asked if there is one: `x == null`, `x is null`, `x?.`, `x ?? y`, `if (x)`.
        static bool IsTested(ExpressionSyntax value, CachedModel m)
        {
            while (value.Parent is ParenthesizedExpressionSyntax parenthesized)
                value = parenthesized;
            if (m.GetTypeInfo(value).ConvertedType?.SpecialType == SpecialType.System_Boolean)
                return true;
            switch (value.Parent)
            {
                case BinaryExpressionSyntax b when b.IsKind(SyntaxKind.EqualsExpression) || b.IsKind(SyntaxKind.NotEqualsExpression) || b.IsKind(SyntaxKind.CoalesceExpression):
                    return true;
                case IsPatternExpressionSyntax _:
                    return true;
                case ConditionalAccessExpressionSyntax maybe when maybe.Expression == value:
                    return true;
            }
            return false;
        }

        // ---- A prefab in the Purr written ----

        // Whether any value of the simulation's code is a prefab
        bool HasPrefabs => prefabs.Count > 0 || godotLoads || godotListed;

        // Whether an expression is a prefab: one of the names above, or read from one.
        bool IsPrefabValue(ExpressionSyntax e, CachedModel m)
        {
            if (!HasPrefabs || e == null)
                return false;
            e = Strip(e);
            if (GodotFinds(e, m, out _) || GodotLoaded(e, m) != null)
                return true;
            switch (e)
            {
                case CastExpressionSyntax cast:
                    return IsPrefabValue(cast.Expression, m);
                case BinaryExpressionSyntax b when b.IsKind(SyntaxKind.AsExpression):
                    return IsPrefabValue(b.Left, m);
                case ConditionalExpressionSyntax either:
                    return IsPrefabValue(either.WhenTrue, m) || IsPrefabValue(either.WhenFalse, m);
                case BinaryExpressionSyntax b when IsGodotHost && b.IsKind(SyntaxKind.CoalesceExpression):
                    return IsPrefabValue(b.Left, m);
                case ElementAccessExpressionSyntax element:
                    return HoldsPrefabs(element.Expression, m);
                case ConditionalAccessExpressionSyntax maybe:
                    return IsPrefabValue(LastAsked(maybe).WhenNotNull, m);
                case SwitchExpressionSyntax picks when IsGodotHost:
                    return picks.Arms.Any(arm => IsPrefabValue(arm.Expression, m));
            }
            if (!IsPrefabType(m.GetTypeInfo(e).Type))
                return false;
            if (GodotTakenFrom(e, m) is ExpressionSyntax held)
                return HoldsPrefabs(held, m);
            if (IsGodotTupleScene(e, m))
                return true;
            var symbol = m.GetSymbolInfo(e).Symbol;
            if (symbol is IPropertySymbol of && IsUnity(of.ContainingType) && (of.Name == "gameObject" || of.Name == "transform"))
                return ReceiverOf(e) is ExpressionSyntax receiver && IsPrefabValue(receiver, m);
            return symbol != null && !(symbol is INamedTypeSymbol) && prefabs.Contains(Definition(symbol));
        }

        // ...or a list, an array or a map of them
        bool HoldsPrefabs(ExpressionSyntax e, CachedModel m)
        {
            e = Strip(e);
            if (GodotLists(e, m, out _))
                return true;
            var symbol = m.GetSymbolInfo(e).Symbol;
            if (symbol is IPropertySymbol values && values.Name == "Values" && IsCollection(values.ContainingType, "Dictionary"))
                return ReceiverOf(e) is ExpressionSyntax receiver && HoldsPrefabs(receiver, m);
            if (GodotEntryOf(symbol) is ExpressionSyntax map)
                return HoldsPrefabs(map, m);
            return symbol != null && !(symbol is INamedTypeSymbol) && prefabs.Contains(Definition(symbol)) && !IsPrefabType(TypeHeld(Definition(symbol)));
        }

        // The class every prefab a value can name has at its root, where its Purr type says one (`Prefab<Enemy>`).
        INamedTypeSymbol PrefabClassOf(ExpressionSyntax e, CachedModel m)
        {
            e = Strip(e);
            switch (e)
            {
                case CastExpressionSyntax cast:
                    return PrefabClassOf(cast.Expression, m);
                case BinaryExpressionSyntax b when b.IsKind(SyntaxKind.AsExpression):
                    return PrefabClassOf(b.Left, m);
                case ConditionalAccessExpressionSyntax maybe:
                    return PrefabClassOf(LastAsked(maybe).WhenNotNull, m);
                case ConditionalExpressionSyntax either:
                    return PrefabClassOf(either.WhenTrue, m) is INamedTypeSymbol one && Same(one, PrefabClassOf(either.WhenFalse, m)) ? one : null;
                case BinaryExpressionSyntax b when IsGodotHost && b.IsKind(SyntaxKind.CoalesceExpression):
                    return PrefabClassOf(b.Left, m) is INamedTypeSymbol first && Same(first, PrefabClassOf(b.Right, m)) ? first : null;
                case SwitchExpressionSyntax picks when IsGodotHost:
                {
                    var arms = picks.Arms.Where(arm => !IsNull(arm.Expression)).Select(arm => PrefabClassOf(arm.Expression, m)).ToList();
                    return arms.Count > 0 && arms.All(of => of != null && Same(of, arms[0])) ? arms[0] : null;
                }
            }
            e = GodotTakenFrom(e, m) ?? e;
            if (IsGodotHost && IsGodotTupleScene(e, m)) // (a tuple's type says no class)
                return null;
            var symbol = m.GetSymbolInfo(e).Symbol;
            if (symbol is IPropertySymbol of && IsUnity(of.ContainingType) && (of.Name == "gameObject" || of.Name == "transform"))
                return ReceiverOf(e) is ExpressionSyntax receiver ? PrefabClassOf(receiver, m) : null;
            if (m.GetTypeInfo(e).Type is INamedTypeSymbol type && (IsIdentity(type) || IsPrefabComponent(type)))
                return type;
            if (e is ElementAccessExpressionSyntax element)
                symbol = m.GetSymbolInfo(Strip(element.Expression)).Symbol;
            if (IsGodotHost)
                symbol = Definition(symbol);
            return symbol != null && prefabClass.TryGetValue(symbol, out var asked) ? asked : null;
        }

        // The Purr type of what holds a prefab: `Prefab<Enemy>` for a simulated class, `Prefab` for a GameObject or a
        // Transform (`Prefab<Bullet>` for a field every object made from which is asked for its Bullet), and a list,
        // an array or a map of them.
        string PrefabType(ITypeSymbol type, ISymbol symbol, SyntaxNode at)
        {
            // An array with no [Length] is a list where the simulation keeps it (Lowerer.Arrays.cs): `public Enemy[]
            // enemyPrefabs;`, which a spawner picks from
            if (type is IArrayTypeSymbol array && array.Rank == 1)
                return "List<" + PrefabType(array.ElementType, symbol, at) + ">";
            if (type is INamedTypeSymbol named)
            {
                if (IsIdentity(named) || IsPrefabComponent(named))
                    return "Prefab<" + ComponentName(named) + ">";
                if (IsEntityObject(named) || IsPrefabPart(named) || IsGodotPackedScene(named))
                    return symbol != null && prefabClass.TryGetValue(symbol, out var asked) ? "Prefab<" + ComponentName(asked) + ">" : "Prefab";
                if (IsCollection(named, "List"))
                    return "List<" + PrefabType(named.TypeArguments[0], symbol, at) + ">";
                if (IsCollection(named, "Dictionary"))
                    return "Map<" + KeyName(named.TypeArguments[0], at) + ", " + PrefabType(named.TypeArguments[1], symbol, at) + ">";
                if (IsQueue(named) || IsStack(named))
                    return QueueOrStackOf(named, PrefabType(named.TypeArguments[0], symbol, at));
            }
            return TypeName(type, at);
        }

        // The type a declared name is written with: a prefab's where the name holds one.
        string TypeOf(ISymbol symbol, ITypeSymbol type, SyntaxNode at)
        {
            // A place that keeps code: its group's struct (Identity.Events.Code)
            if (coded.Count > 0 && symbol != null && CodeType(symbol) is string kept)
                return kept;
            if (prefabs.Count == 0 || symbol == null)
                return TypeName(type, at);
            symbol = Definition(symbol is IMethodSymbol { AssociatedSymbol: IPropertySymbol read } ? read : symbol); // (a property's `get`)
            return prefabs.Contains(symbol) ? PrefabType(type, symbol, at) : TypeName(type, at);
        }

        // A prefab where a value is wanted: the value as it is kept, and whether there is one where a condition is
        // wanted (`if (enemyPrefab)`). Null for anything else.
        string PrefabValue(ExpressionSyntax e)
        {
            if (!HasPrefabs)
                return null;
            if (prefabRefused.Count > 0 && prefabRefused.TryGetValue(e, out var kept))
                return NoPrefab(e, e, kept);
            if (!(e is IdentifierNameSyntax || e is MemberAccessExpressionSyntax || e is ElementAccessExpressionSyntax || e is InvocationExpressionSyntax || e is CastExpressionSyntax
                  || e is ConditionalAccessExpressionSyntax || e is MemberBindingExpressionSyntax
                  || IsGodotHost && e is SwitchExpressionSyntax || e is BinaryExpressionSyntax b && (b.IsKind(SyntaxKind.AsExpression) || IsGodotHost && b.IsKind(SyntaxKind.CoalesceExpression))) || !IsPrefabValue(e, model))
                return null;
            string text = PrefabText(e);
            return model.GetTypeInfo(e).ConvertedType?.SpecialType == SpecialType.System_Boolean ? "(" + text + " != default)" : text;
        }

        string PrefabText(ExpressionSyntax e)
        {
            e = Strip(e);
            if (GodotFinds(e, model, out var found))
                return GodotFoundText(found);
            if (GodotLoaded(e, model) is string path)
                return GodotLoadedText(e, path);
            switch (e)
            {
                // `Rare ?? Usual`, whose left side is a name (Godot.Prefabs)
                case BinaryExpressionSyntax either when IsGodotHost && either.IsKind(SyntaxKind.CoalesceExpression):
                    return GodotSceneOr(either);
                case CastExpressionSyntax cast:
                    return PrefabText(cast.Expression);
                case BinaryExpressionSyntax b when b.IsKind(SyntaxKind.AsExpression):
                    return PrefabText(b.Left);
                // A prefab's `gameObject` is the prefab
                case MemberAccessExpressionSyntax member when model.GetSymbolInfo(member).Symbol is IPropertySymbol of && IsUnity(of.ContainingType) && (of.Name == "gameObject" || of.Name == "transform"):
                    return PrefabText(member.Expression);
            }
            return Plain(e);
        }

        // A side of a comparison of two prefabs, or of one with null. A Godot scene's name is compared as it is with a value of
        // some type, and any other place it is in here asks for no type (Godot.Prefabs)
        string PrefabSide(ExpressionSyntax e, ExpressionSyntax other)
        {
            if (IsNull(e))
                return "default";
            if (!IsGodotHost || !GodotNamesLoaded(e, model) || GodotLoaded(e, model) != null && !GodotLoadedDoes(e) && other != null && !IsNull(other) && !GodotNamesLoaded(other, model))
                return e.Parent is IsPatternExpressionSyntax && !(e is ParenthesizedExpressionSyntax) ? PrefabText(e) : Expression(e); // (`(rare ? a : b) is null`)
            return GodotPicked(PrefabText(e), GodotPickedClass(e, other == null ? null : PrefabClassOf(other, model)));
        }

        // ---- Instantiate, and Spawn of a prefab ----

        // What the lines after a making call set of the new object, where it is made from a prefab: the fields of
        // each component (null: the Transform's), set over what the prefab has.
        sealed class SpawnSet
        {
            public INamedTypeSymbol Component;
            public string Field, Value;
        }

        readonly Dictionary<SyntaxNode, List<SpawnSet>> prefabSets = new Dictionary<SyntaxNode, List<SpawnSet>>();
        // A making call written as a statement of its own, whatever its C# was (`var unused = Instantiate(...);`)
        readonly HashSet<SyntaxNode> spawnStatements = new HashSet<SyntaxNode>();

        const string InstantiateForms = "`Instantiate(prefab)`, `Instantiate(prefab, position, rotation)`, `Instantiate(prefab, parent)`, `Instantiate(prefab, parent, worldPositionStays)` and `Instantiate(prefab, position, rotation, parent)`";

        // `Instantiate(prefab, ...)` and `Spawn(prefab, new Body { ... })`: Purr's Spawn of the value. The prefab's
        // root is placed where the call says (in the world: a new entity has no parent, so its own place is that),
        // then put under the parent it names, its place in the world kept where it was given one and its own place
        // kept where it wasn't, as Unity does. What the next lines set is set over what the prefab has: a component
        // literal changes the fields it names and leaves the others as the prefab has them.
        string PrefabSpawn(InvocationExpressionSyntax call, IMethodSymbol method)
        {
            var arguments = call.ArgumentList.Arguments;
            var given = arguments.Count > 0 ? arguments[0].Expression : null;
            if (given == null || arguments.Any(a => (a.NameColon != null && a.NameColon.Name.Identifier.ValueText != "inChunk") || !a.RefKindKeyword.IsKind(SyntaxKind.None)))
                return RefuseAt(call, "PCS0523", $"Pass `{method.Name}`'s arguments in order, without names: " + (method.Name == "Instantiate" ? InstantiateForms : "`Spawn(prefab, new Body { ... })`") + ".");
            if (!IsPrefabValue(given, model))
                return NoPrefab(call, given, null);
            // The match makes the match's entities from a prefab, and this machine's code this machine's own
            bool mine = IsPurr(method.ContainingType, "Local");
            if (mine && IsMatchCode())
                return RefuseAt(call, "PCS0523", $"`Local.Spawn` makes an entity on this machine only, so simulated code can't use it. Use `Instantiate({given})`, or call `Local.Spawn` from a [View] or [On<T>, Local] method.");
            if (!mine && localCode)
                return RefuseAt(call, "PCS0523", $"`{method.Name}` spawns an entity for the whole match, and this code runs on this machine only. Use `Local.Spawn({given})`, or spawn from a [Simulate] or [Command] method.");
            // What only Unity is asked of is an object this machine shows
            if (KeptIn(call) is ILocalSymbol kept && !IsIdentity(kept.Type) && MadeAskedOfUnity(kept)) // (its turns aren't: Identity.Active.Pool)
                return RefuseAt(call, "PCS0523", $"`{kept.Name}` uses features only Unity has, so simulated code can't spawn it. " + EffectForms);

            var parts = new List<string> { Expression(given) };
            var place = new List<SpawnSet>();
            ExpressionSyntax parent = null, stays = null;
            bool placed = false;
            if (method.Name == "Instantiate")
            {
                for (int i = 1; i < arguments.Count; i++)
                {
                    string name = i < method.Parameters.Length ? method.Parameters[i].Name : "";
                    switch (name)
                    {
                        case "position":
                            placed = true;
                            place.Add(new SpawnSet { Field = "localPosition", Value = Expression(arguments[i].Expression) });
                            break;
                        case "rotation":
                            place.Add(new SpawnSet { Field = "localRotation", Value = Expression(arguments[i].Expression) });
                            break;
                        case "parent":
                            parent = arguments[i].Expression;
                            break;
                        case "instantiateInWorldSpace":
                        case "worldPositionStays":
                            stays = arguments[i].Expression;
                            break;
                        default:
                            return RefuseAt(call, "PCS0523", $"Simulated code doesn't support this `Instantiate`{(name.Length > 0 ? $" with `{name}`" : "")}. Use one of " + InstantiateForms + ".");
                    }
                }
            }
            string inChunkPart = null;
            if (method.Name != "Instantiate")
            {
                for (int i = 1; i < arguments.Count; i++)
                {
                    var argExpr = arguments[i].Expression;
                    var argType = model.GetTypeInfo(argExpr).Type;
                    if (argType != null && IsChunkStruct(argType))
                    {
                        inChunkPart = "Visibility { group = " + Expression(argExpr) + ".group }";
                        continue;
                    }
                    if (argType is INamedTypeSymbol argNamed && (IsUnity(argNamed) || IsGodot(argNamed)) && argNamed.Name == "Vector3")
                    {
                        placed = true;
                        place.Add(new SpawnSet { Field = "localPosition", Value = Expression(argExpr) });
                        continue;
                    }
                    if (argType is INamedTypeSymbol argNamedQ && (IsUnity(argNamedQ) || IsGodot(argNamedQ)) && argNamedQ.Name == "Quaternion")
                    {
                        place.Add(new SpawnSet { Field = "localRotation", Value = Expression(argExpr) });
                        continue;
                    }
                    if (!(Strip(argExpr) is BaseObjectCreationExpressionSyntax))
                        return NoPrefab(call, argExpr, null);
                    parts.Add(Expression(argExpr));
                }
            }
            prefabSets.TryGetValue(call, out var sets);
            foreach (var set in (sets ?? new List<SpawnSet>()).Where(s => s.Component == null))
            {
                place.RemoveAll(before => before.Field == set.Field);
                place.Add(set);
            }
            if (place.Count > 0)
                parts.Add("Transform { " + string.Join(", ", place.Select(p => p.Field + " = " + p.Value)) + " }");
            if (inChunkPart != null)
                parts.Add(inChunkPart);
            if (sets != null)
            {
                var components = new List<INamedTypeSymbol>();
                foreach (var set in sets.Where(s => s.Component != null && !components.Any(c => Same(c, s.Component))))
                    components.Add(set.Component);
                foreach (var component in components)
                {
                    var fields = new List<SpawnSet>();
                    foreach (var set in sets.Where(s => Same(s.Component, component)))
                    {
                        fields.RemoveAll(before => before.Field == set.Field);
                        fields.Add(set);
                    }
                    // A body or an agent is one the prefab has: a prefab with none gets none, as in Unity
                    string held = IsSetAsMade(component) ? "ifPresent: " : "";
                    parts.Add(held + ComponentName(component) + " { " + string.Join(", ", fields.Select(f => Word(f.Field) + " = " + f.Value)) + " }");
                }
            }
            if (spawnedOwner.TryGetValue(call, out var ownerValue))
                parts.Add("Owner { player = " + ownerValue + " }");
            parts.AddRange(MadeOffParts(call)); // Made off at once, its Start held back (Identity.Active.Pool)
            string made = (mine ? "local Spawn(" : "Spawn(") + string.Join(", ", parts) + ")";
            if (parent == null)
                return made;
            string under = OrNone(parent, ParentOf(parent, parent));
            string keeps = stays != null ? Expression(stays) : placed ? "true" : "false";
            // (where turns go down, the helper, which sends the new entity Settle after its parent: Identity.Active.Children)
            if ((IsStatementCall(call) || spawnStatements.Contains(call)) && !childrenTurn)
                return made + ".SetParent(" + under + ", " + keeps + ")";
            return PlacedUnder(PrefabClassOf(given, model)) + "(" + made + ", " + under + ", " + keeps + ")";
        }

        // Unity's `Instantiate(original, parent)` where its value is used: the new entity, put under its parent.
        string PlacedUnder(INamedTypeSymbol type)
        {
            string of = type == null ? "Entity" : "Entity<" + Qualified(type) + ">";
            string name = "UnityPlaced" + (type == null ? "" : Qualified(type).Replace(".", ""));
            return Use(name,
                "// Unity's Instantiate(original, parent): the new entity, under `parent` when the tick ends.\n" +
                $"{of} {name}({of} made, Entity parent, bool worldPositionStays)\n" +
                "{\n" +
                "    made.SetParent(parent, worldPositionStays);\n" + SettleHelperLine("    ", "made") +
                "    return made;\n" +
                "}\n");
        }

        // The local a making call's object is kept in: `var made = Instantiate(...);`, `(GameObject)Instantiate(...)`.
        ILocalSymbol KeptIn(InvocationExpressionSyntax call)
        {
            ExpressionSyntax made = call;
            while (made.Parent is ParenthesizedExpressionSyntax || made.Parent is CastExpressionSyntax || made.Parent is BinaryExpressionSyntax b && b.IsKind(SyntaxKind.AsExpression) && b.Left == made)
                made = (ExpressionSyntax)made.Parent;
            return made.Parent is EqualsValueClauseSyntax first && first.Parent is VariableDeclaratorSyntax declarator ? model.GetDeclaredSymbol(declarator) as ILocalSymbol : null;
        }

        // The making call a value is, behind what C# writes around one: a cast, `as`, and `.GetComponent<T>()`, which
        // names the new object by its T (`asked`).
        InvocationExpressionSyntax MakingCall(ExpressionSyntax value, out INamedTypeSymbol asked)
        {
            asked = null;
            var e = Strip(value);
            while (e is CastExpressionSyntax || e is BinaryExpressionSyntax b && b.IsKind(SyntaxKind.AsExpression))
                e = Strip(e is CastExpressionSyntax cast ? cast.Expression : ((BinaryExpressionSyntax)e).Left);
            if (!(e is InvocationExpressionSyntax call) || !(model.GetSymbolInfo(call).Symbol is IMethodSymbol method))
                return null;
            if (ApiOf(method) == Api.GetComponent && ReceiverOf(call) is ExpressionSyntax of)
            {
                var inner = MakingCall(of, out _);
                if (inner != null)
                    asked = method.TypeArguments[0] as INamedTypeSymbol;
                return inner;
            }
            return IsMaking(method) ? call : null;
        }

        // ---- What is no prefab, and what a prefab is not ----

        // What is handed to `Instantiate` or `Spawn`, or kept where a prefab is, and is no prefab the simulation keeps.
        string NoPrefab(SyntaxNode at, ExpressionSyntax given, ISymbol kept)
        {
            if (IsGodotHost && GodotNoScene(at, given, kept) is string noScene) // (Godot.Prefabs)
                return noScene;
            string what = given == null ? "This" : "`" + given + "`";
            var type = given == null ? null : model.GetTypeInfo(given).Type;
            string holds = kept == null ? "" : $"`{kept.Name}` holds a prefab{SpawnedAt(kept)}, so it can't hold an entity too. ";
            // Unity's own agent, which the match has another in place of
            if (NavigationWords(type, what) is string navigation)
                return RefuseAt(at, "PCS0523", holds + navigation + ".");
            // An effect: a prefab kept by one of Unity's own components
            if (type != null && IsUnityObject(type) && !IsPrefabType(type) && GamesObject(type) == null)
                return RefuseAt(at, "PCS0523", $"{holds}{what} is {An(type.Name)}, which simulated code can't spawn. Use a prefab whose root has a simulated class (`public Enemy enemyPrefab;`). " + EffectForms + NoEffect(given, at));
            // Read from an asset or an object the simulation doesn't keep
            for (var e = given == null ? null : Strip(given); e != null; e = e is MemberAccessExpressionSyntax member ? Strip(member.Expression) : e is ElementAccessExpressionSyntax element ? Strip(element.Expression) : null)
            {
                var symbol = model.GetSymbolInfo(e).Symbol;
                if ((symbol is IFieldSymbol || symbol is IPropertySymbol) && GamesObject(symbol.ContainingType) is INamedTypeSymbol games)
                    return RefuseAt(at, "PCS0523", $"{holds}{what} is read from `{games.Name}`, which isn't simulated. Put the prefab in a field of the identity that spawns it (`public GameObject {symbol.Name};`) and set it in the Inspector.");
                if (symbol is IFieldSymbol stat && stat.IsStatic || symbol is IPropertySymbol statics && statics.IsStatic)
                    return RefuseAt(at, "PCS0523", $"{holds}{what} is static, and simulated code can't read a prefab from a static. Put it in a field of the identity that spawns it (`public GameObject {symbol.Name};`) and set it in the Inspector.");
                // A class of the game's that is no identity and no data the simulation keeps (one that derives from
                // another, or holds what the simulation has no value for: Lowerer.Data.cs says which). A class of the
                // game's own data keeps a prefab as a struct does (`[Serializable] class BuildOption { public Unit
                // prefab; }`), and is not refused here
                if ((symbol is IFieldSymbol || symbol is IPropertySymbol) && symbol.ContainingType is INamedTypeSymbol plain && plain.TypeKind == TypeKind.Class
                    && plain.DeclaringSyntaxReferences.Length > 0 && !IsIdentity(plain) && !IsDataClass(plain) && !IsAssetClass(plain))
                    return RefuseAt(at, "PCS0523", $"{holds}{what} is read from `{plain.Name}`, a class the simulation can't store. Put the prefab in a field of the identity that spawns it (`public GameObject {symbol.Name};`) and set it in the Inspector.");
            }
            return RefuseAt(at, "PCS0523", $"{holds}{what} is an entity, and simulated code can't copy one. Instantiate a prefab asset set in the Inspector (`public Enemy enemyPrefab;`), or build the entity: `Spawn(new Enemy {{ ... }})`.");
        }

        string SpawnedAt(ISymbol holds)
        {
            if (holds == null || !prefabUses.TryGetValue(holds, out var use))
                return "";
            var span = use.GetLocation().GetLineSpan();
            return $" (spawned in {System.IO.Path.GetFileName(span.Path)} line {span.StartLinePosition.Line + 1})";
        }

        // A prefab asked what an entity has.
        string NotAnEntity(SyntaxNode at, ExpressionSyntax prefab)
        {
            var holds = Sources(prefab, model).FirstOrDefault(prefabs.Contains);
            string name = holds?.Name ?? prefab.ToString();
            if (IsGodotHost && IsGodotPackedScene(model.GetTypeInfo(prefab).Type))
                return RefuseAt(at, "PCS0529", $"`{Short(prefab)}` is a scene{SpawnedAt(holds)}, not a node, and simulated code can only instantiate it: `{Short(prefab)}.Instantiate<T>()`. Read and set the node that gives.");
            return RefuseAt(at, "PCS0529", $"`{name}` holds a prefab{SpawnedAt(holds)}, not an entity, so it can't be read or changed here. Keep the entity that `Instantiate` returns in a separate field.");
        }
    }
}
