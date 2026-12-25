// Unity's objects in the simulation's collections: a `Queue<GameObject>` a pool takes from, a `Stack<Transform>`, a
// `HashSet<GameObject>`, a `Dictionary<GameObject, string>` keyed by the object, a `Dictionary<string,
// Queue<GameObject>>` of queues, as a list of them was (Identity.Objects): each object is the entity it is of, so the
// collection is one of entities, `Queue<Entity>`, `Map<Entity, string>`, `Map<string, Queue<Entity>>`, kept, rolled
// back and hashed as the match's state.

using Microsoft.CodeAnalysis;
using Microsoft.CodeAnalysis.CSharp.Syntax;

namespace PurrNet.Cheetah.CSharp
{
    public sealed partial class Lowerer
    {
        // A collection that holds Unity's objects: one of .NET's of one type (a list, a queue, a stack, a set, what a
        // method gives of them) of them, and a dictionary with them as its keys, its values or both, whose other type
        // is a value the simulation keeps (a number, text, a struct, an enum) or a reference to an identity. A
        // dictionary from a class of the game's (`Dictionary<Parcel, GameObject>`) stays plain C#'s, as it was.
        static bool HeldInCollection(INamedTypeSymbol named)
        {
            if (named.TypeArguments.Length == 1)
                return HoldsEntityObject(named.TypeArguments[0]);
            // A dictionary's `Keys` and `Values`
            if (named.TypeArguments.Length == 0 && named.Name is "KeyCollection" or "ValueCollection" && named.ContainingType is INamedTypeSymbol map && map.TypeArguments.Length == 2)
                return HoldsEntityObject(map.TypeArguments[named.Name == "KeyCollection" ? 0 : 1]);
            if (named.TypeArguments.Length != 2 || !(named.Name is "Dictionary" or "KeyValuePair") || named.ContainingNamespace?.ToDisplayString() != "System.Collections.Generic")
                return false;
            bool held = false;
            foreach (var argument in named.TypeArguments)
            {
                if (HoldsEntityObject(argument))
                    held = true;
                else if (!argument.IsValueType && argument.SpecialType != SpecialType.System_String && !IsIdentity(argument))
                    return false;
            }
            return held;
        }

        // A new collection, which holds nothing of Unity's yet (`var queue = new Queue<GameObject>();`): the
        // simulation's, of entities, unless the code asks Unity's own of what it holds (AskedOfUnity). A collection
        // expression (`[]`, C# 12) is told by its kind's name: the analyzer is built against Unity's Roslyn, which has
        // no such syntax (Lowerer.Forms.Patterns' list patterns are told the same way).
        static bool IsMadeCollection(ExpressionSyntax e) =>
            e is BaseObjectCreationExpressionSyntax || e is ArrayCreationExpressionSyntax || e is ImplicitArrayCreationExpressionSyntax
            || e.Kind().ToString() == "CollectionExpression";

        // Whether a local or a parameter, named here, is kept by the code among entities: handed to a method of an
        // identity's field that holds Unity's objects (`available[key].Enqueue(obj)`, `keyOf.TryGetValue(obj, out
        // key)`, `pool.Add(obj)`), used as its key (`keyOf[obj] = key`), or put in it (`seen[i] = obj`). Such a local
        // is the entity, so its `SetActive` and `activeSelf` are the entity's (AskedOfUnity), as a pool turns what it
        // keeps off and on.
        bool KeptAmongEntities(IdentifierNameSyntax name, CachedModel m)
        {
            ExpressionSyntax holder = null;
            switch (Up(name))
            {
                case ArgumentSyntax argument when argument.Parent?.Parent is InvocationExpressionSyntax call:
                    holder = ReceiverOf(call);
                    break;
                case ArgumentSyntax argument when argument.Parent is BracketedArgumentListSyntax && argument.Parent.Parent is ElementAccessExpressionSyntax element:
                    holder = element.Expression;
                    break;
                case AssignmentExpressionSyntax set when Strip(set.Right) == name && Strip(set.Left) is ElementAccessExpressionSyntax into:
                    holder = into.Expression;
                    break;
            }
            while (holder != null && Strip(holder) is ElementAccessExpressionSyntax outer)
                holder = outer.Expression;
            return holder != null && m.GetSymbolInfo(Strip(holder)).Symbol is IFieldSymbol field && IsIdentity(field.ContainingType)
                && !(field.Type is INamedTypeSymbol type && IsEntityObject(type)) && HoldsEntityObject(field.Type);
        }

        // What a method or a property of .NET's collections gives of a collection that holds entities
        // (`pool.Dequeue()`, `taken.Peek()`, `byKey[key].Dequeue()`, `points.First()`, `marks.Keys`, and a loop's
        // `pair.Key` and `pair.Value`): an entity, or a collection of them, as an element read with `[i]` is
        // (IsEntityValue, which has asked already whether the type holds Unity's objects)
        bool TakenFromEntities(ExpressionSyntax e, ISymbol called, CachedModel m)
        {
            string space = called.ContainingNamespace?.ToDisplayString();
            if (space != "System.Collections.Generic" && space != "System.Linq")
                return false;
            var of = called is IMethodSymbol method && method.IsExtensionMethod && method.ReducedFrom == null && e is InvocationExpressionSyntax call && call.ArgumentList.Arguments.Count > 0
                ? call.ArgumentList.Arguments[0].Expression
                : ReceiverOf(e);
            return of != null && IsEntityValue(of, m);
        }
    }
}
