// Which classes the porter makes simulated, read from the scripts as they are: a MonoBehaviour of a file chosen, the
// game's classes it derives from and the classes that derive from it; and which files it leaves alone, and why (a
// ScriptableObject, a plain class, an editor script, a script that plainly shows things on this machine).

using System;
using System.Collections.Generic;
using System.Linq;
using Microsoft.CodeAnalysis;
using Microsoft.CodeAnalysis.CSharp;
using Microsoft.CodeAnalysis.CSharp.Syntax;

namespace PurrNet.Cheetah.CSharp.Porting
{
    sealed class PortPlan
    {
        public readonly HashSet<string> Converted = new HashSet<string>(StringComparer.Ordinal);   // A class's key: made simulated here
        public readonly HashSet<string> DirectBase = new HashSet<string>(StringComparer.Ordinal);  // ...whose base is MonoBehaviour itself
        public readonly Dictionary<string, string> Under = new Dictionary<string, string>(StringComparer.Ordinal); // ...or a class the port makes simulated
        public readonly HashSet<string> Identities = new HashSet<string>(StringComparer.Ordinal);  // Simulated already
        public readonly Dictionary<PortText, string> LeftAlone = new Dictionary<PortText, string>();
        public readonly HashSet<PortText> Ported = new HashSet<PortText>();
        public readonly Dictionary<PortText, string> Reached = new Dictionary<PortText, string>();  // Looks like presentation, ported: why
        public readonly HashSet<PortText> Looks = new HashSet<PortText>();   // Left alone as presentation (each pass may learn it writes the match)
        // A message of a class one object of which is the match's (a singleton) kept plain C#: it reads this machine's
        // devices and changes the match only by calls, on a key or a button going down, of methods of its class, which
        // are made commands. By the method's key: why, and those methods
        public readonly Dictionary<string, (string Why, List<string> Calls, string Device)> PlainMessages = new Dictionary<string, (string, List<string>, string)>(StringComparer.Ordinal);
        public Dictionary<string, string> PlainRefused;   // ...and one whose commands the lowering refused, marked as any: why, said with its mark

        public static string Key(PortText file, string type) => file.Path + "|" + type;
    }

    public static partial class Porter
    {
        // `promoted`: the scripts that look like presentation that an earlier pass found writing the match (by path: why),
        // made simulated as one the simulation reads is. `plainRefused`: the messages kept plain whose commands the
        // lowering refused, marked as any
        static PortPlan Plan(PortRequest request, List<PortText> files, PortResult result, Dictionary<string, string> promoted, Dictionary<string, string> plainRefused)
        {
            var plan = new PortPlan { PlainRefused = plainRefused };
            // An editor script is no game's: it is left alone, and isn't compiled with the game's scripts
            foreach (var file in files.Where(f => f.Chosen && f.Apart))
                plan.LeftAlone[file] = "it is an editor script, in an `Editor` folder.";
            var game = files.Where(f => !f.Apart).ToList();
            var trees = game.ToDictionary(f => f, f => CSharpSyntaxTree.ParseText(f.Text, request.Parse, f.Path));
            var compilation = CSharpCompilation.Create(request.Assembly, trees.Values, request.References, request.Options);
            var classes = new List<(PortText file, ClassDeclarationSyntax syntax, INamedTypeSymbol symbol)>();
            foreach (var file in game)
            {
                var model = compilation.GetSemanticModel(trees[file]);
                foreach (var type in trees[file].GetRoot().DescendantNodes().OfType<ClassDeclarationSyntax>())
                    if (model.GetDeclaredSymbol(type) is INamedTypeSymbol symbol)
                        classes.Add((file, type, symbol));
            }
            var byType = new Dictionary<INamedTypeSymbol, (PortText file, ClassDeclarationSyntax syntax)>(SymbolEqualityComparer.Default);
            foreach (var c in classes)
                byType[c.symbol] = (c.file, c.syntax);

            // The MonoBehaviours of the files chosen, but those plainly presentation in a folder the developer gave
            var chosen = new HashSet<INamedTypeSymbol>(SymbolEqualityComparer.Default);
            var presentation = new Dictionary<PortText, string>();
            var shown = new Dictionary<INamedTypeSymbol, (PortText file, string shows)>(SymbolEqualityComparer.Default);
            foreach (var (file, syntax, symbol) in classes)
            {
                if (!file.Chosen || IsIdentity(symbol) || !IsMonoBehaviour(symbol))
                    continue;
                if (!file.Named && Presentation(syntax, compilation.GetSemanticModel(syntax.SyntaxTree)) is string shows)
                {
                    presentation[file] = $"`{symbol.Name}` looks like presentation: {shows}. Name the file by itself to port it anyway.";
                    shown[symbol] = (file, shows);
                    continue;
                }
                chosen.Add(symbol);
            }
            // ...the game's classes they derive from and those that derive from them: one class is simulated, so are they;
            // and a script that looks like presentation whose fields the simulated classes use, which the simulation can
            // reach only in a simulated class (Reached)
            var made = new HashSet<INamedTypeSymbol>(chosen, SymbolEqualityComparer.Default);
            var why = new Dictionary<INamedTypeSymbol, string>(SymbolEqualityComparer.Default);
            for (bool more = true; more;)
            {
                more = false;
                for (bool grew = true; grew;)
                {
                    grew = false;
                    foreach (var (file, syntax, symbol) in classes)
                    {
                        if (made.Contains(symbol) || IsIdentity(symbol) || !IsMonoBehaviour(symbol))
                            continue;
                        var under = made.FirstOrDefault(m => DerivesFrom(m, symbol));
                        var over = made.FirstOrDefault(m => DerivesFrom(symbol, m));
                        if (under == null && over == null)
                            continue;
                        made.Add(symbol);
                        why[symbol] = over == null ? $"`{under.Name}` derives from `{symbol.Name}`"
                            : $"`{symbol.Name}` derives from `{over.Name}`, which is now simulated";
                        grew = true;
                    }
                }
                var simulated = classes.Where(c => made.Contains(c.symbol) || IsIdentity(c.symbol) && !IsIdentityBase(c.symbol)).ToList();
                foreach (var looks in shown.Keys.Where(s => !made.Contains(s)).ToList())
                {
                    var (file, shows) = shown[looks];
                    string reason;
                    if (Reached(looks, simulated, compilation) is string by)
                        reason = $"`{looks.Name}` looks like presentation ({shows}), but it must be simulated because {by}.";
                    // ...or whose own code changes the match (the lowering said so of a pass before): only a simulated
                    // class's code can, and a command is a simulated class's method
                    else if (promoted.TryGetValue(file.Path, out var changes))
                        reason = $"`{looks.Name}` looks like presentation ({shows}), but it must be simulated because {changes}.";
                    else
                        continue;
                    made.Add(looks);
                    presentation.Remove(file);
                    plan.Reached[file] = reason;
                    more = true;
                }
            }
            foreach (var symbol in made)
            {
                var (file, syntax) = byType[symbol];
                // A base of the game's compiled elsewhere can't be made simulated here
                var foreign = Bases(symbol).TakeWhile(b => !IsUnityMonoBehaviour(b)).FirstOrDefault(b => !byType.ContainsKey(b));
                if (foreign != null)
                {
                    plan.LeftAlone[file] = $"`{symbol.Name}` derives from `{foreign.Name}`, which isn't in these scripts. Port `{foreign.Name}`'s script with it.";
                    continue;
                }
                string key = PortPlan.Key(file, symbol.Name);
                plan.Converted.Add(key);
                if (IsUnityMonoBehaviour(symbol.BaseType))
                    plan.DirectBase.Add(key);
                else
                    plan.Under[key] = symbol.BaseType.Name;
                plan.Ported.Add(file);
                if (!file.Chosen && file.BroughtIn == null)
                {
                    file.BroughtIn = why.TryGetValue(symbol, out var said) ? said : "the chosen scripts need it";
                    file.Chosen = true;
                }
            }
            foreach (var key in plan.Converted.Where(k => plan.LeftAlone.Keys.Any(f => k.StartsWith(f.Path + "|", StringComparison.Ordinal))).ToList())
                plan.Converted.Remove(key);
            // The simulated classes there already: the steps that mend what the lowering says still look at them
            foreach (var (file, syntax, symbol) in classes)
                if (file.Chosen && IsIdentity(symbol) && !IsIdentityBase(symbol))
                {
                    plan.Identities.Add(PortPlan.Key(file, symbol.Name));
                    plan.Ported.Add(file);
                }
            foreach (var file in files.Where(f => f.Chosen && !plan.Ported.Contains(f) && !plan.LeftAlone.ContainsKey(f)))
            {
                var mine = classes.Where(c => c.file == file).ToList();
                plan.LeftAlone[file] = presentation.TryGetValue(file, out var shows) ? shows : NotMonoBehaviour(mine.Select(c => c.symbol).ToList(), trees[file]);
            }
            foreach (var file in plan.LeftAlone.Keys)
                plan.Ported.Remove(file);
            foreach (var file in presentation.Keys.Where(plan.LeftAlone.ContainsKey))
                plan.Looks.Add(file);
            foreach (var (file, syntax, symbol) in classes)
                if (plan.Converted.Contains(PortPlan.Key(file, symbol.Name)))
                    KeptPlain(plan, file, syntax, symbol, compilation, plainRefused);
            return plan;
        }

        internal static readonly CSharpCompilationOptions DefaultOptions = new CSharpCompilationOptions(OutputKind.DynamicallyLinkedLibrary, nullableContextOptions: NullableContextOptions.Disable);

        static IEnumerable<INamedTypeSymbol> Bases(INamedTypeSymbol type)
        {
            for (var b = type.BaseType; b != null; b = b.BaseType)
                yield return b;
        }

        static bool IsUnityMonoBehaviour(ITypeSymbol type) => type != null && type.Name == "MonoBehaviour" && type.ContainingNamespace?.ToDisplayString() == "UnityEngine";

        static bool IsMonoBehaviour(INamedTypeSymbol type) => Bases(type).Any(IsUnityMonoBehaviour);

        static bool IsIdentityBase(ITypeSymbol type) => type.Name == "SimulatedIdentity" && type.ContainingNamespace?.ToDisplayString() == "PurrNet.Cheetah";

        static bool IsIdentity(INamedTypeSymbol type) => Bases(type).Any(IsIdentityBase);

        static bool DerivesFrom(INamedTypeSymbol type, INamedTypeSymbol of) => Bases(type).Any(b => SymbolEqualityComparer.Default.Equals(b, of));

        // Why a file chosen has nothing to port: what its classes are
        static string NotMonoBehaviour(List<INamedTypeSymbol> classes, SyntaxTree tree)
        {
            var asset = classes.FirstOrDefault(c => Bases(c).Any(b => b.Name == "ScriptableObject" && b.ContainingNamespace?.ToDisplayString() == "UnityEngine"));
            if (asset != null)
                return $"`{asset.Name}` is a ScriptableObject, which simulated code can read as it is.";
            var editor = classes.FirstOrDefault(c => Bases(c).Any(b => b.ContainingNamespace?.ToDisplayString() == "UnityEditor"));
            if (editor != null)
                return $"`{editor.Name}` is an editor script.";
            var types = tree.GetRoot().DescendantNodes().OfType<BaseTypeDeclarationSyntax>().Select(t => $"`{t.Identifier.ValueText}`").Distinct().Take(4).ToList();
            return types.Count == 0 ? "it has no class." : $"it has no MonoBehaviour ({string.Join(", ", types)}). Simulated code can use plain C# as it is.";
        }

        // Whether a MonoBehaviour plainly shows things on this machine and holds nothing a match would: it holds or
        // asks for a camera, a canvas or Unity's UI, draws with OnGUI, or it is a camera's follow: it runs in
        // LateUpdate, its other messages `Start` and `Awake` at most, and changes nothing but its own fields and where a
        // Transform is (OnlyPlaces). The reason, or null. It errs toward leaving a script alone: one named by itself is
        // ported anyway
        static string Presentation(ClassDeclarationSyntax type, SemanticModel model)
        {
            var methods = type.Members.OfType<MethodDeclarationSyntax>().Select(m => m.Identifier.ValueText).ToList();
            if (methods.Contains("OnGUI"))
                return "it uses `OnGUI`";
            foreach (var node in type.DescendantNodes().OfType<SimpleNameSyntax>())
            {
                var symbol = model.GetSymbolInfo(node).Symbol;
                var shown = symbol as INamedTypeSymbol ?? (symbol as IFieldSymbol)?.Type as INamedTypeSymbol ?? (symbol as IPropertySymbol)?.Type as INamedTypeSymbol
                    ?? (symbol as ILocalSymbol)?.Type as INamedTypeSymbol;
                if (shown != null && Shows(shown))
                {
                    var line = node.GetLocation().GetLineSpan().StartLinePosition.Line + 1;
                    return $"it uses `{shown.Name}` ({shown.ContainingNamespace.ToDisplayString()}, line {line})";
                }
            }
            if (methods.Contains("LateUpdate"))
            {
                var others = methods.Where(m => m != "LateUpdate" && Lowerer.MarkFor(m) != null).Distinct().ToList();
                if (others.All(m => m == "Start" || m == "Awake") && OnlyPlaces(type, model))
                    return others.Count == 0 ? "it only has `LateUpdate`, like a camera follow"
                        : $"it only moves Transforms, in `LateUpdate` and {string.Join(" and ", others.Select(m => $"`{m}`"))}, like a camera follow";
            }
            return null;
        }

        // Whether a class's code changes nothing but its own fields, its locals and where a Transform is, and calls
        // nothing that changes more: no method of the game's other classes, and of Unity's only its math, its clock, its
        // log, a Transform's own methods and its searches (a camera's follow finds its target)
        static bool OnlyPlaces(ClassDeclarationSyntax type, SemanticModel model)
        {
            var self = model.GetDeclaredSymbol(type);
            foreach (var node in type.DescendantNodes())
            {
                ExpressionSyntax written = node switch
                {
                    AssignmentExpressionSyntax assignment => assignment.Left,
                    PrefixUnaryExpressionSyntax unary when unary.IsKind(SyntaxKind.PreIncrementExpression) || unary.IsKind(SyntaxKind.PreDecrementExpression) => unary.Operand,
                    PostfixUnaryExpressionSyntax unary when unary.IsKind(SyntaxKind.PostIncrementExpression) || unary.IsKind(SyntaxKind.PostDecrementExpression) => unary.Operand,
                    ArgumentSyntax argument when argument.RefKindKeyword.IsKind(SyntaxKind.RefKeyword) || argument.RefKindKeyword.IsKind(SyntaxKind.OutKeyword) => argument.Expression,
                    _ => null,
                };
                if (written != null && !Own(written, self, model))
                    return false;
                if (node is InvocationExpressionSyntax call && model.GetSymbolInfo(call).Symbol is IMethodSymbol method && !SymbolEqualityComparer.Default.Equals(method.ContainingType, self))
                {
                    if (method.DeclaringSyntaxReferences.Length > 0)
                        return false;
                    string space = method.ContainingNamespace?.ToDisplayString() ?? "";
                    string owner = method.ContainingType?.Name ?? "";
                    bool unity = space == "UnityEngine" && (owner is "Mathf" or "Vector2" or "Vector3" or "Vector4" or "Quaternion" or "Time" or "Debug" or "Transform" or "Physics" or "Physics2D"
                                                            || owner is "GameObject" or "Component" or "Object" && (method.Name.StartsWith("Find", StringComparison.Ordinal) || method.Name.StartsWith("GetComponent", StringComparison.Ordinal) || method.Name == "CompareTag"));
                    bool dotnet = space == "System" && (owner == "Math" || owner == "MathF");
                    if (!unity && !dotnet)
                        return false;
                }
            }
            return true;
        }

        // A place written that is the class's own (its field, or a part of one; a local; a parameter), or where a Transform is
        static bool Own(ExpressionSyntax written, INamedTypeSymbol self, SemanticModel model)
        {
            if (written is MemberAccessExpressionSyntax place && model.GetSymbolInfo(place).Symbol is IPropertySymbol placed
                && placed.ContainingType?.Name == "Transform" && placed.ContainingNamespace?.ToDisplayString() == "UnityEngine"
                && placed.Name is "position" or "localPosition" or "rotation" or "localRotation" or "eulerAngles" or "localEulerAngles")
                return true;
            var root = written;
            while (true)
            {
                // (A part of a struct is the struct's; a field of an object another field names is that object's)
                if (root is MemberAccessExpressionSyntax access && !(access.Expression is ThisExpressionSyntax))
                {
                    if (model.GetTypeInfo(access.Expression).Type is ITypeSymbol of && !of.IsValueType)
                        return false;
                    root = access.Expression;
                }
                else if (root is ElementAccessExpressionSyntax element)
                    root = element.Expression;
                else if (root is ParenthesizedExpressionSyntax parenthesized)
                    root = parenthesized.Expression;
                else
                    break;
            }
            var symbol = model.GetSymbolInfo(root).Symbol;
            return symbol is ILocalSymbol || symbol is IParameterSymbol
                || (symbol is IFieldSymbol || symbol is IPropertySymbol) && !symbol.IsStatic && SymbolEqualityComparer.Default.Equals(symbol.ContainingType, self);
        }

        // How the simulated classes use a class that looks like presentation, where they do more than call a method of
        // it as a line of its own (which the simulation runs as plain C#, a line that only shows): a field or a
        // property of it read or written (`GameManager.Instance.IsGameOver`), or one of it kept in a field. Null where
        // they don't
        static string Reached(INamedTypeSymbol looks, List<(PortText file, ClassDeclarationSyntax syntax, INamedTypeSymbol symbol)> simulated, Compilation compilation)
        {
            foreach (var (file, syntax, symbol) in simulated)
            {
                var model = compilation.GetSemanticModel(syntax.SyntaxTree);
                foreach (var node in syntax.DescendantNodes().OfType<SimpleNameSyntax>())
                {
                    var used = model.GetSymbolInfo(node).Symbol;
                    string where = $"line {node.GetLocation().GetLineSpan().StartLinePosition.Line + 1} of {System.IO.Path.GetFileName(syntax.SyntaxTree.FilePath)}";
                    if (used is INamedTypeSymbol kept && SymbolEqualityComparer.Default.Equals(kept, looks)
                        && node.FirstAncestorOrSelf<FieldDeclarationSyntax>() is FieldDeclarationSyntax field && field.Declaration.Type.DescendantNodesAndSelf().Contains(node))
                        return $"`{symbol.Name}` keeps one in a field (`{field.Declaration.Variables.First().Identifier.ValueText}`, {where})";
                    if (!(used is IFieldSymbol || used is IPropertySymbol) || !SymbolEqualityComparer.Default.Equals(used.OriginalDefinition.ContainingType, looks))
                        continue;
                    // The whole of what is named: `GameManager.Instance.IsGameOver` of `Instance`
                    ExpressionSyntax named = node;
                    if (named.Parent is MemberAccessExpressionSyntax right && right.Name == named)
                        named = right;
                    while (named.Parent is MemberAccessExpressionSyntax up && up.Expression == named)
                        named = up;
                    bool called = named.Parent is InvocationExpressionSyntax call && call.Expression == named && call.Parent is ExpressionStatementSyntax
                        || named.Parent is ConditionalAccessExpressionSyntax conditional && conditional.Expression == named && conditional.Parent is ExpressionStatementSyntax;
                    if (called)
                        continue;
                    return $"`{symbol.Name}` uses `{named.WithoutTrivia()}` ({where})";
                }
            }
            return null;
        }

        static bool Shows(INamedTypeSymbol type)
        {
            string space = type.ContainingNamespace?.ToDisplayString() ?? "";
            if (space == "TMPro" || space.StartsWith("UnityEngine.UI", StringComparison.Ordinal) || space.StartsWith("UnityEngine.UIElements", StringComparison.Ordinal)
                || space.StartsWith("UnityEngine.EventSystems", StringComparison.Ordinal))
                return true;
            return space == "UnityEngine" && (type.Name == "Camera" || type.Name == "Canvas" || type.Name == "CanvasGroup" || type.Name == "RectTransform");
        }
    }
}
