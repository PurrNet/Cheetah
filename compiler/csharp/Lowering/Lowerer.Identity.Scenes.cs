// Unity's SceneManager in simulated code: a load is the match's, at the end of the tick,
// on every machine. `SceneManager.LoadScene(...)` and `LoadSceneAsync(...)` become a request the bake takes
// (compiler/cli/unity_assets.c, scene_loads) and purrc's SceneLoads does:
// `UnityEngine.LoadSceneNamed(name, mode)`, `LoadSceneAt(index, mode)`, or `LoadSceneAgain(offset, mode)` for the active
// scene's own index and those after it; `UnloadSceneAsync` is the same with mode 2. A load of one scene alone has each
// player join the new scene again, so its spawner makes their bodies: an object's `[On<Events.PlayerJoined>]` hears that
// join where the object is of the scene joined. `yield return op;` waits for the tick after, when
// the match has the scene whole.
// What has no match meaning (sceneLoaded, allowSceneActivation, Unity's scenes as this machine holds them, a load from
// a view: Identity.Views, UnityChange) is refused in words that say what to write.
//
// What the match's scenes are is read as Unity reads it: `GetActiveScene()` and its `name`, `buildIndex`, `path`,
// `sceneCount`, `GetSceneAt(i)`, `GetSceneByName(..).isLoaded`, and `Match.timeSinceLevelLoad`. Each reads
// SceneLoads.Scenes, which a method that reads them is handed as a class's statics are (Identity.Statics, under one key,
// SceneManager's: `scenesKey`), and each caller with it, as the clock is. A `Scene` is one more than the asset number of the
// scene it names, 0 for none, as Unity's invalid one; it is the match's state, rolled back and hashed with the rest.

using System.Collections.Generic;
using System.Linq;
using Microsoft.CodeAnalysis;
using Microsoft.CodeAnalysis.CSharp;
using Microsoft.CodeAnalysis.CSharp.Syntax;

namespace PurrNet.Cheetah.CSharp
{
    public sealed partial class Lowerer
    {
        // `var op = SceneManager.LoadSceneAsync(...)`: locals that hold a load, which only `yield return op;` waits for
        readonly HashSet<ISymbol> sceneOps = new HashSet<ISymbol>(SymbolEqualityComparer.Default);

        static bool IsSceneLoad(IMethodSymbol method) =>
            method != null && IsSceneManager(method.ContainingType) && (method.Name == "LoadScene" || method.Name == "LoadSceneAsync" || method.Name == "UnloadSceneAsync");

        static bool IsAsyncOperation(ITypeSymbol type) =>
            type?.Name == "AsyncOperation" && NamespaceEquals(type.ContainingNamespace, "UnityEngine");

        // Unity's `Scene`: in simulated code, one more than the asset number of the scene it names (0 for none)
        static bool IsSceneValue(ITypeSymbol type) =>
            type?.Name == "Scene" && NamespaceEquals(type.ContainingNamespace, "UnityEngine.SceneManagement");

        // What a field says whose numbers are scenes': a saved match finds each again in a build that numbers them otherwise
        // (compiler/src/numberings.c). A list's or a set's are its elements, a map's its keys, or its values where no key is a number
        static string SceneMark(ITypeSymbol type)
        {
            bool scenes = type switch
            {
                IArrayTypeSymbol array => IsSceneValue(array.ElementType),
                INamedTypeSymbol map when IsCollection(map, "Dictionary") => IsSceneValue(map.TypeArguments[0])
                    || (IsSceneValue(map.TypeArguments[1]) && map.TypeArguments[0].SpecialType is SpecialType.None or SpecialType.System_String && !IsTouchPhase(map.TypeArguments[0])),
                INamedTypeSymbol list when IsCollection(list, "List") || IsCollection(list, "HashSet") => IsSceneValue(list.TypeArguments[0]),
                _ => IsSceneValue(type),
            };
            return scenes ? "[Number(\"SceneLoads\")] " : "";
        }

        // ---- Reading the match's scenes ----

        // The key SceneLoads.Scenes has among a method's statics: SceneManager's type, whatever reads it
        INamedTypeSymbol scenesKey;

        // ...Godot's SceneTree, whose `CurrentScene` simulated Godot C# reads (Godot.Scenes)
        INamedTypeSymbol ScenesKey => scenesKey ??= compilation.GetTypeByMetadataName(IsGodotHost ? "Godot.SceneTree" : "UnityEngine.SceneManagement.SceneManager");

        bool IsScenesKey(INamedTypeSymbol owner) => scenesKey != null && Same(owner, scenesKey);

        // purrc's own, whichever engine's scenes they are, and the name a method has it under
        const string ScenesType = "SceneLoads.Scenes", ScenesNamed = "LoadedScenes";

        // Whether what the study meets reads the match's scenes, so the method is handed SceneLoads.Scenes (Facts.Member).
        // `GetActiveScene()` written as the scene to load needs none: the request finds it (ActiveSceneOffset).
        bool ReadsScenes(ExpressionSyntax node, ISymbol symbol, CachedModel m)
        {
            if (symbol == null)
                return false;
            if (symbol is IPropertySymbol { IsStatic: true } clock && IsPurr(clock.ContainingType, "Match") && clock.Name == (IsGodotHost ? "TimeSinceLevelLoad" : "timeSinceLevelLoad"))
                return true;
            if (IsGodotHost) // `GetTree().CurrentScene`'s path or name (Godot.Scenes), or a node added to it (Godot.Tree)
                return GodotAsksScene(node is SimpleNameSyntax name ? WithReceiver(name) : node, symbol, m);
            if (IsSceneManager(symbol.ContainingType))
            {
                switch (symbol.Name)
                {
                    case "sceneCount":
                    case "loadedSceneCount":
                    case "GetSceneAt":
                    case "GetSceneByName":
                    case "GetSceneByPath":
                    case "GetSceneByBuildIndex":
                    case "MoveGameObjectToScene":
                        return true;
                    case "GetActiveScene":
                        return !(node.Parent is InvocationExpressionSyntax call && AsSceneToLoad(call, m));
                }
                return false;
            }
            return IsSceneValue(symbol.ContainingType) && (symbol.Name == "isLoaded" || symbol.Name == "IsValid");
        }

        void SceneReadFacts(Facts f, ExpressionSyntax node, ISymbol symbol)
        {
            if (!ReadsScenes(node, symbol, f.Model) || ScenesKey == null)
                return;
            f.Statics[scenesKey] = f.Statics.TryGetValue(scenesKey, out var had) ? Max(had, Access.Read) : Access.Read;
        }

        // `GetActiveScene()` as a load names the scene: itself, its `buildIndex` (plus or minus a value), its `name` or its
        // `path`, as the first argument of a load (the shapes ActiveSceneOffset takes)
        static bool AsSceneToLoad(InvocationExpressionSyntax active, CachedModel m)
        {
            SyntaxNode at = Outer(active);
            if (at.Parent is MemberAccessExpressionSyntax member && member.Expression == at)
            {
                string name = member.Name.Identifier.ValueText;
                if (name != "buildIndex" && name != "name" && name != "path")
                    return false;
                at = Outer(member);
                if (name == "buildIndex" && at.Parent is BinaryExpressionSyntax sum && sum.Left == at
                    && (sum.IsKind(SyntaxKind.AddExpression) || sum.IsKind(SyntaxKind.SubtractExpression)))
                    at = Outer(sum);
            }
            return at.Parent is ArgumentSyntax argument && argument.Parent is ArgumentListSyntax list && list.Arguments[0] == argument
                && list.Parent is InvocationExpressionSyntax load && m.GetSymbolInfo(load).Symbol is IMethodSymbol method && IsSceneLoad(method);
        }

        static SyntaxNode Outer(SyntaxNode e)
        {
            while (e.Parent is ParenthesizedExpressionSyntax)
                e = e.Parent;
            return e;
        }

        // The name the current method has SceneLoads.Scenes under. Where the study didn't hand it (a method learned as it is
        // written), it is learned now and settled, as the scale is (TimeScaleName).
        string ScenesName(SyntaxNode at)
        {
            if (code == null)
                return RefuseAt(at, "PCS0516", "Read the match's scenes in a method, not in a property, an operator or a constant.");
            if (code.StaticsNames.TryGetValue(ScenesKey, out var name))
                return name;
            code.Statics[scenesKey] = Access.Read;
            Settle();
            return code.StaticsNames[scenesKey];
        }

        // SceneManager's methods that read the match's scenes, as Purr; null for any other
        string SceneRead(InvocationExpressionSyntax call, IMethodSymbol method)
        {
            var args = call.ArgumentList.Arguments;
            switch (method.Name)
            {
                case "GetActiveScene":
                    return "UnityEngine.ActiveScene(" + ScenesName(call) + ")";
                case "GetSceneAt":
                    return "UnityEngine.LoadedSceneAt(" + ScenesName(call) + ", " + Expression(args[0].Expression) + ")";
                case "GetSceneByName":
                case "GetSceneByPath":
                    return "UnityEngine.LoadedSceneNamed(" + ScenesName(call) + ", " + Expression(args[0].Expression) + ")";
                case "GetSceneByBuildIndex":
                    return "UnityEngine.LoadedSceneIndexed(" + ScenesName(call) + ", " + Expression(args[0].Expression) + ")";
            }
            return null;
        }

        // SceneManager's properties that read the match's scenes, as Purr; null for any other
        string ScenesProperty(ExpressionSyntax at, ISymbol symbol)
        {
            switch (symbol.Name)
            {
                case "sceneCount":
                case "loadedSceneCount":
                    return "UnityEngine.LoadedSceneCount(" + ScenesName(at) + ")";
                case "sceneCountInBuildSettings":
                    return "UnityEngine.BuildSceneCount()";
            }
            return null;
        }

        // A member of a `Scene`, which is one more than the asset number of the scene it names (0, the default, is none)
        string SceneMember(MemberAccessExpressionSyntax m, ISymbol symbol)
        {
            switch (symbol.Name)
            {
                case "buildIndex":
                    return "UnityEngine.SceneBuildIndex(" + Expression(m.Expression) + ")";
                case "name":
                    return "UnityEngine.SceneName(" + Expression(m.Expression) + ")";
                case "path":
                    return "UnityEngine.ScenePath(" + Expression(m.Expression) + ")";
                case "isLoaded":
                    return "UnityEngine.SceneLoaded(" + ScenesName(m) + ", " + Expression(m.Expression) + ")";
                case "handle":
                    return Expression(m.Expression);
            }
            return RefuseAt(m, "PCS0108", $"`Scene.{symbol.Name}` reads Unity's objects of the scene as this machine holds them, which the match doesn't. Read its `name`, `buildIndex`, `path` or `isLoaded`.");
        }

        // ...and a method of one
        string SceneMethod(InvocationExpressionSyntax call, IMethodSymbol method)
        {
            var receiver = call.Expression is MemberAccessExpressionSyntax access ? access.Expression : null;
            if (receiver != null && method.Name == "IsValid" && call.ArgumentList.Arguments.Count == 0)
                return "UnityEngine.SceneLoaded(" + ScenesName(call) + ", " + Expression(receiver) + ")";
            if (receiver != null && method.Name == "Equals" && call.ArgumentList.Arguments.Count == 1)
                return "(" + Expression(receiver) + " == " + Expression(call.ArgumentList.Arguments[0].Expression) + ")";
            if (method.Name == "GetHashCode" && receiver != null)
                return Expression(receiver);
            return RefuseAt(call, "PCS0108", $"`Scene.{method.Name}` reaches Unity's objects of the scene as this machine holds them, which the match doesn't. Read its `name`, `buildIndex`, `path` or `isLoaded`, and find its objects with `FindAll<T>()`.");
        }

        // What PCS0108 says of a member of SceneManager the simulation has no load for, or null where it isn't one of
        // SceneManager's
        static string SceneManagerWords(ISymbol member)
        {
            if (member == null || !IsSceneManager(member.ContainingType))
                return null;
            string named = $"`SceneManager.{member.Name}`";
            switch (member.Name)
            {
                case "sceneLoaded":
                case "sceneUnloaded":
                case "activeSceneChanged":
                    return $"{named} isn't heard in simulated code: a scene's objects hear `[On<Events.Spawned>] void OnSpawned()` as the match loads it, and `[On<Events.Destroyed>]` as it unloads it.";
                case "SetActiveScene":
                case "CreateScene":
                case "MergeScenes":
                    return $"{named} changes Unity's scenes as this machine holds them, and the match has no such act. Load and unload scenes with `SceneManager.LoadScene` and `SceneManager.UnloadSceneAsync`.";
                default:
                    return $"{named} reads Unity's scenes as this machine holds them, which isn't built in simulated code. Keep which scenes your code loaded in a field.";
            }
        }

        // `SceneManager.LoadScene(...)`, `LoadSceneAsync(...)`, `UnloadSceneAsync(...)` and the rest of SceneManager's
        // methods, as an expression of the simulation's
        string SceneCall(InvocationExpressionSyntax call, IMethodSymbol method)
        {
            Came(call); // (Lowerer.Lost.Effects.cs)
            if (method.Name == "MoveGameObjectToScene")
                return SceneMove(call);
            if (!IsSceneLoad(method))
                return SceneRead(call, method) ?? RefuseAt(call, "PCS0108", SceneManagerWords(method));
            if (code == null)
                return RefuseAt(call, "PCS0108", $"`SceneManager.{method.Name}` loads the match's scenes from a method: call it in a [Command], a [Simulate] or an [On<T>] method.");
            if (code.Local && !code.Match)
                return RefuseAt(call, "PCS0108", $"`SceneManager.{method.Name}` in this machine's code would change the scenes on this machine only. Load the match's scenes in simulated code, or call a [Command] whose body loads it.");
            // Its result is waited for (`yield return`) or kept to be (`var op = ...`), never read
            if (method.Name != "LoadScene" && !(call.Parent is ExpressionStatementSyntax) && !(call.Parent is YieldStatementSyntax)
                && !(call.Parent is ArrowExpressionClauseSyntax { Parent: MethodDeclarationSyntax { ReturnType: PredefinedTypeSyntax { Keyword.ValueText: "void" } } })
                && !(call.Parent is EqualsValueClauseSyntax { Parent: VariableDeclaratorSyntax }))
                return RefuseAt(call, "PCS0108", $"`SceneManager.{method.Name}` gives an operation only `yield return` waits for: write `yield return SceneManager.{method.Name}(...);`, or keep it with `var op = SceneManager.{method.Name}(...);` and wait with `yield return op;`.");
            var args = call.ArgumentList.Arguments;
            int mode = method.Name == "UnloadSceneAsync" ? 2 : 0;
            if (mode == 0 && args.Count > 1)
            {
                var given = model.GetConstantValue(args[1].Expression);
                var type = model.GetTypeInfo(args[1].Expression).Type;
                if (type?.Name != "LoadSceneMode" || !given.HasValue)
                    return RefuseAt(args[1], "PCS0108", "Write the mode as `LoadSceneMode.Single` or `LoadSceneMode.Additive`: the match loads the scene beside the others or alone, as the code says.");
                mode = System.Convert.ToInt32(given.Value) == 1 ? 1 : 0;
            }
            if (args.Count == 0 || mode == 2 && args.Count > 1)
                return RefuseAt(call, "PCS0108", $"Give `SceneManager.{method.Name}` the scene's name or its index in Build Settings.");
            return SceneRequest(args[0].Expression, mode);
        }

        // `SceneManager.MoveGameObjectToScene(x.gameObject, scene);`: the match's object, with what is under it, is the other
        // scene's from the end of the tick, so the unload of the one it left passes it by; the runner moves its GameObject
        string SceneMove(InvocationExpressionSyntax call)
        {
            if (code == null)
                return RefuseAt(call, "PCS0108", "`SceneManager.MoveGameObjectToScene` moves the match's objects from a method: call it in a [Command], a [Simulate] or an [On<T>] method.");
            if (code.Local && !code.Match)
                return RefuseAt(call, "PCS0108", "`SceneManager.MoveGameObjectToScene` in this machine's code would move the object on this machine only. Move it in simulated code, or call a [Command] whose body moves it.");
            var args = call.ArgumentList.Arguments;
            if (args.Count != 2)
                return RefuseAt(call, "PCS0108", "Give `SceneManager.MoveGameObjectToScene` the object and the scene it goes to.");
            NoteSceneMove(args[0].Expression);
            var place = call.GetLocation().GetLineSpan();
            string where = $"{code.Identity?.Name ?? "This code"} ({System.IO.Path.GetFileName(place.Path)}:{place.StartLinePosition.Line + 1}) moves an object with `SceneManager.MoveGameObjectToScene`, but ";
            return "Scene.Move(" + EntityText(args[0].Expression) + ", UnityEngine.LoadedSceneEntity(" + ScenesName(call) + ", " + Expression(args[1].Expression) + "), "
                + Quote(where + "the object isn't at the top of its scene: it is under another object. Only an object at the top of its scene goes to another, so this one stays where it is. Move the object at the top that it's under instead, or call `transform.SetParent(null)` on this one first.")
                + ", " + Quote(where + "the match hasn't loaded the scene it goes to, so the object stays in its own. Load the scene first, with `SceneManager.LoadScene(..., LoadSceneMode.Additive)`: the match has it from the end of that tick.") + ")";
        }

        // The classes whose objects some code moves to another scene, and whether any code moves one it knows no class of
        readonly HashSet<INamedTypeSymbol> sceneMoved = new HashSet<INamedTypeSymbol>(SymbolEqualityComparer.Default);
        bool sceneMovesAny;

        // The classes whose objects some code puts under another object, which may be another scene's or kept, and whether
        // the match's scenes change at all
        readonly HashSet<INamedTypeSymbol> sceneTaken = new HashSet<INamedTypeSymbol>(SymbolEqualityComparer.Default);
        bool sceneChanges;

        // `gameObject`, `crate.gameObject`, `crate.transform.gameObject`: the class of the object moved
        void NoteSceneMove(ExpressionSyntax moved)
        {
            sceneChanges = true;
            if (ClassOfObject(moved) is INamedTypeSymbol type)
                sceneMoved.Add(type);
            else
                sceneMovesAny = true;
        }

        // `item.transform.SetParent(transform)`, null for the code's own. One it knows no class of (`hit.transform`) isn't
        // noted, as every object of every scene would be copied for it: a runner with no copy says so
        void NoteTaken(ExpressionSyntax moved)
        {
            var type = moved == null ? code?.Identity?.OriginalDefinition : ClassOfObject(moved);
            if (type != null)
                sceneTaken.Add(type);
        }

        INamedTypeSymbol ClassOfObject(ExpressionSyntax given)
        {
            var of = Strip(given);
            while (of is MemberAccessExpressionSyntax access && (access.Name.Identifier.ValueText == "gameObject" || access.Name.Identifier.ValueText == "transform"))
                of = Strip(access.Expression);
            bool own = of is ThisExpressionSyntax || of is IdentifierNameSyntax { Identifier: { ValueText: "gameObject" or "transform" } } name && model.GetSymbolInfo(name).Symbol is IPropertySymbol;
            return (own ? code?.Identity : model.GetTypeInfo(of).Type) is INamedTypeSymbol type && IsIdentity(type) ? type.OriginalDefinition : null;
        }

        // The identity's facts' `movesScene`: its objects can be in another scene than their own, whose machines may never
        // have had their own (the bake's map says which objects of a scene those are; compiler/cli/unity_assets.c, carried)
        string MovesSceneKey(INamedTypeSymbol identity) =>
            (sceneMovesAny || sceneMoved.Count > 0 && Lineage(identity).Any(l => sceneMoved.Contains(l.OriginalDefinition)) ? "      \"movesScene\": true,\n" : "")
            // ...`taken`: wherever it is in its scene, it can come to be under an object that isn't that scene's
            + (sceneChanges && sceneTaken.Count > 0 && Lineage(identity).Any(l => sceneTaken.Contains(l.OriginalDefinition)) ? "      \"taken\": true,\n" : "");

        // The request for a scene given as Unity's code gives it: a name, an index, the active scene's own, or a Scene
        string SceneRequest(ExpressionSyntax given, int mode)
        {
            sceneChanges = true;
            var scene = Strip(given);
            // The active scene again, and those after it in Build Settings: GetActiveScene().buildIndex [+ k | - k],
            // .name, .path, and the Scene itself (UnloadSceneAsync(GetActiveScene()))
            if (ActiveSceneOffset(scene) is string offset)
                return "UnityEngine.LoadSceneAgain(" + offset + ", " + mode + ")";
            var type = model.GetTypeInfo(scene).Type;
            // A Scene the code has (`UnloadSceneAsync(SceneManager.GetSceneAt(1))`): the scene by its path, which names
            // one alone
            if (IsSceneValue(type))
                return "UnityEngine.LoadSceneNamed(UnityEngine.ScenePath(" + Expression(scene) + "), " + mode + ")";
            var constant = model.GetConstantValue(scene);
            if (type?.SpecialType == SpecialType.System_String)
                return "UnityEngine.LoadSceneNamed(" + (constant.HasValue && constant.Value is string name ? Quote(name) : Expression(scene)) + ", " + mode + ")";
            return "UnityEngine.LoadSceneAt(" + (constant.HasValue && constant.Value is int index ? index.ToString(System.Globalization.CultureInfo.InvariantCulture) : Expression(scene)) + ", " + mode + ")";
        }

        // `SceneManager.GetActiveScene()`'s own index, name, path or itself, plus or minus what's added: the offset from
        // it, as Purr; null for anything else
        string ActiveSceneOffset(ExpressionSyntax e)
        {
            e = Strip(e);
            if (IsActiveScene(e))
                return "0";
            if (e is MemberAccessExpressionSyntax member && IsActiveScene(Strip(member.Expression))
                && (member.Name.Identifier.ValueText == "buildIndex" || member.Name.Identifier.ValueText == "name" || member.Name.Identifier.ValueText == "path"))
                return "0";
            if (e is BinaryExpressionSyntax sum && (sum.IsKind(SyntaxKind.AddExpression) || sum.IsKind(SyntaxKind.SubtractExpression))
                && Strip(sum.Left) is MemberAccessExpressionSyntax index && index.Name.Identifier.ValueText == "buildIndex" && IsActiveScene(Strip(index.Expression)))
            {
                string by = Expression(sum.Right);
                return sum.IsKind(SyntaxKind.AddExpression) ? by : "-(" + by + ")";
            }
            return null;
        }

        bool IsActiveScene(ExpressionSyntax e) =>
            e is InvocationExpressionSyntax call && model.GetSymbolInfo(call).Symbol is IMethodSymbol method && IsSceneManager(method.ContainingType)
            && method.Name == "GetActiveScene";

        // A statement of the simulation's about a load: `var op = SceneManager.LoadSceneAsync(...)`, the load alone and
        // `op` kept for its wait; what is set or added to an operation, refused in words of its own
        bool SceneStatement(StatementSyntax s, int depth)
        {
            if (s is LocalDeclarationStatementSyntax local && local.Declaration.Variables.Count == 1
                && local.Declaration.Variables[0].Initializer?.Value is ExpressionSyntax value
                && Strip(value) is InvocationExpressionSyntax call && model.GetSymbolInfo(call).Symbol is IMethodSymbol method && IsSceneLoad(method))
            {
                string request = SceneCall(call, method);
                if (request != "default")
                    Line(depth, request + ";");
                if (model.GetDeclaredSymbol(local.Declaration.Variables[0]) is ISymbol op)
                    sceneOps.Add(op);
                return true;
            }
            if (s is ExpressionStatementSyntax { Expression: AssignmentExpressionSyntax set } && Strip(set.Left) is MemberAccessExpressionSyntax target
                && IsAsyncOperation(model.GetTypeInfo(target.Expression).Type))
            {
                string name = target.Name.Identifier.ValueText;
                Report(set, "PCS0108", name == "allowSceneActivation"
                    ? "`allowSceneActivation` isn't needed: the match has a scene whole at the end of the tick that loads it. Load it in the tick it should begin, with a [Command] from the button that lets it in."
                    : name == "completed"
                        ? "`completed` isn't heard in simulated code: write what follows after `yield return op;`, or in the new scene's `[On<Events.Spawned>] void OnSpawned()`."
                        : $"`AsyncOperation.{name}` isn't set in simulated code: the match loads the scene whole at the end of the tick.");
                return true;
            }
            return false;
        }

        // `yield return SceneManager.LoadSceneAsync(...)` and `yield return op;`: the load, then the tick after it, when
        // the match has the scene whole. Null for any other wait.
        List<string> SceneYield(ExpressionSyntax value)
        {
            if (value is InvocationExpressionSyntax call && model.GetSymbolInfo(call).Symbol is IMethodSymbol method && IsSceneLoad(method))
            {
                string request = SceneCall(call, method);
                return request == "default" ? null : new List<string> { request + ";", OneTick };
            }
            if (value is IdentifierNameSyntax named && model.GetSymbolInfo(named).Symbol is ISymbol op && sceneOps.Contains(op))
                return new List<string> { OneTick };
            if (IsAsyncOperation(model.GetTypeInfo(value).Type))
            {
                Report(value, "PCS0508", "Wait for a load where it's asked: `yield return SceneManager.LoadSceneAsync(...);`, or `var op = SceneManager.LoadSceneAsync(...);` and then `yield return op;`.");
                return null;
            }
            return null;
        }

        // What an operation is read for: refused, as only its wait has a meaning in the match
        string SceneOperationMember(MemberAccessExpressionSyntax m)
        {
            string name = m.Name.Identifier.ValueText;
            return RefuseAt(m, "PCS0108", name == "isDone" || name == "progress"
                ? $"`AsyncOperation.{name}` isn't read in simulated code: after `yield return op;` the match has the scene whole, so write what follows there."
                : $"`AsyncOperation.{name}` isn't read in simulated code. Wait for the load with `yield return op;`.");
        }
    }
}
