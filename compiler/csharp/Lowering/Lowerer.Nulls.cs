// `null` of a class of the game's data (Lowerer.Data.cs), where two names are one object (Lowerer.Sharing.cs).
//
// A class that the code says `null` of is written with a number first, which every object of it has as 1:
//
//     struct Gem
//     {
//         [Kind("Gem")] int kind = 1;
//         int hp;
//     }
//
// A place starts with no object, as in C#, and reads 0 there: `held == null` is `held.kind == 0`. That is what a class with
// others under it has already (Lowerer.Values.Hierarchy.cs), so what shows the match's objects to Unity's and Godot's own C#
// gives it `null` too. A class nothing says `null` of has no number, and each place of it starts with an object.

#nullable disable
using System.Collections.Generic;
using System.Linq;
using Microsoft.CodeAnalysis;
using Microsoft.CodeAnalysis.CSharp;
using Microsoft.CodeAnalysis.CSharp.Syntax;

namespace PurrNet.Cheetah.CSharp
{
    public sealed partial class Lowerer
    {
        HashSet<INamedTypeSymbol> nulled;

        // The classes of the game's data that its code says `null` of: a place is given it, tested for it, or asked with a `?`.
        // Nor does one end that has an object of its own kind in each: `class Node { Node next; }`, or two classes that have each other
        HashSet<INamedTypeSymbol> Nulled()
        {
            if (nulled != null)
                return nulled;
            var found = new HashSet<INamedTypeSymbol>(SymbolEqualityComparer.Default);
            foreach (var tree in GameTrees())
            {
                var m = ModelOf(tree);
                void say(ITypeSymbol type)
                {
                    if (type is INamedTypeSymbol { TypeKind: TypeKind.Class } named && !found.Contains(named.OriginalDefinition) && FamilyOf(named) == null && IsDataClass(named))
                        found.Add(named.OriginalDefinition);
                }
                foreach (var none in tree.All<LiteralExpressionSyntax>())
                    if (none.IsKind(SyntaxKind.NullLiteralExpression) || none.IsKind(SyntaxKind.DefaultLiteralExpression))
                        say(m.GetTypeInfo(none).ConvertedType);
                foreach (var none in tree.All<DefaultExpressionSyntax>())
                    say(m.GetTypeInfo(none).Type);
                foreach (var cast in tree.All<CastExpressionSyntax>())
                    if (IsNull(cast.Expression))
                        say(m.GetTypeInfo(cast).Type);
                foreach (var two in tree.All<BinaryExpressionSyntax>())
                    if (two.IsKind(SyntaxKind.CoalesceExpression) || (two.IsKind(SyntaxKind.EqualsExpression) || two.IsKind(SyntaxKind.NotEqualsExpression)) && IsNull(two.Left) != IsNull(two.Right))
                        say(m.GetTypeInfo(IsNull(two.Left) ? two.Right : two.Left).Type);
                foreach (var set in tree.All<AssignmentExpressionSyntax>())
                    if (set.IsKind(SyntaxKind.CoalesceAssignmentExpression))
                        say(m.GetTypeInfo(set.Left).Type);
                foreach (var asked in tree.All<ConditionalAccessExpressionSyntax>())
                    say(m.GetTypeInfo(asked.Expression).Type);
                foreach (var tested in tree.All<IsPatternExpressionSyntax>())
                    say(m.GetTypeInfo(tested.Expression).Type);
                foreach (var written in tree.All<ClassDeclarationSyntax>())
                    if (m.GetDeclaredSymbol(written) is INamedTypeSymbol type && HoldsOwnKind(type, type, new HashSet<INamedTypeSymbol>(SymbolEqualityComparer.Default)))
                        say(type);
            }
            return nulled = found;
        }

        // Whether an object of `of` has one of `type` in its fields, or in those of what it has there. (What a list
        // holds is none at first, and an identity or an asset is another thing that it names)
        static bool HoldsOwnKind(INamedTypeSymbol of, INamedTypeSymbol type, HashSet<INamedTypeSymbol> been)
        {
            foreach (var field in of.GetMembers().OfType<IFieldSymbol>().Where(f => !f.IsStatic))
                if (field.Type is INamedTypeSymbol held && held.DeclaringSyntaxReferences.Length > 0 && (held.IsValueType || IsPlainClass(held))
                    && (Same(held.OriginalDefinition, type.OriginalDefinition) || been.Add(held) && HoldsOwnKind(held, type, been)))
                    return true;
            return false;
        }

        // `this` in a method of a class of the game's data: the object, as every other name of it
        bool NamesObject(ThisExpressionSyntax self) =>
            SayCopies && model.GetTypeInfo(self).Type is INamedTypeSymbol { TypeKind: TypeKind.Class } type && IsDataClass(type)
            && self.FirstAncestorOrSelf<MemberDeclarationSyntax>() is MethodDeclarationSyntax or PropertyDeclarationSyntax;

        bool IsNulled(ITypeSymbol type) => SayCopies && type is INamedTypeSymbol { TypeKind: TypeKind.Class } named && named.DeclaringSyntaxReferences.Length > 0 && Nulled().Contains(named.OriginalDefinition);

        // The number of a class that is 0 where there is no object: null for a type that has none
        string NoneTag(ITypeSymbol type)
        {
            if (!SayCopies || !(type is INamedTypeSymbol named))
                return null;
            if (KeptFamily(named) is Family family)
                return family.Tag;
            if (!IsNulled(named))
                return null;
            string tag = "kind";
            while (named.GetMembers(tag).Length > 0)
                tag += "Of";
            return tag;
        }

        // ...as its struct has it
        string NoneField(INamedTypeSymbol type) => IsNulled(type) ? "[Kind(\"" + KindName(type) + "\")] int " + NoneTag(type) + " = 1;" : null;

        // A field of a simulated class that Unity saves: Unity makes its object with the component, so that it's never `null` at first
        bool MadeByUnity(ISymbol member, ITypeSymbol type) =>
            !IsGodotHost && IsNulled(type) && !type.IsAbstract && IsIdentity(member.ContainingType) && Marked(type.OriginalDefinition, "SerializableAttribute")
            && Serialized(member, member as IFieldSymbol ?? member.ContainingType.GetMembers().OfType<IFieldSymbol>().FirstOrDefault(f => Same(f.AssociatedSymbol, member)));

        // `null` of a class, and a test for it. Null where `e` is neither
        string NullValue(ExpressionSyntax e)
        {
            switch (e)
            {
                case LiteralExpressionSyntax literal when (literal.IsKind(SyntaxKind.NullLiteralExpression) || literal.IsKind(SyntaxKind.DefaultLiteralExpression)) && IsNulled(model.GetTypeInfo(e).ConvertedType):
                    return "default";
                case DefaultExpressionSyntax _ when IsNulled(model.GetTypeInfo(e).Type):
                    return "default";
                case CastExpressionSyntax cast when IsNull(cast.Expression) && NoneTag(model.GetTypeInfo(e).Type) != null: // `(Gem)null`
                    return OfItsType("default", model.GetTypeInfo(e).Type, e);
                case BinaryExpressionSyntax b when (b.IsKind(SyntaxKind.EqualsExpression) || b.IsKind(SyntaxKind.NotEqualsExpression)) && IsNull(b.Left) != IsNull(b.Right):
                {
                    var tested = IsNull(b.Left) ? b.Right : b.Left;
                    if (!(NoneTag(model.GetTypeInfo(tested).Type) is string tag))
                        return null;
                    bool none = b.IsKind(SyntaxKind.EqualsExpression);
                    if (Strip(tested) is ConditionalAccessExpressionSyntax asked)
                        return AskedAlone(asked) is Maybe named && named.There != null ? none ? named.Missing : "(" + named.There + ")" : null;
                    return AskedText(tested) + "." + tag + (none ? " == 0" : " != 0");
                }
            }
            return null;
        }

        // What a member of an object is read from. (`Gem.None` is written as what it gives, a `default` whose type only its place says)
        string AskedText(ExpressionSyntax e)
        {
            string text = Expression(e);
            return text == "default" ? OfItsType(text, model.GetTypeInfo(e).Type, e) : OperandText(text);
        }

        // An object that may be none, asked with a `?.` or a `??`: the test that there is one, and its name after it. What does
        // something to give it is worked out once, in the test, which names it
        Maybe NamedObject(ExpressionSyntax on)
        {
            if (!(NoneTag(model.GetTypeInfo(on).Type) is string tag))
                return null;
            string place = AskedText(on);
            string first = OnceRead(on, ref place, !IsPlace(Strip(on)) || !Calm(on));
            return new Maybe { There = first + place + "." + tag + " != 0", Missing = first == "" ? place + "." + tag + " == 0" : "!(" + first + place + "." + tag + " != 0)", Read = place };
        }

        // The first part of a test, which names `place`, and its name instead: what the line reads more than once and can't work out
        // twice. One in which a name is made, `(Kept(Pick(), out var found) ? found : spare).aim`, can't be written twice either
        string OnceRead(ExpressionSyntax on, ref string place, bool always = false)
        {
            if (!always && place.IndexOf(", out ", System.StringComparison.Ordinal) < 0)
                return "";
            string name = FormLocal(on, "found"), first = Keeps() + "(" + place + ", out mut var " + name + ") && ";
            code?.Taken.Add(name);
            place = name;
            return first;
        }

        // What is read or called of it after its `?.`
        string AfterAsked(ExpressionSyntax on, Maybe named, ExpressionSyntax asked, System.Action further = null)
        {
            bool had = valued.TryGetValue(on, out string was);
            valued[on] = named.Read;
            try
            {
                if (asked != null)
                    return Expression(asked);
                further();
                return null;
            }
            finally
            {
                if (had)
                    valued[on] = was;
                else
                    valued.Remove(on);
            }
        }

        // What an arm of a switch expression names, `held switch { Gem gem => gem.hp++, _ => 0 }`: written as what the switch is of
        ExpressionSyntax SwitchedPlace(ILocalSymbol local) =>
            IsNulled(local.Type) && local.DeclaringSyntaxReferences.FirstOrDefault()?.GetSyntax() is SingleVariableDesignationSyntax name && name.FirstAncestorOrSelf<PatternSyntax>() is PatternSyntax pattern
            && pattern.Ancestors().FirstOrDefault(node => !(node is PatternSyntax || node is SubpatternSyntax || node is PropertyPatternClauseSyntax)) is SwitchExpressionArmSyntax { Parent: SwitchExpressionSyntax of } && Strip(of.GoverningExpression) is (IdentifierNameSyntax or MemberAccessExpressionSyntax or ElementAccessExpressionSyntax) and ExpressionSyntax place ? place : null;

        // What a `?.` asks of
        static ExpressionSyntax AskedOf(MemberBindingExpressionSyntax binding) =>
            binding.Ancestors().OfType<ConditionalAccessExpressionSyntax>().FirstOrDefault(c => c.WhenNotNull.Span.Contains(binding.Span))?.Expression;

        // What a call is on: `gem.Hit(1)`, `held?.Hit(1)`
        static ExpressionSyntax CalledOn(InvocationExpressionSyntax call) =>
            (call.Expression as MemberAccessExpressionSyntax)?.Expression ?? (call.Expression is MemberBindingExpressionSyntax asked ? AskedOf(asked) : null);

        // ...and what it may change. Where nothing is shared, what a `?.` asks of is never an object of the game's own
        ExpressionSyntax CalledWithin(InvocationExpressionSyntax call) => SayCopies ? CalledOn(call) : (call.Expression as MemberAccessExpressionSyntax)?.Expression;
    }
}
