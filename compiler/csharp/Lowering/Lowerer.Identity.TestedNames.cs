// The name a test gives what it tested: `truck` of `last is Truck truck`, of `last is not Truck truck`, and of
// `last.TryGetComponent(out Truck truck)`. In C# it is a variable, given what was tested as it was then:
//
//     if (last is Truck truck)
//     {
//         last = spare;
//         truck.load = 3; // of the one tested, not of `spare`
//     }
//
// As Purr it is a local too, whatever is done with it after: made on the line before the `if` that tests it first,
//
//     var truck = Entity<Truck>(yard.last);
//     if (world.Has<Truck>(truck))
//
// and by the test itself anywhere else (after `&&`, in an `else if`, in a loop's test):
//
//     while (UnityKept(Entity<Truck>(yard.last), out var truck) && world.Has<Truck>(truck))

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
        // What each name is called
        readonly Dictionary<ISymbol, string> testedKept = new Dictionary<ISymbol, string>(SymbolEqualityComparer.Default);
        // Those given to an entity as the tick started (`target.Previous() is Truck truck`)
        readonly HashSet<ISymbol> testedBefore = new HashSet<ISymbol>(SymbolEqualityComparer.Default);

        // Makes the local `named`, which the test `at` of `e` gives: what the test then asks of, the local, and what goes
        // before it in the test. `entity` is what the local is given, of the type `type` where it isn't its own.
        (string First, string Name) NameKept(SyntaxNode at, ExpressionSyntax e, ILocalSymbol named, string entity, string type = null)
        {
            if (PreviousOf(e, code))
                testedBefore.Add(named);
            bool set = IsSetIn(at, named);
            // (a chain's guard is lowered twice: the same local)
            if (!testedKept.TryGetValue(named, out var name))
                name = IsLanguages(named.Name) ? Fresh(named.Name) : RowName(named);
            code.Taken.Add(name);
            testedKept[named] = borrows[named] = name;
            if (ahead != null && ComesFirst(at, aheadIn))
            {
                // (a chain's guard is written twice, before the statement and in it)
                string line = (set ? "mut " : "") + (type ?? "var") + " " + name + " = " + entity + ";";
                if (!ahead.Contains(line))
                    ahead.Add(line);
                return ("", name);
            }
            return (Keeps() + (type == null ? "" : "<" + type + ">") + "(" + entity + ", out " + (set ? "mut " : "") + "var " + name + ") && ", name);
        }

        // ...the name `e.TryGetComponent(out Truck truck)` gives
        (string First, string Name)? Tried(InvocationExpressionSyntax call, ExpressionSyntax e, ArgumentSyntax given, string entity, string type = null) =>
            given.Expression is DeclarationExpressionSyntax { Designation: SingleVariableDesignationSyntax single } && model.GetDeclaredSymbol(single) is ILocalSymbol named
                ? NameKept(call, e, named, entity, type) : null;

        // `test`, with what NameKept puts before it, as one operand of what it is in
        static string KeptTest((string First, string Name)? kept, string test, bool negated, SyntaxNode at)
        {
            if (string.IsNullOrEmpty(kept?.First))
                return negated ? "!" + test : test;
            if (negated)
                return "!(" + kept.Value.First + test + ")";
            bool apart = at.Parent is BinaryExpressionSyntax b && !b.IsKind(SyntaxKind.LogicalAndExpression) && !b.IsKind(SyntaxKind.LogicalOrExpression);
            return apart ? "(" + kept.Value.First + test + ")" : kept.Value.First + test;
        }

        string Keeps() => Use("UnityKept", "// A value, named: what is asked of it and read of it is of the one it was worked out as.\nbool UnityKept<T>(T value, out T kept)\n{\n    kept = value;\n    return true;\n}\n");

        // Whether `at` is what `line`, a statement's expression or its declaration, works out first, whatever the rest of it is
        bool ComesFirst(SyntaxNode at, SyntaxNode line)
        {
            for (; at != line; at = at.Parent)
                switch (at.Parent)
                {
                    case ParenthesizedExpressionSyntax _:
                    case BinaryExpressionSyntax both when both.Left == at:
                    case PrefixUnaryExpressionSyntax not when not.IsKind(SyntaxKind.LogicalNotExpression):
                    case ConditionalExpressionSyntax choice when choice.Condition == at:
                    case AssignmentExpressionSyntax set when set.Right == at && set.IsKind(SyntaxKind.SimpleAssignmentExpression) && Calm(set.Left):
                    case EqualsValueClauseSyntax _:
                    case VariableDeclaratorSyntax _:
                    case VariableDeclarationSyntax { Variables: { Count: 1 } }:
                        break;
                    default:
                        return false;
                }
            return true;
        }

        // `other.TryGetComponent(out Truck truck);`, or `out truck`, whose answer nothing asks for: the name is all of it
        bool OnlyNames(ExpressionSyntax e)
        {
            if (code == null || !(e is InvocationExpressionSyntax call) || !(model.GetSymbolInfo(call).Symbol is IMethodSymbol method) || ApiOf(method) != Api.TryGetComponent || SelfEntity(ReceiverOf(call), code) && !code.Asked.Contains(call)
                || GivesNothing(call.ArgumentList.Arguments.Last()) || !(method.TypeArguments[0] is INamedTypeSymbol type) || !(IsIdentity(type) || IsSimulatedInterface(type) || IsKeptAlone(type))
                || !(call.ArgumentList.Arguments.Last().Expression is DeclarationExpressionSyntax) && !IsIdentity(type))
                return false;
            Expression(call);
            return true;
        }

        // Whether the member `at` is in sets `holder` (`target = null;`, `other.Target = this;`), or takes a `ref` to it
        bool IsSetIn(SyntaxNode at, ISymbol holder)
        {
            var member = at.Ancestors().OfType<MemberDeclarationSyntax>().First();
            return Writes(member).Concat(member.Under<RefExpressionSyntax>().Select(taken => taken.Expression))
                .Any(place => Same(model.GetSymbolInfo(Strip(place)).Symbol, holder));
        }
    }
}
