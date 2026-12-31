// References: an identity the code holds that is not its own entity's. `public Enemy target;` is a field that names
// an entity (Purr's `Entity`), and so is a local, a parameter the code uses as one, an element of a list, a field of
// an event, what `x.GetComponent<T>()` gives for another entity and the row of a loop over FindAll<T>(). What the code
// reads through one is read through the World (`world.Get<Enemy>(target).health`; `Has` for a test against null;
// `GetPrevious` after `.Previous()`), and what it changes is changed in an Edit, a statement of its own:
// `world.Edit<Enemy>(target, enemy) { enemy.health -= damage; }`. Each statement is written where it stands, whole, with
// what it reads in it. Making that fast is purrc's, which has the types and does it for every front end: it puts such
// an Edit off to the end of the system, which keeps the system on every thread, works out in the row what the block
// takes of it (compiler/src/gather_codegen.inc), and makes neighbouring Edits of one component one (compiler/src/edits.c).
// Moving code here would be deciding the same from the C# alone, where a member may be kept in another component than
// the one it is written on. A method that can't be on threads gets a hint that says why and what to write.

using System;
using System.Collections.Generic;
using System.Globalization;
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
            public bool OfOwn;                  // Reference: of the code's own entity, a component beside one it looked up (WeightHeld2D), or one it may have added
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
            public bool Owned;                  // The players' objects: its rows have an Owner, and are read with it (Identity.Players)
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
            if (HasPrefabs && IsPrefabValue(e, m))
                return null;
            // A field the class keeps its own body in is that body, as GetComponent<Rigidbody>() there would be
            if (f != null && !(e is InvocationExpressionSyntax) && f.Inline.TryGetValue(e, out var kept))
                return new Held { Kind = Hold.Own, Type = type, Bound = kept };
            switch (e)
            {
                case ThisExpressionSyntax _:
                    return f?.Self == null ? null : new Held { Kind = Hold.Own, Type = type, Bound = f.Self };
                // (`base.size` is the same entity's: the class the member is of says which component)
                case BaseExpressionSyntax _:
                    return f?.Self == null ? null : new Held { Kind = Hold.Own, Type = f.Self.Type, Bound = f.Self };
                case InvocationExpressionSyntax call:
                {
                    var api = ApiOf(m.GetSymbolInfo(call).Symbol as IMethodSymbol);
                    var receiver = ReceiverOf(call);
                    if (api == Api.GetComponent)
                    {
                        if (f != null && f.Inline.TryGetValue(call, out var inline))
                            return new Held { Kind = Hold.Own, Type = type, Bound = inline };
                        if (f != null && f.Asked.Contains(call))
                            return new Held { Kind = Hold.Reference, Type = type, Entity = receiver, OfOwn = true };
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
                        if (f.Given.TryGetValue(symbol, out var given))
                            return new Held { Kind = Hold.Reference, Type = type, Entity = e, Previous = PreviousOf(given, f) };
                    }
                    // (A chain's lambda is handed an element: a reference like any other, Lowerer.Linq.cs)
                    if (symbol is IParameterSymbol p && p.ContainingSymbol is IMethodSymbol lambda && lambda.MethodKind == MethodKind.AnonymousFunction && !IsChainLambda(lambda, m))
                        return new Held { Kind = Hold.Edited, Type = type, Variable = symbol };
                    // `target.Previous() is Truck truck`, and `var seen = target.Previous();`, stay the reference as the tick started
                    if (symbol is ILocalSymbol && testedBefore.Contains(symbol))
                        return new Held { Kind = Hold.Reference, Type = type, Entity = e, Previous = true };
                    // (one declared after it's read, or in its own value, is half-typed code: `Unit one = one;`)
                    if (symbol is ILocalSymbol local && local.DeclaringSyntaxReferences.FirstOrDefault()?.GetSyntax() is VariableDeclaratorSyntax declarator && declarator.Initializer != null
                        && declarator.SyntaxTree == e.SyntaxTree && declarator.Span.End <= e.SpanStart && HeldOf(declarator.Initializer.Value, f) is Held from && from.Previous)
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
            // ...and a CharacterController's `enabled`, which Unity's is its Collider's (Unity.Controller), and an obstacle's, its
            // Behaviour's (Unity.Agents)
            if (IsControllerEnabled(symbol, on, ModelFor(f)) || AgentTypeOf(access, symbol, ModelFor(f)) != null)
                return HeldOf(on, f);
            return null;
        }

        // The component `a.b` is kept in, where that is one beside what `a` names: a CharacterController's size is its
        // entity's capsule's and its `rewind` the body's (Unity.Controller), a Rigidbody2D's mass the Weight's
        // (Unity.Physics2D.Weight), a Rigidbody's constraints the BodySettings' (Unity.Physics.Beside). A set of one is an
        // Edit of that component, and a read of one is a read of it. Null for any other member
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

        // A parameter of an identity's type is the component the caller holds (its fields are read and written where
        // they are, the fast way) while the code uses nothing else of it. Tested against null, compared, kept, passed
        // on as an entity, or asked for its entity, its transform or another component, it is a reference: an Entity.
        // A [Command]'s is what the caller sends, a reference; a [Simulate], [On<T>] or [View] is handed its own entity's.
        bool IsReferenceParameter(IParameterSymbol p)
        {
            if (p == null || !IsIdentity(p.Type))
                return false;
            p = p.OriginalDefinition;
            // The object of whoever sent the command is no component of the command's own entity (Identity.Players)
            if (IsSenderObject(p))
                return true;
            // A prefab is a value the caller hands over, no component of an entity's (Identity.Prefabs)
            if (prefabs.Contains(p))
                return true;
            // ...and a method of an interface hands each class's the entity, which each reads as it does (Identity.Interfaces)
            if (p.ContainingSymbol is IMethodSymbol of && IsSimulatedInterface(of.ContainingType))
                return true;
            if (p.ContainingSymbol is IMethodSymbol function && TakesNode(function)) // (Lowerer.Godot.Components.cs)
                return false;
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
            if (whole.Contains(p)) // What's called on it reaches more of its object (Identity.Whole)
                return true;
            // A constructor sets the value's fields and changes nothing it is handed: it asks the World (Lowerer.Small.cs)
            if (p.ContainingSymbol is IMethodSymbol { MethodKind: MethodKind.Constructor })
                return true;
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
                    int count = SpawnSets(list, i, out var spawn, out var named, out var sets, out var aliases, out var skipped);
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
                    // ...and what a line further down sets of it
                    if (unitys && named is ILocalSymbol)
                        foreach (var set in list.Skip(i + count).SelectMany(s => s.DescendantNodes()).OfType<AssignmentExpressionSyntax>())
                            if (set.IsKind(SyntaxKind.SimpleAssignmentExpression) && Strip(set.Left) is MemberAccessExpressionSyntax target && Strip(target.Expression) is IdentifierNameSyntax of
                                && model.GetSymbolInfo(of).Symbol is ILocalSymbol local && (Same(local, named) || aliases.Any(a => Same(a.Local, local)))
                                && model.GetSymbolInfo(target).Symbol is ISymbol field && IsIdentity(field.ContainingType) && !setWhereMade.ContainsKey(field))
                                setWhereMade[field] = set.FirstAncestorOrSelf<StatementSyntax>();
                    // ...and what the lines after read and call of it, which its `Awake` hasn't run for yet
                    if (unitys && named is ILocalSymbol)
                        foreach (var asked in list.Skip(i + 1).SelectMany(s => s.DescendantNodes()).OfType<MemberAccessExpressionSyntax>())
                            if (Strip(asked.Expression) is IdentifierNameSyntax on && model.GetSymbolInfo(on).Symbol is ILocalSymbol local && (Same(local, named) || aliases.Any(a => Same(a.Local, local)))
                                && !skipped.Contains(asked) && !(asked.Parent is AssignmentExpressionSyntax whole && whole.Left == asked && whole.IsKind(SyntaxKind.SimpleAssignmentExpression))
                                && model.GetSymbolInfo(asked).Symbol is ISymbol { IsStatic: false } member && IsIdentity(member.ContainingType) && !askedWhereMade.ContainsKey(member.OriginalDefinition))
                                askedWhereMade[member.OriginalDefinition] = asked.FirstAncestorOrSelf<StatementSyntax>();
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
                    case BinaryExpressionSyntax b when (b.IsKind(SyntaxKind.EqualsExpression) || b.IsKind(SyntaxKind.NotEqualsExpression)) && NamesNone(b.Left) != NamesNone(b.Right):
                        if (HeldOf(NamesNone(b.Right) ? b.Left : b.Right, f)?.Kind == Hold.Reference)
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
                    // One of Godot's tree is there (Godot.Tree)
                    case ConditionalAccessExpressionSyntax conditional when GodotTreeOf(conditional.Expression, m, out _) == GodotTree.None:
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
                        if (OpenPropertyRead(binding, f))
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
                case BinaryExpressionSyntax b when (b.IsKind(SyntaxKind.EqualsExpression) || b.IsKind(SyntaxKind.NotEqualsExpression)) && (NamesNone(b.Left) || NamesNone(b.Right)):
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
                    if (declared != null && IsWritten(original) && IsIdentity(declared.Type))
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

        // Whether a statement changes only what is beside the component of a Godot node's class (`ball.Stop();`, which
        // sets its velocity): the Edit is of that alone, and what a method reads of the class is read through the World
        bool ChangesBeside(Held held, SyntaxNode statement) =>
            held.Beside != null && !statement.DescendantNodesAndSelf().OfType<ExpressionSyntax>().Any(e =>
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
            if (NamedByTest(e) is string kept && !IsAnyCollider(model.GetTypeInfo(e).Type)) // (Lowerer.Maybe.cs)
                return kept;
            if (chainKept.Count > 0 && chainKept.TryGetValue(e, out var found)) // (Lowerer.Forms.Chained.cs)
                return found;
            if (IsSimulatedInterface(model.GetTypeInfo(e).Type))
                return InterfaceEntity(e);
            if (PhysicsEntityText(e) is string physical)
                return physical;
            var symbol = model.GetSymbolInfo(e).Symbol;
            if (symbol is IPropertySymbol p && IsUnity(p.ContainingType) && (p.Name == "gameObject" || p.Name == "transform"))
            {
                var of = ReceiverOf(e);
                return of == null || code != null && SelfEntity(of, code) ? OwnEntity(e) : ObjectText(of);
            }
            if (symbol is ILocalSymbol alias && code != null && code.TransformAliases.Contains(alias))
                return OwnEntity(e);
            // `t.parent`, `t.root`: the entity above the one `t` is of
            if (IsAbove(symbol))
                return AboveEntity(e, (IPropertySymbol)symbol);
            var held = HeldOf(e, code);
            if (held == null)
                return HasPrefabs && IsPrefabValue(e, model) ? NotAnEntity(e, e) : Plain(e);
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
            if (held.OfOwn)
                return OwnSays(type);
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
            return held.Variable != null ? RowName(held.Variable) + (KeptRow(held.Variable) ? "" : ".entity") : IsLink(held.Type) ? EntityText(held.Entity) : ObjectText(held.Entity);
        }

        // The component a reference names, where its fields are read: the name an Edit's block has it under, or a
        // copy read through the World.
        string ReferenceComponent(Held held, SyntaxNode at)
        {
            var edit = EditingOf(held);
            if (edit != null)
                return edit.Name;
            ReadsNow(held, at);
            // Every read is written where the C# has it: purrc makes equal ones one, where nothing between them can change it
            return TheWorld(at) + (held.Previous ? ".GetPrevious<" : ".Get<") + TypeText(held) + ">(" + EntityOf(held, at) + ")";
        }

        // A read of what a reference names as it is now
        void ReadsNow(Held held, SyntaxNode at)
        {
            if (code != null && !held.Previous && !ChangedRow(at, held))
                ReadsWhatItChanges(at, held, false);
        }

        // The component an expression holds, as Purr names it where the code is handed one.
        string ComponentText(Held held, ExpressionSyntax e)
        {
            switch (held.Kind)
            {
                case Hold.Own:
                    return held.Bound?.Name ?? "default";
                case Hold.Lookup:
                    return LookedUp(held.Variable) ?? held.Variable.Name;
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
            if (code != null && !held.Previous)
                ReadsWhatItChanges(e, held, true);
            string has = TheWorld(e) + (held.Previous ? ".HasPrevious<" : ".Has<") + TypeText(held) + ">(" + EntityOf(held, e) + ")";
            return present ? has : "!" + has;
        }

        // `a.b` where `a` is an identity: a field of a component the code is handed, of a row's, or read through
        // the World for a reference.
        string HeldField(MemberAccessExpressionSyntax m, ISymbol symbol, Held held)
        {
            if (held.Kind != Hold.Reference)
                return IdentityField(m, symbol, ComponentText(held, m.Expression));
            var edit = EditingOf(held);
            if (edit == null && IsChanged(m) && !ChangedThrough(m, symbol))
                return held.Previous
                    ? RefuseAt(m, "PCS0528", $"`{m.Expression}` is the entity from the start of the tick, which can't be changed. Write to `{((m.Expression as InvocationExpressionSyntax)?.Expression is MemberAccessExpressionSyntax now ? now.Expression.ToString() : "the reference")}.{symbol.Name}`.")
                    : RefuseAt(m, "PCS0528", $"Change another entity's `{symbol.Name}` in its own statement: `{m} = ...;`. Put the value in a local first.");
            return IdentityField(m, symbol, ReferenceComponent(held, m));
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

        // ---- Writes: an Edit each ----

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
            if (!IsWritten(original))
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
                if (writtenByAny && HeldOf(argument.Expression, code) is Held given && HandedAs(given, parameter.Type, argument.Expression, code) is Held passed
                    && passed.Kind == Hold.Reference && !passed.Previous)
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
            Edit(held, e, depth, inner =>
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

        // Writes the Edit a statement is: the block is the statement as it reads, in the order it reads it. Nothing is
        // moved out of it and no other statement is taken into it: purrc does both where it can tell that nothing changes
        // (a value the block takes of the row is worked out in the row, compiler/src/gather_codegen.inc, and neighbouring
        // Edits of one component are one, compiler/src/edits.c), of the types it has checked and for every front end.
        // `asked`: the statement is the developer's own test of the reference (`target?.Hit(2);`), which the Edit's skip
        // stands for, so it is `Maybe(entity)`, and purrc says nothing where there is none.
        void Edit(Held held, ExpressionSyntax statement, int depth, Action<int> block, bool asked)
        {
            if (ParallelEditRefused(statement, TypeText(held)))
                return;
            string entity = EntityOf(held, statement);
            var edit = new Editing { Of = held, Key = KeyOf(held), Name = EditName(held), Entity = entity, Reads = ChangesBeside(held, statement) };
            if (!edit.Reads)
                Costs(held, statement);
            var outer = capture;
            capture = new List<Captured>();
            editing.Add(edit);
            block(depth + 1);
            editing.RemoveAt(editing.Count - 1);
            var lines = capture;
            capture = outer;
            From(statement);
            string maybe = asked ? "Maybe(" + entity + ")" : entity;
            if (lines.Count == 1 && AloneAt(lines[0].Text, edit, maybe) is string alone)
            {
                lines[0].Text = alone;
                Replay(lines, 1);
                return;
            }
            Line(depth, TheWorld(statement) + ".Edit<" + (edit.Reads ? held.Beside : TypeText(held)) + ">(" + maybe + ", " + edit.Name + ")");
            Line(depth, "{");
            Replay(lines, 0);
            Line(depth, "}");
        }

        // A block that is one call for the entity (`target.Hit(2);`) needs no Edit written: the call `at` it is one
        static string AloneAt(string line, Editing edit, string maybe)
        {
            foreach (var end in new[] { " at " + edit.Entity + ";", " at " + edit.Entity + " with " + edit.Name + ";" })
                if (line.EndsWith(end, StringComparison.Ordinal) && !HasWord(line.Substring(0, line.Length - end.Length), edit.Name))
                    return line.Substring(0, line.Length - end.Length) + " at " + maybe + ";";
            return null;
        }

        // Whether `text` names `word`, and not a member of that name (`marshal.Pace` is no `Pace`)
        static bool HasWord(string text, string word)
        {
            bool letter(int at) => at >= 0 && at < text.Length && (char.IsLetterOrDigit(text[at]) || text[at] == '_');
            for (int at = text.IndexOf(word, StringComparison.Ordinal); at >= 0; at = text.IndexOf(word, at + 1, StringComparison.Ordinal))
                if (!letter(at - 1) && !letter(at + word.Length) && !(at > 0 && text[at - 1] == '.'))
                    return true;
            return false;
        }

        void Replay(List<Captured> lines, int shallower)
        {
            foreach (var line in lines)
            {
                here = line.Here ?? here;
                Line(line.Depth - shallower, line.Text);
            }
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
            // What only reads a tilemap, or a box of cells (Unity.Tilemaps)
            if (IsTiles(owner) || IsGridLayout(owner))
                return TileMaps["Tilemap"].Asks.Contains(method.Name);
            if (IsBlock(owner))
                return !ChangesBlock(method);
            if (IsGodotLayer(owner) || IsGodotTileData(owner) || IsGodotRectInt(owner) || IsGodot(owner) && (owner.Name == "Variant" || method.Name is "ToLocal" or "ToGlobal")) // (Godot.Tiles)
                return !method.ReturnsVoid;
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

        // ---- What a shape costs ----

        // Only a [Simulate] method runs for its entities on threads (a handler, a command and a view run one at a
        // time), and a helper may be called by one: the hints below are about those.
        // A coroutine's code, and any task's (a method that starts a coroutine is one), runs for one entity at a time
        // as well: nothing there is on threads.
        bool Threaded => !IsWaiting(code.Method) && (code.Entry ? RunsAsTick(code.Method) && PerEntity(code.Method) : !StartsTasks(code.Method));

        // A [Simulate] method runs for each entity that has what it is handed: an identity's own entity, or a static
        // method's components, its entity, its filters. A static one handed none of them runs once a tick, with no
        // entities to run on threads, whatever its loops do.
        bool PerEntity(IMethodSymbol method) =>
            !method.IsStatic || Filters(method).Any()
            || method.Parameters.Any(p => IsComponent(p.Type) && !IsRow(p.Type) || IsIdentity(p.Type) || IsPurr(p.Type, "Entity") || IsPurr(p.Type, "LocalEntity"));

        static bool HoldsShared(INamedTypeSymbol type) =>
            type.GetMembers().OfType<IFieldSymbol>().Any(f => !f.IsStatic && !f.IsConst && (f.Type.SpecialType == SpecialType.System_String || IsShared(f.Type)
                || IsPurr(f.Type, "Grid2") || IsPurr(f.Type, "Grid3")));

        readonly HashSet<(IMethodSymbol, ITypeSymbol, string)> costsSaid = new HashSet<(IMethodSymbol, ITypeSymbol, string)>();
        readonly HashSet<(IMethodSymbol, string)> movesSaid = new HashSet<(IMethodSymbol, string)>();

        // An Edit Purr can't put off keeps its method on one thread: said where the Edit is, with what to write. Once for
        // all of a method's that change one entity's component, which are an Edit each and moved together; for calls inside
        // expressions (`inline`), once for all of a method's that change one type.
        void Costs(Held held, SyntaxNode at, bool inline = false)
        {
            if (!Threaded)
                return;
            string method = code.Said;
            // What this code has just made waits in its thread's queue, and starts with what the lines right after the one
            // that makes it set
            if (held.Variable == null && NamesMade(held.Entity, at))
            {
                if (movesSaid.Add((code.Method, KeyOf(held) ?? at.SpanStart.ToString(CultureInfo.InvariantCulture))) && (held.Transform || IsIdentity(held.Type)))
                    ReportThread(at, held.Transform ? "PCS0903" : "PCS0906", held.Transform && !IsGodotHost
                        ? $"Changing the `transform` of an object this code has just spawned keeps `{method}` on one thread. If that's too slow, spawn it in its place: `Instantiate(prefab, position, rotation)`."
                        : $"Setting this on an object the code has just spawned keeps `{method}` on one thread. If that's too slow, work out the value before the spawn and set it on the lines right after the one that spawns it.");
                return;
            }
            // ...and so does a component it has just added (one of its own entity's, asked for again, only where purrc finds
            // that the code can come by the line that adds it)
            if (held.Variable == null && IsIdentity(held.Type) && !held.Transform && (held.OfOwn || NamesAdded(held.Entity, at)))
            {
                if (costsSaid.Add((code.Method, held.Type, held.OfOwn ? "own" : "added")))
                    ReportThread(at, "PCS0906", $"Changing a `{held.Type.Name}` this code {(held.OfOwn ? "may have" : "has")} just added keeps `{method}` on one thread. If that's too slow, "
                        + (held.OfOwn ? $"change it in a [Simulate] method of `{held.Type.Name}`'s own." : $"give it its values as it is added: `AddComponent(new {held.Type.Name} {{ ... }})`."),
                        held.OfOwn ? AddedKeeps(held) : null);
                return;
            }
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
            bool said = !costsSaid.Add((code.Method, held.Type, inline ? "" : KeyOf(held) ?? at.SpanStart.ToString(CultureInfo.InvariantCulture)));
            if (!said && code.Self != null && Same(code.Self.Type, held.Type) && code.Self.Use != Access.None)
                ReportThread(at, "PCS0906", $"Changing another entity's `{type}` from a `{type}` method keeps `{method}` on one thread. Send that entity an event (`{held.Entity}.{EntityWord}.Send(new ...)`) and change the fields in `{type}`'s own `[On<T>]` method.");
            else if (!said && HoldsShared(held.Type))
                ReportThread(at, "PCS0905", $"`{type}` holds text, a list or a grid, so changing it through a reference keeps `{method}` on one thread. Move the fields this changes into a separate identity that holds only numbers, vectors and entities.");
            foreach (var call in at.DescendantNodesAndSelf().OfType<InvocationExpressionSyntax>())
            {
                if (!(model.GetSymbolInfo(call).Symbol is IMethodSymbol called) || !(ChangesItsOwn(called) || OfTasks(called)) || !(Known((called.ReducedFrom ?? called).OriginalDefinition) is Facts callee))
                    continue;
                if (callee.World != Access.None || callee.Entity || callee.Looks || callee.Placed && callee.Transform == Access.Read && !OfTasks(called))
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
                ReportThread(at, "PCS0907", $"This loop both reads and changes the `{held.Type.Name}` of the entities it finds, which keeps `{code.Said}` on one thread. Read `{held.Variable.Name}.Previous()`, or move the change to a [Simulate] method of `{held.Type.Name}`.",
                    ReadsKeep(held));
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
            string name = held.Variable?.Name ?? (held.Entity is CastExpressionSyntax or BinaryExpressionSyntax ? "(" + held.Entity + ")" : held.Entity?.ToString()) ?? type;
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
            string asks = known && (said == null || OwnHas(said)) ? null : $"*it changes {InSchedule(held)} and reads";
            // `.Previous()` is a simulated script's (`Previous<T>() where T : SimulatedIdentity`) and a held body's
            // (`PurrRigidbody`, `PurrRigidbody2D`): offered where what names the entity is one, and not for a
            // Transform or a GameObject held as itself, which has none
            var holds = held.Variable != null ? TypeHeld(held.Variable)
                : held.Entity != null && held.Entity.SyntaxTree == model.SyntaxTree ? model.GetTypeInfo(held.Entity).Type
                : held.Transform ? null : held.Type;
            // ...nor for one this code has just spawned, which wasn't there as the tick started
            bool spawned = held.Variable == null && NamesMade(held.Entity, at);
            bool previous = holds != null && (IsIdentity(holds) || IsKeptBody(holds)) && !spawned;
            string kept = spawned ? $" `{name}` was spawned here, so if that's too slow, keep what it was given in a local and use that." : "";
            if (own && inWorld)
                ReportThread(at, "PCS0902", told($"`{code.Said}` changes its own `transform` and reads another entity's, so it runs on one thread."
                    + (previous ? $" If `{name}` has no parent and its place at the start of the tick will do, read `{name}.Previous().transform.localPosition`." : kept)), asks);
            else if (own)
                ReportThread(at, "PCS0902", told($"`{code.Said}` changes its own `{what}` and {(test ? "checks whether another entity has one" : "reads another entity's")}, so it runs on one thread."
                    + (previous ? $" If the value at the start of the tick will do, {(test ? "check" : "read")} `{name}.Previous()`." : test ? "" : kept)), asks);
            // (not of a tilemap: what digs asks what's there first, and as the tick started two could take one tile)
            else if (!test && !held.Transform && code.Edited.Contains(held.Type) && !IsTiles(held.Type))
                ReportThread(at, "PCS0902", told($"`{code.Said}` reads a `{type}` and changes one through a reference, so it runs on one thread."
                    + (previous ? $" If the value at the start of the tick will do, read `{name}.Previous()`." : kept)), ReadsKeep(held));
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
                    $"it changes {InSchedule(held)} and reads other entities' through its World or a query: through an 'Entity<");
            }
        }
    }
}
