// What purrc would say of the text this writes, in its own language's words, at a line of C# whose author never saw
// that text: said here first in C#'s, or written so that there is nothing to say.
//   - A type, a function or a constant with a name the simulation's language has built in (`Path`, `Map`, `Spawn`), a
//     type with one of its words (`component`), a name that starts `purr_`. PCS0038, where it is declared. purrc:
//     "'Path' is a built-in name". What it calls so is purrc's to say (PurrWords.g.cs, tools/purr_words.mjs); a word
//     any other name may be is written so that it is one (Lowerer.ReadAs.Words.cs).
//   - A component a method is handed and never reads is written as the filter it is, `with T`, and a singleton or a
//     query it never reads is not asked for. purrc: "'path' is never used ... write 'with Path'".
//   - A `ref` nothing is written through is handed to be read. purrc: "'walker' is declared mut but never written".
//   - A local nothing names again is its value worked out and dropped, `_ = value;`. purrc: "local 'x' is never used".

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
        // A namespace is emitted once. A word of Purr's can only start one written `@word`, which its types' names,
        // as the host asks for them, would not have; after a `.` it is a name like any other. What the language has
        // built in (`Shards`) may start one: purrc tells the two apart.
        void CheckNamespace(INamespaceSymbol ns, string emitted, SyntaxToken fallback)
        {
            for (int end = emitted.Length; end > 0 && ns != null && !ns.IsGlobalNamespace; ns = ns.ContainingNamespace)
            {
                string part = ns.Name;
                int start = end - part.Length;
                string why = HasNonAscii(part) ? "Use ASCII letters, digits and underscores, like `GameLogic`."
                    : start != 0 ? null
                    : part.StartsWith("purr_", StringComparison.Ordinal) ? "Names starting with `purr_` are reserved for generated code."
                    : PurrWords.Words.Contains(part) ? $"It is a reserved word there. Rename it, for example to `Game{Capitalize(part)}`."
                    : null;
                if (why != null)
                {
                    var location = ns.Locations.FirstOrDefault(l => l.SourceTree == fallback.SyntaxTree) ?? fallback.GetLocation();
                    Report(location, "PCS0038", $"`{part}` can't name a namespace in simulated code. {why}");
                }
                end = start - 1;
            }
        }

        // A name as the simulation's code would have it: refused where its language keeps the name. `declares` is a
        // type, a method or a constant, which share their names with what is built in.
        void Named(SyntaxToken at, string name, string what, bool declares)
        {
            if (declares && PurrWords.Words.Contains(name))
                Report(at, "PCS0038", $"`{at.Text}` is a reserved word in simulated code. Rename {what} to `Game{Capitalize(name)}`.");
            else if (HasNonAscii(name))
                Report(at, "PCS0038", $"`{name}` can't name {what} in simulated code. Use only A-Z, a-z, digits and underscores.");
            else if (name.StartsWith("purr_", StringComparison.Ordinal))
                Report(at, "PCS0038", $"Names starting with `purr_` are reserved for generated code. Rename `{name}`.");
            else if (declares && (PurrWords.Builtin.Contains(name) || PurrWords.Generic.Contains(name)))
                Report(at, "PCS0038", $"`{name}` is a built-in name in simulated code. Rename {what} to `Game{Capitalize(name)}`.");
        }

        static bool HasNonAscii(string name)
        {
            foreach (char c in name)
                if (c > 127) return true;
            return false;
        }

        static string NamedWhat(ISymbol symbol) =>
            symbol is IMethodSymbol ? "a method" : symbol is IFieldSymbol ? "a constant"
            : symbol is INamedTypeSymbol type ? (type.TypeKind == TypeKind.Enum ? "an enum" : type.TypeKind == TypeKind.Class ? "a class" : "a struct") : "a name";

        // The names a method's code declares: its parameters, its locals, a loop's variable, what `out var` and
        // `is T name` make
        void NamesIn(SyntaxNode code)
        {
            foreach (var node in code.DescendantNodes())
            {
                switch (node)
                {
                    case ParameterSyntax p:
                        Named(p.Identifier, p.Identifier.ValueText, "a parameter", declares: false);
                        break;
                    case VariableDeclaratorSyntax v when v.Parent?.Parent is not BaseFieldDeclarationSyntax:
                        Named(v.Identifier, v.Identifier.ValueText, "a local", declares: false);
                        break;
                    case ForEachStatementSyntax f:
                        Named(f.Identifier, f.Identifier.ValueText, "a loop's variable", declares: false);
                        break;
                    case SingleVariableDesignationSyntax d:
                        Named(d.Identifier, d.Identifier.ValueText, "a local", declares: false);
                        break;
                    case LocalFunctionStatementSyntax l:
                        Named(l.Identifier, l.Identifier.ValueText, "a local function", declares: false);
                        break;
                }
            }
        }

        // ---- What a method is handed and doesn't need ----

        static bool IsSingleton(ITypeSymbol type) => Implements(type, "ISingleton");

        // A component a method takes and never names is the filter it is: its entities have the component, and
        // nothing of it is read, so nothing that writes it waits. Null where the parameter is read, or is no
        // component.
        string FilterFor(SyntaxNode body, IParameterSymbol p)
        {
            if (body == null || p.RefKind == RefKind.Out || !IsComponent(p.Type) || IsRow(p.Type) || Reads(body, p) || PassedAttributes(p).Length > 0)
                return null;
            bool local = Has(p, "Local"), verified = Has(p, "Verified");
            if (local && verified)
                return null;
            Reach(p.Type);
            return "with " + (local ? "local " : verified ? "verified " : "") + Reference(p.Type);
        }

        // A singleton or a query a method takes and never names is not asked for
        bool Unasked(SyntaxNode body, IParameterSymbol p) =>
            body != null && p.RefKind != RefKind.Out && !Reads(body, p)
            && (IsSingleton(p.Type) || p.Type is INamedTypeSymbol query && IsPurr(query, "Query") && query.TypeArguments.Length == 1 && IsRow(query.TypeArguments[0]));

        // Whether a `ref` is one something may be written through. A component or a singleton taken by `ref` that
        // the code only reads is handed to be read, so that what else reads it runs beside this.
        bool Changes(IParameterSymbol p)
        {
            if (p.RefKind != RefKind.Ref)
                return false;
            if (!IsComponent(p.Type) && !IsSingleton(p.Type) || p.ContainingSymbol.DeclaringSyntaxReferences.Length == 0)
                return true;
            return MayWrite(p.ContainingSymbol.DeclaringSyntaxReferences[0].GetSyntax(), p);
        }

        static bool IsNumberOrText(ITypeSymbol type) =>
            type != null && (type.TypeKind == TypeKind.Enum || type.SpecialType == SpecialType.System_String
                || type.SpecialType >= SpecialType.System_Boolean && type.SpecialType <= SpecialType.System_Double);

        // Methods of .NET's and Unity's types that read what they are called on, by name
        static readonly HashSet<string> OnlyLooks = new HashSet<string>(StringComparer.Ordinal)
        {
            "Contains", "ContainsKey", "ContainsValue", "IndexOf", "LastIndexOf", "TryGetValue", "Equals", "CompareTo", "ToString", "GetHashCode",
            "StartsWith", "EndsWith",
        };

        // Whether code may change what a parameter names. Sure where it says no: an assignment to it or to a part of
        // it, `++`, `ref` and `out`, a method called on it or on a part that is more than a number (a list's `Add`,
        // a vector's `Normalize`, a struct's own method), a property with code, and a part C# shares where it goes
        // (a list handed on, or kept in a local) are each taken as a change.
        bool MayWrite(SyntaxNode body, IParameterSymbol parameter)
        {
            if (body.SyntaxTree != model.SyntaxTree)
                return true;
            foreach (var id in body.Under<IdentifierNameSyntax>())
            {
                if (id.Identifier.ValueText != parameter.Name || !Same(model.GetSymbolInfo(id).Symbol, parameter))
                    continue;
                ExpressionSyntax at = id;
                bool read = false;
                while (!read)
                {
                    if (at.Parent is ParenthesizedExpressionSyntax paren)
                    {
                        at = paren;
                    }
                    else if (at.Parent is MemberAccessExpressionSyntax member && member.Expression == at)
                    {
                        if (member.Parent is InvocationExpressionSyntax call && call.Expression == member)
                        {
                            // A number's or a text's own method gives a value, and so do the methods of .NET's
                            // and Unity's that only look
                            var called = model.GetSymbolInfo(call).Symbol as IMethodSymbol;
                            bool looks = called != null && (called.DeclaringSyntaxReferences.Length == 0 && OnlyLooks.Contains(called.Name)
                                || OwnMethodReads(called) || LinqReadsValues(called));
                            if (!looks && !IsNumberOrText(model.GetTypeInfo(at).Type))
                                return true;
                            read = true;
                        }
                        else if (model.GetSymbolInfo(member).Symbol is IPropertySymbol property && property.DeclaringSyntaxReferences.Length > 0 && !IsAutoProperty(property))
                        {
                            return true;
                        }
                        else
                        {
                            at = member;
                        }
                    }
                    else if (at.Parent is ElementAccessExpressionSyntax element && element.Expression == at)
                    {
                        at = element;
                    }
                    else
                    {
                        break;
                    }
                }
                if (read)
                    continue;
                if (IsWritten(at) || at.Parent is RefExpressionSyntax || at.Parent is ConditionalAccessExpressionSyntax || at.Parent is ArgumentSyntax { Parent: TupleExpressionSyntax })
                    return true;
                var type = model.GetTypeInfo(at).Type;
                if (type == null || type.TypeKind == TypeKind.Error)
                    return true;
                if (type.IsReferenceType && type.SpecialType != SpecialType.System_String)
                {
                    // A loop over a list of values reads it
                    if (at.Parent is ForEachStatementSyntax loop && loop.Expression == at && model.GetForEachStatementInfo(loop).ElementType is ITypeSymbol each
                        && (each.IsValueType || each.SpecialType == SpecialType.System_String))
                        continue;
                    return true;
                }
            }
            return false;
        }

        // A game's struct's own method that writes none of its fields (`pair.Sum()`), which is written with no `mut`
        // as it is (Lowerer.Declarations.cs, WritesOwnFields): calling it reads
        bool OwnMethodReads(IMethodSymbol called) =>
            !called.IsStatic && !called.IsExtensionMethod && called.MethodKind == MethodKind.Ordinary && called.DeclaringSyntaxReferences.Length > 0
            && called.ContainingType.TypeKind == TypeKind.Struct && !Changes(called);

        // A LINQ method over a list of values (`items.Where(i => i > 0).Count()`): it gives copies and changes nothing,
        // as a loop over the list does (a lambda handed it that writes is a write of its own)
        static bool LinqReadsValues(IMethodSymbol called) =>
            called.IsExtensionMethod && called.ContainingType?.ToDisplayString() == "System.Linq.Enumerable"
            && called.TypeArguments.FirstOrDefault() is ITypeSymbol each
            && (each.IsValueType || each.SpecialType == SpecialType.System_String);

        // A local nothing names after it is declared: its value is worked out, as C# works it out, and kept nowhere
        bool NeverNamed(VariableDeclaratorSyntax v, ILocalSymbol local)
        {
            var body = v.Ancestors().FirstOrDefault(n => n is BaseMethodDeclarationSyntax || n is AccessorDeclarationSyntax || n is LocalFunctionStatementSyntax || n is AnonymousFunctionExpressionSyntax);
            if (body == null)
                return false;
            string name = v.Identifier.ValueText;
            return !body.Under<IdentifierNameSyntax>().Any(id => id.Identifier.ValueText == name && Same(model.GetSymbolInfo(id).Symbol, local) && !InCallLeftOut(id));
        }
    }
}
