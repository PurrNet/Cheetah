// Which objects' Transforms the match's code moves, turns or sizes, which what has physics on them follows, as Unity's
// does: a PurrRigidbody's object takes its body along, a collider under one goes where its object goes on it and is as
// large as that is, and scenery is where its object is. The build adds what does so (a physics package's "movedSource" and
// "partsMovedSource") to a game that needs it and no other, and to those of its objects alone that may go
// (compiler/cli/unity_moved.inc).
//
// - "movesTransforms": some code of the match writes a Transform's place or turn, any object's.
//
// The others say whose, of a place or a turn (`position`, `rotation`, `Translate`, `SetParent`...) and of a scale
// (`localScale = ...`, a flip) apart, for a body's own place moves nothing on the body and its scale does:
//
// - A class's "movesTransform" and "scalesTransform", where code moves or sizes its objects: their own code
//   (`transform.position = p`), or another's by a reference of the class's type (`door.transform.Rotate(...)`); and its
//   "movesUnder", where code does so to what is under them, which it finds there (`transform.Find("Blade")`).
// - "movesHeld" and "scalesHeld": what the Inspector sets a field to (`[SerializeField] Transform blade`), which the
//   build sees.
// - "movesFound" and "scalesFound": any object, where the code comes by it another way (`hit.transform.position = p`).
// - "setsParents": an object is given a parent, whose scale is its too.
//
// Whose it is goes by where the object comes from: through the locals, parameters, lists and methods it is handed on by,
// to the field, the class or the spawn it starts at. What only a View writes is what one machine shows, which no physics
// follows, and what code spawned is moved whole: neither is said. Nor is a scale set as an object is spawned, which its
// Spawn has (Unity.Physics.Scales).

using System.Collections.Generic;
using System.Linq;
using Microsoft.CodeAnalysis;
using Microsoft.CodeAnalysis.CSharp;
using Microsoft.CodeAnalysis.CSharp.Syntax;

namespace PurrNet.Cheetah.CSharp
{
    public sealed partial class Lowerer
    {
        // What is moved, one for places and one for scales
        sealed class MovedObjects
        {
            public readonly HashSet<ISymbol> Classes = new HashSet<ISymbol>(SymbolEqualityComparer.Default); // Their own objects
            public readonly HashSet<ISymbol> Under = new HashSet<ISymbol>(SymbolEqualityComparer.Default);   // ...or what is under them
            public bool Held, Found;
            public readonly HashSet<ISymbol> Asked = new HashSet<ISymbol>(SymbolEqualityComparer.Default); // What values were gone through of
        }

        MovedObjects movedPlaces, movedScales;
        bool movesAny, setsParents;

        // Each value the simulated code gives a field, a field's list, a local or a parameter, with the code that does: with
        // `Out` the call that gives it, handed it as `out` or `ref`. And each call of a method of the game's
        Dictionary<ISymbol, List<(ExpressionSyntax Value, Facts Code, bool Out)>> movedValues;
        Dictionary<ISymbol, List<(InvocationExpressionSyntax Call, Facts Code)>> movedCalls;

        static readonly HashSet<string> MovedPlaces = new HashSet<string>(System.StringComparer.Ordinal)
        {
            "position", "localPosition", "rotation", "localRotation", "eulerAngles", "localEulerAngles", "forward", "up", "right", "parent",
        };

        static readonly HashSet<string> MovedFinds = new HashSet<string>(System.StringComparer.Ordinal)
        {
            "GetChild", "Find", "GetComponentInChildren", "GetComponentsInChildren",
        };

        // What puts a value in a list, a set or a queue, or all of another's
        static readonly HashSet<string> MovedAdds = new HashSet<string>(System.StringComparer.Ordinal)
        {
            "Add", "Insert", "Enqueue", "Push", "AddLast", "AddFirst", "TryAdd", "AddRange", "InsertRange", "UnionWith",
        };

        // ...and what of theirs gives something else than what is in one
        static readonly HashSet<string> MovedElse = new HashSet<string>(System.StringComparer.Ordinal) { "Key", "Keys", "Select", "SelectMany", "Zip", "Aggregate", "Join", "GroupJoin", "GroupBy" };

        // A member of C#'s own lists, queues, dictionaries and arrays, or of LINQ's, that gives what is in it
        static bool OfCollection(ISymbol member) =>
            (member.ContainingType?.SpecialType == SpecialType.System_Array || member.ContainingNamespace?.ToDisplayString() is "System.Collections.Generic" or "System.Linq")
            && !MovedElse.Contains(member.Name);

        void StudyMoved()
        {
            if (movedPlaces != null)
                return;
            movedPlaces = new MovedObjects();
            movedScales = new MovedObjects();
            var codes = IsGodotHost ? new List<Facts>() : facts.Values.Where(f => f.Match && f.Code != null).ToList();
            foreach (var f in codes)
                foreach (var node in Seen(f))
                    switch (node)
                    {
                        case AssignmentExpressionSyntax set when !(set.Left is TupleExpressionSyntax):
                            Moved(Strip(set.Left), f);
                            break;
                        case AssignmentExpressionSyntax set:
                            foreach (var part in ((TupleExpressionSyntax)set.Left).Arguments)
                                Moved(Strip(part.Expression), f);
                            break;
                        case InvocationExpressionSyntax call when f.Model.GetSymbolInfo(call).Symbol is IMethodSymbol method:
                            if (IsUnityTransform(method.ContainingType) && (TransformWrites.Contains(method.Name) || method.Name == "SetParent"))
                            {
                                movesAny |= method.Name != "SetParent";
                                MovedBy(movedPlaces, ReceiverOf(call), f);
                            }
                            setsParents |= method.Name == "SetParent" || method.Parameters.Any(p => p.Name == "parent" && p.Type.Name == "Transform") && call.ArgumentList.Arguments.Count > 1;
                            break;
                    }

            void Moved(ExpressionSyntax place, Facts f)
            {
                if (f.SetInSpawn.Contains(place) || !(f.Model.GetSymbolInfo(place).Symbol is IPropertySymbol p) || !IsUnityTransform(p.ContainingType))
                    return;
                setsParents |= p.Name == "parent";
                movesAny |= p.Name != "parent" && MovedPlaces.Contains(p.Name);
                if (MovedPlaces.Contains(p.Name))
                    MovedBy(movedPlaces, ReceiverOf(place), f);
                else if (p.Name == "localScale")
                    MovedBy(movedScales, ReceiverOf(place), f);
            }

            // The object `e` says is moved, or those of the list it is: null where it's the code's own, named alone
            void MovedBy(MovedObjects moved, ExpressionSyntax e, Facts f)
            {
                e = e == null ? null : Strip(e);
                var own = f.Identity ?? f.Method?.ContainingType;
                if (SelfEntity(e, f))
                {
                    if (own != null)
                        moved.Classes.Add(own.OriginalDefinition);
                    return;
                }
                var type = f.Model.GetTypeInfo(e).Type;
                if (IsIdentity(type) && OfThese(type))
                {
                    moved.Classes.Add(type.OriginalDefinition);
                    return;
                }
                // A body's own place, or a character's, is the body's, and moves nothing on it
                if (moved == movedPlaces && (IsMovedBody(type) || IsCharacterController(type)))
                    return;
                switch (e)
                {
                    case CastExpressionSyntax cast:
                        MovedBy(moved, cast.Expression, f);
                        return;
                    case BinaryExpressionSyntax either when either.IsKind(SyntaxKind.AsExpression):
                        MovedBy(moved, either.Left, f);
                        return;
                    case BinaryExpressionSyntax either when either.IsKind(SyntaxKind.CoalesceExpression):
                        MovedBy(moved, either.Left, f);
                        MovedBy(moved, either.Right, f);
                        return;
                    case ConditionalExpressionSyntax either:
                        MovedBy(moved, either.WhenTrue, f);
                        MovedBy(moved, either.WhenFalse, f);
                        return;
                    case ElementAccessExpressionSyntax element:
                        MovedBy(moved, element.Expression, f);
                        return;
                    case LiteralExpressionSyntax _: // null
                    case DefaultExpressionSyntax _:
                        return;
                    case ArrayCreationExpressionSyntax made:
                        MovedAll(made.Initializer?.Expressions);
                        return;
                    case ImplicitArrayCreationExpressionSyntax made:
                        MovedAll(made.Initializer.Expressions);
                        return;
                    case InitializerExpressionSyntax made: // `Transform[] both = { left, right }`
                        MovedAll(made.Expressions);
                        return;
                    case BaseObjectCreationExpressionSyntax made: // (what it sets its fields to is a value of theirs)
                        MovedAll(made.ArgumentList?.Arguments.Select(a => a.Expression));
                        if (made.Initializer != null && made.Initializer.IsKind(SyntaxKind.CollectionInitializerExpression))
                            MovedAll(made.Initializer.Expressions.SelectMany(x => x is InitializerExpressionSyntax pair ? pair.Expressions : Enumerable.Repeat(x, 1)));
                        return;
                }

                void MovedAll(IEnumerable<ExpressionSyntax> all)
                {
                    foreach (var one in all ?? Enumerable.Empty<ExpressionSyntax>())
                        if (f.Model.GetTypeInfo(one).Type is ITypeSymbol of && !of.IsValueType && of.SpecialType != SpecialType.System_String)
                            MovedBy(moved, one, f);
                }

                var symbol = f.Model.GetSymbolInfo(e).Symbol;
                switch (symbol)
                {
                    case IPropertySymbol p when (p.Name == "transform" || p.Name == "gameObject") && IsUnity(p.ContainingType) && ReceiverOf(e) != null:
                        MovedBy(moved, ReceiverOf(e), f);
                        return;
                    case IMethodSymbol made when made.Name == "Instantiate":
                        moved.Found |= moved == movedScales; // Spawned: moved whole, and sized later, any prefab there is
                        return;
                    case IMethodSymbol call when ApiOf(call) == Api.GetComponent:
                        MovedBy(moved, ReceiverOf(e), f);
                        return;
                    case IMethodSymbol call when MovedFinds.Contains(call.Name) && (call.IsStatic ? null : UnderWhom(ReceiverOf(e), f)) is INamedTypeSymbol above:
                        MovedUnder(moved, above);
                        return;
                    case IMethodSymbol taken when OfCollection(taken.ReducedFrom ?? taken) && ReceiverOf(e) != null: // `pool.Dequeue()`
                    case IPropertySymbol its when OfCollection(its) && ReceiverOf(e) != null: // `pair.Value`
                        MovedBy(moved, ReceiverOf(e), f);
                        return;
                    case IMethodSymbol call when CodeOf(call) is Facts called:
                        MovedReturned(moved, call, called);
                        return;
                    case IPropertySymbol its when its.GetMethod != null && CodeOf(its.GetMethod) is Facts got:
                        MovedReturned(moved, its.GetMethod, got);
                        return;
                    case ILocalSymbol local:
                        if (moved.Asked.Add(local))
                            MovedLocal(moved, local, f);
                        return;
                    case IParameterSymbol parameter:
                        if (moved.Asked.Add(parameter.OriginalDefinition))
                            MovedParameter(moved, (IParameterSymbol)parameter.OriginalDefinition);
                        return;
                    case IFieldSymbol _:
                    case IPropertySymbol _:
                        var kept = HandedField(symbol) ?? symbol as IFieldSymbol;
                        if (kept == null || IsUnity(kept.ContainingType)) // (`hit.collider`)
                            break;
                        kept = kept.OriginalDefinition;
                        if (!moved.Asked.Add(kept))
                            return;
                        moved.Held |= Serialized(kept, null) || Serialized(symbol, kept); // The Inspector's...
                        MovedValues(moved, kept); // ...and what code puts there
                        return;
                }
                moved.Found = true;
            }

            // A class whose facts these are, not another assembly's
            bool OfThese(ITypeSymbol type) => type.OriginalDefinition.DeclaringSyntaxReferences.Length > 0;

            void MovedUnder(MovedObjects moved, INamedTypeSymbol above)
            {
                if (OfThese(above))
                    moved.Under.Add(above.OriginalDefinition);
                else
                    moved.Found = true;
            }

            void MovedValues(MovedObjects moved, ISymbol of)
            {
                foreach (var (value, f, through) in ValuesOf(of))
                {
                    if (!through)
                    {
                        MovedBy(moved, value, f);
                        continue;
                    }
                    // What a call gives by `out`: one of a list's, an object's component, or what the method sets it to
                    var call = (InvocationExpressionSyntax)value;
                    if (f.Model.GetSymbolInfo(call).Symbol is IMethodSymbol method && (OfCollection(method) || IsUnity(method.ContainingType) && method.Name == "TryGetComponent"))
                        MovedBy(moved, ReceiverOf(call), f);
                    else
                        moved.Found = true;
                }
            }

            // The facts of a method of the game's that is the one its call runs, or null
            Facts CodeOf(IMethodSymbol method)
            {
                method = (method.ReducedFrom ?? method).OriginalDefinition;
                return !method.IsVirtual && !method.IsOverride && !method.IsAbstract && facts.TryGetValue(method, out var called) && called.Code != null ? called : null;
            }

            void MovedReturned(MovedObjects moved, IMethodSymbol method, Facts called)
            {
                if (!moved.Asked.Add((method.ReducedFrom ?? method).OriginalDefinition))
                    return;
                if ((called.Syntax?.ExpressionBody ?? called.Accessor as ArrowExpressionClauseSyntax ?? (called.Accessor as AccessorDeclarationSyntax)?.ExpressionBody) is ArrowExpressionClauseSyntax arrow)
                    MovedBy(moved, arrow.Expression, called);
                foreach (var back in called.Code.DescendantNodes(n => !(n is AnonymousFunctionExpressionSyntax || n is LocalFunctionStatementSyntax)).OfType<ReturnStatementSyntax>())
                    if (back.Expression != null)
                        MovedBy(moved, back.Expression, called);
            }

            // What each call hands a method's parameter: any object there is, where not all of its calls are the code's
            void MovedParameter(MovedObjects moved, IParameterSymbol parameter)
            {
                ValuesOf(parameter);
                if (!(parameter.ContainingSymbol is IMethodSymbol method) || method.MethodKind != MethodKind.Ordinary || parameter.RefKind == RefKind.Out
                    || !(CodeOf(method) is Facts its) || its.Entry || UnityMessages.Contains(method.Name) || !movedCalls.TryGetValue(method, out var calls) || HandedOn(method))
                {
                    moved.Found = true;
                    return;
                }
                foreach (var (call, f) in calls)
                {
                    bool reduced = (f.Model.GetSymbolInfo(call).Symbol as IMethodSymbol)?.ReducedFrom != null; // `blade.MoveTo(p)`, an extension's
                    int place = parameter.Ordinal - (reduced ? 1 : 0);
                    if (place < 0)
                    {
                        MovedBy(moved, ReceiverOf(call), f);
                        continue;
                    }
                    var arguments = call.ArgumentList.Arguments;
                    var named = arguments.FirstOrDefault(a => a.NameColon?.Name.Identifier.ValueText == parameter.Name);
                    if (named != null)
                        MovedBy(moved, named.Expression, f);
                    else if (parameter.IsParams)
                        foreach (var one in arguments.Skip(place))
                            MovedBy(moved, one.Expression, f);
                    else if (place < arguments.Count && arguments[place].NameColon == null)
                        MovedBy(moved, arguments[place].Expression, f);
                }
                MovedValues(moved, parameter); // (`what = what.parent`)
            }

            // Whether the code hands a method on as a value (`button.onClick += Move`), so another calls it
            bool HandedOn(IMethodSymbol method)
            {
                foreach (var f in codes)
                    foreach (var name in f.Code.DescendantNodes().OfType<SimpleNameSyntax>())
                        if (name.Identifier.ValueText == method.Name && !(name.Parent is InvocationExpressionSyntax) && !(name.Parent is MemberAccessExpressionSyntax of && of.Name == name && of.Parent is InvocationExpressionSyntax)
                            && !(name.Parent is MemberBindingExpressionSyntax) && f.Model.GetSymbolInfo(name).Symbol is IMethodSymbol handed && Same(handed.OriginalDefinition, method))
                            return true;
                return false;
            }

            void MovedLocal(MovedObjects moved, ILocalSymbol local, Facts f)
            {
                bool known = false;
                foreach (var at in local.DeclaringSyntaxReferences.Select(r => r.GetSyntax()))
                    switch (at)
                    {
                        case ForEachStatementSyntax each:
                            known = true;
                            if (IsSelfTransform(each.Expression, f) && UnderWhom(each.Expression, f) is INamedTypeSymbol above) // `foreach (Transform child in transform)`
                                MovedUnder(moved, above);
                            else
                                MovedBy(moved, each.Expression, f);
                            break;
                        case VariableDeclaratorSyntax one:
                            known = true;
                            if (one.Initializer != null)
                                MovedBy(moved, one.Initializer.Value, f);
                            break;
                        case SingleVariableDesignationSyntax one when one.Parent is DeclarationExpressionSyntax && one.Parent.Parent is ArgumentSyntax: // `out var blade`
                            known = ValuesOf(local).Count > 0;
                            break;
                        case SingleVariableDesignationSyntax one when one.Parent is DeclarationPatternSyntax && one.Parent.Parent is IsPatternExpressionSyntax what: // `x is Transform blade`
                            known = true;
                            MovedBy(moved, what.Expression, f);
                            break;
                    }
                MovedValues(moved, local);
                moved.Found |= !known;
            }

            // The class whose object code looks under: its own, or the one a reference is of
            INamedTypeSymbol UnderWhom(ExpressionSyntax e, Facts f) =>
                SelfEntity(e, f) ? f.Identity ?? f.Method?.ContainingType
                : e is MemberAccessExpressionSyntax m && m.Name.Identifier.ValueText == "transform" ? UnderWhom(m.Expression, f)
                : f.Model.GetTypeInfo(e).Type is INamedTypeSymbol type && IsIdentity(type) ? type : null;

            List<(ExpressionSyntax Value, Facts Code, bool Out)> ValuesOf(ISymbol symbol)
            {
                if (movedValues == null)
                {
                    movedValues = new Dictionary<ISymbol, List<(ExpressionSyntax, Facts, bool)>>(SymbolEqualityComparer.Default);
                    movedCalls = new Dictionary<ISymbol, List<(InvocationExpressionSyntax, Facts)>>(SymbolEqualityComparer.Default);
                    foreach (var f in codes)
                        foreach (var node in f.Code.DescendantNodes())
                            if (node is AssignmentExpressionSyntax set)
                                Given(set.Left, set.Right, f, false);
                            else if (node is InvocationExpressionSyntax call)
                            {
                                if (call.Expression is MemberAccessExpressionSyntax on && MovedAdds.Contains(on.Name.Identifier.ValueText) && call.ArgumentList.Arguments.Count > 0)
                                    Given(on.Expression, call.ArgumentList.Arguments.Last().Expression, f, false);
                                foreach (var argument in call.ArgumentList.Arguments)
                                    if (argument.RefKindKeyword.IsKind(SyntaxKind.OutKeyword) || argument.RefKindKeyword.IsKind(SyntaxKind.RefKeyword))
                                        Given(argument.Expression, call, f, true);
                                if (f.Model.GetSymbolInfo(call).Symbol is IMethodSymbol method && CodeOf(method) != null)
                                {
                                    var of = (method.ReducedFrom ?? method).OriginalDefinition;
                                    if (!movedCalls.TryGetValue(of, out var calls))
                                        movedCalls[of] = calls = new List<(InvocationExpressionSyntax, Facts)>();
                                    calls.Add((call, f));
                                }
                            }
                }
                return movedValues.TryGetValue(symbol, out var values) ? values : new List<(ExpressionSyntax, Facts, bool)>();
            }

            void Given(ExpressionSyntax to, ExpressionSyntax value, Facts f, bool through)
            {
                to = Strip(to);
                while (to is ElementAccessExpressionSyntax element)
                    to = Strip(element.Expression);
                var symbol = to is DeclarationExpressionSyntax made ? made.Designation is SingleVariableDesignationSyntax one ? f.Model.GetDeclaredSymbol(one) : null
                    : f.Model.GetSymbolInfo(to).Symbol;
                symbol = symbol is ILocalSymbol || symbol is IParameterSymbol ? symbol.OriginalDefinition : (HandedField(symbol) ?? symbol as IFieldSymbol)?.OriginalDefinition;
                if (symbol == null)
                    return;
                if (!movedValues.TryGetValue(symbol, out var values))
                    movedValues[symbol] = values = new List<(ExpressionSyntax, Facts, bool)>();
                values.Add((value, f, through));
            }
        }

        static bool IsUnityTransform(INamedTypeSymbol type) => type != null && type.Name == "Transform" && IsUnity(type);

        // A class's lines of the facts (Identity): its objects moved, or sized, or what is under them either
        string MovedKeys(INamedTypeSymbol identity)
        {
            StudyMoved();
            identity = identity.OriginalDefinition;
            return (movedPlaces.Classes.Contains(identity) ? "      \"movesTransform\": true,\n" : "")
                + (movedScales.Classes.Contains(identity) ? "      \"scalesTransform\": true,\n" : "")
                + (movedPlaces.Under.Contains(identity) || movedScales.Under.Contains(identity) ? "      \"movesUnder\": true,\n" : "");
        }

        // ...and the assembly's
        string MovedFacts()
        {
            StudyMoved();
            return (movesAny ? ",\n  \"movesTransforms\": true" : "") + (movedPlaces.Held ? ",\n  \"movesHeld\": true" : "") + (movedScales.Held ? ",\n  \"scalesHeld\": true" : "")
                + (movedPlaces.Found ? ",\n  \"movesFound\": true" : "") + (movedScales.Found ? ",\n  \"scalesFound\": true" : "")
                + (setsParents ? ",\n  \"setsParents\": true" : "");
        }
    }
}
