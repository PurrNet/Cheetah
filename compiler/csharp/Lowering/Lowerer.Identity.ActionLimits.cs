// How far an action's value can go.
//
// `move.ReadValue<Vector2>()` is what the owner's machine says, and a changed client can say (1000, 0). A stick, keys and
// buttons never go past 1, a mouse's movement does, and which of them an action has is in the project's
// .inputactions, which the C# never sees. So the field's bound names a constant, `[Clamp(-UnityEngine.ActionLimits.Move,
// UnityEngine.ActionLimits.Move)]`, and purr's build writes the constant into Unity.purr (compiler/cli/unity_actions.inc):
// 1 where every binding the action can have stays within it, the largest number where one doesn't. A bound is part of
// the input's own repair, so every machine applies it alike, before anything reads the input.
//
// Here is which actions a read can be of: followed from what names the action, through fields, properties and what the
// code assigns them, to `FindAction("Move")`, a property of the class Unity generates, or a field the Inspector sets,
// whose values the build reads. More than one is fine (`driving ? car.Steer : foot.Move`): the constant holds for all.
// An action that can't be followed has no bound, and the hint PCS0943 says so.

using System;
using System.Collections.Generic;
using System.Linq;
using System.Text;
using Microsoft.CodeAnalysis;
using Microsoft.CodeAnalysis.CSharp;
using Microsoft.CodeAnalysis.CSharp.Syntax;

namespace PurrNet.Cheetah.CSharp
{
    // The actions a read can be of
    internal sealed class ActionLimit
    {
        public readonly SortedSet<string> Names = new SortedSet<string>(StringComparer.Ordinal); // "Move", "Player/Move"
        public readonly SortedSet<string> Keys = new SortedSet<string>(StringComparer.Ordinal);  // The Inspector's fields, as Unity saves them
        public bool Unknown;                                                                    // It can be one that isn't among them

        public bool Known => !Unknown && Names.Count + Keys.Count > 0;
        // One name for the same actions wherever they are read, in any assembly
        public string Said => string.Join("|", Names.Concat(Keys.Select(k => ":" + k)));
    }

    public sealed partial class Lowerer
    {
        const string ActionLimitSpace = "UnityEngine.ActionLimits";
        const string ActionNoLimit = "340282346638528859811704183484516925440.0"; // The largest float

        // The limits the input's fields name, by their constants' names
        readonly SortedDictionary<string, ActionLimit> actionLimits = new SortedDictionary<string, ActionLimit>(StringComparer.Ordinal);

        // The bound of a value read of an action, its constant's name; null where the action isn't known, said once at the read
        string ActionLimitOf(ActionRead read, CachedModel m, ExpressionSyntax at)
        {
            var limit = new ActionLimit();
            ActionsNamed(read.Action, m, limit, new HashSet<ISymbol>(SymbolEqualityComparer.Default));
            if (!limit.Known)
            {
                if (!HeldAlready(at))
                    Report(at, "PCS0943", $"The build can't tell which action `{OneSpaced(Strip(read.Action).ToString())}` is, so a cheater can send any number here. "
                        + (ActionPurr(read.Type) is "float" or "int" ? "For movement, limit it: `Mathf.Clamp(value, -1f, 1f)`." : $"For movement, limit it: `{read.Type.Name}.ClampMagnitude(value, 1f)`."));
                return null;
            }
            string name = TagIdentifier(limit.Said);
            actionLimits[name] = limit;
            return name;
        }

        // Whether the code limits the value where it reads it: `Vector2.ClampMagnitude(move.ReadValue<Vector2>(), 1f)`,
        // `move.ReadValue<Vector2>().normalized`
        static bool HeldAlready(ExpressionSyntax at)
        {
            SyntaxNode up = at.Parent;
            while (up is ParenthesizedExpressionSyntax)
                up = up.Parent;
            if (up is MemberAccessExpressionSyntax { Name: { Identifier: { ValueText: "normalized" } } })
                return true;
            return up is ArgumentSyntax && up.Parent?.Parent is InvocationExpressionSyntax { Expression: MemberAccessExpressionSyntax { Name: { Identifier: { ValueText: "ClampMagnitude" or "Clamp" or "Clamp01" or "Normalize" } } } };
        }

        // Every action `written` can be
        void ActionsNamed(ExpressionSyntax written, CachedModel m, ActionLimit into, HashSet<ISymbol> seen)
        {
            if (into.Unknown)
                return;
            var e = Strip(written);
            switch (e)
            {
                case ConditionalExpressionSyntax either:
                    ActionsNamed(either.WhenTrue, m, into, seen);
                    ActionsNamed(either.WhenFalse, m, into, seen);
                    return;
                case BinaryExpressionSyntax other when other.IsKind(SyntaxKind.CoalesceExpression):
                    ActionsNamed(other.Left, m, into, seen);
                    ActionsNamed(other.Right, m, into, seen);
                    return;
                case SwitchExpressionSyntax chosen:
                    foreach (var arm in chosen.Arms)
                        ActionsNamed(arm.Expression, m, into, seen);
                    return;
                case AssignmentExpressionSyntax set when set.IsKind(SyntaxKind.SimpleAssignmentExpression) || set.IsKind(SyntaxKind.CoalesceAssignmentExpression):
                    ActionsNamed(set.Right, m, into, seen);
                    return;
                case PostfixUnaryExpressionSyntax sure when sure.IsKind(SyntaxKind.SuppressNullableWarningExpression):
                    ActionsNamed(sure.Operand, m, into, seen);
                    return;
                case ThrowExpressionSyntax _:
                case LiteralExpressionSyntax none when none.IsKind(SyntaxKind.NullLiteralExpression) || none.IsKind(SyntaxKind.DefaultLiteralExpression):
                    return; // No action: it reads zero
                case ConditionalAccessExpressionSyntax through: // `asset?.FindAction("Move")`
                    ActionsNamed(through.WhenNotNull, m, into, seen);
                    return;
            }
            var symbol = m.GetSymbolInfo(e).Symbol;
            // `fire.action`, of an InputActionReference or an InputActionProperty
            if (symbol is IPropertySymbol { Name: "action" or "reference" } of && InActions(of.ContainingType) && of.ContainingType.Name is "InputActionReference" or "InputActionProperty"
                && e is MemberAccessExpressionSyntax on)
            {
                ActionsNamed(on.Expression, m, into, seen);
                return;
            }
            if (e is InvocationExpressionSyntax || e is ElementAccessExpressionSyntax || e is ElementBindingExpressionSyntax)
            {
                var arguments = e is InvocationExpressionSyntax call ? call.ArgumentList.Arguments : e is ElementAccessExpressionSyntax element ? element.ArgumentList.Arguments : ((ElementBindingExpressionSyntax)e).ArgumentList.Arguments;
                var from = (e as InvocationExpressionSyntax)?.Expression is MemberAccessExpressionSyntax receiver ? receiver.Expression : (e as ElementAccessExpressionSyntax)?.Expression;
                var kind = (symbol as IMethodSymbol)?.ReturnType ?? (symbol as IPropertySymbol)?.Type;
                bool looks = symbol is IPropertySymbol { IsIndexer: true } || symbol?.Name == "FindAction";
                if (looks && IsActionType(kind) && arguments.Count > 0 && m.GetConstantValue(arguments[0].Expression) is { HasValue: true, Value: string name })
                {
                    // `FindActionMap("Player").FindAction("Move")`, else a map or an asset the name is looked for in
                    into.Names.Add(!name.Contains("/") && from != null && ActionMapNamed(from, m) is string map ? map + "/" + name : name);
                    return;
                }
                if (symbol is IMethodSymbol { Name: "Create", IsStatic: true } made && InActions(made.ContainingType) && arguments.Count == 1)
                {
                    ActionsNamed(arguments[0].Expression, m, into, seen);
                    return;
                }
                if (symbol is IMethodSymbol { Name: "Clone" } copied && InActions(copied.ContainingType) && from != null)
                {
                    ActionsNamed(from, m, into, seen);
                    return;
                }
                if (symbol is IMethodSymbol { IsVirtual: false, IsAbstract: false, IsOverride: false } method && !InActions(method.ContainingType))
                {
                    ActionsReturned(method.OriginalDefinition, into, seen);
                    return;
                }
                into.Unknown = true;
                return;
            }
            switch (symbol)
            {
                case ILocalSymbol local when ActionLocalValue(local) is ExpressionSyntax given:
                    ActionsNamed(given, ModelOf(given), into, seen);
                    return;
                case IPropertySymbol generated when GeneratedAction(generated) is string named:
                    into.Names.Add(named);
                    return;
                case IFieldSymbol _:
                case IPropertySymbol _:
                    ActionsHeld(symbol.OriginalDefinition, into, seen);
                    return;
            }
            into.Unknown = true;
        }

        // `FindActionMap("Player")`, `asset.actionMaps["Player"]`: the map, where it is named with a constant
        string ActionMapNamed(ExpressionSyntax written, CachedModel m)
        {
            var e = Strip(written);
            if (m.GetSymbolInfo(e).Symbol is ILocalSymbol local && ActionLocalValue(local) is ExpressionSyntax given)
                return ActionMapNamed(given, ModelOf(given));
            return e is InvocationExpressionSyntax { Expression: MemberAccessExpressionSyntax { Name: { Identifier: { ValueText: "FindActionMap" } } } } call && call.ArgumentList.Arguments.Count > 0
                && m.GetConstantValue(call.ArgumentList.Arguments[0].Expression) is { HasValue: true, Value: string name } ? name : null;
        }

        // `controls.Player.Move`, of the class Unity generates: "Player/Move", as identifiers have them (the build compares
        // letters and digits alone). Read by the names, as the class may be another assembly's
        static string GeneratedAction(IPropertySymbol property) =>
            IsActionType(property.Type) && property.ContainingType is { TypeKind: TypeKind.Struct, ContainingType: { } around } maps && maps.Name.EndsWith("Actions", StringComparison.Ordinal) && maps.Name.Length > 7
            && around.AllInterfaces.Any(i => i.Name == "IInputActionCollection" && InActions(i)) ? maps.Name.Substring(0, maps.Name.Length - 7) + "/" + property.Name : null;

        // Every action a field or a property can hold: what it is declared with, what the code assigns it and, where Unity
        // saves it, what the Inspector set
        void ActionsHeld(ISymbol held, ActionLimit into, HashSet<ISymbol> seen)
        {
            if (!seen.Add(held))
                return;
            var type = (held as IFieldSymbol)?.Type ?? ((IPropertySymbol)held).Type;
            var declared = held.DeclaringSyntaxReferences.Select(r => r.GetSyntax(cancel)).FirstOrDefault();
            if (declared == null || !InActions(type) || type.Name is not ("InputAction" or "InputActionReference" or "InputActionProperty")
                || held is IPropertySymbol { IsVirtual: true } or IPropertySymbol { IsAbstract: true } or IPropertySymbol { IsOverride: true })
            {
                into.Unknown = true;
                return;
            }
            if (held is IPropertySymbol property && !AutoProperty(property))
            {
                ActionsReturnedBy(declared, into, seen);
                return;
            }
            var backing = held is IPropertySymbol auto ? auto.ContainingType.GetMembers().OfType<IFieldSymbol>().FirstOrDefault(f => Same(f.AssociatedSymbol, auto)) : null;
            bool saved = !held.IsStatic && Serialized(held, backing);
            bool any = saved;
            if (saved)
            {
                into.Keys.Add(held is IPropertySymbol ? "<" + held.Name + ">k__BackingField" : held.Name);
                foreach (var was in (backing ?? held).GetAttributes().Where(a => a.AttributeClass?.Name == "FormerlySerializedAsAttribute" && a.ConstructorArguments.Length == 1))
                    if (was.ConstructorArguments[0].Value is string old)
                        into.Keys.Add(old);
            }
            // (what a field Unity saves is declared with, the saved value replaces)
            var initial = declared is VariableDeclaratorSyntax variable ? variable.Initializer?.Value : (declared as PropertyDeclarationSyntax)?.Initializer?.Value;
            if (initial != null && !saved)
            {
                any = true;
                ActionsNamed(initial, ModelOf(initial), into, seen);
            }
            foreach (var given in ActionsAssigned(held))
            {
                any = true;
                if (given == null)
                    into.Unknown = true;
                else
                    ActionsNamed(given, ModelOf(given), into, seen);
            }
            // One the game gives in another assembly, or never
            if (!any)
                into.Unknown = true;
        }

        void ActionsReturned(IMethodSymbol method, ActionLimit into, HashSet<ISymbol> seen)
        {
            if (!seen.Add(method))
                return;
            if (method.DeclaringSyntaxReferences.Select(r => r.GetSyntax(cancel)).FirstOrDefault() is SyntaxNode declared)
                ActionsReturnedBy(declared, into, seen);
            else
                into.Unknown = true;
        }

        // What a method, or a property's getter, returns
        void ActionsReturnedBy(SyntaxNode declared, ActionLimit into, HashSet<ISymbol> seen)
        {
            var arrow = (declared as MethodDeclarationSyntax)?.ExpressionBody ?? (declared as PropertyDeclarationSyntax)?.ExpressionBody;
            SyntaxNode body = arrow ?? (SyntaxNode)(declared as MethodDeclarationSyntax)?.Body;
            if (body == null && (declared as BasePropertyDeclarationSyntax)?.AccessorList?.Accessors.FirstOrDefault(a => a.IsKind(SyntaxKind.GetAccessorDeclaration)) is AccessorDeclarationSyntax getter)
            {
                arrow = getter.ExpressionBody;
                body = arrow ?? (SyntaxNode)getter.Body;
            }
            var given = arrow != null ? new[] { arrow.Expression }
                : body?.DescendantNodes(n => !(n is AnonymousFunctionExpressionSyntax || n is LocalFunctionStatementSyntax)).OfType<ReturnStatementSyntax>().Select(r => r.Expression).Where(r => r != null).ToArray();
            if (given == null || given.Length == 0)
            {
                into.Unknown = true;
                return;
            }
            foreach (var one in given)
                ActionsNamed(one, ModelOf(one), into, seen);
        }

        static bool AutoProperty(IPropertySymbol property) => property.ContainingType.GetMembers().OfType<IFieldSymbol>().Any(f => Same(f.AssociatedSymbol, property));

        readonly Dictionary<ISymbol, List<ExpressionSyntax>> actionAssigned = new Dictionary<ISymbol, List<ExpressionSyntax>>(SymbolEqualityComparer.Default);

        // What the code gives a field or a property that holds an action, null for what can't be read (`out move`). Only
        // the lines that name it are bound
        IEnumerable<ExpressionSyntax> ActionsAssigned(ISymbol held)
        {
            if (actionAssigned.TryGetValue(held, out var known))
                return known;
            var all = actionAssigned[held] = new List<ExpressionSyntax>();
            foreach (var tree in GameTreesOf(held))
            {
                var m = ModelOf(tree);
                foreach (var node in tree.AllOf<AssignmentExpressionSyntax, ArgumentSyntax>())
                {
                    ExpressionSyntax place = node is AssignmentExpressionSyntax a ? a.Left
                        : node is ArgumentSyntax handed && !handed.RefKindKeyword.IsKind(SyntaxKind.None) && !handed.RefKindKeyword.IsKind(SyntaxKind.InKeyword) ? handed.Expression : null;
                    if (place == null || node is AssignmentExpressionSyntax told && (told.IsKind(SyntaxKind.AddAssignmentExpression) || told.IsKind(SyntaxKind.SubtractAssignmentExpression)))
                        continue;
                    // `(move, jump) = (a, b)`: each is given something, and which isn't followed
                    var places = place is TupleExpressionSyntax several ? several.Arguments.Select(x => x.Expression) : new[] { place };
                    foreach (var one in places)
                        if (one.DescendantNodesAndSelf().OfType<SimpleNameSyntax>().Any(n => n.Identifier.ValueText == held.Name) && Same(m.GetSymbolInfo(Strip(one)).Symbol?.OriginalDefinition, held))
                            all.Add(one == place && node is AssignmentExpressionSyntax set ? set.Right : null);
                }
            }
            return all;
        }

        // ---- What is written ----

        // The bound before the field, or nothing
        static string ActionBound(ActionField field)
        {
            if (field.Godot != null)
                return GodotActionBound(field);
            if (field.Limit == null)
                return "";
            return "[Clamp(-" + ActionMost(field) + ", " + ActionMost(field) + ")] ";
        }

        static string ActionMost(ActionField field) => ActionLimitSpace + "." + field.Limit + (field.Purr == "int" ? "_whole" : "");

        // The constants where the C# is a folder's, which has no project and no bindings: no limit. A Unity project's build
        // writes them from its .inputactions (compiler/cli/unity_actions.inc)
        string ActionLimitDeclarations()
        {
            if (inProject || actionLimits.Count == 0)
                return "";
            var text = new StringBuilder("\n// How far each action's value can go: a folder's C# has no bindings, so any number\nnamespace " + ActionLimitSpace + "\n{\n");
            foreach (var name in actionLimits.Keys)
                text.Append("    const float ").Append(name).Append(" = ").Append(ActionNoLimit).Append(";\n    const int ").Append(name).Append("_whole = 2147483647;\n");
            return text.Append("}\n").ToString();
        }

        // The facts file's: each constant the code names, with the actions it holds for
        string ActionLimitFacts()
        {
            if (actionLimits.Count == 0)
                return null;
            var json = new StringBuilder(",\n  \"action_limits\": [");
            bool first = true;
            foreach (var limit in actionLimits)
            {
                json.Append(first ? "\n" : ",\n").Append("    { \"name\": ").Append(Json(limit.Key))
                    .Append(", \"actions\": [").Append(string.Join(", ", limit.Value.Names.Select(Json)))
                    .Append("], \"fields\": [").Append(string.Join(", ", limit.Value.Keys.Select(Json))).Append("] }");
                first = false;
            }
            return json.Append("\n  ]").ToString();
        }
    }
}
