// Godot's scene changes in simulated C#: `GetTree().ChangeSceneToFile(path)`,
// `ChangeSceneToPacked(scene)` and `ReloadCurrentScene()` are the match's, at the end of the tick, on every machine, as
// the same calls of simulated GDScript are: `SceneLoads.Again()` for the scene again (purrc's own),
// and of the bake's names of the project's scenes (PurrLower.levels_code),
// `Godot.Levels.Named(path)` for a path, and `Godot.Levels.Packed(scene)` for a PackedScene, each node's own from the
// Inspector, one in a list, or whichever the code picked: a prefab as any other it holds (Godot.Prefabs), which the bake has the
// level of. The bake (purr_build_csharp.gd) turns a constant path into
// `SceneLoads.To(level)`; a path worked out as the game runs stays Named, which finds the level by its path. A change
// from this machine's own code (a view, `View(...)`, an `[On<T>, Local]` method) would be this machine's alone, and is
// refused (PGC0009), as is one given what has no path.
//
// Which scene the match has is read as Godot reads it: `GetTree().CurrentScene.SceneFilePath` and `.Name`, of the scene
// the match last changed to, which SceneLoads.Scenes keeps (handed down as a class's statics are, under SceneTree's key:
// Identity.Scenes). The rest of `CurrentScene` is this machine's tree, refused with what to write. `Reparent(GetTree().Root)`
// keeps the node when the scene changes (Identity.Statics, KeepsAcrossScenes).

using Microsoft.CodeAnalysis;
using Microsoft.CodeAnalysis.CSharp.Syntax;

namespace PurrNet.Cheetah.CSharp
{
    public sealed partial class Lowerer
    {
        static bool IsGodotSceneChange(IMethodSymbol method) =>
            method != null && method.ContainingType?.Name == "SceneTree" && IsGodot(method.ContainingType)
            && (method.Name == "ChangeSceneToFile" || method.Name == "ChangeSceneToPacked" || method.Name == "ReloadCurrentScene");

        // What a view, `View(...)` or a local handler is told of a scene change, or null where `call` isn't one
        static string GodotSceneChangeHere(InvocationExpressionSyntax call, IMethodSymbol method, string view) =>
            IsGodotSceneChange(method)
                ? $"`{Brief(call)}` in {view} would change the scene on this machine alone, and the match would go on in the old one. Change it in simulated code (a [Simulate], [On<T>] or [Command] method), or call a [Command] whose body changes it."
                : null;

        // `GetTree().ChangeSceneToFile(...)`, `ChangeSceneToPacked(...)`, `ReloadCurrentScene()` in simulated code
        string GodotSceneChange(InvocationExpressionSyntax call, IMethodSymbol method)
        {
            string name = method.Name;
            if (code == null)
                return RefuseAt(call, "PGC0009", $"`GetTree().{name}` changes the match's scene from a method: call it in a [Command], a [Simulate] or an [On<T>] method.");
            if (localCode || (code.Local && !code.Match))
                return RefuseAt(call, "PGC0009", GodotSceneChangeHere(call, method, "this machine's code"));
            // Godot says whether the change could start (an Error); the match changes the scene at the end of the tick
            if (!(call.Parent is ExpressionStatementSyntax)
                && !(call.Parent is ArrowExpressionClauseSyntax { Parent: MethodDeclarationSyntax { ReturnType: PredefinedTypeSyntax { Keyword.ValueText: "void" } } }))
                return RefuseAt(call, "PGC0009", $"`GetTree().{name}(...)` is a statement in simulated code: the match changes the scene at the end of the tick, so there's no Error to read. Write it on a line of its own.");
            var args = call.ArgumentList.Arguments;
            if (name == "ReloadCurrentScene")
                return "SceneLoads.Again()";
            if (args.Count != 1)
                return RefuseAt(call, "PGC0009", $"Give `GetTree().{name}` one scene.");
            var given = Strip(args[0].Expression);
            if (name == "ChangeSceneToFile")
            {
                var constant = model.GetConstantValue(given);
                if (constant.HasValue && constant.Value is string path)
                    return GodotScenePath(given, path);
                if (model.GetTypeInfo(given).Type?.SpecialType != SpecialType.System_String)
                    return RefuseAt(given, "PGC0009", "`ChangeSceneToFile` takes a scene's path, a string: `GetTree().ChangeSceneToFile(\"res://level_2.tscn\");`.");
                return "Godot.Levels.Named(" + Expression(given) + ")";
            }
            // ChangeSceneToPacked: `GD.Load<PackedScene>("res://...")` (or ResourceLoader's), a name that is one and nothing else,
            // or any PackedScene the build knows
            if (GodotLoaded(given, model) is string said)
            {
                if (GodotLoadedDoes(given)) // (`Nearest().Known`, whose `Known` is always one scene)
                    ahead.Add("_ = " + EntityText(((MemberAccessExpressionSyntax)Uncast(given)).Expression) + ";");
                return GodotScenePath(given, said);
            }
            if (GodotFinds(given, model, out var found)) // (a scene to instantiate is what it finds, and no level)
                return RefuseAt(given, "PGC0009", $"For a path worked out as the game runs, change to the scene by its path: `GetTree().ChangeSceneToFile({found})`.");
            if (given is InvocationExpressionSyntax load && model.GetSymbolInfo(load).Symbol is IMethodSymbol loader && loader.Name == "Load"
                && (loader.ContainingType?.Name == "GD" || loader.ContainingType?.Name == "ResourceLoader") && IsGodot(loader.ContainingType)
                && load.ArgumentList.Arguments.Count >= 1 && model.GetConstantValue(load.ArgumentList.Arguments[0].Expression) is { HasValue: true, Value: string loaded })
                return GodotScenePath(load.ArgumentList.Arguments[0].Expression, loaded);
            if (IsGodotPackedScene(model.GetTypeInfo(given).Type as INamedTypeSymbol) && IsPrefabValue(given, model))
            {
                string scene = Expression(given);
                return "Godot.Levels.Packed(" + (GodotNamesLoaded(given, model) ? GodotPicked(scene, GodotPickedClass(given)) : scene) + ")";
            }
            return RefuseAt(given, "PGC0009", "`ChangeSceneToPacked` takes a PackedScene field set in the Inspector (`[Export] public PackedScene NextLevel;`), or `GD.Load<PackedScene>(\"res://level_2.tscn\")`.");
        }

        static bool IsGodotCurrentScene(ISymbol symbol) =>
            symbol is IPropertySymbol { Name: "CurrentScene" } p && p.ContainingType?.Name == "SceneTree" && IsGodot(p.ContainingType);

        bool IsCurrentSceneRead(ExpressionSyntax e) =>
            GodotTreeOf(e, model, out _) == GodotTree.Scene;

        const string CurrentSceneWords = "Read which scene the match has with `GetTree().CurrentScene.SceneFilePath` or `.Name`, find its nodes with `FindAll<T>()`, and add one to it with `AddChild`.";

        // `GetTree().CurrentScene.SceneFilePath` and `.Name`: the scene the match last changed to; `GetTree().CurrentScene`
        // anywhere else is this machine's node of it. Null where `m` is neither
        string GodotSceneRead(MemberAccessExpressionSyntax m, ISymbol symbol)
        {
            if (IsCurrentSceneRead(m.Expression))
            {
                string name = m.Name.Identifier.ValueText;
                if (name == "SceneFilePath" || name == "Name")
                    return "Godot.Levels." + (name == "Name" ? "SceneName" : "ScenePath") + "(" + ScenesName(m) + ")";
                return RefuseAt(m, "PGC0009", $"`GetTree().CurrentScene.{name}` reaches the scene's nodes as this machine holds them, which the match doesn't. {CurrentSceneWords}");
            }
            if (IsGodotCurrentScene(symbol) && !(m.Parent is MemberAccessExpressionSyntax up && up.Expression == m) && !(m.Parent is InvocationExpressionSyntax))
                return RefuseAt(m, "PGC0009", $"`GetTree().CurrentScene` is this machine's node of the scene, which simulated code doesn't hold. {CurrentSceneWords}");
            return null;
        }

        // A method called on `GetTree().CurrentScene`: this machine's tree. Null for any other call
        string GodotSceneMethod(InvocationExpressionSyntax call) =>
            call.Expression is MemberAccessExpressionSyntax access && !(access.Name.Identifier.ValueText is "AddChild" or "AddSibling" or "CallDeferred" or "GetNode" or "GetNodeOrNull") && IsCurrentSceneRead(access.Expression)
                ? RefuseAt(call, "PGC0009", $"`GetTree().CurrentScene.{access.Name.Identifier.ValueText}(...)` reaches the scene's nodes as this machine holds them, which the match doesn't. {CurrentSceneWords}")
                : null;

        // A scene named by its path, written in the code: a scene file (that the project has one there, the bake says)
        string GodotScenePath(ExpressionSyntax at, string path)
        {
            if (!path.StartsWith("res://", System.StringComparison.Ordinal) || !(path.EndsWith(".tscn", System.StringComparison.Ordinal) || path.EndsWith(".scn", System.StringComparison.Ordinal)))
                return RefuseAt(at, "PGC0009", $"`{path}` isn't a scene: change to a scene file by its path, `GetTree().ChangeSceneToFile(\"res://level_2.tscn\");`.");
            return "Godot.Levels.Named(" + Quote(path) + ")";
        }
    }
}
