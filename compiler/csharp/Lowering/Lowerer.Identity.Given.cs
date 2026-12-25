// What a function needs of its caller with no parameter written: components of the entity it runs for, the clock, the
// World, the entity itself, statics and queries. A function says what its own code names (`given (...)`), a call says
// only whose it is, and purrc works out what each call reaches and passes it:
//
//     void Unit_Hit(int by) given (mut Unit unit) { unit.health -= by; }
//     Unit_Hit(2);                      // this entity's
//     Unit_Hit(2) at target;            // another's: its components are read and changed through the World
//     Unit_Hit(2) at Maybe(target);     // target?.Hit(2)
//
// A method of a struct or a data class is one of Purr's, which can't be given anything: what it needs is among its
// parameters, and each call passes it.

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
        // ---- What a function says it needs ----

        // The parameters a function has that its C# doesn't write
        List<string> HiddenParameters(Facts f)
        {
            var list = new List<string>();
            if (f == null || f.Entry)
                return list;
            Hidden(f, list, "Entity " + f.EntityName);
            return list;
        }

        void Hidden(Facts f, List<string> list, string entity)
        {
            if (f.Transform != Access.None)
                list.Add((f.Transform == Access.Write ? "mut " : "") + "Transform " + f.TransformName);
            GodotAddBindings(f, list, entry: false);
            PackageAddBindings(f, list, entry: false);
            if (f.Self != null && f.Self.Use != Access.None)
                list.Add((f.Self.Use == Access.Write ? "mut " : "") + ComponentName(f.Self.Type) + " " + f.Self.Name);
            foreach (var component in f.Components.Where(b => b.Parameter == null && b.Use != Access.None))
                list.Add((component.Use == Access.Write ? "mut " : "") + ComponentName(component.Type) + " " + component.Name);
            if (f.Time && f.TimeParameter == null)
                list.Add("Time " + f.TimeName);
            if (PhysicsParameter(f) is string physics)
                list.Add(physics);
            if (Physics2DParameter(f) is string physics2D)
                list.Add(physics2D);
            if (f.ViewTime && f.ViewTimeParameter == null)
                list.Add("ViewTime " + f.ViewTimeName);
            if (f.Devices && f.DevicesParameter == null)
                list.Add("Devices " + f.DevicesName);
            if (ScreenParameter(f) is string screen)
                list.Add(screen);
            if (f.World != Access.None && f.WorldParameter == null)
                list.Add((f.World == Access.Write ? "mut " : "") + "World " + f.WorldName);
            if (f.Entity || f.Above)
                list.Add(entity);
            list.AddRange(SharedParameters(f));
        }

        static string Given(IReadOnlyCollection<string> needs) => needs.Count == 0 ? "" : " given (" + string.Join(", ", needs) + ")";

        // Whether a function reaches anything of the entity it runs for: a call of one that doesn't is for no entity
        bool OfEntity(Facts f)
        {
            if (f == null)
                return false;
            bool raw = false;
            if (IsGodotHost)
                GodotEachBinding(f, (_, __, ___) => raw = true);
            return raw || f.Entity || f.Above || f.Transform != Access.None || f.Self != null && f.Self.Use != Access.None || f.Components.Any(b => b.Parameter == null && b.Use != Access.None);
        }

        // ---- What a call says ----

        // A call for the code's own entity, or for none. `with`: the component of it the code has under another name
        // (one it looked up)
        string Called(string name, Facts callee, IEnumerable<string> arguments, SyntaxNode at, string with = null)
        {
            Gives(callee, at);
            if (callee.Hidden)
                calledGiven.Add(name.Substring(name.LastIndexOf('.') + 1));
            string text = name + "(" + string.Join(", ", arguments) + ")";
            return with == null ? text : Standing(at, text + " with " + with);
        }

        // ...and one for the entity `entity`, whose component the code has as `with` where it has it
        static string CalledAt(string text, string entity, SyntaxNode at, string with = null) =>
            Standing(at, text + " at " + entity + (with == null ? "" : " with " + with));

        // `Unit_Seen() at target with world.Get<Unit>(target)`: a call says what its function reads of the entity until the
        // reads around it are settled (Identity.Shared). One made once for several is a local, whose name the call says;
        // any other is purrc's to make, and is left out as the line is written.
        static string AskedByCall(string text)
        {
            const string with = " with ";
            for (int at = text.IndexOf(with, StringComparison.Ordinal); at >= 0; at = text.IndexOf(with, at + 1, StringComparison.Ordinal))
            {
                int end = at + with.Length;
                while (end < text.Length && NameStart(text[end]))
                    end++;
                if (end == at + with.Length || string.CompareOrdinal(text, end, ".Get", 0, 4) != 0)
                    continue;
                int depth = 0;
                for (end = text.IndexOf('(', end); end >= 0 && end < text.Length; end++)
                    if (text[end] == '(')
                        depth++;
                    else if (text[end] == ')' && --depth == 0)
                        break;
                if (end < 0)
                    continue;
                text = text.Substring(0, at) + text.Substring(end + 1);
                at--;
            }
            return text;
        }

        // Such a call in parentheses where something may be asked of its value: what follows it would be of the entity
        static string Standing(SyntaxNode at, string text)
        {
            while (at.Parent is ConditionalAccessExpressionSyntax maybe && maybe.WhenNotNull == at)
                at = maybe;
            return at is StatementSyntax || at.Parent is ExpressionStatementSyntax || at.Parent is ArrowExpressionClauseSyntax { Parent: MethodDeclarationSyntax { ReturnType: PredefinedTypeSyntax none } } && none.Keyword.IsKind(SyntaxKind.VoidKeyword)
                ? text : "(" + text + ")";
        }

        // What this code can't give a function it calls, said at the call
        void Gives(Facts callee, SyntaxNode at)
        {
            if (callee == null || callee.Entry || !callee.Hidden)
                return;
            if (code == null)
            {
                Report(at, "PCS0521", $"`{callee.Said}` needs the tick's clock or its entity's components, which this code doesn't have. Call it from a method instead.");
                return;
            }
            if (callee.Devices && callee.DevicesParameter == null)
                DevicesPassed(callee, at);
            if (callee.Screen && callee.InputParameter == null)
                ScreenPassed(callee, at);
            LentAtOnce(callee, at);
        }

        // ---- A struct's or a data class's method ----

        // Whether a method is written as one of a struct's, which Purr passes everything by its parameters
        static bool IsMember(IMethodSymbol method) =>
            !method.IsStatic && method.ReducedFrom == null && method.MethodKind == MethodKind.Ordinary && !IsIdentity(method.ContainingType) && !IsAssetClass(method.ContainingType);

        // What a call of one passes for what it needs, in the order its declaration has it (Hidden)
        List<string> MemberArguments(Facts callee, SyntaxNode at)
        {
            var list = new List<string>();
            Gives(callee, at);
            if (code == null || callee == null || callee.Entry || !callee.Hidden)
                return list;
            if (callee.Time && callee.TimeParameter == null)
                list.Add(code.TimeName);
            if (PhysicsHanded(callee))
                list.Add(code.PhysicsName);
            if (Physics2DHanded(callee))
                list.Add(code.Physics2DName);
            if (callee.ViewTime && callee.ViewTimeParameter == null)
                list.Add(code.ViewTimeName);
            if (callee.Devices && callee.DevicesParameter == null)
                list.Add(code.DevicesName ?? "default");
            if (callee.Screen && callee.InputParameter == null)
                list.Add(code.ScreenName ?? "default");
            if (callee.World != Access.None && callee.WorldParameter == null)
                list.Add(code.WorldName);
            foreach (var owner in callee.Statics.Keys.OrderBy(Qualified, StringComparer.Ordinal))
                list.Add(code.StaticsNames.TryGetValue(owner, out var name) ? name : "default");
            foreach (var query in callee.Queries)
                list.Add(code.Queries.FirstOrDefault(mine => SameQuery(mine, query))?.Name ?? "default");
            return list;
        }
    }
}
