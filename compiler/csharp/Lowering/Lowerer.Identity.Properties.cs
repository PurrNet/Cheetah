// A property with code of an identity: `public bool IsDead => hp <= 0;`, `get` and `set` with bodies. It is Purr's
// computed property of the component, written inside it as a struct's is: its accessors name the component's fields
// alone, and a use is the field's use (`health.IsDead`, `world.Get<Health>(target).IsDead`, `other.Hearts = 3` in
// an Edit). It is the component's own where its code uses the class's own values and nothing a method would be
// handed: any other is refused where the simulation's code names it (PCS0517), with what it reaches and what to
// write.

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
        // Why each property with code isn't its component's own: null where it is
        readonly Dictionary<ISymbol, string> propertiesJudged = new Dictionary<ISymbol, string>(SymbolEqualityComparer.Default);

        // The properties with code that the simulation's code names, found once before a component is written:
        // those are written inside their component, which nothing can add to afterwards
        HashSet<ISymbol> propertiesNamed;

        // The properties with a `get` alone that reaches what a method reaches (the entity's `transform`, another
        // component, a reference, the clock, a method of the class): each `get` is a function, handed what it
        // reaches as a method is, and a read of the property is the call. What a method may reach, a property may.
        readonly HashSet<ISymbol> propertyFunctions = new HashSet<ISymbol>(SymbolEqualityComparer.Default);

        // ...and those kept from being the component's own by what their code reaches, a `set` beside the `get` or
        // not: the others are refused whatever they have (one that hands on an object, a virtual one)
        readonly HashSet<ISymbol> propertiesReaching = new HashSet<ISymbol>(SymbolEqualityComparer.Default);

        bool IsFunctionProperty(IPropertySymbol property)
        {
            property = property.OriginalDefinition;
            return HasCode(property) && NotOwn(property) != null && propertyFunctions.Contains(property);
        }

        // The code of a property's `get`: its `=>`, or its accessor.
        static SyntaxNode GetterOf(IPropertySymbol property)
        {
            if (!(property.DeclaringSyntaxReferences.FirstOrDefault()?.GetSyntax() is PropertyDeclarationSyntax syntax))
                return null;
            if (syntax.ExpressionBody != null)
                return syntax.ExpressionBody;
            return syntax.AccessorList?.Accessors.FirstOrDefault(a => a.IsKind(SyntaxKind.GetAccessorDeclaration) && (a.Body != null || a.ExpressionBody != null));
        }

        // The `get` a node is the code of: null for any other node.
        IMethodSymbol GetterAt(SyntaxNode node)
        {
            if (node is AccessorDeclarationSyntax accessor && accessor.IsKind(SyntaxKind.GetAccessorDeclaration))
                return model.GetDeclaredSymbol(accessor);
            if (node is ArrowExpressionClauseSyntax arrow && arrow.Parent is PropertyDeclarationSyntax declared)
                return model.GetDeclaredSymbol(declared)?.GetMethod;
            return null;
        }

        static bool HasCode(ISymbol symbol) =>
            symbol is IPropertySymbol property && !property.IsStatic && !property.IsIndexer && IsIdentity(property.ContainingType) && !IsAutoProperty(property);

        // The code of a property: its `=>`, and each accessor's body. `Get` says which reads.
        static IEnumerable<(SyntaxNode Body, bool Get)> AccessorsOf(PropertyDeclarationSyntax syntax)
        {
            if (syntax.ExpressionBody != null)
                yield return (syntax.ExpressionBody, true);
            foreach (var accessor in syntax.AccessorList?.Accessors ?? default)
            {
                var body = (SyntaxNode)accessor.Body ?? accessor.ExpressionBody;
                if (body != null)
                    yield return (body, accessor.IsKind(SyntaxKind.GetAccessorDeclaration));
            }
        }

        // Whether a property with code is written inside its component: the simulation names it, and its code is the
        // component's own.
        bool IsOwnProperty(IPropertySymbol property)
        {
            property = property.OriginalDefinition;
            if (!HasCode(property) || identitiesRefused.Contains(property.ContainingType))
                return false;
            if (propertiesNamed == null)
                PropertiesNamed();
            return propertiesNamed.Contains(property) && NotOwn(property) == null;
        }

        // What keeps a property with code from being its component's own, as the rest of a sentence that starts with
        // its name ("reads the clock..."). Null where nothing does.
        string NotOwn(IPropertySymbol property)
        {
            property = property.OriginalDefinition;
            if (propertiesJudged.TryGetValue(property, out var known))
                return known;
            // One that names itself is judged by the rest of its code
            propertiesJudged[property] = null;
            return propertiesJudged[property] = Judged(property);
        }

        string Judged(IPropertySymbol property)
        {
            if (!(property.DeclaringSyntaxReferences.FirstOrDefault()?.GetSyntax() is PropertyDeclarationSyntax syntax))
                return "is declared in another assembly, where its code can't be read";
            // One a class under it may override is read as the entity's class's (Identity.Inherit)
            if ((property.IsAbstract || property.IsVirtual || property.IsOverride) && OverriddenWhy(property) is string overridden)
                return overridden;
            var type = property.Type;
            // One that gives an object, with a `get` alone, is a function as a method that gives one is
            // ...as a scene the match instantiates is (Godot.Prefabs)
            // ...as is an object of the game's own class, or a list, where two names can be one (Lowerer.Sharing.cs)
            bool shares = SayCopies && (IsDataClass(type) || IsShared(type));
            bool gives = (shares || IsIdentity(type) || IsEntityObject(type) || IsKeptBody(type) || IsGodotPackedScene(type) && prefabs.Contains(property)) && property.SetMethod == null && property.GetMethod != null;
            if ((IsIdentity(type) || IsEntityObject(type) || IsKeptBody(type)) && !gives)
            {
                // (with a `get` beside its `set`, the `set` is what is in the way)
                if (property.GetMethod != null)
                    propertiesReaching.Add(property);
                return $"returns {An(Describe(type))}, another object";
            }
            if (HoldsIdentity(type) && !gives)
                return $"returns {An(Describe(type))}, which holds references to other entities. Use the field that holds them instead";
            if (IsUnityOwn(type) && !gives)
                return $"returns {An(Describe(type))}, {(IsGodotHost ? "Godot" : "Unity")}'s own object, which simulated code can't use";
            // (One that hands on a collection of the class as it is, `=> items;`, is that field: HandedField)
            if (IsCollectionShaped(type) && !shares)
                return $"builds {An(Describe(type))}, which would be a copy in simulated code. Return one of the class's fields (`=> items;`), or use the field directly";
            if (type.TypeKind == TypeKind.TypeParameter || type.IsReferenceType && !gives && !shares && type.SpecialType != SpecialType.System_String)
                return $"returns {An(Describe(type))}, which would be a copy in simulated code. Use the field it returns instead";
            if (syntax.AccessorList != null && syntax.AccessorList.Accessors.Any(a => !a.IsKind(SyntaxKind.GetAccessorDeclaration) && !a.IsKind(SyntaxKind.SetAccessorDeclaration)))
                return "has an `init`, which simulated code doesn't support";

            var m = ModelOf(syntax.SyntaxTree);
            // A field of a class above it is another component's, which a method is handed, and one that turns on what a
            // class under it overrides is written for each class as a method is (Identity.Inherit)
            var above = AboveRead(property, syntax, m);
            foreach (var (body, get) in AccessorsOf(syntax))
            {
                // The first thing it reaches, and of what starts at one place the innermost: `other` of `other.hp`
                (SyntaxNode At, string Why) first = default;
                foreach (var node in body.DescendantNodesAndSelf())
                    if ((first.At == null || node.SpanStart == first.At.SpanStart) && Beyond(node, m) is string beyond)
                        first = (node, beyond);
                if (get)
                    foreach (var target in Writes(body))
                    {
                        var root = Root(target);
                        var written = m.GetSymbolInfo(root).Symbol;
                        if (root is ThisExpressionSyntax || (written is IFieldSymbol || written is IPropertySymbol) && !written.IsStatic && IsIdentity(written.ContainingType))
                            return $"changes `{target}` in its `get`, which may only read";
                    }
                if (first.Why == null && above == null && !gives)
                    continue;
                // What a method may reach, a `get` may: with no `set` beside it, it is a function
                propertiesReaching.Add(property);
                if (property.SetMethod == null && property.GetMethod != null)
                    propertyFunctions.Add(property);
                return above ?? first.Why ?? $"returns {An(Describe(type))}, another object";
            }
            return above;
        }

        static string Lowered(string name) => name.Length == 0 ? name : char.ToLowerInvariant(name[0]) + name.Substring(1);

        // What one node of a property's code reaches beyond the class's own values. Null where nothing.
        string Beyond(SyntaxNode node, CachedModel m)
        {
            // Whether a joint, a body, a collider or a Transform is there is the World's to say, which a function is handed
            if (node is ExpressionSyntax asked && !NamesNone(asked) && TestedThere(asked, m) && m.GetTypeInfo(asked).Type is var part && (IsAnyJoint(part) || IsKeptBody(part) || IsObjectNamed(part)))
                return $"asks whether `{asked}` is there";
            switch (node)
            {
                case ThisExpressionSyntax self:
                    return self.Parent is MemberAccessExpressionSyntax of && of.Expression == self
                        ? null
                        : "uses `this` as a value, and a property can only use the class's fields";
                case BaseExpressionSyntax _:
                    return "uses `base`, and a property can only use its own class's fields";
                case AwaitExpressionSyntax _:
                    return "uses `await`";
                case MemberAccessExpressionSyntax access:
                    return Reached(access, m.GetSymbolInfo(access).Symbol, Strip(access.Expression) is ThisExpressionSyntax, m);
                case SimpleNameSyntax name when !(name.Parent is MemberAccessExpressionSyntax up && up.Name == name) && !(name.Parent is NameColonSyntax) && !(name.Parent is NameEqualsSyntax):
                    return Reached(name, m.GetSymbolInfo(name).Symbol, true, m);
                case InvocationExpressionSyntax _:
                case ElementAccessExpressionSyntax _:
                case CastExpressionSyntax _:
                case BinaryExpressionSyntax _:
                case ConditionalExpressionSyntax _:
                    return Another((ExpressionSyntax)node, m);
            }
            return null;
        }

        // A value that is another object: an identity's, Unity's.
        static string Another(ExpressionSyntax e, CachedModel m)
        {
            var type = m.GetTypeInfo(e).Type;
            if (type == null || !HoldsIdentity(type) && !IsUnityOwn(type))
                return null;
            return $"uses `{e}`, another object (`{Describe(type)}`)";
        }

        string Reached(ExpressionSyntax at, ISymbol symbol, bool own, CachedModel m)
        {
            if (symbol == null || symbol is INamedTypeSymbol || symbol is INamespaceSymbol)
                return null;
            var owner = symbol.ContainingType;
            if (symbol.IsStatic)
            {
                if (IsMatchClock(symbol) || IsUnityTime(owner))
                    return $"reads the clock (`{at}`)";
                // A static the match keeps (`PlayerStats.Money`): its class's singleton, which a function is handed
                // where a property of the component has the fields alone (Identity.Statics)
                if ((symbol is IFieldSymbol || symbol is IPropertySymbol) && IsMatchStatic(symbol) && !registries.ContainsKey(symbol))
                    return $"reads `{at}`, a static shared by the match";
                return Another(at, m);
            }
            if (!(symbol is IFieldSymbol || symbol is IPropertySymbol || symbol is IEventSymbol || symbol is IMethodSymbol method && method.MethodKind == MethodKind.Ordinary))
                return Another(at, m); // A local, a parameter, `value`
            bool identity = IsIdentity(owner);
            // A value's own member: a struct's field, a list's Count
            if (!identity && !IsIdentityBase(owner) && !IsUnityObject(owner))
                return Another(at, m);
            if (!own)
                return $"reads another entity (`{at}`)";
            if (!identity)
                return $"uses `{symbol.Name}`, which belongs to the entity and isn't a field of this class";
            switch (symbol)
            {
                case IMethodSymbol _:
                    return $"calls the method `{symbol.Name}`";
                case IEventSymbol _:
                    return $"uses the C# event `{symbol.Name}`";
                case IPropertySymbol other when !IsAutoProperty(other):
                    return NotOwn(other) == null ? null : $"reads `{other.Name}`, a property that uses more than this class's fields";
            }
            var type = symbol is IFieldSymbol f ? f.Type : ((IPropertySymbol)symbol).Type;
            switch (FieldKind(symbol))
            {
                case null:
                    return $"uses `{symbol.Name}`, which has an error where it's declared";
                case "local":
                    return $"uses the [Local] field `{symbol.Name}`";
                case "state":
                    return HoldsIdentity(type)
                        ? $"uses `{symbol.Name}`, a reference to another entity"
                        : null;
                default:
                    return $"uses `{symbol.Name}`, which is {OwnObject(type)}";
            }
        }

        void PropertiesNamed()
        {
            propertiesNamed = new HashSet<ISymbol>(SymbolEqualityComparer.Default);
            // The names such properties have, so that only a name that may be one is looked up
            var names = new HashSet<string>(StringComparer.Ordinal);
            // ...and the names the game's methods have, which the code is followed into
            var methods = new HashSet<string>(StringComparer.Ordinal);
            foreach (var tree in compilation.SyntaxTrees)
            {
                foreach (var property in tree.Declared<PropertyDeclarationSyntax>())
                    if (property.Parent is ClassDeclarationSyntax type && (type.BaseList != null || type.Modifiers.Any(SyntaxKind.PartialKeyword)) && AccessorsOf(property).Any())
                        names.Add(property.Identifier.ValueText);
                foreach (var method in tree.Declared<MethodDeclarationSyntax>())
                    methods.Add(method.Identifier.ValueText);
                foreach (var local in tree.All<LocalFunctionStatementSyntax>())
                    methods.Add(local.Identifier.ValueText);
            }
            if (names.Count == 0)
                return;
            var todo = new Queue<(SyntaxNode Code, CachedModel Model)>();
            // ...and what a method that code calls names, and each override of it, and each class's method of an
            // interface's: the simulation runs those too, whose facts may be learned only once a component is written
            // (an override's body, compiled for its class's view)
            var walked = new HashSet<ISymbol>(SymbolEqualityComparer.Default);
            void walk(IMethodSymbol method, SyntaxNode code, CachedModel model)
            {
                method = (method.ReducedFrom ?? method).OriginalDefinition;
                if (!walked.Add(method) || IsGenerated(method))
                    return;
                if (code != null)
                    todo.Enqueue((code, model));
                else
                    foreach (var reference in method.DeclaringSyntaxReferences)
                        todo.Enqueue((reference.GetSyntax(), ModelOf(reference.SyntaxTree)));
                foreach (var over in OverridesOf(method))
                    walk(over, null, null);
                if (!method.IsStatic && IsSimulatedInterface(method.ContainingType))
                    foreach (var implementation in Implementations(method))
                        walk(implementation, null, null);
            }
            foreach (var f in facts.Values.ToList())
                if (f.Code != null)
                    walk(f.Method, f.Code, f.Model);
            while (todo.Count > 0)
            {
                var (body, m) = todo.Dequeue();
                foreach (var name in body.Under<IdentifierNameSyntax>())
                {
                    if (methods.Contains(name.Identifier.ValueText) && m.GetSymbolInfo(name).Symbol is IMethodSymbol called && called.DeclaringSyntaxReferences.Length > 0
                        && (called.MethodKind == MethodKind.Ordinary || called.MethodKind == MethodKind.ReducedExtension || called.MethodKind == MethodKind.LocalFunction))
                        walk(called, null, null);
                    if (!names.Contains(name.Identifier.ValueText) || !(m.GetSymbolInfo(name).Symbol is IPropertySymbol named))
                        continue;
                    // Through an interface, the property of each class that implements it (Identity.Interfaces), and with each
                    // every override of it, which may have code where it has none (`{ get; } = 100`): Identity.Inherit
                    foreach (var read in IsSimulatedInterface(named.ContainingType) ? InterfaceProperties(named) : new[] { named })
                        foreach (var property in PropertyOverrides(read).Prepend(read.OriginalDefinition))
                            if (HasCode(property) && propertiesNamed.Add(property))
                                foreach (var reference in property.DeclaringSyntaxReferences) // (what a property names, the simulation names)
                                    todo.Enqueue((reference.GetSyntax(), ModelOf(reference.SyntaxTree)));
                }
            }
        }

        // A read of a property whose `get` is a function: the call, handed what the `get` reaches as a method's
        // call is. Through a reference it is handed that entity's component, and may reach no more of that entity
        // (a method's own limit, PCS0522).
        string Got(SyntaxNode at, IPropertySymbol property, string on)
        {
            if (GetRefused(at, property) is string refusal)
                return refusal;
            var getter = ((IPropertySymbol)property.OriginalDefinition).GetMethod;
            var known = Known(getter);
            var receiver = at is MemberAccessExpressionSyntax access ? access.Expression : at is MemberBindingExpressionSyntax binding ? ReceiverOf(binding) : null;
            bool own = receiver == null || IsThisOrBase(receiver);
            var bound = own ? null : BoundOf(receiver, code);
            var held = own || bound != null ? null : HeldOf(receiver, code);
            if (held != null && held.Kind != Hold.Own && held.Kind != Hold.Lookup)
                return ThroughCall(at, getter, known, held, receiver, _ => Enumerable.Empty<string>());
            var beside = held?.Type ?? (bound == code.Self ? null : bound?.Type);
            if (beside != null && !RunsAsWritten(getter, beside))
                return BesideRefused(at, getter, beside, bound, receiver);
            // ...and on a component the code is handed, its entity, handed beside it (Identity.Entities, Handed). One of a
            // class above is of another component, which only its entity has
            if (HandedComponent(code, bound))
            {
                bool above = bound.EntityName == null && !Same(getter.ContainingType, bound.Type);
                string refused = above ? HandedLineageRefused(at, getter, bound, receiver) : HandedRefused(at, getter, known, bound, receiver);
                if (refused != null)
                    return refused;
                Reach(getter);
                Gives(known, at);
                return bound.EntityName == null ? Standing(at, Reference(getter) + "() with " + bound.Name) : CalledAt(Reference(getter) + "()", bound.EntityName, at, bound.Name);
            }
            // One of this entity's the code looked up, by the name it has it under
            if (held?.Kind == Hold.Lookup && known.Self != null && OfEntity(known))
            {
                Reach(getter);
                // (one that may have changed since, or that reads more of the entity: the World's, as for another entity)
                return LookedUp(held.Variable) != null || OfMoreThanSelf(known) ? CalledAt(Reference(getter) + "()", code.Own, at) : Called(Reference(getter), known, Enumerable.Empty<string>(), at, on);
            }
            // ...or one it may lack, which only a test names (`GetComponent<Dog>()?.Reach`): the World's too
            if (held?.Kind == Hold.Own && held.Bound == null)
            {
                Reach(getter);
                return CalledAt(Reference(getter) + "()", code.Own, at);
            }
            // (a method Purr runs once for every class asks the entity which it is, as for a method: Identity.Inherit)
            if (PicksItsOwn && (own || bound != null && bound == code.Self))
            {
                var over = view ?? code.Identity;
                if (receiver == null || !(Strip(receiver) is BaseExpressionSyntax))
                {
                    if (TurnsOnClass(getter, over))
                        return Standing(at, Dispatched(DispatcherOf(getter, over)) + "()");
                }
                else if (UsesOverridden(getter, over))
                    return RefuseAt(at, "PCS0522", $"`base.{property.Name}` uses something a class under `{over.Name}` overrides, and `{NameSaid(code.Method)}` runs the same code for all of them. Read `base.{property.Name}` in a method of `{over.Name}`, and call that here.");
            }
            return Called(OwnBody(getter), known, Enumerable.Empty<string>(), at);
        }

        // A property of another component the code holds, where the object's class decides what it gives: nothing here tells the class.
        string BesideRefused(SyntaxNode at, IMethodSymbol getter, INamedTypeSymbol type, Bound bound, ExpressionSyntax receiver)
        {
            if (HandedComponent(code, bound))
                return HandedLineageRefused(at, getter, bound, receiver);
            ReachEach(getter, type);
            string name = NameSaid(getter), function = NameSaid(code.Method);
            return RefuseAt(at, "PCS0522", $"`{name}` depends on the object's class, and `{function}` only gets the `{type.Name}` component. "
                + (bound?.Parameter == null ? $"Keep the `{type.Name}` in a field, and read `{name}` from that." : $"Make `{function}` a method of `{type.Name}` that isn't static."));
        }

        // Why a property that isn't its component's own can't be read here, said there. Null where it can.
        string GetRefused(SyntaxNode at, IPropertySymbol property)
        {
            var getter = ((IPropertySymbol)property.OriginalDefinition).GetMethod;
            if (!IsFunctionProperty(property) || !(Known(getter) is Facts known))
                return PropertyWithCode(at, property, null);
            // A field that is this machine's, read by code every machine runs
            if (code.Match && LocalIn(known) is string local)
                return RefuseAt(at, "PCS0517", $"`{property.Name}` reads the [Local] field `{local}`, so simulated code can't use it. Read it in a [View] method, or keep the value in a field that isn't [Local].");
            if (known.Self != null && known.Self.Use == Access.Write || known.World == Access.Write || known.Transform == Access.Write || (known.Entity || known.Looks) && known.Calls.Count > 0 && known.Components.Any(b => b.Use == Access.Write))
            {
                // (Its code is the simulation's all the same: what it calls is no plain C#)
                Reach(getter);
                return RefuseAt(at, "PCS0517", $"The `get` of `{property.Name}` changes state. Make it a method: `{property.Type.ToDisplayString(SymbolDisplayFormat.MinimallyQualifiedFormat)} {Capitalize(property.Name)}() ...`.");
            }
            return null;
        }

        // A method's name as its author wrote it: a `get`'s is its property's.
        static string NameSaid(IMethodSymbol method) =>
            method.MethodKind == MethodKind.PropertyGet && method.AssociatedSymbol != null ? method.AssociatedSymbol.Name
            : method.MethodKind == MethodKind.AnonymousFunction ? LambdaSaid(method)
            : method.MethodKind == MethodKind.Constructor ? "new " + method.ContainingType.Name : method.Name; // (a lambda subscribed to an event: Identity.Events.Lambdas)

        // The first [Local] field a `get`'s own code names: null where it names none.
        string LocalIn(Facts getter)
        {
            foreach (var name in getter.Code.Under<IdentifierNameSyntax>())
                if (getter.Model.GetSymbolInfo(name).Symbol is ISymbol named && (named is IFieldSymbol || named is IPropertySymbol auto && IsAutoProperty(auto))
                    && !named.IsStatic && IsIdentity(named.ContainingType) && FieldKind(named) == "local")
                    return named.Name;
            return null;
        }

        // A `get` that is a function, written: `bool Tower_HasTarget(Tower tower, World world)`.
        void Getter(SyntaxNode syntax, IMethodSymbol getter)
        {
            if (identitiesRefused.Contains(getter.ContainingType) || !(syntax.FirstAncestorOrSelf<PropertyDeclarationSyntax>() is PropertyDeclarationSyntax declared))
                return;
            Begin(syntax, "function");
            identityNames.Add(ViewName(getter));
            Declare(getter, declared, declared.Identifier);
            Line(0, Signature(getter, syntax));
            Body(syntax, 0);
        }

        // The properties with code written inside an identity's component, in the order they are declared.
        List<IPropertySymbol> OwnProperties(INamedTypeSymbol identity) =>
            MembersInOrder(identity).OfType<IPropertySymbol>().Where(IsOwnProperty).ToList();

        // The field a property hands on as it is, where it does nothing else: `public IReadOnlyList<ItemStack> Slots
        // => slots;` (or `{ get { return slots; } }`), a `get` alone, of the class's own collection, typed as the
        // field is or as an interface its type implements (`IEnumerable<T>`, `IReadOnlyCollection<T>`). A use of it
        // in the simulation's code is a use of the field at that place, and plain C# reads it as it reads the field.
        // Null for any other property: one that does more than hand the field on stays a property with code.
        readonly Dictionary<ISymbol, IFieldSymbol> handedFields = new Dictionary<ISymbol, IFieldSymbol>(SymbolEqualityComparer.Default);

        IFieldSymbol HandedField(ISymbol symbol)
        {
            if (!(symbol is IPropertySymbol property))
                return null;
            property = (IPropertySymbol)property.OriginalDefinition;
            if (handedFields.TryGetValue(property, out var known))
                return known;
            return handedFields[property] = FindHandedField(property);
        }

        IFieldSymbol FindHandedField(IPropertySymbol property)
        {
            if (property.IsStatic || property.IsIndexer || property.SetMethod != null || property.GetMethod == null || property.IsAbstract || property.IsVirtual || property.IsOverride
                || !IsIdentity(property.ContainingType) || IsAutoProperty(property))
                return null;
            if (!(property.DeclaringSyntaxReferences.FirstOrDefault()?.GetSyntax() is PropertyDeclarationSyntax syntax))
                return null;
            ExpressionSyntax value = syntax.ExpressionBody?.Expression;
            if (value == null && syntax.AccessorList?.Accessors.SingleOrDefault() is AccessorDeclarationSyntax get && get.IsKind(SyntaxKind.GetAccessorDeclaration))
                value = get.ExpressionBody?.Expression
                    ?? (get.Body?.Statements.Count == 1 && get.Body.Statements[0] is ReturnStatementSyntax returned ? returned.Expression : null);
            value = value == null ? null : Strip(value);
            if (value is MemberAccessExpressionSyntax own && Strip(own.Expression) is ThisExpressionSyntax)
                value = own.Name;
            if (!(value is IdentifierNameSyntax name) || !(ModelOf(syntax.SyntaxTree).GetSymbolInfo(name).Symbol is IFieldSymbol field))
                return null;
            if (field.IsStatic || !SymbolEqualityComparer.Default.Equals(field.ContainingType, property.ContainingType))
                return null;
            // What it hands on is the field's own collection, as that or as what the collection is to C#
            if (!(IsCollection(field.Type, "List") || IsCollection(field.Type, "HashSet") || IsCollection(field.Type, "Dictionary") || field.Type is IArrayTypeSymbol))
                return null;
            if (!SymbolEqualityComparer.Default.Equals(property.Type, field.Type) && !field.Type.AllInterfaces.Contains(property.Type, SymbolEqualityComparer.Default))
                return null;
            return field;
        }

        // What `e` is in the simulation where it is such a property, `bar.Slots`, or a local made from one and never
        // set again (`var held = Slots;`): the field's type (`List<ItemStack>` for an `IReadOnlyList<ItemStack>`). Null
        // for any other value.
        ITypeSymbol HandedType(ExpressionSyntax e, CachedModel m = null)
        {
            m ??= model;
            e = e == null ? null : Strip(e);
            if (!(e is IdentifierNameSyntax || e is MemberAccessExpressionSyntax || e is MemberBindingExpressionSyntax) || m == null)
                return null;
            var symbol = m.GetSymbolInfo(e).Symbol;
            if (symbol is ILocalSymbol local && local.DeclaringSyntaxReferences.FirstOrDefault()?.GetSyntax() is VariableDeclaratorSyntax declared
                && declared.Initializer != null && declared.SyntaxTree == e.SyntaxTree && !(declared.Initializer.Value is IdentifierNameSyntax again && m.GetSymbolInfo(again).Symbol is ILocalSymbol))
            {
                var body = declared.FirstAncestorOrSelf<BlockSyntax>();
                bool set(ExpressionSyntax place) => Strip(place) is IdentifierNameSyntax named && named.Identifier.ValueText == local.Name && Same(m.GetSymbolInfo(named).Symbol, local);
                if (body == null || body.DescendantNodes().Any(n => n is AssignmentExpressionSyntax a && set(a.Left) || n is ArgumentSyntax arg && !arg.RefKindKeyword.IsKind(SyntaxKind.None) && set(arg.Expression)))
                    return null;
                return HandedType(declared.Initializer.Value, m);
            }
            return HandedField(symbol)?.Type;
        }

        // A member of what C# has such a property as (`IReadOnlyCollection<T>.Count`, `IReadOnlyDictionary<K, V>
        // .ContainsKey`), used on one: the field's type's own (`List<T>.Count`), which the simulation has. Any other
        // member as it is.
        ISymbol AsHanded(ExpressionSyntax receiver, ISymbol member)
        {
            if (receiver == null || member?.ContainingType?.TypeKind != TypeKind.Interface || !(HandedType(receiver) is ITypeSymbol kept))
                return member;
            // An array's count is its Length
            if (kept is IArrayTypeSymbol && member is IPropertySymbol && member.Name == "Count")
                return compilation.GetSpecialType(SpecialType.System_Array).GetMembers("Length").FirstOrDefault() ?? member;
            var own = kept.FindImplementationForInterfaceMember(member);
            // One the type implements apart (a Dictionary's `IReadOnlyDictionary<K, V>.Keys`): its public one of that name
            if (own != null && own.Name != member.Name)
                own = kept.GetMembers(member.Name).FirstOrDefault(s => s.Kind == member.Kind && s.DeclaredAccessibility == Accessibility.Public
                    && (!(s is IMethodSymbol a) || a.Parameters.Length == ((IMethodSymbol)member).Parameters.Length));
            return own ?? member;
        }

        // A .NET collection, or what C# has one as (`IReadOnlyList<T>`), or an array.
        static bool IsCollectionShaped(ITypeSymbol type) =>
            type is IArrayTypeSymbol || type?.ContainingNamespace?.ToDisplayString() == "System.Collections.Generic";

        // Whether `e` is a property with code of an identity's that the simulation refuses, said where it is: what C# has
        // it as (`IReadOnlyCollection<T>.Count`) is .NET's, and the property is why.
        bool PropertyRefused(ExpressionSyntax e)
        {
            if (code == null || !(model.GetSymbolInfo(Strip(e)).Symbol is IPropertySymbol property) || !HasCode(property) || HandedField(property) != null
                || IsOwnProperty(property) || IsFunctionProperty(property))
                return false;
            Expression(e);
            return true;
        }

        // A use of a property with code, on the component named `on`.
        string PropertyWithCode(SyntaxNode at, IPropertySymbol property, string on)
        {
            if (IsOwnProperty(property))
                return on + "." + property.Name;
            string type = property.Type.ToDisplayString(SymbolDisplayFormat.MinimallyQualifiedFormat);
            bool function = code != null && IsFunctionProperty(property);
            if (function && Known(((IPropertySymbol)property.OriginalDefinition).GetMethod) != null)
                return Got(at, property, on);
            string method = $"`{(property.GetMethod == null ? "void Set" : type + " ")}{Capitalize(property.Name)}({(property.GetMethod == null ? type + " value" : "")}) ...`";
            if (!function && NotOwn(property) is string why)
            {
                // A collection: what to write is said with it
                if (IsCollectionShaped(property.Type))
                    return RefuseAt(at, "PCS0517", $"`{property.Name}` is a property that {why}.");
                // With a `get` alone it would reach what a method does: the `set` is what keeps it the component's
                if (propertiesReaching.Contains(property.OriginalDefinition) && property.GetMethod != null)
                    return RefuseAt(at, "PCS0517", $"`{property.Name}` has a `set`, and it {why}. Move the `set` into a method: `void Set{Capitalize(property.Name)}({type} value) ...`.");
                return RefuseAt(at, "PCS0517", $"`{property.Name}` is a property that {why}. Make it a method: {method}.");
            }
            return RefuseAt(at, "PCS0517", $"`{property.Name}` is only used by a method passed as a value. Call that method from a [Simulate], [On<T>] or [Command] method, or make `{property.Name}` a method: {method}.");
        }
    }
}
