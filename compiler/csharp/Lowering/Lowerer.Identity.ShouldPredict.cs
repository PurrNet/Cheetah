// "Should predict": `[ShouldPredict] bool ChasesMe(PlayerID player) => target == player;`, which says whether the machine
// of `player` predicts the object. Purr's own is a `predict` declaration. A method marked so is a function like any other,
// so the game's code calls it, a class under it overrides it and `base.` runs it as C# does; what Purr asks is a `predict`
// that calls it, one for each set of classes that run one body (Identity.Inherit, Regions):
//
//     bool Enemy_ChasesMe(PlayerID player) given (Enemy enemy) { return enemy.target == player; }
//     predict Enemy_ChasesMe(PlayerID player, with Enemy, without Boss) { return Enemy_ChasesMe(player); }
//
// It reads the match and changes nothing. What it does besides, itself or through what it calls, is refused here at the
// line that does it (ShouldPredictRules): purrc would say it of the Purr.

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
        const string PredictMark = "ShouldPredict";

        // The marks a method has one of: what Purr runs, which nothing else calls, and this
        static readonly string[] MethodMarks = { "Simulate", "On", "OnChanged", "View", "Command", PredictMark };

        static bool SaysPredicted(IMethodSymbol method) => method != null && Has(method, PredictMark);

        // ---- What it is written as ----

        void ShouldPredict(MethodDeclarationSyntax syntax, IMethodSymbol m)
        {
            if (!ShouldPredictKept(syntax, m))
                return;
            ShouldPredictRules(m);
            bool own = !m.IsStatic;
            foreach (var region in Regions(m) ?? new List<ClassRegion> { new ClassRegion { Root = own ? m.ContainingType : null } })
            {
                var body = ViewOf(m, region.Root);
                From(syntax);
                Into(SpaceOf(m), m);
                int refused = Refusals;
                var takes = new List<string>();
                var passes = new List<string>();
                var with = new List<string>();
                foreach (var p in m.Parameters)
                    ShouldPredictTakes(p, takes, passes, with);
                if (Refusals > refused)
                    return;
                if (own)
                    with.Insert(0, "with " + ComponentName(region.Root));
                with.AddRange(region.Without.Select(under => "without " + ComponentName(under)));
                with.AddRange(Filters(m));
                // A class the method takes too is asked for already
                takes.AddRange(with.Distinct().Where(filter => !takes.Any(taken => filter.StartsWith("with ", StringComparison.Ordinal) && taken.StartsWith(filter.Substring(5) + " ", StringComparison.Ordinal))));
                string name = own ? ViewNameFor(m, region.Root) : PurrName(m), runs = own ? ViewNameFor(m, body) : Reference(m);
                if (own)
                    LowerFor(m, body);
                else
                    Reach(m);
                if (output.Length > 0)
                    output.Append('\n');
                Line(0, "predict " + Word(name) + "(" + string.Join(", ", takes) + ")");
                Line(0, "{");
                Line(1, "return " + Word(runs) + "(" + string.Join(", ", passes) + ");");
                Line(0, "}");
            }
        }

        // A parameter of the method's: what Purr hands the `predict`, and what that passes on
        void ShouldPredictTakes(IParameterSymbol p, List<string> takes, List<string> passes, List<string> with)
        {
            if (IsPurr(p.Type, "Entity"))
            {
                passes.Add("this");
                return;
            }
            if (IsIdentity(p.Type) && IsReferenceParameter(p)) // (the method uses it as an object, whatever it reads of it)
            {
                with.Add("with " + ComponentName(p.Type));
                passes.Add("this");
                return;
            }
            if (IsIdentity(p.Type))
                takes.Add(ComponentName(p.Type) + " " + p.Name);
            else if (BindingParameter(p, PredictMark) is string taken)
                takes.Add(taken);
            else
                return;
            passes.Add(p.Name);
            if (IsIdentity(p.Type) && HandedParameter(p) != null)
                passes.Add("this");
        }

        // ---- What it may be ----

        // Whether it is one that can be asked, saying why where it isn't
        bool ShouldPredictKept(MethodDeclarationSyntax syntax, IMethodSymbol m)
        {
            bool refuse(SyntaxNodeOrToken at, string why)
            {
                Report(at.GetLocation(), "PCS0620", why);
                return false;
            }
            string name = m.Name;
            if (Has(m, "ViewCall") || Has(m, "Worker")) // (said where those are: Identity.ViewCall, Identity.Workers)
                return false;
            foreach (var other in new[] { "Local", "Native", "Verified", "Tick", "Stage", "Before", "After" })
                if (m.GetAttributes().FirstOrDefault(a => IsAttributeNamed(a.AttributeClass, other)) is AttributeData marked)
                    return refuse(marked.ApplicationSyntaxReference?.GetSyntax() ?? syntax, $"[{other}] doesn't work on `{name}`, because it is [ShouldPredict]. Remove [{other}].");
            foreach (var owned in new[] { "WithOwnership", "WithoutOwnership" })
                if (m.GetAttributes().FirstOrDefault(a => IsAttributeNamed(a.AttributeClass, owned)) is AttributeData marked)
                    return refuse(marked.ApplicationSyntaxReference?.GetSyntax() ?? syntax, $"[{owned}] doesn't work on `{name}`, because it is [ShouldPredict]. "
                        + (owned == "WithOwnership" ? "Write `owner == player`." : "Write `owner != player`."));
            if (m.IsGenericMethod)
                return refuse(syntax.Identifier, $"`{name}` is [ShouldPredict], so it can't have type parameters. Write it with specific types.");
            if (IsTask(m.ReturnType, out _) || IsEnumerator(m.ReturnType) || m.IsAsync)
                return refuse(syntax.ReturnType, $"`{name}` is [ShouldPredict], so it can't wait. Return a `bool`.");
            if (m.ReturnType.SpecialType != SpecialType.System_Boolean || m.RefKind != RefKind.None)
                return refuse(syntax.ReturnType, $"`{name}` is [ShouldPredict], so it must return a `bool`. Return true to predict the object.");
            IParameterSymbol player = null;
            foreach (var p in m.Parameters)
            {
                var at = p.DeclaringSyntaxReferences[0].GetSyntax();
                string type = p.Type.ToDisplayString(SymbolDisplayFormat.MinimallyQualifiedFormat);
                if (p.RefKind is RefKind.Ref or RefKind.Out)
                    return refuse(at, $"`{p.Name}` can't be `{(p.RefKind == RefKind.Ref ? "ref" : "out")}`, because `{name}` is [ShouldPredict] and changes nothing. Write `{type} {p.Name}`.");
                if (Has(p, "Sender"))
                {
                    SenderMisplaced(p, PredictMark);
                    return false;
                }
                if (Has(p, "Local"))
                    return refuse(at, $"`{p.Name}` is [Local], which `{name}` can't read, because it is [ShouldPredict]. Take something the match keeps.");
                if (Implements(p.Type, "IInput") || IsPurr(p.Type, "Devices") || IsPurr(p.Type, "ViewTime") || IsPurr(p.Type, "Session"))
                    return refuse(at, $"`{name}` is [ShouldPredict], so it can't read `{type}`. Keep what it needs in a field of the object.");
                if (!IsPurr(p.Type, "PlayerID"))
                    continue;
                if (player != null)
                    return refuse(at, $"`{name}` is [ShouldPredict], so it only gets one player, the one this machine plays. Remove `{p.Name}`.");
                player = p;
            }
            if (player == null)
                return refuse(syntax.Identifier, $"`{name}` is [ShouldPredict], so it must take the player this machine plays. Add `PlayerID player`.");
            bool asked = !m.IsStatic || m.Parameters.Any(p => IsIdentity(p.Type) || IsComponent(p.Type))
                || Attributes(m, "With").Any(a => (a.AttributeClass.IsGenericType ? a.AttributeClass.TypeArguments[0] : a.ConstructorArguments.FirstOrDefault().Value) is INamedTypeSymbol t && IsComponent(t));
            return asked || refuse(syntax.Identifier, $"`{name}` is static and names no class, so it is asked of no object. Take one, like `Enemy enemy`.");
        }

        // ---- What it may do ----

        // The methods gone through already: one two of them call is said once
        readonly HashSet<IMethodSymbol> shouldPredictSeen = new HashSet<IMethodSymbol>(SymbolEqualityComparer.Default);

        // What the method does that isn't reading the match, itself or through what it calls, each said where it is done
        void ShouldPredictRules(IMethodSymbol asked)
        {
            if (!(Known(asked) is Facts first))
                return;
            var next = new Queue<Facts>();
            next.Enqueue(first);
            while (next.Count > 0)
            {
                var f = next.Dequeue();
                if (!shouldPredictSeen.Add(f.Method))
                    continue;
                int refused = Refusals;
                string why = SaysPredicted(f.Method) ? $"because `{f.Said}` is [ShouldPredict]" : $"because [ShouldPredict] `{asked.Name}` calls `{f.Said}`";
                var was = model;
                model = f.Model;
                try
                {
                    ShouldPredictReads(f, why);
                    ShouldPredictChanges(f, why);
                }
                finally
                {
                    model = was;
                }
                if (Refusals > refused)
                    continue;
                foreach (var run in Runs(f).ToList())
                    if (Known(run) is Facts called && called.Code != null)
                        next.Enqueue(called);
            }
        }

        void ShouldPredictSaid(SyntaxNode at, string why, string can, string hint, string id = "PCS0621")
        {
            Report(at, id, $"`{Brief(at)}` can't {can} here, {why}. {hint}");
            notHere.Add(at);
        }

        // What a [ShouldPredict] method can't read or do: that simulated code can't either is no second error of it (Report)
        readonly List<SyntaxNode> notHere = new List<SyntaxNode>();

        // What is said of code the simulation doesn't have, in a [ShouldPredict]: moving it to a [View] is no help there,
        // as the answer is the simulation's
        static string SaidWhereAsked(string id, string message)
        {
            int hint = message.LastIndexOf(". ", StringComparison.Ordinal);
            return hint < 0 || id == "PCS0621" || id == "PCS0622" || message.IndexOf("View", hint, StringComparison.Ordinal) < 0
                ? message : message.Substring(0, hint + 2) + "Keep what this method needs of it in a simulated field.";
        }

        bool NotHere(Location at) =>
            notHere.Count > 0 && notHere.Any(n => n.SyntaxTree == at.SourceTree && n.Span.Contains(at.SourceSpan));

        // This machine's own: its devices, its screen and what shows on it
        void ShouldPredictReads(Facts f, string why)
        {
            const string id = "PCS0622";
            const string camera = "Use `PlayerCamera.Of(player)` for the player's camera.", keep = "Read it in a [Simulate] method, and keep it in a field.";
            if (f.ReadsDevices && f.DevicesAt != null)
                ShouldPredictSaid(f.DevicesAt, why, "be read", keep, id);
            if (f.ReadsScreen && f.ScreenAt != null)
                ShouldPredictSaid(f.ScreenAt is BinaryExpressionSyntax || f.ScreenAt is PrefixUnaryExpressionSyntax || f.ScreenAt is ParenthesizedExpressionSyntax
                    ? f.ScreenAt.DescendantNodes().OfType<MemberAccessExpressionSyntax>().FirstOrDefault(m => f.Model.GetSymbolInfo(m).Symbol is IPropertySymbol { IsStatic: true }) ?? f.ScreenAt : f.ScreenAt, why, "be read",
                    f.ScreenAt.DescendantNodesAndSelf().Any(n => n is SimpleNameSyntax && f.Model.GetSymbolInfo(n).Symbol?.ContainingType?.Name == "Input") ? keep : camera, id);
            foreach (var name in Seen(f).OfType<IdentifierNameSyntax>().Where(n => n.Identifier.ValueText is "GetCamera3D" or "GetCamera2D").ToList())
            {
                SyntaxNode at = name;
                while (at.Parent is InvocationExpressionSyntax || at.Parent is MemberAccessExpressionSyntax)
                    at = at.Parent;
                if (!NotHere(at.GetLocation()))
                    ShouldPredictSaid(at, why, "be read", camera, id);
            }
            // A line that shows something. (The study's advice, to write a `View(...)` of it, is another method's: PCS0548.
            // What else it said of these lines is what is wrong with them: data the match can't keep.)
            bool inLines(LoweringDiagnostic d) => !d.IsHint && f.Out.Keys.Any(line => d.Location.SourceTree == line.SyntaxTree && line.Span.Contains(d.Location.SourceSpan));
            if (f.Out.Count > 0 && !diagnostics.Any(d => d.Id != "PCS0548" && inLines(d)))
            {
                Refusals -= diagnostics.RemoveAll(d => d.Id == "PCS0548" && inLines(d));
                foreach (var shown in f.Out.Keys.OrderBy(n => n.SpanStart))
                    ShouldPredictSaid(shown, why, "run", shown.DescendantNodesAndSelf().Any(n => f.Model.GetSymbolInfo(n).Symbol is IMethodSymbol { MethodKind: MethodKind.DelegateInvoke } or IMethodSymbol { Name: "EmitSignal" } or IEventSymbol)
                        ? "Do it in a [Simulate] method." : "Show things in a [View] method.");
            }
            foreach (var name in Seen(f).OfType<SimpleNameSyntax>().ToList())
            {
                var at = name.Parent is MemberAccessExpressionSyntax of && of.Name == name ? (ExpressionSyntax)of : name;
                if (!(f.Model.GetSymbolInfo(name).Symbol is ISymbol symbol) || !(symbol is IFieldSymbol || symbol is IPropertySymbol))
                    continue;
                if (symbol.Name is "isOwner" or "IsOwner" && IsIdentityBase(symbol.ContainingType))
                    ShouldPredictSaid(at, why, "be read", $"Write `{(at == name ? "" : ((MemberAccessExpressionSyntax)at).Expression + ".")}{(IsGodotHost ? "OwnerId" : "owner")} == player`.", id);
                else if (IsLocalMember(symbol) && !symbol.IsStatic && !IsInitialized(name))
                    Report(at, id, $"`{symbol.Name}` is [Local] and can't be read here, {why}. Read something the match keeps.");
            }
        }

        void ShouldPredictChanges(Facts f, string why)
        {
            const string change = "Change it in a [Simulate] method.", instead = "Do it in a [Simulate] method.";
            var said = new HashSet<SyntaxNode>();
            void refuse(SyntaxNode at, string can, string hint)
            {
                if (said.Add(at))
                    ShouldPredictSaid(at, why, can, hint);
            }
            void written(ExpressionSyntax place)
            {
                if (!IsScratch(place, f))
                    refuse(place, "change", change);
            }
            foreach (var place in Writes(f).ToList())
                written(place);
            foreach (var node in Seen(f).ToList())
            {
                if (node.Ancestors().Any(said.Contains))
                    continue;
                if (node is AwaitExpressionSyntax || node is YieldStatementSyntax)
                {
                    refuse(node, "wait", instead);
                    continue;
                }
                if (node is SimpleNameSyntax name && f.Model.GetSymbolInfo(name).Symbol is IPropertySymbol { IsStatic: true } rolled && IsRoll(rolled))
                {
                    refuse(name.Parent is MemberAccessExpressionSyntax of && of.Name == name ? of : name, "roll", "Roll in a [Simulate] method and keep the result in a field.");
                    continue;
                }
                if (!(node is InvocationExpressionSyntax call) || !(f.Model.GetSymbolInfo(call).Symbol is IMethodSymbol method))
                    continue;
                var original = (method.ReducedFrom ?? method).OriginalDefinition;
                var on = call.Expression is MemberAccessExpressionSyntax access ? access.Expression
                    : call.Expression is MemberBindingExpressionSyntax ? call.FirstAncestorOrSelf<ConditionalAccessExpressionSyntax>()?.Expression : null;
                if (IsRoll(original))
                    refuse(call, "roll", "Roll in a [Simulate] method and keep the result in a field.");
                else if (on != null && Changes(method, on, f.Model))
                    written(on);
                else if (Has(original, "ViewCall") || original.Name == "View" && (IsPurrApi(original) || IsIdentityBase(original.ContainingType)))
                    refuse(call, "run", "Show things in a [View] method.");
                else if (IsLog(original))
                    refuse(call, "run", "Log in a [Simulate] or a [View] method.");
                else if (Has(original, "Command") || CommandOf(original) != null)
                    refuse(call, "be sent", "Call it from a [Simulate] or a [View] method.");
                else if (Has(original, "Worker") || original.IsAsync || IsEnumerator(original.ReturnType))
                    refuse(call, "start", instead);
                else if (original.Name == "Parallel" && IsPurrApi(original) || original.ContainingType.Name == "Parallel" && IsPurrApi(original))
                    refuse(call, "run", "Use an ordinary loop.");
                else if (original.MethodKind == MethodKind.DelegateInvoke && f.Model.GetSymbolInfo(on ?? call.Expression).Symbol is IEventSymbol)
                    refuse(call, "run", instead);
                else if (IsMaking(original) || ApiOf(method) is Api.AddComponent or Api.AddComponentValue or Api.RemoveComponent or Api.GiveOwnership or Api.RemoveOwnership or Api.Send or Api.DestroyEntity or Api.DestroyObject
                    || original.DeclaringSyntaxReferences.Length == 0 && DoesSomething(call, original))
                    refuse(call, "run", instead);
            }
        }

        // A call of no code of the game's that is made for what it does: it gives nothing, or what it gives goes nowhere.
        // (What works on a list or a value of the code's own, as `Array.Sort(distances)`, is that code's own affair.)
        bool DoesSomething(InvocationExpressionSyntax call, IMethodSymbol method)
        {
            if (!method.ReturnsVoid && !(call.Parent is ExpressionStatementSyntax || call.Parent is ConditionalAccessExpressionSyntax { Parent: ExpressionStatementSyntax }))
                return method.Name is "Move" or "SimpleMove" or "MoveAndSlide" or "MoveAndCollide" or "StartCoroutine" or "Load" or "LoadAsync" or "EmitSignal";
            var of = method.ContainingType;
            if (of.TypeKind == TypeKind.Delegate)
                return false;
            return !(method.Name == "Assert" && of.Name == "Debug" || NamespaceUnder(of.ContainingNamespace, "System") && of.Name != "Console");
        }

        static bool IsLog(IMethodSymbol method) =>
            method.IsStatic && (method.ContainingType.Name == "Debug" && method.Name.StartsWith("Log", StringComparison.Ordinal) || method.ContainingType.Name == "Console" && method.Name.StartsWith("Write", StringComparison.Ordinal)
                || method.ContainingType.Name == "GD" && (method.Name.StartsWith("Print", StringComparison.Ordinal) || method.Name.StartsWith("Push", StringComparison.Ordinal)));

        // The match's own rolls. (A generator the code makes from a seed is its own.)
        static bool IsRoll(ISymbol symbol) =>
            symbol.IsStatic && symbol.ContainingType is INamedTypeSymbol of && (of.Name == "Random" && (IsUnity(of) || IsPurrApi(symbol))
                || of.Name == "GD" && symbol.Name.StartsWith("Rand", StringComparison.Ordinal) && symbol.Name != "RandFromSeed");

        // Whether a place the code writes is its own: a local or a parameter, or a value or a list in one. A local that is
        // a list of the match's (`var items = bag.items;`) is that list.
        bool IsScratch(ExpressionSyntax place, Facts f)
        {
            for (var e = Strip(place); ;)
            {
                switch (e)
                {
                    case ElementAccessExpressionSyntax element:
                        e = Strip(element.Expression);
                        continue;
                    case MemberAccessExpressionSyntax access when f.Model.GetSymbolInfo(access).Symbol is { IsStatic: false }:
                        if (!(f.Model.GetTypeInfo(access.Expression).Type is ITypeSymbol held) || !held.IsValueType && !IsDataClass(held) && !IsEngineValue(held))
                            return false;
                        e = Strip(access.Expression);
                        continue;
                    case IdentifierNameSyntax name:
                        switch (f.Model.GetSymbolInfo(name).Symbol)
                        {
                            case ILocalSymbol local: return !((IsShared(local.Type) || IsDataClass(local.Type) || IsEngineValue(local.Type)) && KeptElsewhere(local, f)); // (what a `ref` local names is asked beside it: Written)
                            // (a value's own method changes what it is called on, which its caller says: Changes)
                            case ISymbol { IsStatic: false } field when field is IFieldSymbol || field is IPropertySymbol:
                                return !IsIdentity(field.ContainingType) && !(IsIdentity(f.Method.ContainingType) && HasBase(f.Method.ContainingType, field.ContainingType)); // (`enabled`, which Unity's own base has)
                            case IParameterSymbol p: return p.RefKind != RefKind.Ref || !SaysPredicted(f.Method);
                            case IDiscardSymbol: return true;
                            default: return false;
                        }
                    case ThisExpressionSyntax: return !IsIdentity(f.Method.ContainingType);
                    case DeclarationExpressionSyntax: case BaseObjectCreationExpressionSyntax: case ArrayCreationExpressionSyntax: case ImplicitArrayCreationExpressionSyntax:
                        return true;
                    default:
                        return false;
                }
            }
        }

        // An object of the engine's that is no part of the scene: a query a method fills in (`ray.Exclude = mine;`)
        static bool IsEngineValue(ITypeSymbol type)
        {
            if (type.TypeKind != TypeKind.Class || type.DeclaringSyntaxReferences.Length > 0)
                return false;
            for (var at = type; at != null; at = at.BaseType)
                if (at.Name is "Node" or "Component" or "GameObject" || at.Name.StartsWith("Simulated", StringComparison.Ordinal))
                    return false;
            return true;
        }

        static bool HasBase(INamedTypeSymbol type, INamedTypeSymbol over)
        {
            for (var at = type; at != null; at = at.BaseType)
                if (Same(at.OriginalDefinition, over.OriginalDefinition))
                    return true;
            return false;
        }

        // Whether a local is ever given a list that is kept somewhere: a field's, an element's, a row's
        bool KeptElsewhere(ILocalSymbol local, Facts f)
        {
            if (!(local.DeclaringSyntaxReferences.FirstOrDefault()?.GetSyntax() is SyntaxNode declared))
                return false;
            if (declared is ForEachStatementSyntax || declared is SingleVariableDesignationSyntax)
                return true;
            bool kept(ExpressionSyntax value) => value != null && Strip(value) is ElementAccessExpressionSyntax || value != null && f.Model.GetSymbolInfo(Strip(value)).Symbol is IFieldSymbol or IPropertySymbol;
            return kept((declared as VariableDeclaratorSyntax)?.Initializer?.Value)
                || f.Code.Under<AssignmentExpressionSyntax>().Any(a => Same(f.Model.GetSymbolInfo(Strip(a.Left)).Symbol, local) && kept(a.Right));
        }
    }
}
