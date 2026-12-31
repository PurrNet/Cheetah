// The Input System's actions in the simulation's code.
//
// `jump.WasPressedThisFrame()`, `move.ReadValue<Vector2>()` and `fire.action.triggered` in a [Simulate] method ask
// this machine's bindings about this machine's devices, which the simulation can't do in a tick. So each read is made
// a field of the player's input, as a place on the screen is (Identity.Screen, whose study, hand-offs and scan these
// go through): Unity evaluates the action on the player's machine, with its rebinding, composites, interactions and
// processors, and the simulation's code reads what the object's owner sent. The generator writes how each action is
// found, from the expression the code names it by (`move`, `fire.action`, `InputSystem.actions.FindAction("Move")`,
// `InputManager.Instance.GameControls.Jump`): plain C# run on the player's machine, on the object of theirs where it
// begins at a field of the class. A read is a root of its own: what is worked out of it is the simulation's.
//
// Callbacks (`jump.performed += OnJump`) are read as such reads: Lowerer.ReadAs.Actions.cs. Godot's actions
// (`Input.IsActionPressed("fire")`) are fields of the input too, which its runner asks Godot for: Lowerer.Godot.InputMap.cs.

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
    // What is read of an action. Those that happen in a tick are true in one tick: a tick whose input is late has them
    // false, and a later input has what it missed.
    internal enum ActionKind { Held, InProgress, Started, Performed, Canceled, Completed, Active, Value, Told }

    // An action the simulation's code reads: how Unity's side finds it, the lines of a method that returns it
    internal sealed class ActionFound
    {
        public string Name;       // action source: source0
        public string Said;       // As the code names it
        public string Where;
        public string Lines;
        public string Value;      // What its value is read as, an ActionValue's name
        public bool Enable;       // Set in the Inspector, where the game enables no action
    }

    // A field of the player's input that an action read is
    internal sealed class ActionField
    {
        public string Name;       // In the input and in the local singleton: action0
        public string Purr;       // Its type in the input
        public ActionKind Kind;
        public ActionFound Of;
        public string Written, Where;
        public string Reads;      // Its [Reads]: Written, told apart from the others'
        public string ReadsMoved; // ...and that of its movement, where it Moves
        public string Limit;      // The constant its value is held to (Identity.ActionLimits), null for none
        public string Godot;      // What Godot's runner asks for it each frame, as godot.json has it (Godot.InputMap); null for Unity's
        public bool Sent = true;  // The input has it: not what only an input's own `Sample` reads

        public bool Happens => Kind is ActionKind.Started or ActionKind.Performed or ActionKind.Canceled or ActionKind.Completed;
        // A mouse's movement is added up between ticks, apart from the value a stick has: a field of its own, in one tick
        // and never again, where the stick's is held
        public bool Moves => Godot == null && (Kind is ActionKind.Value or ActionKind.Told && Purr is "float" or "float2");
    }

    // What the generator writes Unity's side from
    internal sealed class ScreenStudy
    {
        public IReadOnlyList<ScreenField> Fields = Array.Empty<ScreenField>();
        public IReadOnlyList<ActionField> Actions = Array.Empty<ActionField>();
        public IReadOnlyList<ActionFound> Sources = Array.Empty<ActionFound>();
        public IReadOnlyList<string> Kept = Array.Empty<string>();   // The static fields finding them takes
        public bool Any => Fields.Count > 0 || Actions.Count > 0;
    }

    public sealed partial class Lowerer
    {
        internal const string ActionSingleton = "UnityActions";
        string ActionSingletonName => IsGodotHost ? GodotActionSingleton : ActionSingleton;

        sealed class ActionRead
        {
            public ActionKind Kind;
            public string Edge = "";          // `.down` of WasPressedThisFrame
            public ITypeSymbol Type;          // ReadValue's
            public ExpressionSyntax Action;   // What names the action
            public GodotActionAsk Godot;      // ...or what one of Godot's `Input`'s calls asks (Godot.InputMap)
        }

        // Where an action is found: null Text, with Why, where Unity's side can't
        sealed class ActionPath
        {
            public string Text;               // The expression that has it, the lines before it in Lines
            public readonly StringBuilder Lines = new StringBuilder();
            public int Count;                 // Locals in the lines
            public INamedTypeSymbol Self;     // The simulated class whose object it begins at
            public bool Inspector;            // It comes from what the Inspector sets
            public string Why;
        }

        static bool InActions(ITypeSymbol type) => type?.ContainingNamespace?.ToDisplayString() == "UnityEngine.InputSystem";
        static bool IsActionType(ITypeSymbol type) => type?.Name == "InputAction" && type.ContainingType == null && InActions(type);

        internal static readonly HashSet<string> ActionWords = new HashSet<string>(StringComparer.Ordinal)
        {
            "ReadValue", "IsPressed", "WasPressedThisFrame", "WasReleasedThisFrame", "WasPerformedThisFrame", "WasCompletedThisFrame", "IsInProgress", "inProgress", "triggered",
            "ActionCallbacks",
        };

        bool? actionsAny;

        // Whether the game's code names anything an action is read by, and the package has what samples one (an older
        // Input System's project hasn't): a game that doesn't is asked nothing more
        bool ActionsAny()
        {
            var words = IsGodotHost ? GodotActionWords : ActionWords;
            return actionsAny ??= (IsGodotHost || compilation.GetTypeByMetadataName("PurrNet.Cheetah.ActionSource") != null)
                && GameTrees(words).Any(tree => tree.GetRoot().DescendantTokens().Any(t => t.IsKind(SyntaxKind.IdentifierToken) && words.Contains(t.ValueText)));
        }

        readonly Dictionary<ExpressionSyntax, ActionRead> actionReads = new Dictionary<ExpressionSyntax, ActionRead>();

        // What `e` reads of an action, whatever the action is named by; null for any other expression
        ActionRead ActionReadOf(ExpressionSyntax e, CachedModel m)
        {
            if (!(e is InvocationExpressionSyntax || e is MemberAccessExpressionSyntax) || !ActionsAny())
                return null;
            if (actionReads.TryGetValue(e, out var known))
                return known;
            return actionReads[e] = IsGodotHost ? GodotActionRead(e, m) : ActionReadNew(e, m);
        }

        static ActionRead ActionReadNew(ExpressionSyntax e, CachedModel m)
        {
            if (e is MemberAccessExpressionSyntax property)
                return property.Name.Identifier.ValueText is "triggered" or "inProgress" && m.GetSymbolInfo(property).Symbol is IPropertySymbol asked && IsActionType(asked.ContainingType)
                    ? new ActionRead { Kind = asked.Name == "triggered" ? ActionKind.Performed : ActionKind.InProgress, Action = property.Expression }
                    : null;
            var call = (InvocationExpressionSyntax)e;
            if (!(call.Expression is MemberAccessExpressionSyntax named) || !ActionWords.Contains(named.Name.Identifier.ValueText) && !(named.Expression.ToString().EndsWith("ActionCallbacks", StringComparison.Ordinal))
                || !(m.GetSymbolInfo(call).Symbol is IMethodSymbol method))
                return null;
            if (method.IsStatic)
            {
                if (method.ContainingType?.Name != "ActionCallbacks" || !IsPurrApi(method))
                    return null;
                return new ActionRead
                {
                    Kind = method.Name == "Value" ? ActionKind.Told : (ActionKind)System.Enum.Parse(typeof(ActionKind), method.Name),
                    Type = method.Name == "Value" ? method.TypeArguments[0] : null, Action = call.ArgumentList.Arguments[0].Expression,
                };
            }
            if (!IsActionType(method.ContainingType))
                return null;
            var read = new ActionRead { Action = named.Expression };
            switch (method.Name)
            {
                case "IsPressed": read.Kind = ActionKind.Held; break;
                case "WasPressedThisFrame": read.Kind = ActionKind.Held; read.Edge = ".down"; break;
                case "WasReleasedThisFrame": read.Kind = ActionKind.Held; read.Edge = ".up"; break;
                case "WasPerformedThisFrame": read.Kind = ActionKind.Performed; break;
                case "WasCompletedThisFrame": read.Kind = ActionKind.Completed; break;
                case "IsInProgress": read.Kind = ActionKind.InProgress; break;
                case "ReadValue" when method.TypeArguments.Length == 1: read.Kind = ActionKind.Value; read.Type = method.TypeArguments[0]; break;
                default: return null;
            }
            return read;
        }

        // The types an action's value is sent as
        static string ActionPurr(ITypeSymbol type) => ScreenPurrType(type) is "float" or "int" or "float2" or "float3" ? ScreenPurrType(type) : null;

        // Why a read can't be sent, for its refusal; null for one that can
        string ActionRefused(ActionRead read, CachedModel m)
        {
            if (read.Godot != null)
                return read.Godot.Refused.Count > 0 ? read.Godot.Refused[0].Why : null;
            if (read.Type != null && ActionPurr(read.Type) == null)
                return $"Simulated code can read an action as a `float`, `int`, `Vector2` or `Vector3`, not as `{Describe(read.Type)}`."
                    + (read.Type.SpecialType == SpecialType.System_Boolean ? " For a button, use `IsPressed()`." : "");
            return ActionPathOf(read.Action, m).Why;
        }

        readonly Dictionary<ExpressionSyntax, ActionPath> actionPaths = new Dictionary<ExpressionSyntax, ActionPath>();

        ActionPath ActionPathOf(ExpressionSyntax action, CachedModel m)
        {
            if (actionPaths.TryGetValue(action, out var known))
                return known;
            var path = new ActionPath();
            actionPaths[action] = new ActionPath { Why = "its action names itself." }; // A local whose value names itself is none
            path.Text = ActionStep(action, m, path);
            if (path.Text == null)
                path.Why = path.Why ?? ActionHow;
            return actionPaths[action] = path;
        }

        const string ActionHow = "Name the action by a field of this class, a static, or `InputSystem.actions.FindAction(\"Jump\")`.";

        // One step of what names an action, as plain C# whose every name is whole: its value in a local, and nothing
        // found where a step has none
        string ActionStep(ExpressionSyntax written, CachedModel m, ActionPath path)
        {
            var e = Strip(written);
            string fail(string why)
            {
                path.Why = path.Why ?? why;
                return null;
            }
            string keep(string text, ITypeSymbol type)
            {
                string name = "a" + path.Count++.ToString(CultureInfo.InvariantCulture);
                path.Lines.Append("        var ").Append(name).Append(" = ").Append(text).Append(";\n");
                if (type == null || !type.IsValueType)
                    path.Lines.Append("        if (").Append(name).Append(" == null) return null;\n");
                return name;
            }
            string self(INamedTypeSymbol of)
            {
                if (HasTypeParameters(of))
                    return fail($"`{of.Name}` is generic, and the code that finds the action on the player's machine isn't.");
                path.Self = of;
                string mine = ActionKept("static " + Whole(of) + " {0};\n", "mine");
                return keep("global::PurrNet.Cheetah.ActionSampling.Mine<" + Whole(of) + ">(ref " + mine + ")", of);
            }
            string member(string on, ISymbol symbol)
            {
                var type = symbol is IFieldSymbol f ? f.Type : ((IPropertySymbol)symbol).Type;
                path.Inspector |= symbol is IFieldSymbol set && (type.Name is "InputActionReference" or "InputActionProperty" || IsActionType(type)) && InActions(type) && Serialized(set, null);
                if (compilation.IsSymbolAccessibleWithin(symbol, compilation.Assembly) && (symbol is IFieldSymbol || compilation.IsSymbolAccessibleWithin(((IPropertySymbol)symbol).GetMethod ?? symbol, compilation.Assembly)))
                    return keep((on ?? Whole(symbol.ContainingType)) + "." + symbol.Name, type);
                // A private one: `InputAction move;`, `PlayerControls controls;`
                if (HasTypeParameters(symbol.ContainingType) || HasTypeParameters(type) || !compilation.IsSymbolAccessibleWithin(symbol.ContainingType, compilation.Assembly) || !compilation.IsSymbolAccessibleWithin(type, compilation.Assembly))
                    return fail($"`{symbol.Name}` can't be reached from other code. Make it, its class and its type internal or public.");
                string hidden = "global::PurrNet.Cheetah.ActionMember<" + Whole(symbol.ContainingType) + ", " + Whole(type) + ">";
                string reader = ActionKept("static readonly " + hidden + " {0} = new " + hidden + "(\"" + symbol.Name + "\");\n", "member");
                return keep(reader + (on == null ? ".Static" : ".Of(" + on + ")"), type);
            }
            var found = m.GetSymbolInfo(e).Symbol;
            switch (e)
            {
                case ThisExpressionSyntax _:
                case BaseExpressionSyntax _:
                    return m.GetTypeInfo(e).Type is INamedTypeSymbol own && IsIdentity(own) ? self(own) : fail(ActionHow);
                case IdentifierNameSyntax _ when found is ILocalSymbol local:
                    return ActionLocalValue(local) is ExpressionSyntax given ? ActionStep(given, ModelOf(given), path)
                        : fail($"`{local.Name}` is given its action where Unity's side can't follow. Read the action by its own name, or set `{local.Name}` once, where it's declared.");
                case IdentifierNameSyntax _ when found is IParameterSymbol parameter:
                    return fail($"`{parameter.Name}` is a parameter, which may be any action. Read the action where you call the method, and pass the value in.");
                case IdentifierNameSyntax _ when found is IFieldSymbol || found is IPropertySymbol:
                    if (found.IsStatic)
                        return member(null, found);
                    if (!IsIdentity(found.ContainingType))
                        return fail(ActionHow);
                    return self(found.ContainingType) is string mine ? member(mine, found) : null;
                case MemberAccessExpressionSyntax access when found is IFieldSymbol || found is IPropertySymbol:
                {
                    if (found.IsStatic)
                        return member(null, found);
                    if (Strip(access.Expression) is ExpressionSyntax of && !(of is ThisExpressionSyntax || of is BaseExpressionSyntax) && m.GetTypeInfo(of).Type is INamedTypeSymbol other && IsIdentity(other))
                        return fail($"`{Brief(access)}` is another object's action. Each object reads its own owner's input: read the action in `{other.Name}`.");
                    return ActionStep(access.Expression, m, path) is string on ? member(on, found) : null;
                }
                case ElementAccessExpressionSyntax element when found is IPropertySymbol indexer && !indexer.IsStatic:
                {
                    if (!ActionArguments(element.ArgumentList.Arguments, m, out var index))
                        return fail(NamedAction);
                    if (!(ActionStep(element.Expression, m, path) is string on))
                        return null;
                    // `asset["Jump"]` throws where there is none; FindAction finds the same
                    return InActions(indexer.ContainingType) ? ActionLooked(on, m.GetTypeInfo(element.Expression).Type, "FindAction(" + index + ")", indexer.Type, keep) : keep(on + "[" + index + "]", indexer.Type);
                }
                case InvocationExpressionSyntax call when found is IMethodSymbol method && (method.MethodKind == MethodKind.Ordinary || method.MethodKind == MethodKind.ReducedExtension):
                {
                    if (method.Parameters.Any(p => p.RefKind != RefKind.None) || !ActionArguments(call.ArgumentList.Arguments, m, out var handed))
                        return fail(NamedAction);
                    if (method.ReturnsVoid || method.TypeArguments.Any(HasTypeParameters) || method.MethodKind == MethodKind.ReducedExtension || !compilation.IsSymbolAccessibleWithin(method, compilation.Assembly))
                        return fail(ActionHow);
                    string name = method.Name + (method.TypeArguments.Length == 0 ? "" : "<" + string.Join(", ", method.TypeArguments.Select(Whole)) + ">") + "(" + handed + ")";
                    if (method.IsStatic)
                        return keep(Whole(method.ContainingType) + "." + name, method.ReturnType);
                    // `GetComponent<PlayerInput>()` of the object's own
                    string on = call.Expression is MemberAccessExpressionSyntax through ? ActionStep(through.Expression, m, path)
                        : m.GetEnclosingSymbol(call.SpanStart)?.ContainingType is INamedTypeSymbol around && IsIdentity(around) ? self(around) : fail(ActionHow);
                    if (on == null)
                        return null;
                    var asked = call.Expression is MemberAccessExpressionSyntax receiver ? m.GetTypeInfo(receiver.Expression).Type : null;
                    return method.Name is "FindAction" or "FindActionMap" && asked != null && asked.IsReferenceType ? ActionLooked(on, asked, name, method.ReturnType, keep) : keep(on + "." + name, method.ReturnType);
                }
            }
            return fail(ActionHow);
        }

        const string NamedAction = "Name the action with a constant, like `FindAction(\"Jump\")`: the player's machine finds it before the tick.";

        // `asset.FindAction("Jump")` goes through every action by its name: once for an asset, not each frame
        string ActionLooked(string on, ITypeSymbol from, string asked, ITypeSymbol gives, Func<string, ITypeSymbol, string> keep)
        {
            string lookup = "global::PurrNet.Cheetah.ActionLookup<" + Whole(from) + ", " + Whole(gives) + ">";
            string kept = ActionKept("static readonly " + lookup + " {0} = new " + lookup + "(from => from." + asked + ");\n", "lookup");
            return keep(kept + ".In(" + on + ")", gives);
        }

        static string Whole(ITypeSymbol type) => type.ToDisplayString(SymbolDisplayFormat.FullyQualifiedFormat);

        static bool HasTypeParameters(ITypeSymbol type) => type switch
        {
            ITypeParameterSymbol _ => true,
            IArrayTypeSymbol array => HasTypeParameters(array.ElementType),
            INamedTypeSymbol named => named.TypeArguments.Any(HasTypeParameters) || named.ContainingType != null && HasTypeParameters(named.ContainingType),
            _ => false,
        };

        static bool ActionArguments(SeparatedSyntaxList<ArgumentSyntax> arguments, CachedModel m, out string text)
        {
            var said = new List<string>();
            text = null;
            foreach (var argument in arguments)
            {
                var constant = m.GetConstantValue(argument.Expression);
                if (!constant.HasValue || !argument.RefKindKeyword.IsKind(SyntaxKind.None))
                    return false;
                string value = constant.Value is string s ? SymbolDisplay.FormatLiteral(s, true) : constant.Value == null ? "null" : ScreenConstantText(constant.Value);
                if (m.GetTypeInfo(argument.Expression).ConvertedType is INamedTypeSymbol { TypeKind: TypeKind.Enum } named)
                    value = "(" + Whole(named) + ")(" + value + ")";
                said.Add((argument.NameColon == null ? "" : argument.NameColon.Name + ": ") + value);
            }
            text = string.Join(", ", said);
            return true;
        }

        // The static fields finding the actions takes, by their text
        readonly Dictionary<string, string> actionKept = new Dictionary<string, string>(StringComparer.Ordinal);
        readonly List<string> actionKeptOrder = new List<string>();

        string ActionKept(string text, string name)
        {
            if (!actionKept.TryGetValue(text, out var kept))
            {
                actionKept[text] = kept = name + actionKept.Count.ToString(CultureInfo.InvariantCulture);
                actionKeptOrder.Add(string.Format(CultureInfo.InvariantCulture, text.Replace("{", "{{").Replace("}", "}}").Replace("{{0}}", "{0}"), kept));
            }
            return kept;
        }

        // ---- A local that names an action, or what holds one ----

        readonly Dictionary<ILocalSymbol, ExpressionSyntax> actionLocals = new Dictionary<ILocalSymbol, ExpressionSyntax>(SymbolEqualityComparer.Default);

        // `var jump = controls.Player.Jump;`, `var player = InputManager.Instance.GameControls;`: what it was given,
        // where that is all it is ever given
        ExpressionSyntax ActionLocalValue(ILocalSymbol local)
        {
            if (actionLocals.TryGetValue(local, out var known))
                return known;
            actionLocals[local] = null;
            if (!(local.DeclaringSyntaxReferences.FirstOrDefault()?.GetSyntax() is VariableDeclaratorSyntax declared) || declared.Initializer == null || !(declared.Parent?.Parent is LocalDeclarationStatementSyntax))
                return null;
            var body = ActionBody(declared);
            if (body == null || AssignedAgain(local, body, ModelOf(declared)))
                return null;
            return actionLocals[local] = declared.Initializer.Value;
        }

        static SyntaxNode ActionBody(SyntaxNode at) => at.Ancestors().FirstOrDefault(a => a is BaseMethodDeclarationSyntax || a is AccessorDeclarationSyntax || a is AnonymousFunctionExpressionSyntax || a is LocalFunctionStatementSyntax);

        readonly Dictionary<ILocalSymbol, bool> actionNames = new Dictionary<ILocalSymbol, bool>(SymbolEqualityComparer.Default);

        // Whether a local is only a name for an action or what holds one: every use of it is part of a read, so it is
        // no local of the simulation's
        bool NamesAction(ILocalSymbol local)
        {
            if (!ActionsAny() || !local.Type.IsReferenceType && !(local.Type.IsValueType && local.Type is INamedTypeSymbol { SpecialType: SpecialType.None }) || local.Type.SpecialType != SpecialType.None)
                return false;
            if (actionNames.TryGetValue(local, out var known))
                return known;
            actionNames[local] = false;
            if (!(ActionLocalValue(local) is ExpressionSyntax given) || !(ActionBody(given) is SyntaxNode body))
                return false;
            var m = ModelOf(given);
            var uses = body.Under<IdentifierNameSyntax>().Where(id => id.Identifier.ValueText == local.Name && Same(m.GetSymbolInfo(id).Symbol, local)).ToList();
            // (one that only named a callback's action has none left)
            return actionNames[local] = (uses.Count > 0 || IsInputAction(local.Type)) && uses.All(id => ActionPart(id, m));
        }

        // Whether `e` is part of what names an action that is read (`controls.Gameplay` of
        // `controls.Gameplay.Jump.IsPressed()`), or of what a local that names one is given
        bool ActionPart(ExpressionSyntax e, CachedModel m)
        {
            SyntaxNode at = e;
            for (var up = e.Parent; up != null; at = up, up = up.Parent)
            {
                switch (up)
                {
                    case ParenthesizedExpressionSyntax _:
                    case ArgumentSyntax _:
                    case ArgumentListSyntax _:
                    case BracketedArgumentListSyntax _:
                        continue;
                    case InvocationExpressionSyntax _:
                    case MemberAccessExpressionSyntax _:
                        // (what names the action, or the name it is read by)
                        if (ActionReadOf((ExpressionSyntax)up, m) is ActionRead read)
                            return (read.Action.Span.Contains(e.Span) || (up as InvocationExpressionSyntax)?.Expression == at || (up as MemberAccessExpressionSyntax)?.Name == at) && ActionRefused(read, m) == null;
                        continue;
                    case ElementAccessExpressionSyntax _:
                        continue;
                    case EqualsValueClauseSyntax _:
                        return up.Parent is VariableDeclaratorSyntax declared && m.GetDeclaredSymbol(declared) is ILocalSymbol local && NamesAction(local);
                    default:
                        return false;
                }
            }
            return false;
        }

        // Whether `e` is an action's read or part of one: nothing of the study's or of a shown line's
        bool OfAction(ExpressionSyntax e, CachedModel m) => ActionsAny() && Screened(e, m) is Screenish what && what.Act && (what.Object || what.Read != null);

        // Whether what the code asks of the player's machine first is an action
        bool ScreenActs(Facts f) => f.ScreenAt is ExpressionSyntax at && Screened(at, f.Model)?.Mixed == true;

        // ---- The fields ----

        readonly List<ActionField> actionFields = new List<ActionField>();
        IEnumerable<ActionField> SentActions => actionFields.Where(f => f.Sent);
        readonly List<ActionFound> actionSources = new List<ActionFound>();
        readonly Dictionary<string, ActionFound> actionBySource = new Dictionary<string, ActionFound>(StringComparer.Ordinal);
        bool? gameEnables;

        // Whether the game turns any action on itself: then which are on is its own to say. (The class Unity generates of an
        // asset has an `Enable()` of its own, which is no call of the game's.)
        bool GameEnables() => gameEnables ??= GameTrees().Any(tree => tree.All<InvocationExpressionSyntax>().Any(call =>
            call.Expression is MemberAccessExpressionSyntax named && named.Name.Identifier.ValueText is "Enable" or "Disable" && call.Expression is MemberAccessExpressionSyntax on
            && !(call.Ancestors().OfType<TypeDeclarationSyntax>().LastOrDefault() is TypeDeclarationSyntax around && IsInputAction(ModelOf(tree).GetDeclaredSymbol(around) as ITypeSymbol))
            && ModelOf(tree).GetTypeInfo(on.Expression).Type is ITypeSymbol type && (IsInputAction(type) || type.ContainingType != null && IsInputAction(type.ContainingType))));

        string PlaceSaid(SyntaxNode at) => PlaceSaid(at.GetLocation());

        string PlaceSaid(Location at)
        {
            var span = (sentMessages?.Back(at) ?? at).GetLineSpan();
            return System.IO.Path.GetFileName(span.Path) + " line " + (span.StartLinePosition.Line + 1).ToString(CultureInfo.InvariantCulture);
        }

        static string OneSpaced(string text) => string.Join(" ", text.Split(new[] { ' ', '\t', '\r', '\n' }, StringSplitOptions.RemoveEmptyEntries));

        // The action a read is of, found once however many reads there are of it: one more where the game reads its
        // value as two types
        ActionFound ActionFoundFor(ActionRead read, CachedModel m)
        {
            var path = ActionPathOf(read.Action, m);
            string value = read.Type == null ? "None" : ActionPurr(read.Type) switch { "float" => "Float", "int" => "Int", "float2" => "Vector2", _ => "Vector3" };
            string lines = path.Lines + "        return " + path.Text + ";\n";
            for (int again = 0; ; again++)
            {
                string key = lines + again.ToString(CultureInfo.InvariantCulture);
                if (!actionBySource.TryGetValue(key, out var found))
                {
                    actionBySource[key] = found = new ActionFound
                    {
                        Name = "source" + actionSources.Count.ToString(CultureInfo.InvariantCulture), Said = OneSpaced(Strip(read.Action).ToString()), Where = PlaceSaid(read.Action),
                        Lines = lines, Value = value, Enable = path.Inspector && !GameEnables(),
                    };
                    actionSources.Add(found);
                    return found;
                }
                if (value == "None" || found.Value == value)
                    return found;
                if (found.Value == "None")
                {
                    found.Value = value;
                    return found;
                }
            }
        }

        // A read as the game has it: the reads a callback becomes (ReadAs.Actions) by the callback's own name
        static string ReadSaid(ActionRead read, ExpressionSyntax at)
        {
            string action = OneSpaced(Strip(read.Action).ToString());
            if (!(at is InvocationExpressionSyntax { Expression: MemberAccessExpressionSyntax told }) || !told.Expression.ToString().EndsWith("ActionCallbacks", StringComparison.Ordinal))
                return OneSpaced(at.ToString());
            return told.Name.Identifier.ValueText switch { "Value" => action + ", as its callbacks are told it", "Active" => action + ", while it is active", var named => action + "." + named.ToLowerInvariant() };
        }

        // What a read is of the input, `\u0001` where the input's name goes
        string ActionReadAt(ActionRead read, CachedModel m, ExpressionSyntax at)
        {
            if (read.Godot != null)
                return GodotActionSent(read.Godot, at);
            var of = ActionFoundFor(read, m);
            string purr = read.Type == null ? "bool" : ActionPurr(read.Type);
            var field = actionFields.FirstOrDefault(f => f.Of == of && f.Kind == read.Kind && f.Purr == purr);
            if (field == null)
                actionFields.Add(field = new ActionField
                {
                    Name = "action" + actionFields.Count.ToString(CultureInfo.InvariantCulture), Purr = purr, Kind = read.Kind, Of = of, Written = ReadSaid(read, at), Where = PlaceSaid(at), Reads = Reads(ReadSaid(read, at), PlaceSaid(at)),
                    Limit = read.Type == null ? null : ActionLimitOf(read, m, at),
                });
            if (!field.Moves)
                return InputHere + "." + field.Name + read.Edge;
            field.ReadsMoved ??= Reads(field.Written + ", what it moved", field.Where);
            // Where it is and what it moved, together within what its bindings can say
            string whole = InputHere + "." + field.Name + " + " + InputHere + "." + field.Name + "Moved";
            return field.Limit == null ? "(" + whole + ")" : "Math.Clamp(" + whole + ", -" + ActionMost(field) + ", " + ActionMost(field) + ")";
        }

        // An action read inside what is asked of the camera (`Camera.main.ScreenPointToRay(point.ReadValue<Vector2>())`):
        // its value this frame, in the C# that works the whole out
        string ActionCSharp(ActionRead read, CachedModel m)
        {
            string on = ActionFoundFor(read, m).Name;
            screenActions.Add(on);
            switch (read.Type == null ? "bool" : ActionPurr(read.Type))
            {
                case "bool": return "(" + on + "." + (read.Kind == ActionKind.Held ? "Pressed" : read.Kind.ToString()) + " != 0f)";
                case "float": return on + ".Value.x";
                case "int": return "((int)" + on + ".Value.x)";
                case "float2": return "((global::UnityEngine.Vector2)" + on + ".Value)";
            }
            return on + ".Value";
        }

        readonly HashSet<string> screenActions = new HashSet<string>(StringComparer.Ordinal);

        // ---- Written ----

        void ActionSingletonText()
        {
            var text = new StringBuilder();
            text.Append(IsGodotHost
                    ? "// The Input Map's actions the simulation's code reads, as Godot's Input has them on the player's machine each frame (the\n"
                    + "// runner asks it, godot.json's `actions`) and sent as the player's input. A [Gather] field keeps a press between two ticks\n"
                    + "// for the next one.\n"
                    : "// The Input System's actions the simulation's code reads, evaluated on the player's machine each frame (Unity's side:\n"
                    + "// what the generator writes, ActionSampling) and sent as the player's input. A [Gather] field keeps what happens between\n"
                    + "// two ticks for the next one.\n")
                .Append("local singleton ").Append(ActionSingletonName).Append("\n{\n");
            foreach (var field in actionFields)
            {
                text.Append("    // ").Append(field.Written).Append(" (").Append(field.Where).Append(")\n    ");
                if (field.Happens)
                    text.Append("[Gather] int ");
                else if (field.Kind is ActionKind.Held or ActionKind.InProgress)
                    text.Append("[Gather] bool ");
                else
                    text.Append(field.Purr).Append(' ');
                text.Append(field.Name).Append(";\n");
                if (field.Moves)
                    text.Append("    [Gather] ").Append(field.Purr).Append(' ').Append(field.Name).Append("Moved;\n");
            }
            helpers[ActionSingletonName] = text.Append("}\n").ToString();
        }

        // Its fields in the input. What happens and what moves is in one tick, whatever comes late, and a guess never repeats
        // it; the others are let go of as a key or a stick is
        static IEnumerable<string> ActionInput(ActionField field)
        {
            yield return field.Reads + ActionBound(field) + (field.Happens ? "[Accumulate] " : field.Kind == ActionKind.Told ? "[DontExtrapolate] " : "") + field.Purr + " " + field.Name + ";";
            if (field.Moves)
                yield return field.ReadsMoved + ActionBound(field) + "[Accumulate] " + field.Purr + " " + field.Name + "Moved;";
        }

        static IEnumerable<string> ActionSample(ActionField field, string from)
        {
            yield return field.Name + " = " + from + "." + field.Name + (field.Happens ? " > 0" : "") + ";";
            if (field.Moves)
                yield return field.Name + "Moved = " + from + "." + field.Name + "Moved;";
        }

        // What a method the Input System calls on this machine is instead: a handler of an action's event is subscribed in
        // simulated code, and a message of a PlayerInput's (`OnMove(InputValue value)`) reads the action itself
        static string ActionHandlerAdvice(IMethodSymbol method)
        {
            string action = method.Name.StartsWith("On", StringComparison.Ordinal) && method.Name.Length > 2 ? method.Name.Substring(2) : "Move";
            string field = SyntaxFacts.GetKeywordKind(Camel(action)) == SyntaxKind.None ? Camel(action) : "action";
            return method.Parameters.Any(p => IsContext(p.Type))
                ? $"Subscribe it in simulated code instead: `[On<Events.Spawned>] void OnSpawned() => {field}.performed += {method.Name};`."
                : $"Read the action in a [Simulate] method instead, like `InputSystem.actions.FindAction(\"{action}\").ReadValue<Vector2>()`.";
        }

        // Why an action can't be read here, by the name of what reads it: the words after the read. Null where its
        // words are the screen's.
        string ActionReadRefused(ExpressionSyntax e, string what)
        {
            if (!IsGodotHost && code.Method.Name == "Sample" && code.Method.ContainingType is INamedTypeSymbol { TypeKind: TypeKind.Struct })
                return InputActionWords($"`{what}` reads", true);
            if (code.Method.Name is "Sanitize" or "Extrapolate" && Implements(code.Method.ContainingType, "IInput"))
                return $"`{what}` can't be read in `{code.Method.Name}`. Read it in " + (IsGodotHost ? "`Sample`, or in a [Simulate] method." : "a [Simulate] method.");
            if (NoDevices(code) is string why)
                return $"`{what}` can't be read here, because `{code.Method.Name}` " + (code.Entry && Has(code.Method, "Command")
                    ? $"is a [Command]. Read it where you call it: `if ({what}) {code.Method.Name}();`" : why);
            if (code.Local)
                return $"`{code.Method.Name}` is called by both a [View] method and simulated code, so it can't read `{what}`. Read it in each caller and pass the value in.";
            if (!code.Screen)
                return $"`{what}` can't be read here. Read it in the body of `{code.Method.Name}` and keep it in a local.";
            return null;
        }
    }
}
