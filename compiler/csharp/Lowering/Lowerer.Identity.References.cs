// References: an identity the code holds that is not its own entity's. `public Enemy target;` is a field that names
// an entity (Purr's `Entity`), and so is a local, a parameter the code uses as one, an element of a list, a field of
// an event, what `x.GetComponent<T>()` gives for another entity and the row of a loop over FindAll<T>(). What the code
// reads through one is read through the World (`world.Get<Enemy>(target).health`; `Has` for a test against null;
// `GetPrevious` after `.Previous()`), and what it changes is changed in an Edit, a statement of its own:
// `world.Edit<Enemy>(target, enemy) { enemy.health -= damage; }`. An Edit whose block reads nothing through the World
// is what Purr puts off to the end of the system and so keeps on every thread, so the statements around a write fold
// into its block wherever the result is the same: the test that guards it, the writes beside it, and what they read
// of the same component; what they read of others is read before the block. A method no fold can keep on threads gets
// a hint that says why and what to write.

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
        // How the code holds an identity: its own entity's (a component it is handed), one it looked up, a query's
        // row, the row of a loop over FindAll, the component an Edit's block names, or a reference to another entity.
        enum Hold { Own, Lookup, Row, Found, Edited, Reference }

        sealed class Held
        {
            public Hold Kind;
            public INamedTypeSymbol Type;       // The component (null for a Transform)
            public INamedTypeSymbol Of;         // ...and what the C# has it in, where that is another's: a Weight a PurrRigidbody2D's mass is kept in
            public bool Transform;              // The entity's Transform, reached as `x.transform`
            public Bound Bound;                 // Own
            public ISymbol Variable;            // Lookup, Edited, Found; and a FindAll row the loop changes, a reference
            public ExpressionSyntax Entity;     // Reference: the C# that names the entity. Row: `row.field`
            public bool Previous;               // As the tick started: `.Previous()`
            public string Beside;               // Reference: what is changed is a Godot node's body or the like, by a method of `Type`: its Purr type
            public bool OfOwn;                  // Reference: of the code's own entity, a component beside one it looked up (WeightHeld2D)
        }

        // The query a loop over FindAll<T>() goes through: one for each identity a method loops over. One with a Tag
        // is of the entities that have a tag's component (Identity.Tags), and has no Type.
        sealed class FoundQuery
        {
            public INamedTypeSymbol Type;
            public string Tag;
            public string Name, Binding;
            public bool Read;                   // A loop reads the rows' own fields: the component is a binding
            public bool Inactive;               // It finds the objects that are off too (Identity.Active)
            public bool Named;                  // `Tag` is a name the code finds by, not a tag (Identity.Names)
            public bool Changed;                // This machine's code changes its rows' [Local] fields where they are: `mut`
        }

        sealed class FoundLoop
        {
            public FoundQuery Query;
            public bool Written;                // The loop changes its rows, which a query's are not: through the World
            public bool Read;                   // The loop reads its rows' own fields (through the World too, once Written)
            public bool Kept;                   // The loop waits: its entities are kept in a list as it starts, references from there on
            public bool Changed;                // ...or, in this machine's code, changes them where they are (LocalRows)
        }

        // Whether a method's FindAll rows are changed where they are: a view's or an [On<T>, Local]'s, this machine's code,
        // which changes only the rows' [Local] fields (what else it would change purrc refuses, as of a view's own), and
        // through a `mut` binding of the query, as local code changes a row's local fields with no Edit
        static bool LocalRows(Facts f) =>
            f.Entry && (Has(f.Method, "View") || Has(f.Method, "On") && Has(f.Method, "Local"));

        // An Edit being written: the statements of its block name the component, not the reference.
        sealed class Editing
        {
            public Held Of;
            public string Key, Name, Entity;
            public bool Reads;                  // Nothing in the block changes `Of`'s own component: it is of the one beside it
            public bool Hoist;

            public bool Several;                // More than one statement: a read of another place keeps its turn
            public bool Worked;                 // A value was worked out before it, in the row
            public HashSet<ISymbol> Locals;
            public readonly List<string> Hoists = new List<string>();
            public readonly Dictionary<string, string> Hoisted = new Dictionary<string, string>(StringComparer.Ordinal);
        }

        sealed class Captured
        {
            public int Depth;
            public string Text;
            public Location Here;
        }

        readonly List<Editing> editing = new List<Editing>();
        readonly Dictionary<IParameterSymbol, bool> referenceParameters = new Dictionary<IParameterSymbol, bool>(SymbolEqualityComparer.Default);
        List<Captured> capture;
        int editNames;
        bool working;

        CachedModel ModelFor(Facts f) => f?.Model ?? model;

        // ---- What an identity is, where code names one ----

        Held HeldOf(ExpressionSyntax e, Facts f)
        {
            if (e == null)
                return null;
            e = Strip(e);
            var m = ModelFor(f);
            // ...or Unity's Rigidbody, which is its package's Body, as an identity is its component (Unity.Physics.Kept)
            if (!(m.GetTypeInfo(e).Type is INamedTypeSymbol type) || !IsIdentity(type) && !IsKeptBody(type) && !IsPurrChunkViewer(type) && !IsPurrMeshCollider(type) || e is BaseObjectCreationExpressionSyntax)
                return null;
            // A prefab is no entity (Identity.Prefabs)
            if (prefabs.Count > 0 && IsPrefabValue(e, m))
                return null;
            // A field the class keeps its own body in is that body, as GetComponent<Rigidbody>() there would be
            if (f != null && !(e is InvocationExpressionSyntax) && f.Inline.TryGetValue(e, out var kept))
                return new Held { Kind = Hold.Own, Type = type, Bound = kept };
            switch (e)
            {
                case ThisExpressionSyntax _:
                    return f?.Self == null ? null : new Held { Kind = Hold.Own, Type = type, Bound = f.Self };
                case InvocationExpressionSyntax call:
                {
                    var api = ApiOf(m.GetSymbolInfo(call).Symbol as IMethodSymbol);
                    var receiver = ReceiverOf(call);
                    if (api == Api.GetComponent)
                    {
                        if (f != null && f.Inline.TryGetValue(call, out var inline))
                            return new Held { Kind = Hold.Own, Type = type, Bound = inline };
                        if (f != null && SelfEntity(receiver, f))
                            return new Held { Kind = Hold.Own, Type = type, Bound = f.Find(type) };
                        // Another object's Rigidbody is named by the call, which is none where that object has none
                        // that moves (Unity.Physics.Kept, OtherBody)
                        if (IsMovedBody(type))
                            return new Held { Kind = Hold.Reference, Type = type, Entity = call, Previous = PreviousOf(receiver, f) };
                        return new Held { Kind = Hold.Reference, Type = type, Entity = receiver, Previous = PreviousOf(receiver, f) };
                    }
                    // A component the code is handed (its own entity's, a row's) is this tick's: as the tick started,
                    // it is read through the World, by its entity, like any reference
                    if (api == Api.Previous && HeldOf(receiver, f) is Held now)
                        return now.Kind == Hold.Reference
                            ? new Held { Kind = Hold.Reference, Type = type, Variable = now.Variable, Entity = now.Entity, Previous = true }
                            : new Held { Kind = Hold.Reference, Type = type, Entity = receiver, Previous = true };
                    break;
                }
                case IdentifierNameSyntax id:
                {
                    var symbol = m.GetSymbolInfo(id).Symbol;
                    if (symbol is INamedTypeSymbol)
                        return null;
                    if (!(symbol is ILocalSymbol || symbol is IParameterSymbol))
                        break;
                    if (f != null)
                    {
                        if (f.Aliases.TryGetValue(symbol, out var bound))
                            return new Held { Kind = Hold.Own, Type = type, Bound = bound };
                        if (f.Lookups.ContainsKey(symbol))
                            return new Held { Kind = Hold.Lookup, Type = type, Variable = symbol };
                        if (f.Candidates.ContainsKey(symbol))
                            return new Held { Kind = Hold.Own, Type = type, Bound = f.Find(type) };
                        if (f.Found.TryGetValue(symbol, out var loop))
                            return new Held { Kind = loop.Written || loop.Kept ? Hold.Reference : Hold.Found, Type = type, Variable = symbol, Entity = e };
                        // (one that is a local of its own is what it was given: Identity.TestedNames)
                        if (f.Given.TryGetValue(symbol, out var given))
                            return new Held { Kind = Hold.Reference, Type = type, Entity = testedKept.ContainsKey(symbol) ? e : given, Previous = PreviousOf(given, f) };
                    }
                    // (A chain's lambda is handed an element: a reference like any other, Lowerer.Linq.cs)
                    if (symbol is IParameterSymbol p && p.ContainingSymbol is IMethodSymbol lambda && lambda.MethodKind == MethodKind.AnonymousFunction && !IsChainLambda(lambda, m))
                        return new Held { Kind = Hold.Edited, Type = type, Variable = symbol };
                    // `target.Previous() is Truck truck`, and `var seen = target.Previous();`, stay the reference as the tick started
                    if (symbol is ILocalSymbol && testedBefore.Contains(symbol))
                        return new Held { Kind = Hold.Reference, Type = type, Entity = e, Previous = true };
                    if (symbol is ILocalSymbol local && local.DeclaringSyntaxReferences.FirstOrDefault()?.GetSyntax() is VariableDeclaratorSyntax declarator
                        && declarator.Initializer != null && declarator.SyntaxTree == e.SyntaxTree && HeldOf(declarator.Initializer.Value, f) is Held from && from.Previous)
                        return new Held { Kind = Hold.Reference, Type = type, Entity = e, Previous = true };
                    // ...as the body `target.Previous().TryGetComponent(out PurrRigidbody body)` gives is
                    if (IsMovedBody(type) && symbol.DeclaringSyntaxReferences.FirstOrDefault()?.GetSyntax() is SingleVariableDesignationSyntax { Parent.Parent.Parent.Parent: InvocationExpressionSyntax tried }
                        && tried.SyntaxTree == e.SyntaxTree && ApiOf(m.GetSymbolInfo(tried).Symbol as IMethodSymbol) == Api.TryGetComponent && PreviousOf(ReceiverOf(tried), f))
                        return new Held { Kind = Hold.Reference, Type = type, Entity = e, Previous = true };
                    break;
                }
                case MemberAccessExpressionSyntax access:
                    if (m.GetSymbolInfo(access).Symbol is IFieldSymbol row && IsRow(row.ContainingType))
                        return new Held { Kind = Hold.Row, Type = type, Entity = access };
                    if (m.GetSymbolInfo(access).Symbol is INamedTypeSymbol)
                        return null;
                    break;
                // `All[i]` in a counted loop over a static list every instance adds itself to: the loop's row
                case ElementAccessExpressionSyntax element:
                    if (f != null && element.ArgumentList.Arguments.Count == 1 && m.GetSymbolInfo(Strip(element.ArgumentList.Arguments[0].Expression)).Symbol is ILocalSymbol counter
                        && f.Found.TryGetValue(counter, out var counted) && RegistryOf(element.Expression, m) != null)
                        return new Held { Kind = counted.Written ? Hold.Reference : Hold.Found, Type = type, Variable = counter, Entity = e };
                    break;
            }
            return new Held { Kind = Hold.Reference, Type = type, Entity = e };
        }

        // Whether what names an entity names it as the tick started: `target.Previous()`, and what is reached from it.
        bool PreviousOf(ExpressionSyntax e, Facts f)
        {
            for (e = e == null ? null : Strip(e); e != null;)
            {
                if (ModelFor(f).GetSymbolInfo(e).Symbol is IPropertySymbol p && IsUnity(p.ContainingType) && (p.Name == "gameObject" || p.Name == "transform"))
                {
                    e = ReceiverOf(e) is ExpressionSyntax of ? Strip(of) : null;
                    continue;
                }
                return HeldOf(e, f)?.Previous ?? false;
            }
            return false;
        }

        // `x.transform` of another entity: its Transform, read and changed through the World like its other components.
        Held TransformOf(ExpressionSyntax e, Facts f)
        {
            if (e == null)
                return null;
            e = Strip(e);
            // The player's camera's is no entity's: the input says where it is (Identity.Screen)
            if (OfPlayersCamera(e, null, ModelFor(f)))
                return null;
            // What is above an entity is an entity, named by the expression itself (`transform.parent`)
            if (IsAbove(ModelFor(f).GetSymbolInfo(e).Symbol))
                return new Held { Kind = Hold.Reference, Transform = true, Entity = e, Previous = PreviousOf(ReceiverOf(e), f) };
            if (!(ModelFor(f).GetSymbolInfo(e).Symbol is IPropertySymbol p) || p.Name != "transform" || !IsUnity(p.ContainingType))
            {
                // A Transform the code keeps (a field, a local, a parameter, an element, what a call gives) is the
                // entity it is of (Identity.Objects)
                var kept = ModelFor(f).GetTypeInfo(e).Type;
                if (IsEntityObject(kept) && kept.Name == "Transform" && !IsNull(e) && !(ModelFor(f).GetSymbolInfo(e).Symbol is INamedTypeSymbol) && !(f != null && IsSelfTransform(e, f))
                    && !IsPrefabValue(e, ModelFor(f)))
                    return new Held { Kind = Hold.Reference, Transform = true, Entity = e };
                return null;
            }
            var of = ReceiverOf(e);
            if (of == null || f != null && SelfEntity(of, f))
                return null;
            return new Held { Kind = Hold.Reference, Transform = true, Entity = of, Previous = PreviousOf(of, f) };
        }

        // The component `a.b` is a field of, where that is an identity's or another entity's Transform.
        Held Through(ExpressionSyntax access, Facts f)
        {
            var symbol = ModelFor(f).GetSymbolInfo(access).Symbol;
            var on = ReceiverOf(access);
            // (an event the simulation's code subscribes to is a list of the component's: Identity.Events)
            if (!(symbol is IFieldSymbol || symbol is IPropertySymbol || IsSubscribed(symbol)) || symbol.IsStatic)
                return null;
            if (IsIdentity(symbol.ContainingType))
                return Rebase(HeldOf(on, f), symbol.ContainingType, f) ?? HeldOf(on, f);
            if (IsUnity(symbol.ContainingType) && symbol.ContainingType.Name == "Transform")
                return TransformOf(on, f);
            // A Rigidbody's member is its Body's (Unity.Physics.Kept); a PurrChunkViewer's is its Chunks.Viewer's
            if (IsKeptBody(symbol.ContainingType) || IsPurrChunkViewer(symbol.ContainingType) || IsPurrMeshCollider(symbol.ContainingType))
                return HeldOf(on, f);
            // ...and a CharacterController's `enabled`, which Unity's is its Collider's (Unity.Controller)
            if (IsControllerEnabled(symbol, on, ModelFor(f)))
                return HeldOf(on, f);
            return null;
        }

        // The component `a.b` is kept in, where that is one beside what `a` names: a CharacterController's size is its
        // entity's capsule's and its `rewind` the body's (Unity.Controller), a Rigidbody2D's mass the Weight's
        // (Unity.Physics2D.Weight), a Rigidbody's constraints the BodySettings' (Unity.Physics.Beside). A set of one is an
        // Edit of that component, and a read of one is a read of it: what an Edit's block names, and what may be another
        // name of the entity it changes, is asked of this as well as of what `a` names. Null for any other member
        Held KeptBeside(ExpressionSyntax e)
        {
            if (code == null || !(e is MemberAccessExpressionSyntax || e is MemberBindingExpressionSyntax))
                return null;
            var member = model.GetSymbolInfo(e).Symbol;
            var type = ControllerBeside(member) ?? (IsWeight2D(member) ? BodyWeight2D : IsRigidbodyLock(member) ? BodySettings : null);
            if (type == null || !(HeldOf(ReceiverOf(e), code) is Held of))
                return null;
            // One the method is handed has its component handed beside it; any other's is reached through the World
            return of.Kind is Hold.Reference or Hold.Lookup || of.Kind == Hold.Own && of.Bound == null ? BesideBody(of, type)
                : new Held { Kind = of.Kind, Type = type, Of = of.Type, Variable = of.Variable, Entity = of.Entity };
        }

        // What an expression names of an entity: the component, and the one a member of it is kept in
        IEnumerable<Held> NamedIn(ExpressionSyntax e)
        {
            if (HeldOf(e, code) is Held held)
                yield return held;
            if (KeptBeside(e) is Held beside)
                yield return beside;
        }

        // A parameter of an identity's type is the component the caller holds (its fields are read and written where
        // they are, the fast way) while the code uses nothing else of it. Tested against null, compared, kept, passed
        // on as an entity, or asked for its entity, its transform or another component, it is a reference: an Entity.
        // A [Command]'s is what the caller sends, a reference; a [Simulate], [On<T>] or [View] is handed its own entity's.
        bool IsReferenceParameter(IParameterSymbol p)
        {
            if (p == null || !IsIdentity(p.Type))
                return false;
            p = p.OriginalDefinition;
            // A prefab is a value the caller hands over, no component of an entity's (Identity.Prefabs)
            if (prefabs.Contains(p))
                return true;
            // ...and a method of an interface hands each class's the entity, which each reads as it does (Identity.Interfaces)
            if (p.ContainingSymbol is IMethodSymbol of && IsSimulatedInterface(of.ContainingType))
                return true;
            if (referenceParameters.TryGetValue(p, out var known))
                return known;
            // While it's worked out: a method that hands the parameter to itself asks nothing new of it
            referenceParameters[p] = false;
            // ...and a closed hierarchy's slot and its bodies are handed one thing: the entity where any uses it as one
            // (Lowerer.Values.Hierarchy.cs)
            if (FamilyParameters(p) is List<IParameterSymbol> together)
            {
                foreach (var q in together)
                    referenceParameters[q] = false;
                bool any = together.Any(UsedAsEntity);
                foreach (var q in together)
                    referenceParameters[q] = any;
                return any;
            }
            return referenceParameters[p] = UsedAsEntity(p);
        }

        bool UsedAsEntity(IParameterSymbol p)
        {
            if (!(p.ContainingSymbol is IMethodSymbol method) || method.MethodKind != MethodKind.Ordinary)
                return false;
            if (Entries.Any(k => Has(method, k)))
                return Has(method, "Command") && !method.IsStatic;
            // A coroutine's, or an async method's, is a reference whatever it does: a task is handed no component but
            // its own entity's (purrc: it gets each again as it goes on, so a copy of another's would miss changes)
            if (IsWaiting(method))
                return true;
            var syntax = method.DeclaringSyntaxReferences.Select(r => r.GetSyntax()).OfType<MethodDeclarationSyntax>().FirstOrDefault(s => s.Body != null || s.ExpressionBody != null);
            if (syntax == null)
                return false;
            var m = ModelOf(syntax);
            foreach (var id in syntax.Under<IdentifierNameSyntax>())
            {
                if (id.Identifier.ValueText != p.Name || !Same(m.GetSymbolInfo(id).Symbol, p))
                    continue;
                SyntaxNode at = id;
                while (at.Parent is ParenthesizedExpressionSyntax || at.Parent is PostfixUnaryExpressionSyntax u && u.IsKind(SyntaxKind.SuppressNullableWarningExpression))
                    at = at.Parent;
                switch (at.Parent)
                {
                    case MemberAccessExpressionSyntax access when access.Expression == at:
                    {
                        var member = m.GetSymbolInfo(access).Symbol;
                        if ((member is IFieldSymbol || member is IPropertySymbol) && !member.IsStatic && IsIdentity(member.ContainingType))
                            continue;
                        if (member is IMethodSymbol called && !called.IsStatic && called.MethodKind == MethodKind.Ordinary && IsIdentity(called.ContainingType) && !Entries.Any(k => Has(called, k)))
                            continue;
                        return true;
                    }
                    case ArgumentSyntax argument when argument.Parent?.Parent is InvocationExpressionSyntax call && m.GetSymbolInfo(call).Symbol is IMethodSymbol target:
                    {
                        var original = (target.ReducedFrom ?? target).OriginalDefinition;
                        var parameter = ParameterOf(argument, target);
                        var declared = parameter == null ? null : original.Parameters.FirstOrDefault(q => q.Name == parameter.Name);
                        if (declared != null && original.DeclaringSyntaxReferences.Length > 0 && IsIdentity(declared.Type) && !IsReferenceParameter(declared))
                            continue;
                        return true;
                    }
                }
                return true;
            }
            return false;
        }

        // ---- What the code asks of the World through references: studied before anything is written ----

        // What the lines after a Spawn set of the new entity is set where the entity is made (Identity.Entities):
        // found here, so the study takes none of it for a change through a reference.
        void Makes(Facts f)
        {
            var saved = model;
            model = f.Model;
            foreach (var node in f.Code.DescendantNodes())
            {
                var list = node is BlockSyntax block ? block.Statements : node is SwitchSectionSyntax section ? section.Statements : default;
                for (int i = 0; i < list.Count; i++)
                {
                    int count = SpawnSets(list, i, out var spawn, out _, out var sets, out _, out var skipped);
                    if (count == 0 || sets == null)
                        continue;
                    // (what a set sets, a call taken as its sets, a test of the new object: Identity.Entities, SpawnSets)
                    f.SetInSpawn.UnionWith(skipped);
                    NoteMadeCalls(skipped);
                    bool unitys = (model.GetSymbolInfo(spawn).Symbol as IMethodSymbol)?.Name == "Instantiate";
                    foreach (var set in sets)
                    {
                        // ...and noted for the made object's own `Awake`, which reads it (WokenWithValues)
                        if (unitys && set.Component != null && set.Symbol != null && !setWhereMade.ContainsKey(set.Symbol))
                            setWhereMade[set.Symbol] = set.At;
                    }
                }
            }
            model = saved;
        }

        void References(Facts f)
        {
            var m = f.Model;
            foreach (var node in Seen(f).OfType<ExpressionSyntax>())
            {
                if (f.SetInSpawn.Count > 0 && node.AncestorsAndSelf().Any(f.SetInSpawn.Contains))
                    continue;
                // Through an interface classes of the simulation implement: whether the entity is one, its property (Identity.Interfaces)
                if (InterfaceAsks(node, f))
                    f.World = Max(f.World, Access.Read);
                // Whether the object a kept Transform, GameObject or collider names is there still (Identity.Hierarchy)
                if (AsksThere(node, f))
                    f.World = Max(f.World, Access.Read);
                switch (node)
                {
                    case MemberAccessExpressionSyntax access:
                        if (IsGodotAlive(access) && HeldOf(access.Expression, f)?.Kind == Hold.Reference)
                            f.World = Max(f.World, Access.Read);
                        if (Through(access, f) is Held of)
                        {
                            if (of.Kind == Hold.Reference)
                                f.World = Max(f.World, Access.Read);
                            else if (of.Kind == Hold.Found && of.Variable != null)
                                f.Found[of.Variable].Read = true;
                        }
                        // A property a class under overrides, read of a row: which class is asked (Identity.Inherit)
                        if (OpenPropertyRead(access, f))
                            f.World = Max(f.World, Access.Read);
                        break;
                    // The code's own `transform` or `gameObject` compared is its entity
                    case BinaryExpressionSyntax same when (same.IsKind(SyntaxKind.EqualsExpression) || same.IsKind(SyntaxKind.NotEqualsExpression))
                        && (IsSelfTransform(same.Left, f) || IsSelfTransform(same.Right, f) || IsSelfGameObject(same.Left, f) || IsSelfGameObject(same.Right, f)):
                        f.Entity = true;
                        break;
                    case BinaryExpressionSyntax b when (b.IsKind(SyntaxKind.EqualsExpression) || b.IsKind(SyntaxKind.NotEqualsExpression)) && IsNull(b.Left) != IsNull(b.Right):
                        if (HeldOf(IsNull(b.Right) ? b.Left : b.Right, f)?.Kind == Hold.Reference)
                            f.World = Max(f.World, Access.Read);
                        break;
                    // ...and `target is Harvester h` of any entity's, which the World is asked (Identity.Inherit)
                    case IsPatternExpressionSyntax pattern:
                        if (HeldOf(pattern.Expression, f)?.Kind == Hold.Reference || TestsClass(pattern, f))
                            f.World = Max(f.World, Access.Read);
                        break;
                    case BinaryExpressionSyntax tested when tested.IsKind(SyntaxKind.IsExpression):
                        if (TestsClass(tested, f))
                            f.World = Max(f.World, Access.Read);
                        break;
                    // (...and what a `?.` gives that is a reference too, where it is tested: NamedAfter)
                    case ConditionalAccessExpressionSyntax conditional:
                        if (HeldOf(conditional.Expression, f)?.Kind == Hold.Reference || HeldOf(conditional, f) != null)
                            f.World = Max(f.World, Access.Read);
                        break;
                    // `found?.hp`, where `found` is a row of a FindAll: the row is read
                    case MemberBindingExpressionSyntax binding:
                        if (m.GetSymbolInfo(binding).Symbol is ISymbol bound && (bound is IFieldSymbol || bound is IPropertySymbol) && !bound.IsStatic && IsIdentity(bound.ContainingType)
                            && HeldOf(ReceiverOf(binding), f) is Held row && row.Kind == Hold.Found && row.Variable != null)
                            f.Found[row.Variable].Read = true;
                        // `muzzle?.position`: another entity's Transform, through the World
                        if (m.GetSymbolInfo(binding).Symbol is IPropertySymbol placed && IsUnity(placed.ContainingType) && placed.ContainingType.Name == "Transform"
                            && TransformOf(ReceiverOf(binding), f) != null)
                            f.World = Max(f.World, Access.Read);
                        break;
                    // `target ?? other`, `target ??= other;`: whether the reference names an entity is asked of the World
                    case BinaryExpressionSyntax either when either.IsKind(SyntaxKind.CoalesceExpression):
                        if (HeldOf(either.Left, f)?.Kind == Hold.Reference)
                            f.World = Max(f.World, Access.Read);
                        break;
                    case AssignmentExpressionSyntax filled when filled.IsKind(SyntaxKind.CoalesceAssignmentExpression):
                        if (HeldOf(filled.Left, f)?.Kind == Hold.Reference)
                            f.World = Max(f.World, Access.Read);
                        break;
                    case InvocationExpressionSyntax call:
                    {
                        var method = m.GetSymbolInfo(call).Symbol as IMethodSymbol;
                        var api = ApiOf(method);
                        if ((api == Api.TryGetComponent || api == Api.HasComponent || api == Api.GetComponent) && !SelfEntity(ReceiverOf(call), f)
                            && (api != Api.GetComponent || !IsIdentity(method.TypeArguments[0]) && !IsIdentityBase(method.TypeArguments[0]) && !IsKeptAlone(method.TypeArguments[0]) && !IsSimulatedInterface(method.TypeArguments[0])))
                            f.World = Max(f.World, Access.Read);
                        // `this.Previous()`: the code's own entity, asked of the World
                        if (api == Api.Previous && HeldOf(ReceiverOf(call), f) is Held now && (now.Kind == Hold.Own || now.Kind == Hold.Lookup))
                            f.Entity = true;
                        break;
                    }
                }
                // The code's own `transform` or `gameObject` as a value (passed on, kept, compared) is its entity
                if ((IsSelfTransform(node, f) || IsSelfGameObject(node, f)) && !(node is ParenthesizedExpressionSyntax)
                    && !(node.Parent is MemberAccessExpressionSyntax reached && (reached.Expression == node || reached.Name == node))
                    && !(node.Parent is ForEachStatementSyntax)
                    && !(node.Parent is EqualsValueClauseSyntax && node.Parent.Parent is VariableDeclaratorSyntax declared && m.GetDeclaredSymbol(declared) is ILocalSymbol aliased && f.TransformAliases.Contains(aliased))
                    && !(m.GetSymbolInfo(node).Symbol is ILocalSymbol))
                    f.Entity = true;
                if (node is ParenthesizedExpressionSyntax || !(HeldOf(node, f) is Held held))
                    continue;
                // As a condition (`if (target)`), a reference is a test of the World; an identity of the code's own
                // entity used as a value (kept, compared, passed on as an entity) is the entity
                if (m.GetTypeInfo(node).ConvertedType?.SpecialType == SpecialType.System_Boolean)
                {
                    if (held.Kind == Hold.Reference)
                        f.World = Max(f.World, Access.Read);
                }
                else if ((held.Kind == Hold.Own || held.Kind == Hold.Lookup) && AsValue(node, f))
                {
                    f.Entity = true;
                }
            }
        }

        // Whether an identity is used as a value: the entity, where a member access, a call's component parameter and
        // a test against null use the component.
        bool AsValue(ExpressionSyntax e, Facts f)
        {
            var m = f.Model;
            SyntaxNode at = e;
            while (at.Parent is ParenthesizedExpressionSyntax || at.Parent is PostfixUnaryExpressionSyntax u && u.IsKind(SyntaxKind.SuppressNullableWarningExpression))
                at = at.Parent;
            switch (at.Parent)
            {
                case MemberAccessExpressionSyntax access when access.Expression == at:
                case ConditionalAccessExpressionSyntax conditional when conditional.Expression == at:
                case IsPatternExpressionSyntax _:
                case ExpressionStatementSyntax _:
                    return false;
                // `Hero Me => this;` gives the entity; `void Look() => GetComponent<Hero>();` gives nothing
                case ArrowExpressionClauseSyntax arrow:
                    return arrow.Parent is PropertyDeclarationSyntax || !(m.GetDeclaredSymbol(arrow.Parent) is IMethodSymbol { ReturnsVoid: true });
                case BinaryExpressionSyntax b when (b.IsKind(SyntaxKind.EqualsExpression) || b.IsKind(SyntaxKind.NotEqualsExpression)) && (IsNull(b.Left) || IsNull(b.Right)):
                    return false;
                case EqualsValueClauseSyntax value when value.Parent is VariableDeclaratorSyntax declarator && m.GetDeclaredSymbol(declarator) is ILocalSymbol local
                    && (f.Aliases.ContainsKey(local) || f.Candidates.ContainsKey(local) || f.Lookups.ContainsKey(local)):
                    return false;
                case ArgumentSyntax argument when argument.Parent?.Parent is InvocationExpressionSyntax call && m.GetSymbolInfo(call).Symbol is IMethodSymbol target:
                {
                    if (ApiOf(target) == Api.DestroyObject)
                        return false;
                    var original = (target.ReducedFrom ?? target).OriginalDefinition;
                    var parameter = ParameterOf(argument, target);
                    var declared = parameter == null ? null : original.Parameters.FirstOrDefault(q => q.Name == parameter.Name);
                    if (declared != null && original.DeclaringSyntaxReferences.Length > 0 && !IsGenerated(original) && IsIdentity(declared.Type))
                        return IsReferenceParameter(declared);
                    return true;
                }
            }
            return true;
        }

        // A component the code doesn't hold, read or changed by a method it calls: a reference's goes through the
        // World, and the row of a FindAll loop that is changed is a reference from then on.
        bool Reached(Facts f, Held held, Access use)
        {
            bool changed = false;
            if (held.Kind == Hold.Found && held.Variable != null && f.Found.TryGetValue(held.Variable, out var loop))
            {
                if (use != Access.Write)
                {
                    changed = !loop.Read;
                    loop.Read = true;
                    return changed;
                }
                if (LocalRows(f))
                {
                    changed = !loop.Changed || !loop.Read;
                    loop.Changed = loop.Read = true;
                    return changed;
                }
                loop.Written = true;
                changed = true;
                held = new Held { Kind = Hold.Reference, Type = held.Type, Variable = held.Variable, Entity = held.Entity };
            }
            if (held.Kind != Hold.Reference)
                return changed;
            changed |= Raise(ref f.World, use);
            if (use == Access.Write && !held.Transform)
                changed |= f.Edited.Add(held.Type);
            return changed;
        }

        bool DestroysOwn(Facts f, ExpressionSyntax target)
        {
            target = Strip(target);
            if (f.Model.GetSymbolInfo(target).Symbol is IPropertySymbol p && p.Name == "gameObject" && IsUnity(p.ContainingType))
                return SelfEntity(ReceiverOf(target), f);
            // A GameObject the code keeps (a parameter, a field, a local) names its entity itself
            if (IsEntityObject(f.Model.GetTypeInfo(target).Type))
                return false;
            var held = HeldOf(target, f);
            return held == null || held.Kind == Hold.Own || held.Kind == Hold.Lookup;
        }

        // `foreach (var enemy in FindAll<Enemy>())`, with `.Indexed()` and `.Parallel()`: the call, or null.
        InvocationExpressionSyntax FoundSource(ExpressionSyntax source, CachedModel m, out bool parallel, out bool indexed)
        {
            parallel = indexed = false;
            for (source = Strip(source); source is InvocationExpressionSyntax call; source = Strip(((MemberAccessExpressionSyntax)call.Expression).Expression))
            {
                if (!(m.GetSymbolInfo(call).Symbol is IMethodSymbol method))
                    return null;
                // Unity's own for every object of a type is the same loop (Identity.Tags)
                if (ApiOf(method) == Api.FindAll || SearchOf(method) == Search.All && !IsBodySearch(method))
                    return call;
                if (!IsPurr(method.ContainingType, "Found") || !(call.Expression is MemberAccessExpressionSyntax))
                    return null;
                parallel |= method.Name == "Parallel";
                indexed |= method.Name == "Indexed";
            }
            return null;
        }

        // The identity whose entities a loop's source goes through: `FindAll<Enemy>()`, or a static list every Enemy
        // adds itself to (Identity.Statics). Null where the source is neither.
        INamedTypeSymbol FoundType(ExpressionSyntax source, CachedModel m)
        {
            var call = FoundSource(source, m, out _, out _);
            if (call != null)
                return (m.GetSymbolInfo(call).Symbol as IMethodSymbol)?.TypeArguments[0] is INamedTypeSymbol asked && (IsIdentity(asked) || asked.IsValueType && IsComponent(asked)) ? asked : null;
            return RegistryOf(source, m)?.Of;
        }

        void LearnLoop(Facts f, ForEachStatementSyntax loop)
        {
            // A loop over a chain of FindAll's (`foreach (var e in FindAll<Enemy>().Where(...))`): Lowerer.Linq.cs
            var chained = ChainOf(loop.Expression, f.Model);
            if (!(FoundType(chained != null && chained.End == null ? chained.Source : loop.Expression, f.Model) is INamedTypeSymbol type) || !(f.Model.GetDeclaredSymbol(loop) is ILocalSymbol variable))
                return;
            // A loop that waits (a `yield` or an `await` in its body) goes over the entities as they were when it
            // started, which is what Unity's loop over the array `FindObjectsOfType` handed it does: they are kept in
            // a list, and each is a reference from there on (`KeptLoop`). A sorted chain and one made into a list are
            // a list already.
            bool kept = WaitsInside(loop.Statement)
                && (chained == null || chained.End == null && !chained.Steps.Any(step => IsOrder(StepName(step, f.Model))));
            var found = new FoundLoop { Query = QueryOf(f, type, null, SourceFindsInactive(chained != null && chained.End == null ? chained.Source : loop.Expression, f.Model)), Written = RowsWritten(f, loop.Statement, variable, null), Kept = kept };
            if (found.Written && !kept && LocalRows(f))
            {
                found.Written = false;
                found.Changed = found.Read = true;
            }
            // A component struct's row is its value, read wherever the loop names it (C# gives no way to change it)
            if (type.IsValueType)
                found.Read = loop.Statement.DescendantNodesAndSelf().OfType<IdentifierNameSyntax>().Any(id => id.Identifier.ValueText == variable.Name && Same(f.Model.GetSymbolInfo(id).Symbol, variable));
            // (What a Select gives is no row, and a sorted chain's loop goes through a list of the entities)
            if (chained == null || !chained.Steps.Any(step => StepName(step, f.Model) == "Select" || IsOrder(StepName(step, f.Model))))
                f.Found[variable] = found;
            if (chained != null)
                LearnRows(f, chained, found);
        }

        // Whether a loop writes its rows' own fields: `enemy.health -= 1`, `enemy.path.Add(p)`. The row is the loop's
        // variable, or, in a counted loop with no name for it, the element of `list` the variable counts (`All[i]`).
        bool RowsWritten(Facts f, StatementSyntax body, ILocalSymbol variable, ISymbol list)
        {
            bool isRow(ExpressionSyntax e)
            {
                e = Strip(e);
                if (list == null)
                    return e is IdentifierNameSyntax id && Same(f.Model.GetSymbolInfo(id).Symbol, variable);
                return e is ElementAccessExpressionSyntax read && Same(f.Model.GetSymbolInfo(Strip(read.Expression)).Symbol, list);
            }
            IEnumerable<ExpressionSyntax> targets = Writes(body);
            var called = new HashSet<ExpressionSyntax>();
            foreach (var changed in body.Under<InvocationExpressionSyntax>())
                if (changed.Expression is MemberAccessExpressionSyntax on && f.Model.GetSymbolInfo(changed).Symbol is IMethodSymbol changes && Changes(changes, on.Expression, f.Model))
                {
                    targets = targets.Concat(new[] { on.Expression });
                    called.Add(Strip(on.Expression));
                }
            foreach (var target in targets)
            {
                for (var e = Strip(target); e != null; e = e is MemberAccessExpressionSyntax up ? Strip(up.Expression) : e is ElementAccessExpressionSyntax element ? Strip(element.Expression) : null)
                {
                    // (`row.target.health -= 1` and `row.target.Hit(2)` change the entity `target` names, which the
                    // row's field only reaches)
                    if ((e != Strip(target) || called.Contains(e)) && e is MemberAccessExpressionSyntax reached && f.Model.GetSymbolInfo(reached).Symbol is ISymbol field
                        && !field.IsStatic && (field is IFieldSymbol held ? held.Type : (field as IPropertySymbol)?.Type) is ITypeSymbol kept && kept.IsReferenceType && IsIdentity(kept))
                        break;
                    if (e is MemberAccessExpressionSyntax access && isRow(access.Expression)
                        && f.Model.GetSymbolInfo(access).Symbol is ISymbol member && IsIdentity(member.ContainingType))
                        return true;
                }
            }
            return false;
        }

        // Whether code waits where it stands: a `yield return` or an `await` of its own, not a lambda's inside it.
        static bool WaitsInside(SyntaxNode body) =>
            body.DescendantNodesAndSelf(n => !(n is AnonymousFunctionExpressionSyntax) && !(n is LocalFunctionStatementSyntax))
                .Any(n => n is YieldStatementSyntax y && y.IsKind(SyntaxKind.YieldReturnStatement) || n is AwaitExpressionSyntax);

        bool KeptRow(ISymbol variable) => code != null && code.Found.TryGetValue(variable, out var loop) && loop.Kept;

        // ---- Names and keys ----

        string TypeText(Held held) => held.Transform ? "Transform" : ComponentName(held.Type);

        // What says two references are one place: the names the entity is reached through, which the statements
        // folded into one Edit never change. Null where the entity is worked out (a call): no two uses are known alike.
        string Path(ExpressionSyntax e)
        {
            if (e == null)
                return "this";
            e = Strip(e);
            var symbol = model.GetSymbolInfo(e).Symbol;
            switch (e)
            {
                case ThisExpressionSyntax _:
                    return "this";
                case IdentifierNameSyntax _:
                    if (symbol is ILocalSymbol || symbol is IParameterSymbol)
                    {
                        if (code != null && code.Given.TryGetValue(symbol, out var given) && !testedKept.ContainsKey(symbol))
                            return Path(given);
                        if (code != null && (code.Aliases.ContainsKey(symbol) || code.Lookups.ContainsKey(symbol) || code.TransformAliases.Contains(symbol)))
                            return "this";
                        return symbol.Name + "@" + (symbol.Locations.FirstOrDefault()?.SourceSpan.Start ?? 0);
                    }
                    if ((symbol is IFieldSymbol || symbol is IPropertySymbol) && !symbol.IsStatic)
                        return IsIdentityBase(symbol.ContainingType) || IsUnity(symbol.ContainingType) ? "this" : "this." + symbol.Name;
                    return null;
                case MemberAccessExpressionSyntax access:
                    if (!(symbol is IFieldSymbol || symbol is IPropertySymbol) || symbol.IsStatic)
                        return null;
                    if (IsIdentityBase(symbol.ContainingType) && symbol.Name == "entity" || IsUnity(symbol.ContainingType) && (symbol.Name == "gameObject" || symbol.Name == "transform"))
                        return Path(access.Expression);
                    return Path(access.Expression) is string of ? of + "." + symbol.Name : null;
                case InvocationExpressionSyntax call:
                {
                    var api = ApiOf(symbol as IMethodSymbol);
                    return api == Api.GetComponent || api == Api.Previous ? Path(ReceiverOf(call)) : null;
                }
                case ElementAccessExpressionSyntax element when element.ArgumentList.Arguments.Count == 1:
                {
                    var index = Strip(element.ArgumentList.Arguments[0].Expression);
                    bool simple = index is LiteralExpressionSyntax || index is IdentifierNameSyntax name && model.GetSymbolInfo(name).Symbol is ILocalSymbol;
                    return simple && Path(element.Expression) is string list ? list + "[" + index + "]" : null;
                }
            }
            return null;
        }

        string KeyOf(Held held)
        {
            string path = held.Variable != null ? held.Variable.Name + "@" + (held.Variable.Locations.FirstOrDefault()?.SourceSpan.Start ?? 0) : Path(held.Entity);
            return path == null ? null : (held.Transform ? "Transform" : held.Type.ToDisplayString()) + (held.Previous ? " before " : " of ") + path;
        }

        // The Edit that is being written for this reference, if one is: its block names the component.
        Editing EditingOf(Held held)
        {
            if (held == null || held.Kind != Hold.Reference || held.Previous || editing.Count == 0)
                return null;
            string key = KeyOf(held);
            for (int i = editing.Count - 1; i >= 0; i--)
            {
                var edit = editing[i];
                if (edit.Reads)
                    continue;
                if (key != null ? edit.Key == key : edit.Of.Entity == held.Entity && edit.Of.Transform == held.Transform && Same(edit.Of.Type, held.Type))
                    return edit;
            }
            return null;
        }

        // The Edit a change `WriteOf` gave is made in, if one is being written
        Editing ChangingOf(Held held) => held?.Beside != null ? EntityEditing(held) : EditingOf(held);

        // Whether the statements change only what is beside the component of a Godot node's class (`ball.Stop();`, which
        // sets its velocity): the Edit is of that alone, and what a method reads of the class is read through the World
        bool ChangesBeside(Held held, IReadOnlyList<SyntaxNode> region) =>
            held.Beside != null && !region.SelectMany(n => n.DescendantNodesAndSelf()).OfType<ExpressionSyntax>().Any(e =>
                (e is InvocationExpressionSyntax call && model.GetSymbolInfo(call).Symbol is IMethodSymbol method ? CallWrites(call, method).Select(w => w.Held) : new[] { WriteOf(e) })
                .Any(w => w != null && w.Beside == null && SameKey(w, held)));

        string Fresh(string wanted)
        {
            string name = wanted;
            for (int n = 2; IsLanguages(name) || code != null && code.Taken.Contains(name) || editing.Any(e => e.Name == name); n++)
                name = wanted + n;
            return name;
        }

        static string LastName(ExpressionSyntax e)
        {
            var token = e?.DescendantTokens().LastOrDefault(t => t.IsKind(SyntaxKind.IdentifierToken)) ?? default;
            return token.IsKind(SyntaxKind.IdentifierToken) ? token.ValueText : null;
        }

        // The name an Edit's block has the component under: the reference's own where that is free (`target`), then
        // the component's (`enemy`).
        string EditName(Held held)
        {
            string type = held.Transform ? "Transform" : PhysicsName(held.Type); // (a body's by Unity's name, `rigidbody`)
            string camel = char.ToLowerInvariant(type[0]) + type.Substring(1);
            var wanted = new List<string>();
            string last = held.Variable == null && Strip(held.Entity) is ExpressionSyntax named && (named is IdentifierNameSyntax || named is MemberAccessExpressionSyntax) ? LastName(named) : null;
            if (held.Transform)
                wanted.Add((last ?? "other") + "Transform");
            else if (last != null && !(model.GetSymbolInfo(Strip(held.Entity)).Symbol is ILocalSymbol) && !(model.GetSymbolInfo(Strip(held.Entity)).Symbol is IParameterSymbol)
                     && Same(model.GetTypeInfo(Strip(held.Entity)).Type, held.Type))
                wanted.Add(last);
            wanted.Add(camel);
            wanted.Add("other" + type);
            foreach (var name in wanted)
                if (Fresh(name) == name)
                    return name;
            return Fresh("edited" + type);
        }

        // ---- The entity, the component and the tests ----

        string OwnEntity(SyntaxNode at) =>
            code?.Own ?? RefuseAt(at, "PCS0521", "This uses the entity a method runs for. Move it into a method, out of the property, operator or constant.");

        string TheWorld(SyntaxNode at) =>
            code != null ? code.WorldName : RefuseAt(at, "PCS0521", "This uses another entity, which only a method can do. Move it into a method, out of the property, operator or constant.");

        // The entity an expression is on, as Purr: an identity (its entity), `x.gameObject`, `x.transform`, or an
        // Entity as it is.
        string EntityText(ExpressionSyntax e)
        {
            e = Strip(e);
            if (NamedByTest(e) is string kept) // (Lowerer.Maybe.cs)
                return kept;
            if (IsSimulatedInterface(model.GetTypeInfo(e).Type))
                return InterfaceEntity(e);
            if (PhysicsEntityText(e) is string physical)
                return physical;
            var symbol = model.GetSymbolInfo(e).Symbol;
            if (symbol is IPropertySymbol p && IsUnity(p.ContainingType) && (p.Name == "gameObject" || p.Name == "transform"))
            {
                var of = ReceiverOf(e);
                return of == null || code != null && SelfEntity(of, code) ? OwnEntity(e) : EntityText(of);
            }
            if (symbol is ILocalSymbol alias && code != null && code.TransformAliases.Contains(alias))
                return OwnEntity(e);
            // `t.parent`, `t.root`: the entity above the one `t` is of
            if (IsAbove(symbol))
                return AboveEntity(e, (IPropertySymbol)symbol);
            var held = HeldOf(e, code);
            if (held == null)
                return prefabs.Count > 0 && IsPrefabValue(e, model) ? NotAnEntity(e, e) : Plain(e);
            // What names the entity is the expression itself (a field, a local, an element, a call): as it lowers
            if (held.Kind == Hold.Reference && held.Variable == null && held.Entity == e)
                return Plain(e);
            return EntityOf(held, e);
        }

        // ---- References that say their class: `Entity<Enemy>` ----

        // An identity as a value is a reference that says its class, `Entity<Enemy>` (Lowerer.Types), through which
        // an entity that has no Enemy is no entity. What names the entity says the class already where it is a
        // field, a local, a parameter, an element or a call's result of that class, a row's entity, or `this` in a
        // method Purr runs for the class's own entities. Anything else is said: `Entity<Enemy>(x)` of another
        // class's reference (`x.GetComponent<Enemy>()`), of a GameObject, a Transform or an Entity taken for one,
        // and of the entity a function is handed (`self`, a plain Entity: what a function does to its own entity it
        // does to whatever is there, as before). Saying checks nothing and costs nothing; each use through the
        // reference asks.
        string SaidToBe(ExpressionSyntax e, INamedTypeSymbol type, string entity)
        {
            if (entity == "default" || Says(e, type))
                return entity;
            return "Entity<" + ComponentName(type) + ">(" + entity + ")";
        }

        // One of the values an expression picks between (`near ?? this`, `found ? near : this`): the code's own entity is
        // a plain Entity there, which would make the whole one, so it says its class beside the others, which do.
        string Arm(ExpressionSyntax e, string text = null)
        {
            text ??= Expression(e);
            return code != null && text != null && (text == "this" || text == "self") && model.GetTypeInfo(e).ConvertedType is INamedTypeSymbol type && IsIdentity(type)
                ? "Entity<" + ComponentName(type) + ">(" + text + ")"
                : text;
        }

        // Whether the entity an expression names, as EntityText writes it, is an `Entity<type>` already: declared
        // one, or known to purrc to have the component.
        bool Says(ExpressionSyntax e, INamedTypeSymbol type)
        {
            if (e == null)
                return OwnSays(type);
            e = Strip(e);
            var symbol = model.GetSymbolInfo(e).Symbol;
            if (symbol is IPropertySymbol p && IsUnity(p.ContainingType) && (p.Name == "gameObject" || p.Name == "transform"))
            {
                var of = ReceiverOf(e);
                return of == null || code != null && SelfEntity(of, code) ? OwnSays(type) : Says(of, type);
            }
            if (symbol is ILocalSymbol alias && code != null && code.TransformAliases.Contains(alias))
                return OwnSays(type);
            if (IsAbove(symbol))
                return false;
            // What a Spawn makes with the component has it, and so does a `var` given that entity and never another.
            // One made from a prefab has what the prefab's type says every such prefab has (`Prefab<Enemy>`)
            if (e is InvocationExpressionSyntax made && symbol is IMethodSymbol spawn && IsMaking(spawn))
                return TakesPrefab(made, spawn)
                    ? made.ArgumentList.Arguments.Count > 0 && Same(PrefabClassOf(made.ArgumentList.Arguments[0].Expression, model), type)
                    : made.ArgumentList.Arguments.Any(a => Same(model.GetTypeInfo(a.Expression).Type, type) || Gives(model.GetTypeInfo(a.Expression).Type, type));
            // (...and a `var` of an identity's given what a Spawn made: `var blade = Spawn(new Blade()).GetComponent<Blade>();`)
            if (symbol is ILocalSymbol local && (IsPurr(local.Type, "Entity") || IsIdentity(local.Type)) && !mutableLocals.Contains(local)
                && local.DeclaringSyntaxReferences.FirstOrDefault()?.GetSyntax() is VariableDeclaratorSyntax declarator && declarator.Initializer != null
                && declarator.Parent is VariableDeclarationSyntax declaration && declaration.Type.IsVar && declaration.Parent is LocalDeclarationStatementSyntax
                && declarator.SyntaxTree == e.SyntaxTree)
                return Says(declarator.Initializer.Value, type);
            var held = HeldOf(e, code);
            if (held == null)
                return false;
            // The expression itself, as it lowers: its C# type is what its Purr type says, but for what a loop reads
            // out of a set or a map's keys, which keep the plain Entity (Lowerer.Types, KeyName)
            if (held.Kind == Hold.Reference && held.Variable == null && held.Entity == e)
                return Same(held.Type, type) && !(symbol is ILocalSymbol read && read.DeclaringSyntaxReferences.FirstOrDefault()?.GetSyntax() is ForEachStatementSyntax loop
                    && loop.SyntaxTree == e.SyntaxTree && model.GetTypeInfo(loop.Expression).Type is INamedTypeSymbol over && (IsCollection(over, "HashSet") || over.Name == "KeyCollection"));
            switch (held.Kind)
            {
                case Hold.Own:
                case Hold.Lookup:
                    return OwnSays(type);
                // A row's entity: its query takes the class
                case Hold.Row:
                case Hold.Found:
                    return Same(held.Type, type);
                case Hold.Edited:
                    return false;
            }
            return held.Variable != null ? Same(held.Type, type) : Says(held.Entity, type);
        }

        // `this` in a system, a handler or a view of an identity's is known to have the identity's component, which
        // is the method's parameter or its filter. A function's `self` is a plain Entity.
        bool OwnSays(INamedTypeSymbol type) => code != null && code.HasThis && code.Self != null && Same(code.Self.Type, type);

        string EntityOf(Held held, SyntaxNode at)
        {
            switch (held.Kind)
            {
                // (a component the code is handed: the entity handed beside it, Identity.Entities, Handed)
                case Hold.Own when HandedComponent(code, held.Bound):
                    return HandedEntityOf(held.Bound, at);
                case Hold.Own:
                case Hold.Lookup:
                    return OwnEntity(at);
                case Hold.Row:
                {
                    var row = (MemberAccessExpressionSyntax)held.Entity;
                    var rows = model.GetTypeInfo(row.Expression).Type;
                    if (rows == null || !rows.GetMembers("entity").Any())
                        return RefuseAt(at, "PCS0527", $"This uses the row's entity, but `{rows?.Name}` doesn't have it. Add `public Entity entity;` to the row.");
                    return Expression(row.Expression) + ".entity";
                }
                case Hold.Found:
                    return RowName(held.Variable) + ".entity";
                case Hold.Edited:
                    return RefuseAt(at, "PCS0527", $"`{held.Variable.Name}` is the component this Edit changes. Use the entity you passed to the Edit.");
            }
            if (held.OfOwn)
                return OwnEntity(at);
            // (a loop that waits goes over the entities it kept: its variable is the entity itself)
            return held.Variable != null ? RowName(held.Variable) + (KeptRow(held.Variable) ? "" : ".entity") : EntityText(held.Entity);
        }

        // The component a reference names, where its fields are read: the name an Edit's block has it under, or a
        // copy read through the World.
        string ReferenceComponent(Held held, SyntaxNode at)
        {
            var edit = EditingOf(held);
            if (edit != null)
            {
                editNames++;
                return edit.Name;
            }
            if (JustMade(held, at))
                return "default";
            if (code != null && !held.Previous && !ChangedRow(at, held))
                ReadsWhatItChanges(at, held, false);
            // Several reads of one reference are one where nothing between them changes it (Identity.Shared)
            return Shared(TheWorld(at) + (held.Previous ? ".GetPrevious<" : ".Get<") + TypeText(held) + ">(" + EntityOf(held, at) + ")", at, held);
        }

        // The component an expression holds, as Purr names it where the code is handed one.
        string ComponentText(Held held, ExpressionSyntax e)
        {
            switch (held.Kind)
            {
                case Hold.Own:
                    return held.Bound?.Name ?? "default";
                case Hold.Lookup:
                    return LookedAgain(held.Variable) ?? held.Variable.Name;
                case Hold.Edited:
                    return held.Variable.Name;
                case Hold.Row:
                    return Plain(Strip(e));
                case Hold.Found:
                    return RowName(held.Variable) + "." + code.Found[held.Variable].Query.Binding;
            }
            return ReferenceComponent(held, e);
        }

        // Whether there is such an entity with the component now: what a test of a reference against null means.
        string IsThere(ExpressionSyntax e, bool present)
        {
            var held = HeldOf(e, code);
            if (held == null)
                return null;
            // A component the code holds is there
            if (held.Kind != Hold.Reference || EditingOf(held) != null)
                return present ? "true" : "false";
            if (JustMade(held, e))
                return "default";
            if (code != null && !held.Previous)
                ReadsWhatItChanges(e, held, true);
            int names = editNames;
            string has = TheWorld(e) + (held.Previous ? ".HasPrevious<" : ".Has<") + TypeText(held) + ">(" + EntityOf(held, e) + ")";
            if (names == editNames)
                has = Hoisted(has, e, "has" + Capitalize(LastName(held.Variable == null ? held.Entity : NamedBy(e)) ?? held.Type.Name));
            return present ? has : "!" + has;
        }

        // A read through the World in an Edit's block would keep the Edit from being put off: where the read doesn't
        // depend on the block, it is read before it.
        string Hoisted(string text, ExpressionSyntax read, string wanted)
        {
            var edit = editing.Count > 0 ? editing[editing.Count - 1] : null;
            if (edit == null || !edit.Hoist || capture == null || working || text == "default")
                return text;
            if (read.DescendantNodesAndSelf().OfType<IdentifierNameSyntax>().Any(id => model.GetSymbolInfo(id).Symbol is ISymbol named && edit.Locals.Contains(named)))
                return text;
            if (NamesBlock(text, edit))
                return text;
            if (edit.Hoisted.TryGetValue(text, out var name))
                return name;
            name = Fresh(wanted);
            code.Taken.Add(name);
            edit.Hoisted[text] = name;
            edit.Hoists.Add("var " + name + " = " + text + ";");
            return name;
        }

        // Whether Purr names the component an Edit's block has, which is there only in that block. Asked of the text
        // itself, whatever its C# was taken for: nothing that names it is ever written before the block.
        static bool NamesBlock(string text, Editing edit) => NamePlaces(text, edit.Name).Any();

        // `a.b` where `a` is an identity: a field of a component the code is handed, of a row's, or read through
        // the World for a reference.
        string HeldField(MemberAccessExpressionSyntax m, ISymbol symbol, Held held)
        {
            if (held.Kind != Hold.Reference)
                return IdentityField(m, symbol, ComponentText(held, m.Expression));
            if (GodotMadeField(m, symbol) is string made)
                return made;
            var edit = EditingOf(held);
            if (edit == null && IsChanged(m) && !ChangedThrough(m, symbol))
                return held.Previous
                    ? RefuseAt(m, "PCS0528", $"`{m.Expression}` is the entity from the start of the tick, which can't be changed. Write to `{((m.Expression as InvocationExpressionSyntax)?.Expression is MemberAccessExpressionSyntax now ? now.Expression.ToString() : "the reference")}.{symbol.Name}`.")
                    : RefuseAt(m, "PCS0528", $"Change another entity's `{symbol.Name}` in its own statement: `{m} = ...;`. Put the value in a local first.");
            int names = editNames;
            string text = IdentityField(m, symbol, ReferenceComponent(held, m));
            if (edit == null && names == editNames)
                text = Hoisted(text, m, (LastName(held.Variable == null ? held.Entity : NamedBy(m.Expression)) ?? "other") + Capitalize(symbol.Name));
            return text;
        }

        // `bomb.ownerPlayer.activeBombs -= 1`, `car.Rear[0].Brake = 1f`: what is changed is the entity the field (or an
        // element of its list) names, which the field is only read to reach; a field of a value (a struct's) is changed
        // where it is.
        bool ChangedThrough(MemberAccessExpressionSyntax m, ISymbol symbol)
        {
            var type = symbol is IFieldSymbol f ? f.Type : (symbol as IPropertySymbol)?.Type;
            ExpressionSyntax at = m;
            for (; at.Parent is ElementAccessExpressionSyntax element && element.Expression == at; at = element)
                type = model.GetTypeInfo(element).Type;
            return NamesEntity(type) && at.Parent is MemberAccessExpressionSyntax through && through.Expression == at;
        }

        // Whether a reference of the type names an entity whose members are its own, not its holder's
        static bool NamesEntity(ITypeSymbol type) =>
            type != null && type.IsReferenceType && (IsIdentity(type) || IsKeptBody(type) || IsGodotEntityNode(type));

        // Whether the place `e` starts is written: assigned, incremented, passed by `ref`, or a list a call changes.
        bool IsChanged(ExpressionSyntax e)
        {
            SyntaxNode at = e;
            while (at.Parent is ParenthesizedExpressionSyntax || at.Parent is MemberAccessExpressionSyntax up && up.Expression == at && !(up.Parent is InvocationExpressionSyntax)
                || at.Parent is ElementAccessExpressionSyntax element && element.Expression == at)
                at = at.Parent;
            if (at is ExpressionSyntax place && IsWritten(place))
                return true;
            if (at.Parent is ArgumentSyntax handed && DataArgumentChanged(handed))
                return true;
            return at.Parent is MemberAccessExpressionSyntax called && called.Expression == at && called.Parent is InvocationExpressionSyntax call
                && model.GetSymbolInfo(call).Symbol is IMethodSymbol method && Changes(method, called.Expression);
        }

        // ---- Writes: an Edit, and what folds into its block ----

        // The reference an expression statement changes a component of: `target.health -= 1`, `target.path.Add(p)`,
        // `target.transform.localPosition = p`, a method of the reference's identity that changes it, a helper handed
        // it to change. Null where it changes none.
        Held WriteOf(ExpressionSyntax e)
        {
            if (code == null)
                return null;
            e = Strip(e);
            switch (e)
            {
                // `target.transform.parent = ...` changes nothing of the Transform: the entity is given its parent
                case AssignmentExpressionSyntax a when IsAbove(model.GetSymbolInfo(Strip(a.Left)).Symbol):
                    return null;
                // `target.mass = ...`, `target.constraints = ...`, `target.height = ...`: what the member is kept in
                case AssignmentExpressionSyntax a when KeptBeside(Strip(a.Left)) is Held beside && beside.Kind == Hold.Reference && !beside.Previous:
                    return beside;
                case AssignmentExpressionSyntax a:
                    return Target(a.Left) ?? ChangedOn(a.Right);
                case PrefixUnaryExpressionSyntax u when u.IsKind(SyntaxKind.PreIncrementExpression) || u.IsKind(SyntaxKind.PreDecrementExpression):
                    return Target(u.Operand);
                case PostfixUnaryExpressionSyntax u when u.IsKind(SyntaxKind.PostIncrementExpression) || u.IsKind(SyntaxKind.PostDecrementExpression):
                    return Target(u.Operand);
                // `target?.Hit(2);`, and `a?.b?.Hit(2);`, whose last reference is the one changed
                case ConditionalAccessExpressionSyntax chain when LastAsked(chain).WhenNotNull is InvocationExpressionSyntax bound && IsAskedCall(bound)
                    && model.GetSymbolInfo(bound).Symbol is IMethodSymbol asked:
                    return CallWrite(bound, asked);
                case InvocationExpressionSyntax call when model.GetSymbolInfo(call).Symbol is IMethodSymbol method:
                    return CallWrite(call, method);
            }
            return null;
        }

        // The first a call changes. A call can change several entities it is handed (`effect.Apply(source,
        // target)`, whose method changes both): where the first is in an Edit, another it is handed that is in
        // none is, and the Edit's block asks again (ReferenceWrite), so the Edits nest, the first outermost.
        // What else the first's Edit takes (its body, its Transform) is that Edit's own
        Held CallWrite(InvocationExpressionSyntax call, IMethodSymbol method)
        {
            Held first = null;
            foreach (var (held, handed) in CallWrites(call, method))
            {
                if (first == null)
                {
                    first = held;
                    if (ChangingOf(held) == null)
                        return held;
                }
                else if (handed && ChangingOf(held) == null)
                    return held;
            }
            return first;
        }

        // What a call changes of other entities, in the order WriteOf asks (above).
        IEnumerable<(Held Held, bool Handed)> CallWrites(InvocationExpressionSyntax call, IMethodSymbol method)
        {
            var receiver = ReceiverOf(call);
            // `other.StartCoroutine(other.Flash())`: a task started for that entity (Identity.Clock); and
            // `other.CancelInvoke()`, which moves its counts (Identity.Stops)
            if (ChangedOn(call) is Held started)
                yield return (started, false);
            if (call.Expression is MemberAccessExpressionSyntax access && Changes(method, access.Expression) && Target(access.Expression) is Held list)
                yield return (list, false);
            if (IsUnity(method.ContainingType) && method.ContainingType.Name == "Transform" && TransformWrites.Contains(method.Name) && TransformOf(receiver, code) is Held moved && !moved.Previous)
                yield return (moved, false);
            // `target.AddForce(...)`: another entity's body pushed (Unity.Physics.Kept)
            if (receiver != null && ChangesBody(method) && HeldOf(receiver, code) is Held pushed && pushed.Kind == Hold.Reference && !pushed.Previous)
                yield return (pushed, false);
            // `target.MovePosition(...)`: what sends it, beside its body (Unity.Physics.Beside)
            if (receiver != null && BesideMoved(call, method) is Held sent)
                yield return (sent, false);
            if (receiver != null && ChangesItsOwn(method) && HeldOf(receiver, code) is Held on && on.Kind == Hold.Reference && !on.Previous && !Dispatches((method.ReducedFrom ?? method).OriginalDefinition, on.Type))
                yield return (on, false);
            if (receiver != null && BeyondWritten(method, HeldOf(receiver, code)) is Held beyond)
                yield return (beyond, false);
            // One of the game's own data or a collection that the method changes through its parameter, kept by
            // another entity
            foreach (var argument in call.ArgumentList.Arguments)
                if ((DataArgumentChanged(argument) || CollectionArgumentChanged(argument)) && Target(argument.Expression) is Held data)
                    yield return (data, false);
            var original = (method.ReducedFrom ?? method).OriginalDefinition;
            if (original.DeclaringSyntaxReferences.Length == 0 || IsGenerated(original))
                yield break;
            // On an open call on this entity (`ApplyEffect(player)` in a base class lowered for a concrete view),
            // check the resolved override; on a dispatched call (`pk.ApplyTo(p)`), check every concrete case.
            var checkTargets = new List<IMethodSymbol>();
            bool ownReceiver = receiver == null || IsThisOrBase(receiver) || (code != null && BoundOf(receiver, code) != null);
            if (Inherits && code != null && !original.IsStatic && IsIdentity(original.ContainingType) && !IsBaseCall(call))
            {
                if (ownReceiver)
                    checkTargets.Add(Resolve(view ?? code.Identity, original));
                else if (HeldOf(receiver, code) is Held recvHeld && Dispatches(original, recvHeld.Type))
                    checkTargets.AddRange(CasesOf(original, recvHeld.Type).Select(c => c.Target));
                else
                    checkTargets.Add(original);
            }
            else
            {
                checkTargets.Add(original);
            }
            foreach (var argument in call.ArgumentList.Arguments)
            {
                var parameter = ParameterOf(argument, method);
                bool writtenByAny = checkTargets.Any(t =>
                {
                    var declared = parameter != null && parameter.Ordinal < t.Parameters.Length
                        ? t.Parameters[parameter.Ordinal]
                        : (parameter == null ? null : t.Parameters.FirstOrDefault(q => q.Name == parameter.Name));
                    return declared != null && IsIdentity(declared.Type) && Known(t) is Facts callee
                        && callee.Aliases.TryGetValue(declared, out var handed) && handed.Use == Access.Write;
                });
                if (writtenByAny && HeldOf(argument.Expression, code) is Held passed && passed.Kind == Hold.Reference && !passed.Previous)
                    yield return (passed, true);
            }
        }

        // A method of an identity that changes its own fields: called on a reference, it changes that entity's.
        bool ChangesItsOwn(IMethodSymbol method)
        {
            var original = (method.ReducedFrom ?? method).OriginalDefinition;
            return !original.IsStatic && original.MethodKind == MethodKind.Ordinary && IsIdentity(original.ContainingType) && original.DeclaringSyntaxReferences.Length > 0
                && !Entries.Any(k => Has(original, k)) && Known(original) is Facts callee && callee.Self != null && callee.Self.Use == Access.Write;
        }

        Held Target(ExpressionSyntax target)
        {
            for (var e = Strip(target); e != null;)
            {
                // `car.FrontLeft.Brake = 1f;` of a Godot node: the node's, and nothing of the car's
                if (IsGodotHost && e != Strip(target) && NamesEntity(model.GetTypeInfo(e).Type))
                    return null;
                switch (e)
                {
                    case MemberAccessExpressionSyntax access:
                        if (Through(access, code) is Held held)
                            return held.Kind == Hold.Reference && !held.Previous ? held : null;
                        e = Strip(access.Expression);
                        continue;
                    case ElementAccessExpressionSyntax element:
                        e = Strip(element.Expression);
                        continue;
                    // A local that names a place of the game's own data (Lowerer.Data.Changed.cs): the place
                    case IdentifierNameSyntax _ when DataPlace(e) is ExpressionSyntax place:
                        e = Strip(place);
                        continue;
                }
                return null;
            }
            return null;
        }

        bool SameKey(Held a, Held b)
        {
            if (a == null || b == null || a.Transform != b.Transform)
                return false;
            string key = KeyOf(a);
            return key != null && key == KeyOf(b);
        }

        // The last `?.` of `a?.b?.c`: the one whose members are asked for.
        static ConditionalAccessExpressionSyntax LastAsked(ConditionalAccessExpressionSyntax chain)
        {
            while (chain.WhenNotNull is ConditionalAccessExpressionSyntax inner)
                chain = inner;
            return chain;
        }

        // An expression statement that is an Edit of its own: `target.health -= damage;`.
        bool IsReferenceWrite(ExpressionSyntax e) => WriteOf(e) is Held held && ChangingOf(held) == null;

        bool ReferenceWrite(ExpressionSyntax e, int depth)
        {
            var held = WriteOf(e);
            if (held == null || ChangingOf(held) != null)
                return false;
            Edit(held, new SyntaxNode[] { e }, depth, Quiet(e, true), inner =>
            {
                // A second entity the same call changes: its Edit inside this one's (WriteOf)
                if (ReferenceWrite(e, inner))
                    return;
                // A Transform's call that is several lines (SetPositionAndRotation) writes them in the block
                // An element of a list of the other entity's, taken out to be changed, is taken out in the block
                if (!ArrayAssigned(e, inner) && !TakenOut(e, inner) && !IdentityExpressionStatement(e, inner))
                    Line(inner, ExpressionLine(e));
                ShowPlace(e, inner); // (Unity.Physics.Snap)
            }, asked: Strip(e) is ConditionalAccessExpressionSyntax);
            return true;
        }

        // Writes an Edit: what its block reads through the World where it can be read first, then the block.
        // `leave`: the statements were under `if (target == null) return;` (or `continue;`), which the Edit's own skip
        // stands for. Where something is worked out before the Edit, the test stays, so it is worked out only for an
        // entity that is there. `asked`: the developer's own test of the reference is what the skip stands for, so it is
        // `Maybe(entity)`, and purrc says nothing where there is none.
        bool Edit(Held held, IReadOnlyList<SyntaxNode> region, int depth, bool hoist, Action<int> block, string leave = null, bool asked = false)
        {
            if (JustMade(held, region[0]))
                return false;
            if (ParallelEditRefused(region[0], TypeText(held)))
                return false;
            string entity = EntityOf(held, region[0]);
            var edit = new Editing
            {
                Of = held, Key = KeyOf(held), Name = EditName(held), Entity = entity, Reads = ChangesBeside(held, region), Hoist = hoist, Several = !(region.Count == 1 && region[0] is ExpressionSyntax),
                Locals = new HashSet<ISymbol>(SymbolEqualityComparer.Default),
            };
            foreach (var node in region.SelectMany(n => n.DescendantNodesAndSelf()))
            {
                var declared = node is VariableDeclaratorSyntax || node is SingleVariableDesignationSyntax || node is ForEachStatementSyntax ? model.GetDeclaredSymbol(node) : null;
                if (declared != null)
                    edit.Locals.Add(declared);
            }
            if (!edit.Reads)
                Costs(held, region);
            var outer = capture;
            capture = new List<Captured>();
            editing.Add(edit);
            block(depth + 1);
            editing.RemoveAt(editing.Count - 1);
            var lines = capture;
            capture = outer;
            From(region[0]);
            if (leave != null && edit.Worked)
                Line(depth, "if (!" + TheWorld(region[0]) + ".Has<" + TypeText(held) + ">(" + entity + ")) " + leave + ";");
            foreach (var read in edit.Hoists)
                Line(depth, read);
            string maybe = asked && !(leave != null && edit.Worked) ? "Maybe(" + entity + ")" : entity;
            if (lines.Count == 1 && AloneAt(lines[0].Text, edit, maybe) is string alone)
            {
                lines[0].Text = alone;
                Replay(lines, 1);
                return edit.Worked;
            }
            Line(depth, TheWorld(region[0]) + ".Edit<" + (edit.Reads ? held.Beside : TypeText(held)) + ">(" + maybe + ", " + edit.Name + ")");
            Line(depth, "{");
            Replay(lines, 0);
            Line(depth, "}");
            return edit.Worked;
        }

        // A block that is one call for the entity (`target.Hit(2);`) needs no Edit written: the call `at` it is one
        static string AloneAt(string line, Editing edit, string maybe)
        {
            foreach (var end in new[] { " at " + edit.Entity + ";", " at " + edit.Entity + " with " + edit.Name + ";" })
                if (line.EndsWith(end, StringComparison.Ordinal) && !NamePlaces(line.Substring(0, line.Length - end.Length), edit.Name).Any())
                    return line.Substring(0, line.Length - end.Length) + " at " + maybe + ";";
            return null;
        }

        void Replay(List<Captured> lines, int shallower)
        {
            foreach (var line in lines)
            {
                here = line.Here ?? here;
                Line(line.Depth - shallower, line.Text);
            }
        }

        // ---- What a block takes of the row, worked out in the row ----

        // Purr runs a put-off Edit's block after the entities, on one thread, and counts all of the block as that
        // thread's work: a system whose blocks are most of what it does stays on one thread. So a value the block
        // only takes from the row (it names neither the component the block changes nor a variable of the block's)
        // and that is real work (a call: math, a helper that only reads) is worked out before the Edit, on the
        // entities' threads, and the block is handed the result.
        string WorkedOut(ExpressionSyntax e)
        {
            if (working || capture == null || editing.Count == 0)
                return null;
            var edit = editing[editing.Count - 1];
            if (!edit.Hoist || !IsWork(e, edit))
                return null;
            working = true;
            string text = Expression(e);
            working = false;
            if (NamesBlock(text, edit))
                return null;
            edit.Worked = true;
            return Hoisted(text, e, WorkName(e));
        }

        bool IsWork(ExpressionSyntax e, Editing edit)
        {
            if (e is ParenthesizedExpressionSyntax || e is LiteralExpressionSyntax || e is AssignmentExpressionSyntax || e is DeclarationExpressionSyntax || e is AnonymousFunctionExpressionSyntax
                || e is BaseObjectCreationExpressionSyntax || e is InitializerExpressionSyntax || IsWritten(e) || e.Parent is ExpressionStatementSyntax || e.Parent is ArgumentSyntax by && !by.RefKindKeyword.IsKind(SyntaxKind.None))
                return false;
            var info = model.GetTypeInfo(e);
            var type = info.Type;
            if (type == null || info.ConvertedType == null || !Same(type, info.ConvertedType) && !(info.ConvertedType.SpecialType != SpecialType.None))
                return false;
            // A plain value: a number, a truth, an enum, a vector, an entity
            bool plain = type.SpecialType != SpecialType.None && type.SpecialType != SpecialType.System_String && type.SpecialType != SpecialType.System_Void && type.SpecialType != SpecialType.System_Object
                || type.TypeKind == TypeKind.Enum || type is INamedTypeSymbol value && value.IsValueType && (IsUnity(value) || IsMathematics(value) || IsPurr(value, "Entity"));
            if (!plain || model.GetSymbolInfo(e).Symbol is INamedTypeSymbol)
                return false;
            bool work = false;
            foreach (var node in e.DescendantNodesAndSelf())
            {
                switch (node)
                {
                    case AssignmentExpressionSyntax _:
                    case AwaitExpressionSyntax _:
                    case AnonymousFunctionExpressionSyntax _:
                    case DeclarationExpressionSyntax _:
                    case ConditionalAccessExpressionSyntax _:
                    case IsPatternExpressionSyntax _:
                    case BaseObjectCreationExpressionSyntax creation when !(model.GetTypeInfo(creation).Type is INamedTypeSymbol made && (IsUnity(made) || IsMathematics(made))):
                    case PrefixUnaryExpressionSyntax up when up.IsKind(SyntaxKind.PreIncrementExpression) || up.IsKind(SyntaxKind.PreDecrementExpression):
                    case PostfixUnaryExpressionSyntax down when down.IsKind(SyntaxKind.PostIncrementExpression) || down.IsKind(SyntaxKind.PostDecrementExpression):
                        return false;
                    case InvocationExpressionSyntax call:
                        if (!(model.GetSymbolInfo(call).Symbol is IMethodSymbol method) || !IsQuiet(method))
                            return false;
                        work |= ApiOf(method) == Api.None;
                        break;
                    case IdentifierNameSyntax id:
                        if (model.GetSymbolInfo(id).Symbol is ISymbol named && edit.Locals.Contains(named))
                            return false;
                        break;
                }
                // Unity's `normalized`, `magnitude` and the like are worked out too
                if (node is MemberAccessExpressionSyntax member && model.GetSymbolInfo(member).Symbol is IPropertySymbol property && !property.IsStatic && property.ContainingType.IsValueType
                    && IsUnity(property.ContainingType) && property.Name.Length > 1)
                    work = true;
                if (!(node is ExpressionSyntax part))
                    continue;
                // What `x.Previous()` is asked of names the entity as the tick started, not the block's component
                if (part != e && part.Ancestors().TakeWhile(up => up != e.Parent).Any(IsPreviousCall))
                    continue;
                // What names the component the block changes stays in the block; and where the block has several
                // statements, so does what reads another component of that type (the code's own entity's, a row's):
                // the two may be one entity, and an earlier statement of the block may have changed it
                if (edit.Of.Transform)
                {
                    if (TransformOf(part, code) is Held moved && (EditingOf(moved) != null || edit.Several && !moved.Previous) || edit.Several && IsSelfTransform(part, code))
                        return false;
                }
                else if (NamedIn(part).Any(held => EditingOf(held) != null || edit.Several && !held.Previous && Same(held.Type, edit.Of.Type)))
                    return false;
                if (!edit.Of.Transform && TransformOf(part, code) is Held other && EditingOf(other) != null)
                    return false;
            }
            return work;
        }

        // The name a worked-out value has: what it is for.
        string WorkName(ExpressionSyntax e)
        {
            SyntaxNode at = e;
            while (at.Parent is ParenthesizedExpressionSyntax || at.Parent is CastExpressionSyntax)
                at = at.Parent;
            switch (at.Parent)
            {
                case AssignmentExpressionSyntax set when set.Right == at && LastName(set.Left) is string field:
                    return set.IsKind(SyntaxKind.SimpleAssignmentExpression) ? "new" + Capitalize(field) : field + "Change";
                case ArgumentSyntax argument when argument.Parent?.Parent is InvocationExpressionSyntax call && model.GetSymbolInfo(call).Symbol is IMethodSymbol method && ParameterOf(argument, method) is IParameterSymbol parameter:
                    return parameter.Name;
            }
            return "worked";
        }

        // The terms of `a && b && c`.
        static IEnumerable<ExpressionSyntax> Conjuncts(ExpressionSyntax e)
        {
            e = Strip(e);
            if (e is BinaryExpressionSyntax b && b.IsKind(SyntaxKind.LogicalAndExpression))
                return Conjuncts(b.Left).Concat(Conjuncts(b.Right));
            return new[] { e };
        }

        // A term among others joined by `&&`, as Purr.
        string Term(ExpressionSyntax term)
        {
            string text = Expression(term);
            return term is BinaryExpressionSyntax b && (b.IsKind(SyntaxKind.LogicalOrExpression) || b.IsKind(SyntaxKind.CoalesceExpression)) || term is ConditionalExpressionSyntax ? "(" + text + ")" : text;
        }

        // A term that says the reference names an entity: `target != null`, `target`, `target is not null`.
        bool IsPresent(ExpressionSyntax term, Held held)
        {
            term = Strip(term);
            ExpressionSyntax tested = null;
            switch (term)
            {
                case MemberAccessExpressionSyntax access when IsGodotAlive(access):
                    tested = access.Expression;
                    break;
                case BinaryExpressionSyntax b when b.IsKind(SyntaxKind.NotEqualsExpression) && IsNull(b.Left) != IsNull(b.Right):
                    tested = IsNull(b.Right) ? b.Left : b.Right;
                    break;
                case IsPatternExpressionSyntax pattern when pattern.Pattern is UnaryPatternSyntax not && not.Pattern is ConstantPatternSyntax constant && IsNull(constant.Expression):
                    tested = pattern.Expression;
                    break;
                default:
                    if (model.GetTypeInfo(term).ConvertedType?.SpecialType == SpecialType.System_Boolean && model.GetTypeInfo(term).Type is INamedTypeSymbol type && IsIdentity(type))
                        tested = term;
                    break;
            }
            return tested != null && HeldOf(tested, code) is Held of && of.Kind == Hold.Reference && !of.Transform && SameKey(of, held);
        }

        // `x.Previous()`: what is under it names the entity as the tick started, which no block changes.
        bool IsPreviousCall(SyntaxNode node) =>
            node is InvocationExpressionSyntax call && ApiOf(model.GetSymbolInfo(call).Symbol as IMethodSymbol) == Api.Previous;

        // What a reference is named by, for a local's name: `enemy` of `enemy.Previous()`.
        ExpressionSyntax NamedBy(ExpressionSyntax e)
        {
            for (e = Strip(e); IsPreviousCall(e) && ReceiverOf((InvocationExpressionSyntax)e) is ExpressionSyntax of; e = Strip(of)) { }
            return e;
        }

        // Whether code names the component a reference is to: what has to be in the Edit's block. What it reads of
        // the entity as the tick started (`target.Previous().health`) is no part of that component.
        bool Names(SyntaxNode node, Held held)
        {
            foreach (var part in node.DescendantNodesAndSelf(n => !IsPreviousCall(n)).OfType<ExpressionSyntax>())
            {
                if (held.Transform ? SameKey(TransformOf(part, code), held) : NamedIn(part).Any(other => other.Kind == Hold.Reference && SameKey(other, held)))
                    return true;
            }
            return false;
        }

        // Whether code calls a function of the game's: what it does isn't known to be only a read, so nothing around
        // it is moved.
        bool CallsCode(SyntaxNode node)
        {
            foreach (var call in node.DescendantNodesAndSelf().OfType<InvocationExpressionSyntax>())
            {
                if (!(model.GetSymbolInfo(call).Symbol is IMethodSymbol method))
                    return true;
                if (!IsQuiet(method))
                    return true;
            }
            return node.DescendantNodesAndSelf().Any(n => n is AwaitExpressionSyntax || n is LambdaExpressionSyntax);
        }

        // A call that only works out a value: math, and what asks about a reference.
        bool IsQuiet(IMethodSymbol method)
        {
            var api = ApiOf(method);
            if (api == Api.GetComponent || api == Api.HasComponent || api == Api.Previous)
                return true;
            var owner = method.ContainingType;
            if (method.DeclaringSyntaxReferences.Length > 0 || IsGenerated(method))
                return false;
            string ns = owner.ContainingNamespace?.ToDisplayString() ?? "";
            if (ns == "Unity.Mathematics")
                return true;
            if (ns == "UnityEngine")
                return method.IsStatic && (owner.Name == "Mathf" || owner.Name.StartsWith("Vector", StringComparison.Ordinal) || owner.Name == "Quaternion" || owner.Name == "Color");
            // No method of Godot's math changes the value it is called on: each returns another
            if (IsGodot(owner) && (GodotValueTypes.ContainsKey(owner.Name) || owner.Name == "Mathf"))
                return method.Parameters.All(p => p.RefKind == RefKind.None || p.RefKind == RefKind.In);
            return ns == "System" && (owner.Name == "Math" || owner.Name == "MathF" || owner.SpecialType == SpecialType.System_Char);
        }

        // Whether code reads, through another reference, the component type this one is: the two may be one entity,
        // so the read keeps its place among the writes. A Transform's is asked of whatever names one, a method of it
        // too: where another object is may follow from this one's place, as a child's does
        bool ReadsAnother(SyntaxNode node, Held held)
        {
            if (held.Transform)
                return node.DescendantNodesAndSelf(n => !IsPreviousCall(n)).OfType<ExpressionSyntax>()
                    .Any(part => TransformOf(part, code) is Held at && at.Kind == Hold.Reference && !at.Previous && !SameKey(at, held));
            bool another(Held other) =>
                other != null && other.Kind == Hold.Reference && !other.Transform && !other.Previous && Same(other.Type, held.Type) && !SameKey(other, held);
            return node.DescendantNodesAndSelf().Where(n => n is MemberAccessExpressionSyntax || n is MemberBindingExpressionSyntax).Cast<ExpressionSyntax>()
                .Any(access => another(Through(access, code)) || another(KeptBeside(access)));
        }

        // A condition that only works out a value, of what the block may read: the reference's own fields, what the
        // code is handed, and other entities' (read before the block).
        bool Works(ExpressionSyntax e, Held held) =>
            !CallsCode(e) && !ReadsAnother(e, held) && !Writes(e).Any() && !e.DescendantNodesAndSelf().Any(n => n is AssignmentExpressionSyntax || n is DeclarationExpressionSyntax || n is IsPatternExpressionSyntax p && p.Pattern is DeclarationPatternSyntax);

        // Whether a statement only changes the reference's component (and locals of its own): what an Edit's block
        // may hold with the same result as the statement written alone.
        bool Folds(StatementSyntax s, Held held, bool nested)
        {
            if (!nested && !KeyStays(s, held))
                return false;
            switch (s)
            {
                case ExpressionStatementSyntax e:
                    return SameKey(WriteOf(e.Expression), held) && !ReadsAnother(e, held) && Quiet(e.Expression, false) && !Writes(e.Expression).Any();
                case BlockSyntax block:
                    return block.Statements.Count > 0 && block.Statements.All(inner => Folds(inner, held, true));
                case IfStatementSyntax test:
                    return Works(test.Condition, held) && Folds(test.Statement, held, true) && (test.Else == null || Folds(test.Else.Statement, held, true));
                case WhileStatementSyntax loop:
                    return Works(loop.Condition, held) && Folds(loop.Statement, held, true);
                case ForStatementSyntax loop:
                    return loop.Declaration != null && loop.Declaration.Variables.All(v => v.Initializer != null && Works(v.Initializer.Value, held)) && loop.Initializers.Count == 0
                        && (loop.Condition == null || Works(loop.Condition, held)) && loop.Incrementors.All(i => !CallsCode(i) && WriteOf(i) == null && !ReadsAnother(i, held))
                        && Folds(loop.Statement, held, true);
                case LocalDeclarationStatementSyntax declared when nested:
                    return declared.Declaration.Variables.All(v => v.Initializer != null && Works(v.Initializer.Value, held) && !(model.GetTypeInfo(v.Initializer.Value).Type is INamedTypeSymbol t && IsIdentity(t)));
            }
            return false;
        }

        // The entity an Edit is of is worked out once, before its block (`world.Edit<Unit>(squad.units[i], unit) { ... }`),
        // so a statement folds into the block only where what names the entity stays the same all through it. It reads
        // nothing the statement declares: a `for`'s own variable, a local of its block, a pattern's or an `out`'s (each
        // out of scope where the Edit is written). And it reads nothing a loop in it changes, a counter its incrementors
        // or its body move on (`n++`), which names another entity each turn, as C# reads it again each turn.
        bool KeyStays(StatementSyntax s, Held held)
        {
            var names = new HashSet<ISymbol>(SymbolEqualityComparer.Default);
            if (held.Variable != null)
                names.Add(held.Variable);
            else
                NamesIn(held.Entity, names, 0);
            if (names.Count == 0)
                return true;
            foreach (var node in s.DescendantNodesAndSelf())
            {
                if ((node is VariableDeclaratorSyntax || node is SingleVariableDesignationSyntax || node is ForEachStatementSyntax || node is ParameterSyntax)
                    && model.GetDeclaredSymbol(node) is ISymbol declared && names.Contains(declared))
                    return false;
                if (node is ForStatementSyntax || node is WhileStatementSyntax || node is DoStatementSyntax || node is CommonForEachStatementSyntax)
                    foreach (var target in Writes(node))
                        if (WrittenName(target) is ISymbol written && names.Contains(written))
                            return false;
            }
            return true;
        }

        // The locals, parameters and fields an expression names, through the names that stand for a reference (StandsFor).
        void NamesIn(ExpressionSyntax e, HashSet<ISymbol> names, int depth)
        {
            if (e == null || depth > 8)
                return;
            foreach (var id in e.DescendantNodesAndSelf().OfType<IdentifierNameSyntax>())
            {
                if (!(model.GetSymbolInfo(id).Symbol is ISymbol symbol) || !(symbol is ILocalSymbol || symbol is IParameterSymbol || symbol is IFieldSymbol || symbol is IPropertySymbol))
                    continue;
                if (names.Add(symbol) && StandsFor(symbol, code) is ExpressionSyntax given)
                    NamesIn(given, names, depth + 1);
            }
        }

        // What a write changes, as a name an entity's expression may read: `n` of `n++`, `units` of `units[i] = u`, `hp`
        // of `units[i].hp = 0`.
        ISymbol WrittenName(ExpressionSyntax target)
        {
            target = Strip(target);
            while (target is ElementAccessExpressionSyntax element)
                target = Strip(element.Expression);
            return model.GetSymbolInfo(target).Symbol;
        }

        // An expression statement that changes the reference and calls nothing of the game's but (at most) the one
        // method that changes it: what it reads through the World can be read first, in the order C# reads it. Among
        // other statements, that method may change nothing but the component it is handed.
        bool Quiet(ExpressionSyntax e, bool alone)
        {
            foreach (var call in e.DescendantNodesAndSelf().OfType<InvocationExpressionSyntax>())
            {
                if (!(model.GetSymbolInfo(call).Symbol is IMethodSymbol method))
                    return false;
                if (IsQuiet(method) || Changes(method))
                    continue;
                // Unity's Transform calls nothing of the game's: `target.transform.Translate(...)` after another
                // change of the same Transform is the same Edit's
                if (IsUnity(method.ContainingType) && method.ContainingType.Name == "Transform")
                    continue;
                // The call that is the statement: a method of the reference's identity, or a helper handed it
                if ((call == Strip(e) || Strip(e) is ConditionalAccessExpressionSyntax conditional && conditional.WhenNotNull == call)
                    && (alone || Known((method.ReducedFrom ?? method).OriginalDefinition) is Facts callee && callee.World == Access.None && !callee.Entity && callee.Transform == Access.None
                        && !callee.Components.Any(b => b.Parameter == null && b.Use != Access.None)))
                    continue;
                return false;
            }
            return !e.DescendantNodesAndSelf().Any(n => n is AwaitExpressionSyntax || n is LambdaExpressionSyntax);
        }

        // The first reference a statement changes a component of.
        Held Written(StatementSyntax s)
        {
            foreach (var e in s.DescendantNodesAndSelf().OfType<ExpressionStatementSyntax>())
                if (WriteOf(e.Expression) is Held held)
                    return held;
            return null;
        }

        // Whether a statement writes a field the reference itself is reached through (`target.next = ...` where the
        // Edit is of `target.next.next`): what follows names another entity, so it is the last of its Edit.
        bool Moves(StatementSyntax s, Held held)
        {
            var path = held.Variable != null || held.Entity == null ? new List<ISymbol>() : held.Entity.DescendantNodesAndSelf().OfType<SimpleNameSyntax>()
                .Select(n => model.GetSymbolInfo(n).Symbol).Where(symbol => symbol is IFieldSymbol || symbol is IPropertySymbol).ToList();
            if (path.Count == 0)
                return false;
            foreach (var target in Writes(s))
                for (var e = Strip(target); e != null; e = e is MemberAccessExpressionSyntax up ? Strip(up.Expression) : e is ElementAccessExpressionSyntax element ? Strip(element.Expression) : null)
                    if (e is MemberAccessExpressionSyntax access && model.GetSymbolInfo(access).Symbol is ISymbol field && path.Any(p => Same(p, field)))
                        return true;
            return false;
        }

        // `if (...) return;` at a method's own top level, and `if (...) continue;` at a loop's: `leave` is the word
        // that ends the statements there, or null where neither does.
        static bool IsGuard(StatementSyntax s, string leave) =>
            s is IfStatementSyntax test && test.Else == null && (leave == "return" ? OnlyReturns(test.Statement) : leave == "continue" && OnlyContinues(test.Statement));

        static bool OnlyContinues(StatementSyntax s) =>
            s is ContinueStatementSyntax || s is BlockSyntax block && block.Statements.Count == 1 && block.Statements[0] is ContinueStatementSyntax;

        static bool Leaves(StatementSyntax s, string leave) =>
            leave == "return" ? s is ReturnStatementSyntax last && last.Expression == null : s is ContinueStatementSyntax;

        // A term of a guard that says the reference names nothing: `target == null`, `!target`, `target is null`.
        bool IsMissing(ExpressionSyntax term, Held held)
        {
            term = Strip(term);
            ExpressionSyntax tested = null;
            switch (term)
            {
                case BinaryExpressionSyntax b when b.IsKind(SyntaxKind.EqualsExpression) && IsNull(b.Left) != IsNull(b.Right):
                    tested = IsNull(b.Right) ? b.Left : b.Right;
                    break;
                case PrefixUnaryExpressionSyntax not when not.IsKind(SyntaxKind.LogicalNotExpression):
                    tested = Strip(not.Operand) is MemberAccessExpressionSyntax access && IsGodotAlive(access) ? access.Expression : not.Operand;
                    break;
                case IsPatternExpressionSyntax pattern when pattern.Pattern is ConstantPatternSyntax constant && IsNull(constant.Expression):
                    tested = pattern.Expression;
                    break;
            }
            return tested != null && HeldOf(tested, code) is Held of && of.Kind == Hold.Reference && !of.Transform && SameKey(of, held);
        }

        bool GuardFolds(StatementSyntax s, Held held) =>
            Disjuncts(((IfStatementSyntax)s).Condition).All(term => IsMissing(term, held) || Works(term, held));

        // What follows a guard, to the end of the method or of the loop's body: guards of the same reference,
        // statements that only change it, and a last `return;` or `continue;`.
        bool RestFolds(IReadOnlyList<StatementSyntax> statements, int from, Held held, string leave)
        {
            bool writes = false;
            for (int i = from; i < statements.Count; i++)
            {
                var s = statements[i];
                if (Leaves(s, leave) && i == statements.Count - 1)
                    break;
                if (IsGuard(s, leave))
                {
                    if (!GuardFolds(s, held))
                        return false;
                    continue;
                }
                if (!Folds(s, held, false) || Moves(s, held) && i < statements.Count - 1)
                    return false;
                writes = true;
            }
            return writes;
        }

        // Folds the statements from `at` into one Edit where they change one reference's component and nothing else.
        // Gives how many statements it wrote, or 0.
        int Fold(IReadOnlyList<StatementSyntax> statements, int at, int depth, string leave)
        {
            if (code == null)
                return 0;
            var s = statements[at];
            if (leave == "return" && !code.Method.ReturnsVoid)
                leave = null;
            // `if (target == null || target.health <= 0) return;` and a rest that only changes `target`: the Edit's
            // block is skipped where the entity has none, and tests the rest inside. In a loop's body, the same
            // with `continue`
            if (leave != null && IsGuard(s, leave))
            {
                Held guarded = null;
                for (int i = at + 1; i < statements.Count && guarded == null; i++)
                    guarded = Written(statements[i]);
                if (guarded != null && KeyOf(guarded) != null && ChangingOf(guarded) == null && GuardFolds(s, guarded) && RestFolds(statements, at + 1, guarded, leave))
                {
                    // Of the guard's terms, what tests the reference is the Edit's own skip, what reads its component
                    // is tested in the block, and the rest is the code's own test, which stays where it is: an
                    // entity it turns away does nothing more
                    var terms = Disjuncts(((IfStatementSyntax)s).Condition).ToList();
                    var missing = terms.Where(term => IsMissing(term, guarded)).ToList();
                    var own = terms.Where(term => !missing.Contains(term) && !Names(term, guarded)).ToList();
                    if (missing.Count > 0 || own.Count < terms.Count)
                    {
                        From(s);
                        if (own.Count > 0)
                            Line(depth, "if (" + string.Join(" || ", own.Select(Expression)) + ") " + leave + ";");
                        var region = statements.Skip(at).ToList();
                        Edit(guarded, region, depth, true, inner => Guarded(statements, at, inner, guarded, leave, own), missing.Count > 0 ? leave : null, missing.Count > 0);
                        return statements.Count - at;
                    }
                }
            }
            var held = Written(s);
            if (held == null || ChangingOf(held) != null || !Folds(s, held, false))
                return 0;
            int count = 1;
            if (KeyOf(held) != null)
                while (at + count < statements.Count && !Moves(statements[at + count - 1], held) && Folds(statements[at + count], held, false))
                    count++;
            // One expression statement is written where expression statements are
            if (count == 1 && s is ExpressionStatementSyntax)
                return 0;
            // `if (target != null && cooldown <= 0) target.health -= ...;`: the code's own tests stay outside the Edit
            // (an entity they turn away logs nothing), and so does the test of the reference where something is
            // worked out for the block
            if (count == 1 && s is IfStatementSyntax test && test.Else == null)
            {
                var terms = Conjuncts(test.Condition).ToList();
                var present = terms.Where(term => IsPresent(term, held)).ToList();
                var own = terms.Where(term => !present.Contains(term) && !Names(term, held)).ToList();
                if (present.Count > 0 || own.Count > 0)
                {
                    var inside = terms.Where(term => !present.Contains(term) && !own.Contains(term)).ToList();
                    var outer = capture;
                    capture = new List<Captured>();
                    bool worked = Edit(held, new SyntaxNode[] { s }, depth + 1, true, inner =>
                    {
                        From(s);
                        if (inside.Count > 0)
                            Embedded("if (" + string.Join(" && ", inside.Select(Term)) + ")", test.Statement, inner);
                        else if (test.Statement is BlockSyntax block)
                            Statements(block.Statements, inner, null);
                        else
                            Statement(test.Statement, inner);
                    }, asked: present.Count > 0 || AsksItself(test.Statement, held));
                    var lines = capture;
                    capture = outer;
                    From(s);
                    var conditions = new List<string>();
                    if (present.Count > 0 && worked)
                        conditions.Add(TheWorld(s) + ".Has<" + TypeText(held) + ">(" + EntityOf(held, s) + ")");
                    conditions.AddRange(own.Select(Term));
                    if (conditions.Count == 0)
                    {
                        Replay(lines, 1);
                        return 1;
                    }
                    Line(depth, "if (" + string.Join(" && ", conditions) + ")");
                    Line(depth, "{");
                    Replay(lines, 0);
                    Line(depth, "}");
                    return 1;
                }
            }
            Edit(held, statements.Skip(at).Take(count).ToList(), depth, true, inner =>
            {
                for (int i = at; i < at + count; i++)
                    Statement(statements[i], inner);
            }, asked: statements.Skip(at).Take(count).All(one => AsksItself(one, held)));
            return count;
        }

        // Whether a statement asks for the reference itself: `target?.Hurt(1);`, `if (target != null) target.hp -= 1;`
        bool AsksItself(StatementSyntax s, Held held) =>
            s is ExpressionStatementSyntax e ? Strip(e.Expression) is ConditionalAccessExpressionSyntax
            : s is BlockSyntax block ? block.Statements.All(inner => AsksItself(inner, held))
            : s is IfStatementSyntax test && (Conjuncts(test.Condition).Any(term => IsPresent(term, held)) && test.Else == null || AsksItself(test.Statement, held) && (test.Else == null || AsksItself(test.Else.Statement, held)));

        // `outside`: the first guard's terms that were tested before the Edit.
        void Guarded(IReadOnlyList<StatementSyntax> statements, int at, int depth, Held held, string leave, List<ExpressionSyntax> outside = null)
        {
            for (int i = at; i < statements.Count; i++)
            {
                var s = statements[i];
                if (Leaves(s, leave))
                    return;
                if (!IsGuard(s, leave))
                {
                    Statement(s, depth);
                    continue;
                }
                From(s);
                var terms = Disjuncts(((IfStatementSyntax)s).Condition).Where(term => !IsMissing(term, held) && !(i == at && outside != null && outside.Contains(term))).ToList();
                if (terms.Count == 0)
                    continue;
                Line(depth, "if (!(" + string.Join(" || ", terms.Select(Expression)) + "))");
                Line(depth, "{");
                Guarded(statements, i + 1, depth + 1, held, leave);
                Line(depth, "}");
                return;
            }
        }

        // ---- What a shape costs ----

        // Only a [Simulate] method runs for its entities on threads (a handler, a command and a view run one at a
        // time), and a helper may be called by one: the hints below are about those.
        // A coroutine's code, and any task's (a method that starts a coroutine is one), runs for one entity at a time
        // as well: nothing there is on threads.
        bool Threaded => !IsWaiting(code.Method) && (code.Entry ? Has(code.Method, "Simulate") && PerEntity(code.Method) : !StartsTasks(code.Method));

        // A [Simulate] method runs for each entity that has what it is handed: an identity's own entity, or a static
        // method's components, its entity, its filters. A static one handed none of them runs once a tick, with no
        // entities to run on threads, whatever its loops do.
        bool PerEntity(IMethodSymbol method) =>
            !method.IsStatic || Filters(method).Any()
            || method.Parameters.Any(p => IsComponent(p.Type) && !IsRow(p.Type) || IsIdentity(p.Type) || IsPurr(p.Type, "Entity") || IsPurr(p.Type, "LocalEntity"));

        static bool HoldsShared(INamedTypeSymbol type) =>
            type.GetMembers().OfType<IFieldSymbol>().Any(f => !f.IsStatic && !f.IsConst && (f.Type.SpecialType == SpecialType.System_String || IsShared(f.Type)
                || IsPurr(f.Type, "Grid2") || IsPurr(f.Type, "Grid3")));

        readonly HashSet<(IMethodSymbol, ITypeSymbol)> costsSaid = new HashSet<(IMethodSymbol, ITypeSymbol)>();
        readonly HashSet<(IMethodSymbol, string)> movesSaid = new HashSet<(IMethodSymbol, string)>();

        // An Edit Purr can't put off keeps its method on one thread: said where the Edit is, with what to write.
        // For calls inside expressions (`inline`), once for all of a method's that change one type; and for a Transform,
        // once for all of a method's that change one entity's, which are several Edits where one reads another's place.
        void Costs(Held held, IReadOnlyList<SyntaxNode> region, bool inline = false)
        {
            if (!Threaded)
                return;
            var at = region[0];
            string method = code.Said;
            if (held.Transform)
            {
                if (KeyOf(held) is string moved && !movesSaid.Add((code.Method, moved)))
                    return;
                // ...said by the method's name where a call moves it (Identity.Entities, Beyond)
                if (MovedBy(at) is string moving)
                {
                    ReportThread(at, "PCS0903", MovedWords(moving, NamedBy(held.Entity)));
                    return;
                }
                ReportThread(at, "PCS0903", $"Changing another entity's `transform` keeps `{method}` on one thread. Send that entity an event (`{held.Entity}.{EntityWord}.Send(new MoveTo {{ ... }})`) and set `transform.localPosition` in its own `[On<MoveTo>]` method.");
                return;
            }
            string type = held.Type.Name;
            bool said = inline && !costsSaid.Add((code.Method, held.Type));
            if (!said && code.Self != null && Same(code.Self.Type, held.Type) && code.Self.Use != Access.None)
                ReportThread(at, "PCS0906", $"Changing another entity's `{type}` from a `{type}` method keeps `{method}` on one thread. Send that entity an event (`{held.Entity}.{EntityWord}.Send(new ...)`) and change the fields in `{type}`'s own `[On<T>]` method.");
            else if (!said && HoldsShared(held.Type))
                ReportThread(at, "PCS0905", $"`{type}` holds text, a list or a grid, so changing it through a reference keeps `{method}` on one thread. Move the fields this changes into a separate identity that holds only numbers, vectors and entities.");
            foreach (var call in region.SelectMany(n => n.DescendantNodesAndSelf()).OfType<InvocationExpressionSyntax>())
            {
                if (!(model.GetSymbolInfo(call).Symbol is IMethodSymbol called) || !(ChangesItsOwn(called) || OfTasks(called)) || !(Known((called.ReducedFrom ?? called).OriginalDefinition) is Facts callee))
                    continue;
                if (callee.World != Access.None || callee.Entity || callee.Placed && callee.Transform == Access.Read && !OfTasks(called))
                    ReportThread(call, "PCS0904", $"`{called.Name}` does more than change its own fields, so calling it for another entity keeps `{method}` on one thread. Keep only the changes to `{type}`'s fields in it, or send the entity an event.");
            }
        }

        // A loop over FindAll<T>() that changes its rows goes through the World for each, a query's rows being
        // read: where it also reads them outside the change, Purr can't put the changes off.
        readonly HashSet<ISymbol> changedRows = new HashSet<ISymbol>(SymbolEqualityComparer.Default);

        bool ChangedRow(SyntaxNode at, Held held)
        {
            if (held.Variable == null || held.Transform || !code.Found.TryGetValue(held.Variable, out var loop))
                return false;
            if (Threaded && changedRows.Add(held.Variable))
                ReportThread(at, "PCS0907", $"This loop both reads and changes the `{held.Type.Name}` of the entities it finds, which keeps `{code.Said}` on one thread. Read `{held.Variable.Name}.Previous()`, or move the change to a [Simulate] method of `{held.Type.Name}`.");
            return true;
        }

        // The class a reference says its entity has: the class its C# type is, and null for one that says nothing.
        // `known`: this can be read off the C# here. A name typed by a class reads that class's entities or, written
        // as a plain entity, any entity's: of the code's own class the method is on one thread either way, and of
        // another the schedule is asked. A GameObject's or a Transform's local is given whatever its lines give it,
        // and is not known. `untyped`: the field or the parameter that holds a plain one, where the code names it
        // directly and its type could say a class (a GameObject, a Transform, an Entity).
        INamedTypeSymbol ClassSaid(Held held, out ISymbol untyped, out bool known)
        {
            untyped = null;
            known = true;
            // A row of a loop, and a name the lowering gave it: its own class's
            if (held.Variable != null || held.Entity == null)
                return held.Type;
            for (var e = Strip(held.Entity); e != null;)
            {
                var symbol = model.GetSymbolInfo(e).Symbol;
                // What is asked of the entity is the entity's still: its components, its GameObject, its Transform
                if (e is InvocationExpressionSyntax call && ApiOf(symbol as IMethodSymbol) == Api.GetComponent
                    || symbol is IPropertySymbol of && IsUnity(of.ContainingType) && (of.Name == "gameObject" || of.Name == "transform"))
                {
                    var receiver = ReceiverOf(e);
                    if (receiver == null)
                        break;
                    e = Strip(receiver);
                    continue;
                }
                var type = model.GetTypeInfo(e).Type as INamedTypeSymbol;
                if (type != null && IsIdentity(type))
                    return type;
                if (type != null && (symbol is IFieldSymbol field && !field.IsStatic || symbol is IParameterSymbol)
                    && (IsUnity(type) && (type.Name == "GameObject" || type.Name == "Transform") || IsPurr(type, "Entity")))
                {
                    untyped = symbol;
                    return null;
                }
                break;
            }
            known = false;
            return null;
        }

        // Whether every entity the code runs for has the class: its own, or one it uses with no test.
        bool OwnHas(INamedTypeSymbol type) =>
            RunsAny(f => f.Self != null && Same(f.Self.Type, type) || f.Components.Any(b => b.Parameter == null && Same(b.Type, type)));

        // A read, through a reference, of a component the method also changes: its own entity's (another thread may
        // be changing the one it reads), or one through a reference (Purr can't put that change off). A test of
        // whether the entity has one is no read of its values: beside a change through a reference it costs nothing.
        // `inWorld`: the read is of the other entity's place in the world, which is not kept as the tick started.
        // `by`: the read is a method's, called for the entity (Identity.Entities, Beyond): said first.
        void ReadsWhatItChanges(SyntaxNode at, Held held, bool test, bool inWorld = false, string by = null)
        {
            if (!Threaded)
                return;
            string told(string message) => by == null ? message : by + ". " + message;
            // (what is kept beside a body is the body to the code: Unity.Physics2D.Weight, Unity.Physics.Beside)
            string type = held.Transform ? "Transform" : IsBodyWeight2D(held.Type) || IsBodyTarget2D(held.Type) ? "PurrRigidbody2D"
                : IsBesideBody(held.Type) ? "PurrRigidbody" : (held.Of ?? held.Type).Name;
            string name = held.Variable?.Name ?? held.Entity?.ToString() ?? type;
            bool own = held.Transform
                ? MovesItself
                : RunsAny(f => f.Self != null && Same(f.Self.Type, held.Type) && f.Self.Use == Access.Write
                    || f.Components.Any(b => Same(b.Type, held.Type) && b.Use == Access.Write && (f == code || b.Parameter == null || f.Entry)));
            string what = held.Transform ? "transform" : type;
            // Whose the read is decides it. A reference that says a class the code's own entity has reads the
            // code's own kind, and one that says nothing (a GameObject, a Transform) reads any entity: the method is
            // on one thread, whatever the game. One that says another class reads none of the code's own entities
            // unless one of them has that class too, which only the whole game shows: said where the schedule's
            // reason for the method begins as purrc's two for such a read do (Lowerer.Identity.Threads.cs). The
            // place in the world reads what is above the entity too, and that is asked the same way: through a
            // reference that says a class purrc takes it as a read of that class's entities and of the ones that
            // can be above them, and of no other,
            // so the method keeps its threads unless one of its own entities is among those
            var said = ClassSaid(held, out var untyped, out bool known);
            string asks = known && (said == null || OwnHas(said)) ? null : $"it changes {type} and reads";
            // `.Previous()` is a simulated script's (`Previous<T>() where T : SimulatedIdentity`) and a held body's
            // (`PurrRigidbody`, `PurrRigidbody2D`): offered where what names the entity is one, and not for a
            // Transform or a GameObject held as itself, which has none
            var holds = held.Variable != null ? TypeHeld(held.Variable)
                : held.Entity != null && held.Entity.SyntaxTree == model.SyntaxTree ? model.GetTypeInfo(held.Entity).Type
                : held.Transform ? null : held.Type;
            bool previous = holds != null && (IsIdentity(holds) || IsKeptBody(holds));
            if (own && inWorld)
                ReportThread(at, "PCS0902", told($"`{code.Said}` changes its own `transform` and reads another entity's, so it runs on one thread."
                    + (previous ? $" If `{name}` has no parent and its place at the start of the tick will do, read `{name}.Previous().transform.localPosition`." : "")), asks);
            else if (own)
                ReportThread(at, "PCS0902", told($"`{code.Said}` changes its own `{what}` and {(test ? "checks whether another entity has one" : "reads another entity's")}, so it runs on one thread."
                    + (previous ? $" If the value at the start of the tick will do, {(test ? "check" : "read")} `{name}.Previous()`." : "")), asks);
            else if (!test && !held.Transform && code.Edited.Contains(held.Type))
                ReportThread(at, "PCS0902", told($"`{code.Said}` reads a `{type}` and changes one through a reference, so it runs on one thread."
                    + (previous ? $" If the value at the start of the tick will do, read `{name}.Previous()`." : "")));
            // ...and where the read is through a field or a parameter that says nothing, saying what it holds may be
            // all it takes: held to purrc's own words for it, which name a class that would do and are said only
            // where one would (of a place in the world too, then). Asked of a method that changes the component,
            // since the words begin with that
            if (own && untyped != null)
            {
                string declared = TypeHeld(untyped).Name;
                string place = untyped is IParameterSymbol ? "parameter" : "field";
                string still = declared == "GameObject" ? $"`{untyped.Name}.gameObject` still gives its GameObject" : declared == "Transform" ? $"`{untyped.Name}.transform` still gives its Transform" : $"`{untyped.Name}.entity` still gives its entity";
                ReportThread(at, "PCS0911", told($"`{untyped.Name}` is {(declared == "Entity" ? "an" : "a")} `{declared}`, so it could be any entity, which keeps `{code.Said}` on one thread. Give the {place} the class it holds: `{(untyped is IParameterSymbol ? "" : "public ")}Enemy {untyped.Name}{(untyped is IParameterSymbol ? "" : ";")}`. {still}."),
                    $"it changes {type} and reads other entities' through its World or a query: through an 'Entity<");
            }
        }
    }
}
