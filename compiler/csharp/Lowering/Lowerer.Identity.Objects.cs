// A GameObject or a Transform in the simulation's code is the entity it is of: a field (`public Transform muzzle;`),
// a local, a parameter, an element of a list. Its `transform` and `GetComponent<T>()` go the way a reference's do
// (Identity.References, Identity.Places); as a value it is an Entity, `null` the null entity.
//
// A field of an identity typed so is the simulation's state where a line of the simulation's names it, and Unity's
// own object, no part of the component, where only plain C# does: a MonoBehaviour that is no identity, a method the
// simulation never runs (`Start`, `Update`), and a shown line (Identity.Shown), which is plain C# too.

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
        // Unity's or Godot's objects that stand for an entity
        static bool IsEntityObject(ITypeSymbol type) =>
            type is INamedTypeSymbol named && (named.Name == "Transform" || named.Name == "GameObject") && NamespaceEquals(named.ContainingNamespace, "UnityEngine")
            || IsGodotEntityNode(type);

        static bool HoldsEntityObject(ITypeSymbol type) => type switch
        {
            IArrayTypeSymbol array => HoldsEntityObject(array.ElementType),
            // (...a collection of them: a list, a queue, a stack, a set, a dictionary with one as its key or its value, one
            // in another; Identity.Collections)
            INamedTypeSymbol named => IsEntityObject(named) || HeldInCollection(named),
            _ => false,
        };

        // The fields of identities typed GameObject or Transform (or a list or an array of them) that a line of the
        // simulation's names: the simulation's, each an Entity.
        readonly HashSet<ISymbol> objectFields = new HashSet<ISymbol>(SymbolEqualityComparer.Default);

        // Which of those fields are the simulation's. One is where a line names it that the simulation runs, that
        // asks more of it than Unity alone has (its tag, a component of Unity's), and that is no shown line with every
        // such field read as Unity's object. So a field only shown lines and plain methods name stays Unity's, as does
        // one the code only asks Unity's own of, where the line that can't be shown says so; and one the simulation
        // reads the place or the components of, compares, sets, keeps or passes on is the entity, in every line that
        // names it. So is one it turns off or on, or asks whether it is on, itself or through a local, a loop or a
        // method it is handed to (TurnedInUse): a turn in simulated code is always the match's, whatever the object is,
        // and one on this machine only is written in a View.
        void Objects()
        {
            // The fields there are to ask of, by how they are spelled: most assemblies have none, and in one that
            // has, only a name spelled as one of them is looked up
            var spelled = new HashSet<string>(StringComparer.Ordinal);
            foreach (var tree in GameTrees())
            {
                var m = ModelOf(tree);
                foreach (var declared in tree.Declared<ClassDeclarationSyntax>())
                {
                    if (!(m.GetDeclaredSymbol(declared) is INamedTypeSymbol type) || !IsIdentity(type))
                        continue;
                    // (...and the fields of a Rigidbody that is no own body, each a reference to another entity's: Unity.Physics.Kept;
                    // and of a Collider2D: Unity.Physics2D.Colliders)
                    // (...and a static that holds them, kept in the class's statics: Identity.Statics, `Keepable`)
                    foreach (var member in type.GetMembers())
                        if (!member.IsStatic && (member is IFieldSymbol held && (HoldsEntityObject(held.Type) || IsBodyReferenceField(held, held.Type) || HoldsKeptBodies(held.Type) && BufferOf(held) == null || IsColliderReferenceField(held))
                            || member is IPropertySymbol auto && IsAutoProperty(auto) && HoldsEntityObject(auto.Type))
                            || IsStaticCandidate(member) && HoldsEntityObject(StaticType(member)))
                            spelled.Add(member.Name);
                }
            }
            if (spelled.Count == 0)
                return;
            var named = new Dictionary<ISymbol, List<SimpleNameSyntax>>(SymbolEqualityComparer.Default);
            foreach (var tree in GameTrees(spelled))
            {
                var m = ModelOf(tree);
                foreach (var name in tree.All<SimpleNameSyntax>())
                {
                    if (!spelled.Contains(name.Identifier.ValueText))
                        continue;
                    var symbol = m.GetSymbolInfo(name).Symbol;
                    var type = symbol is IFieldSymbol field ? field.Type : symbol is IPropertySymbol property && IsAutoProperty(property) ? property.Type : null;
                    // ...and a collider, the entity whose shapes it is (Unity.Physics2D.Colliders)
                    if (type == null || symbol.IsStatic && !(IsStaticCandidate(symbol) && HoldsEntityObject(type)) || !IsIdentity(symbol.ContainingType)
                        || !HoldsEntityObject(type) && !IsBodyReferenceField(symbol, type) && !(HoldsKeptBodies(type) && BufferOf(symbol) == null) && !IsColliderReferenceField(symbol))
                        continue;
                    // Plain C# (a MonoBehaviour that is no identity, an editor's class) uses it as Unity's object
                    var inside = name.Ancestors().OfType<TypeDeclarationSyntax>().FirstOrDefault();
                    if (inside != null && m.GetDeclaredSymbol(inside) is INamedTypeSymbol owner && !IsIdentity(owner) && IsUnityOwn(owner))
                        continue;
                    if (!named.TryGetValue(symbol, out var at))
                        named[symbol] = at = new List<SimpleNameSyntax>();
                    at.Add(name);
                }
            }
            if (named.Count == 0)
                return;
            var reached = ReachedOnce();
            // Each method's lines sorted with no field yet the simulation's: all asked before any is added
            var sorted = new Dictionary<MethodDeclarationSyntax, Facts>();
            var simulations = named.Where(field => !prefabs.Contains(field.Key) && !IsCameraPlaceField(field.Key) && field.Value.Any(name => OnSimulationLine(name, reached, sorted))).Select(field => field.Key).ToList();
            bodyFields.UnionWith(simulations.Where(field => field is IFieldSymbol body && (IsKeptBody(body.Type) || HoldsKeptBodies(body.Type))));
            objectFields.UnionWith(simulations.Where(field => !bodyFields.Contains(field)));
            // What was a plain method with every such field Unity's is asked again with the entities known
            plainMethods.Clear();
        }

        // The methods the simulation's code can reach: the ones it runs, and every method those name, called or
        // taken as a value. More than the study follows (a shown line's calls are plain C#'s): the careful side,
        // as a method reached is one whose lines make a field the simulation's.
        HashSet<ISymbol> Reached()
        {
            DiscoverBehaviorTrees();
            DiscoverStateMachines();
            var reached = new HashSet<ISymbol>(SymbolEqualityComparer.Default);
            var todo = new Stack<MethodDeclarationSyntax>();
            // A method reached reaches what overrides it: the simulation runs an override where it runs the method it
            // replaces (a [Simulate] `Update` of the class above, a virtual helper called), and the override has no
            // mark of its own (Identity.Inherit). Only an assembly with overrides has any
            var overrides = new Dictionary<ISymbol, List<IMethodSymbol>>(SymbolEqualityComparer.Default);
            var declaredMethodNames = new HashSet<string>(StringComparer.Ordinal);
            var entryCandidates = new List<(SyntaxTree Tree, MethodDeclarationSyntax Syntax, bool Data)>();
            foreach (var tree in GameTrees())
            {
                CachedModel m = null;
                foreach (var syntax in tree.Declared<MethodDeclarationSyntax>())
                {
                    declaredMethodNames.Add(syntax.Identifier.ValueText);
                    if (syntax.Modifiers.Any(SyntaxKind.OverrideKeyword))
                    {
                        m ??= ModelOf(tree);
                        if (m.GetDeclaredSymbol(syntax) is IMethodSymbol over && over.OverriddenMethod is IMethodSymbol replaced)
                        {
                            var key = replaced.OriginalDefinition;
                            if (!overrides.TryGetValue(key, out var list))
                                overrides[key] = list = new List<IMethodSymbol>();
                            list.Add(over.OriginalDefinition);
                        }
                    }
                    bool data = syntax.Parent is StructDeclarationSyntax;
                    if (syntax.AttributeLists.Count > 0 || data)
                        entryCandidates.Add((tree, syntax, data));
                }
            }
            void reach(IMethodSymbol method)
            {
                method = (method.ReducedFrom ?? method).OriginalDefinition;
                if (!reached.Add(method))
                    return;
                // ...but nothing in a [ViewCall]'s, whose call is a `View(...)` (Identity.ViewCall)
                if (IsCalledView(method))
                    return;
                foreach (var declared in method.DeclaringSyntaxReferences)
                    if (declared.GetSyntax() is MethodDeclarationSyntax syntax && !IsShownTree(syntax.SyntaxTree))
                        todo.Push(syntax);
                if (overrides.TryGetValue(method, out var replacing))
                    foreach (var over in replacing)
                        reach(over);
                // ...and a closed hierarchy's method, every body its call can run (Lowerer.Values.Hierarchy.cs)
                foreach (var filling in FamilyFilling(method))
                    reach(filling);
            }
            foreach (var (tree, syntax, data) in entryCandidates)
            {
                var m = ModelOf(tree);
                if (m.GetDeclaredSymbol(syntax) is IMethodSymbol method && (data || Entries.Any(k => Has(method, k)) && !MovedToPlain(method)))
                    reach(method);
            }
            // ...and what the Inspector wires to a simulated script's UnityEvent, which its raise calls (Events.Inspector)
            foreach (var wired in WiredMethods())
                reach(wired);
            while (todo.Count > 0)
            {
                var syntax = todo.Pop();
                var m = ModelOf(syntax.SyntaxTree);
                IMethodSymbol caller = null;
                bool callerChecked = false;
                // ...but nothing in a `View(...)`'s lambda: what it runs is this machine's plain C# (Identity.View)
                Func<SyntaxNode, bool> simulated = n => !(n is InvocationExpressionSyntax view
                    && (view.Expression as SimpleNameSyntax ?? (view.Expression as MemberAccessExpressionSyntax)?.Name)?.Identifier.ValueText == "View"
                    && IsViewCall(view, m, out _));
                foreach (var node in syntax.DescendantNodes(simulated))
                {
                    if (node is SimpleNameSyntax name)
                    {
                        if (!declaredMethodNames.Contains(name.Identifier.ValueText))
                            continue;
                        if (m.GetSymbolInfo(name).Symbol is IMethodSymbol called && called.DeclaringSyntaxReferences.Length > 0)
                            reach(called);
                    }
                    else if (node is InvocationExpressionSyntax call)
                    {
                        var calleeName = (call.Expression as SimpleNameSyntax ?? (call.Expression as MemberAccessExpressionSyntax)?.Name)?.Identifier.ValueText;
                        // Run calls the leaves in this tree's initializer. Reset and unrun trees reach no leaves.
                        if (calleeName == "Run" && behaviorTrees.Count != 0 && call.Expression is MemberAccessExpressionSyntax on
                            && m.GetSymbolInfo(call).Symbol is IMethodSymbol run && IsBehaviorTreeType(run.ContainingType)
                            && BehaviorTreeOf(on.Expression, m) is BehaviorTreeInfo tree)
                            foreach (var leaf in tree.Leaves)
                                reach(leaf);
                        // ...and Run of a state machine, every state's methods
                        if (calleeName == "Run" && stateMachines.Count != 0 && call.Expression is MemberAccessExpressionSyntax smOn
                            && m.GetSymbolInfo(call).Symbol is IMethodSymbol smRun && IsStateMachineType(smRun.ContainingType)
                            && StateMachineOf(smOn.Expression, m) is StateMachineInfo machine)
                            foreach (var leaf in machine.Leaves)
                                reach(leaf);
                        if ((calleeName ?? (call.Expression as MemberBindingExpressionSyntax)?.Name.Identifier.ValueText) == "Send"
                            && m.GetSymbolInfo(call).Symbol is IMethodSymbol send && send.TypeArguments.Length == 1)
                        {
                            var payload = send.TypeArguments[0];
                            if (IsPurr(send.ContainingType, "Match"))
                                broadcasts.Add(payload);
                            else if (IsIdentityBase(send.ContainingType) || IsEntityType(send.ContainingType))
                                targetedSends.Add(payload);
                        }
                        // ...and the method of its own an `Invoke` or an `InvokeRepeating` names, by a constant, which the
                        // simulation runs later as the caller's code (Identity.Clock, InvokedLater)
                        if (calleeName is "Invoke" or "InvokeRepeating"
                            && m.GetSymbolInfo(call).Symbol is IMethodSymbol unity && IsUnity(unity.ContainingType) && unity.ContainingType.Name == "MonoBehaviour"
                            && (ReceiverOf(call) is not ExpressionSyntax receiver || Strip(receiver) is ThisExpressionSyntax))
                        {
                            if (!callerChecked)
                            {
                                callerChecked = true;
                                caller = m.GetDeclaredSymbol(syntax) as IMethodSymbol;
                            }
                            if (caller != null && IsIdentity(caller.ContainingType)
                                && InvokedMethod(m, caller.ContainingType, call, out _) is IMethodSymbol later)
                                reach(later);
                        }
                    }
                }
            }
            return reached;
        }

        // Whether a naming is on a line of the simulation's: in a method it can reach, and on no View's. What is
        // in no method (a property's code, a constructor) is counted, as nothing sorts it.
        bool OnSimulationLine(SimpleNameSyntax name, HashSet<ISymbol> reached, Dictionary<MethodDeclarationSyntax, Facts> sorted)
        {
            var syntax = name.Ancestors().OfType<MethodDeclarationSyntax>().FirstOrDefault();
            if (syntax == null)
                return true;
            var m = ModelOf(syntax.SyntaxTree);
            if (!(m.GetDeclaredSymbol(syntax) is IMethodSymbol method))
                return true;
            // Plain C#: a message of Unity's, a button's method
            if (!reached.Contains(method.OriginalDefinition))
                return false;
            var value = name.Parent is MemberAccessExpressionSyntax through && through.Name == name ? (ExpressionSyntax)through : name;
            // Turned, or asked whether it is on: the match's, but in this machine's own code
            if (!IsCalledView(method) && !Has(method, "View") && !Has(method, "Local") && !InViewLambda(name, m)
                && TurnedInUse(value, m, new HashSet<ISymbol>(SymbolEqualityComparer.Default)))
                return true;
            // What only Unity has an answer for is asked of Unity's object, whether or not the line can be shown
            if (UnitysUse(value, m))
                return false;
            if (method.IsStatic || !IsIdentity(method.ContainingType))
                return true;
            if (!sorted.TryGetValue(syntax, out var f))
            {
                f = new Facts { Method = method, Syntax = syntax, Model = m, Entry = Entries.Any(k => Has(method, k)), Identity = method.ContainingType, Deciding = true };
                Sort(f);
                sorted[syntax] = f;
            }
            // A line a View could be (`Deciding`: no PCS0548) names Unity's object, as it does once wrapped; one refused
            // for what it does to the simulation, or is handed of it (an entity set in a field), is the simulation's
            foreach (var at in name.AncestorsAndSelf())
                if (f.Out.TryGetValue(at, out var line))
                    return line.Refused;
            return true;
        }

        // Whether a GameObject (or a list or an array of them) is turned off or on where it is used, or asked whether it
        // is on: `panel.SetActive(false)`, `panels[i].activeSelf`, `foreach (var p in panels) p.SetActive(false)`,
        // `var p = panel; p.SetActive(false)`, `panels.ForEach(p => p.SetActive(false))`, and `Hide(panel)`, whose
        // method does it. `asked` holds the locals and parameters gone through, so one handed on to itself ends.
        bool TurnedInUse(ExpressionSyntax value, CachedModel m, HashSet<ISymbol> asked)
        {
            if (value.Parent is ParenthesizedExpressionSyntax || value.Parent is PostfixUnaryExpressionSyntax sure && sure.IsKind(SyntaxKind.SuppressNullableWarningExpression))
                return TurnedInUse((ExpressionSyntax)value.Parent, m, asked);
            if (AskedActive(Strip(value), m))
                return true;
            bool Any(ISymbol symbol)
            {
                if (symbol == null || !asked.Add(symbol))
                    return false;
                foreach (var declared in symbol.DeclaringSyntaxReferences)
                {
                    var at = declared.GetSyntax();
                    var within = at.Ancestors().OfType<MemberDeclarationSyntax>().FirstOrDefault();
                    if (within == null || IsShownTree(at.SyntaxTree))
                        continue;
                    var model = ModelOf(at.SyntaxTree);
                    foreach (var use in within.Under<IdentifierNameSyntax>())
                        if (use.Identifier.ValueText == symbol.Name && Same(model.GetSymbolInfo(use).Symbol, symbol) && !InViewLambda(use, model) && TurnedInUse(use, model, asked))
                            return true;
                }
                return false;
            }
            switch (value.Parent)
            {
                case ElementAccessExpressionSyntax element when element.Expression == value:
                    return TurnedInUse(element, m, asked);
                case CastExpressionSyntax cast:
                    return TurnedInUse(cast, m, asked);
                case ConditionalExpressionSyntax either when either.Condition != value:
                    return TurnedInUse(either, m, asked);
                case BinaryExpressionSyntax none when none.IsKind(SyntaxKind.CoalesceExpression):
                    return TurnedInUse(none, m, asked);
                case ForEachStatementSyntax loop when loop.Expression == value:
                    return Any(m.GetDeclaredSymbol(loop));
                case EqualsValueClauseSyntax set when set.Parent is VariableDeclaratorSyntax made:
                    return m.GetDeclaredSymbol(made) is ILocalSymbol local && Any(local);
                case AssignmentExpressionSyntax set when set.Right == value:
                    return m.GetSymbolInfo(Strip(set.Left)).Symbol is ILocalSymbol kept && Any(kept);
                case ArgumentSyntax argument when argument.Parent?.Parent is InvocationExpressionSyntax call && m.GetSymbolInfo(call).Symbol is IMethodSymbol handed:
                {
                    var called = (handed.ReducedFrom ?? handed).OriginalDefinition;
                    return !IsCalledView(called) && !Has(called, "View") && called.Parameters.FirstOrDefault(p => HandedValue(call, handed, p) == value) is IParameterSymbol of && Any(of);
                }
                // A method called on it: an extension's `this`, or a list's or a chain's, whose lambdas take its elements
                // and which may give one of them, or some
                case MemberAccessExpressionSyntax access when access.Expression == value && access.Parent is InvocationExpressionSyntax call && call.Expression == access
                    && m.GetSymbolInfo(call).Symbol is IMethodSymbol method:
                {
                    if (method.ReducedFrom != null && method.ReducedFrom.DeclaringSyntaxReferences.Length > 0)
                        return !IsCalledView(method) && Any(method.ReducedFrom.OriginalDefinition.Parameters[0]);
                    if (!HoldsEntityObject(m.GetTypeInfo(value).Type) || IsEntityObject(m.GetTypeInfo(value).Type))
                        return false;
                    return call.ArgumentList.Arguments.Select(a => a.Expression).OfType<LambdaExpressionSyntax>()
                            .Any(lambda => m.GetSymbolInfo(lambda).Symbol is IMethodSymbol takes && takes.Parameters.Any(p => IsEntityObject(p.Type) && Any(p)))
                        || HoldsEntityObject(m.GetTypeInfo(call).Type) && TurnedInUse(call, m, asked);
                }
            }
            return false;
        }

        // A value that is an entity to the simulation: a Transform, one of the fields above or what it holds, the
        // GameObject of an identity or of a Transform, a local made from one, and a local or a parameter the code
        // asks nothing of that only Unity has. Read by the lowering as the entity; no Unity object to a shown line.
        bool IsEntityValue(ExpressionSyntax e, CachedModel m)
        {
            if (e == null)
                return false;
            e = Strip(e);
            var type = m.GetTypeInfo(e).Type;
            if (!HoldsEntityObject(type))
                return false;
            // The object the code is in (`gameObject`, `transform`, or `this.` either): an entity only in an identity; a
            // plain MonoBehaviour's own is Unity's object (Identity.Views, SimulatedObject, asks the same)
            if (m.GetSymbolInfo(e).Symbol is IPropertySymbol own && (own.Name == "gameObject" || own.Name == "transform") && IsUnity(own.ContainingType)
                && (!(ReceiverOf(e) is ExpressionSyntax self) || self is ThisExpressionSyntax || self is BaseExpressionSyntax))
                return IsIdentity(m.GetEnclosingSymbol(e.SpanStart)?.ContainingType);
            if (IsEntityObject(type) && type.Name == "Transform")
                return true;
            switch (e)
            {
                case ElementAccessExpressionSyntax element:
                    return IsEntityValue(element.Expression, m);
                case ConditionalExpressionSyntax either:
                    return (IsNull(either.WhenTrue) || IsEntityValue(either.WhenTrue, m)) && (IsNull(either.WhenFalse) || IsEntityValue(either.WhenFalse, m));
                // `(GameObject)Instantiate(prefab)`, `Instantiate(prefab) as GameObject`
                case CastExpressionSyntax cast:
                    return IsEntityValue(cast.Expression, m);
                case BinaryExpressionSyntax b when b.IsKind(SyntaxKind.AsExpression):
                    return IsEntityValue(b.Left, m);
                // `target?.gameObject`, `held ?? target.gameObject` (Lowerer.Maybe.cs)
                case ConditionalAccessExpressionSyntax asked:
                    return IsEntityValue(LastAsked(asked).WhenNotNull, m);
                case BinaryExpressionSyntax b when b.IsKind(SyntaxKind.CoalesceExpression):
                    return IsEntityValue(b.Left, m) && (IsNull(b.Right) || IsEntityValue(b.Right, m));
                // What `Instantiate` makes from a prefab the simulation keeps (Identity.Prefabs) is a new entity
                case InvocationExpressionSyntax making when m.GetSymbolInfo(making).Symbol is IMethodSymbol makes && IsMaking(makes):
                    return TakesPrefab(making, makes) && making.ArgumentList.Arguments.Count > 0 && IsPrefabValue(making.ArgumentList.Arguments[0].Expression, m);
            }
            var symbol = m.GetSymbolInfo(e).Symbol;
            switch (symbol)
            {
                case IFieldSymbol _:
                    return objectFields.Contains(symbol) || TouchedObject(symbol); // A touch's `other` (Lowerer.Touches.cs)
                case IPropertySymbol property:
                    if (property.Name == "gameObject" && IsUnity(property.ContainingType))
                        return ReceiverOf(e) is ExpressionSyntax of ? IsIdentity(m.GetTypeInfo(of).Type) || IsKeptBody(m.GetTypeInfo(of).Type) || IsEntityValue(of, m) : true;
                    // ...and a property that hands such a field on (`Spots => spots`, Identity.Properties), and what a
                    // collection of entities has (`pair.Key`, `marks.Keys`): Identity.Collections
                    return objectFields.Contains(symbol) || HandedField(symbol) is IFieldSymbol handed && objectFields.Contains(handed) || TakenFromEntities(e, property, m);
                case ILocalSymbol local:
                    switch (local.DeclaringSyntaxReferences.FirstOrDefault()?.GetSyntax())
                    {
                        case ForEachStatementSyntax loop when loop.SyntaxTree == e.SyntaxTree:
                            return IsEntityValue(loop.Expression, m);
                        case VariableDeclaratorSyntax made when made.Initializer != null && !IsNull(made.Initializer.Value) && made.SyntaxTree == e.SyntaxTree:
                            return IsSimulated(made.Initializer.Value, m) || IsEntityValue(made.Initializer.Value, m)
                                || IsMadeCollection(made.Initializer.Value) && !AskedOfUnity(local); // (Identity.Collections)
                    }
                    return !AskedOfUnity(local);
                case IParameterSymbol parameter:
                    return !AskedOfUnity(parameter);
                case IMethodSymbol called when e is InvocationExpressionSyntax:
                    // What a search of a list of entities finds is one of them (Identity.Active.Handed)
                    if (FoundElement((InvocationExpressionSyntax)e, called, m))
                        return true;
                    // ...and what a chain's `Select` gives where its lambda gives an entity (Linq.Many)
                    if (SelectsEntities((InvocationExpressionSyntax)e, called, m))
                        return true;
                    // What a search by a tag finds is an entity (Identity.Tags), and by a name (Identity.Names)
                    if (SearchOf(called) == Search.FirstTagged || SearchOf(called) == Search.AllTagged || SearchOf(called) == Search.ByName)
                        return true;
                    // What a collection of entities gives (`free.Dequeue()`, `taken.Peek()`): Identity.Collections
                    if (TakenFromEntities(e, called, m))
                        return true;
                    // What a method of the simulation's gives
                    called = (called.ReducedFrom ?? called).OriginalDefinition;
                    if (called.DeclaringSyntaxReferences.Length == 0 || IsGenerated(called) || InShownPart(called))
                        return false;
                    return called.IsStatic ? !PlainMethod(called) : IsIdentity(called.ContainingType);
            }
            return false;
        }

        // Whether the code asks of a local or a parameter something only Unity has (`panel.SetActive(false)`,
        // `effect.GetComponent<ParticleSystem>()`), itself or what it holds: it is Unity's object then.
        readonly Dictionary<ISymbol, bool> askedOfUnity = new Dictionary<ISymbol, bool>(SymbolEqualityComparer.Default);

        bool AskedOfUnity(ISymbol symbol)
        {
            if (askedOfUnity.TryGetValue(symbol, out var known))
                return known;
            askedOfUnity[symbol] = false;
            var within = symbol.DeclaringSyntaxReferences.FirstOrDefault()?.GetSyntax().Ancestors().OfType<MemberDeclarationSyntax>().FirstOrDefault();
            if (within == null)
                return false;
            var m = ModelOf(within.SyntaxTree);
            bool turned = false, kept = false;
            foreach (var name in within.Under<IdentifierNameSyntax>())
                if (name.Identifier.ValueText == symbol.Name && Same(m.GetSymbolInfo(name).Symbol, symbol))
                {
                    kept |= KeptAmongEntities(name, m);
                    // A turn or a read of whether it is on is the entity's where the code keeps it among entities
                    // (`kept`, Identity.Collections) or where it is a parameter every call hands an entity
                    // (Identity.Active.Handed), and Unity's otherwise; anything else only Unity has is Unity's
                    if (AskedActive(name, m))
                        turned |= !HandedTurn(symbol, name, m);
                    else if (UnitysUse(name, m))
                        return askedOfUnity[symbol] = true;
                }
            return askedOfUnity[symbol] = turned && !kept;
        }

        bool UnitysUse(ExpressionSyntax value, CachedModel m)
        {
            switch (Up(value))
            {
                case MemberAccessExpressionSyntax access when Strip(access.Expression) == value:
                {
                    var member = m.GetSymbolInfo(access).Symbol;
                    return member is IMethodSymbol asked && AsksForUnity(asked) || OnlyUnitys(member);
                }
                // `panel?.SetActive(false)`
                case ConditionalAccessExpressionSyntax maybe when Strip(maybe.Expression) == value && First(maybe.WhenNotNull) is MemberBindingExpressionSyntax binding:
                {
                    var member = m.GetSymbolInfo(binding).Symbol;
                    return member is IMethodSymbol asked && AsksForUnity(asked) || OnlyUnitys(member);
                }
                case ElementAccessExpressionSyntax element when Strip(element.Expression) == value:
                    return UnitysUse(element, m);
                case ForEachStatementSyntax loop when Strip(loop.Expression) == value:
                    return m.GetDeclaredSymbol(loop) is ILocalSymbol each && AskedOfUnity(each);
            }
            return false;
        }

        // A Transform or a GameObject where a value is wanted: the entity, whether there is one where a condition is
        // wanted (`if (muzzle)`), and no entity for `null`. Null for anything else.
        string ObjectValue(ExpressionSyntax e)
        {
            var info = model.GetTypeInfo(e);
            if (IsNull(e) && IsEntityObject(info.ConvertedType))
                return "default";
            if (!IsEntityObject(info.Type) || e is ParenthesizedExpressionSyntax || e is AssignmentExpressionSyntax || e is ConditionalExpressionSyntax || e is CastExpressionSyntax
                || e is PostfixUnaryExpressionSyntax || e is AwaitExpressionSyntax || e is BinaryExpressionSyntax || model.GetSymbolInfo(e).Symbol is INamedTypeSymbol)
                return null;
            // A `foreach` over a transform goes through its children, which the simulation keeps no list of
            if (e.Parent is ForEachStatementSyntax over && over.Expression == e && info.Type.Name == "Transform")
                return TransformRefusal(e, "GetEnumerator");
            bool tested = info.ConvertedType?.SpecialType == SpecialType.System_Boolean;
            var symbol = model.GetSymbolInfo(e).Symbol;
            bool named = symbol is IPropertySymbol p && IsUnity(p.ContainingType) && (p.Name == "transform" || p.Name == "gameObject") || IsAbove(symbol)
                || symbol is ILocalSymbol alias && code != null && code.TransformAliases.Contains(alias);
            if (!named && !tested)
                return null;
            string entity = named ? EntityText(e) : Plain(e);
            return tested ? "(" + ObjectThere(e, entity, true) + ")" : entity;
        }

        // What Unity's GameObject has beside its entity, its Transform and its components: why the simulation has none.
        static readonly Dictionary<string, string> GameObjectRefused = new Dictionary<string, string>(StringComparer.Ordinal)
        {
            // (of an entity, the simulation's own: Identity.Active; these are the words for Unity's own object)
            ["SetActive"] = "can't change this object here, because it isn't simulated. Move the line into `View(() => ...)`",
            ["activeSelf"] = "isn't available here, because this object isn't simulated. Read it in a [View] method, or keep the state in a field (`public bool active;`)",
            ["activeInHierarchy"] = "isn't available here, because this object isn't simulated. Read it in a [View] method, or keep the state in a field (`public bool active;`)",
            ["name"] = "isn't available in simulated code. Keep the name in a field: `public string title;`",
            ["scene"] = "isn't available in simulated code. Read it in a [View] method",
            ["isStatic"] = "isn't available in simulated code, because it's an editor setting",
            ["hideFlags"] = "isn't available in simulated code, because it's an editor setting",
        };

        static bool OnlyUnitys(ISymbol member) =>
            member != null && (member.ContainingType?.Name == "GameObject" || member.ContainingType?.Name == "Object" && member.Name == "name") && IsUnity(member.ContainingType)
            && GameObjectRefused.ContainsKey(member.Name);

        // A member of a GameObject that is another entity's (`spawnPoint.SetActive(false)`); null for what lowers
        // elsewhere (`transform`, `gameObject`, GetComponent and the rest). Where it is asked of a field, the way
        // to have Unity's object is said too: a field only shown lines name.
        string GameObjectRefusal(ExpressionSyntax at, ISymbol member)
        {
            if (!OnlyUnitys(member))
                return null;
            string kept = ReceiverOf(at) is ExpressionSyntax of && model.GetSymbolInfo(Strip(of)).Symbol is ISymbol field && objectFields.Contains(field)
                ? $" `{field.Name}` is an entity here because other simulated lines use it as one. For Unity's own object, use a separate field that only View lines read."
                : "";
            return RefuseAt(at, "PCS0510", $"`{member.Name}` {GameObjectRefused[member.Name]}.{kept}");
        }
    }
}
