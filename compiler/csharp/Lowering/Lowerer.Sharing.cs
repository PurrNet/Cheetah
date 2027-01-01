// For measuring what the simulation's code shares (purrc's `--sharing`, compiler/src/mentions.h). C# says when an object is
// copied (`new List<int>(a)`, `a.ToArray()`), and the Purr written for it says nothing, as the simulation's values are
// copied wherever they are put. `purr-cs --say-copies` writes them as `a.Copy()`, and says the names of the types that are
// plain values in C# too: its structs and its tuples. A local is then written as it is in C#, `mut var slot = bag.slots[i];`,
// where the Purr of today has `bag.slots[i]` wherever `slot` is read, and a parameter given another object is a local of its own.

#nullable disable
using System.Collections.Generic;
using System.Linq;
using Microsoft.CodeAnalysis;
using Microsoft.CodeAnalysis.CSharp.Syntax;

namespace PurrNet.Cheetah.CSharp
{
    public sealed partial class Lowerer
    {
        // (An analyzer built with `-p:DefineConstants=SAY_COPIES` says them as Unity compiles)
#if SAY_COPIES
        public static bool SayCopies = true;
#else
        public static bool SayCopies;
#endif
        // Whether two names of one of `type` are two of one object in the Purr. A StringBuilder is text there, so whose each name is
        // is worked out here, as in today's form
        static bool SaysNames(ITypeSymbol type) => SayCopies && !IsBuilder(type);

        // The structs of this game that are values in C# too, by the whole names Purr has for them
        readonly HashSet<string> plainValues = new HashSet<string>(System.StringComparer.Ordinal);

        // ...and those of its helpers (Use) that stand for a struct of Unity's. The others stand for a class (UnityCollision,
        // UnityAnimationCurve, Queue). One is named only in a game that has it: another's class of that name is an object
        static readonly string[] unityStructs =
        {
            "UnityRay", "UnityRaycastHit", "UnityRaycastHit2D", "UnityContactPoint", "UnityContactPoint2D", "UnityContactFilter2D",
            "UnityJointLimits", "UnityJointMotor", "UnityJointSpring", "UnitySoftJointLimit", "UnitySoftJointLimitSpring", "UnityJointDrive",
            "UnityJointAngleLimits2D", "UnityJointMotor2D", "UnityJointSuspension2D", "UnityJointTranslationLimits2D", "UnityKeyframe", "UnityWheelHit",
        };

        // `new List<int>(a)`, whose copy is what Purr has of `a` wherever it's put
        static string Copied(string place) => SayCopies ? (IsOne(place) ? place : "(" + place + ")") + ".Copy()" : place;

        // Whether what's written after Purr is of all of it: `open ? rows : others` isn't one, `(open ? rows : others)[0]` is
        static bool IsOne(string purr)
        {
            int depth = 0;
            if (!purr.StartsWith("purr_value", System.StringComparison.Ordinal))
                foreach (char c in purr)
                    if (c == ' ' && depth == 0)
                        return false;
                    else
                        depth += c is '(' or '[' or '{' ? 1 : c is ')' or ']' or '}' ? -1 : 0;
            return true;
        }

        // ...of `from`, whose type can be a helper's struct with its list inside: that list is copied, as the struct's own copy
        // has the same one
        string Copied(ExpressionSyntax from)
        {
            var type = model.GetTypeInfo(from).Type;
            string place = Expression(from);
            string[] beside = RankOf(type) == 2 ? new[] { "length0", "length1" } : RankOf(type) == 3 ? new[] { "length0", "length1", "length2" } : IsQueue(type) ? new[] { "head" } : IsStack(type) ? new string[0] : null;
            if (!SayCopies || beside == null)
                return Copied(place);
            string name = TypeName(type, from);
            string made(string of) => name + " { items = " + of + ".items.Copy()" + string.Concat(beside.Select(each => ", " + each + " = " + of + "." + each)) + " }";
            if (IsPlace(Strip(from)) && Calm(Strip(from)))
                return made(place);
            string generic = name.Substring(0, name.IndexOf('<')); // (What a call gave is asked for once)
            name = generic + "<T>";
            return Use(generic + "Copy", name + " " + generic + "Copy<T>(" + name + " from) { return " + made("from") + "; }\n") + "(" + place + ")";
        }

        // `curve.keys`, `collision.contacts`: Unity gives a new array each time. One only looked in needs none
        string CopiedWhereKept(string place, ExpressionSyntax read)
        {
            SyntaxNode at = read;
            while (at.Parent is ParenthesizedExpressionSyntax)
                at = at.Parent;
            return at.Parent is MemberAccessExpressionSyntax || at.Parent is ElementAccessExpressionSyntax || at.Parent is ForEachStatementSyntax ? place : Copied(place);
        }

        // `name` is a value in C# too: a struct, a tuple
        void PlainValue(string name) => plainValues.Add(name);

        // A loop that changes its elements goes by number, as Purr's `foreach` gives them to read, and each has its name in it.
        // False for any other loop
        bool NamedLoop(ForEachStatementSyntax loop, int depth)
        {
            if (!(model.GetDeclaredSymbol(loop) is ILocalSymbol each) || !SaysNames(each.Type) || !mutableLocals.Contains(each) || !IsShared(each.Type) && !IsDataClass(each.Type))
                return false;
            var source = Strip(loop.Expression);
            if (!IsPlace(source) || !IsCollection(model.GetTypeInfo(source).Type, "List") && !IsArray(source))
                return false;
            NamedLoop(loop, each, Listed(source), FreshName(loop, each.Name + "At"), new List<LambdaExpressionSyntax>(), depth);
            return true;
        }

        void NamedLoop(ForEachStatementSyntax loop, ILocalSymbol each, string list, string number, List<LambdaExpressionSyntax> tests, int depth)
        {
            Line(depth, "for (int " + number + " = 0; " + number + " < " + list + ".count; " + number + "++)");
            Line(depth, "{");
            foreach (var test in tests)
                Line(depth + 1, "if (" + Not(AskedOf(test, list + "[" + number + "]", depth + 1, Condition)) + ") continue;");
            Line(depth + 1, "mut var " + each.Name + " = " + list + "[" + number + "];");
            if (loop.Statement is BlockSyntax block)
                Statements(block.Statements, depth + 1);
            else
                Statement(loop.Statement, depth + 1);
            Line(depth, "}");
        }

        // The last line of the Purr then, by which purrc knows the file is of a language with objects (compiler/src/mentions.h).
        // Purr's own structs and a package's, TrackedTransform and Godot.Rect2, are values wherever they are
        string PlainValues() => SayCopies ? "// plain values: " + string.Join(",", plainValues.Concat(unityStructs.Where(helpers.ContainsKey)).OrderBy(name => name, System.StringComparer.Ordinal)) + "\n" : "";
    }
}
