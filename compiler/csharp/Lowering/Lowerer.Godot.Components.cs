// The nodes of a project's .purr components: a class purr writes for each (purr.generated/Duel/DuelPlayer.cs), which a scene
// has and the game's C# names as it names a simulated class of its own (`[Export] public DuelPlayer Target;`). Purr declares
// the component already, so nothing is written for the class: wherever code names it, it's the component, Duel.Player, and the
// build is told of the fields its Inspector has. A .purr file's function that takes one has an overload beside it that takes
// its node, handed the component as a method of the game's is: through the World for another entity's, in an Edit where the
// function changes it.

using System;
using System.Collections.Generic;
using System.Linq;
using Microsoft.CodeAnalysis;
using Microsoft.CodeAnalysis.CSharp.Syntax;

namespace PurrNet.Cheetah.CSharp
{
    public sealed partial class Lowerer
    {
        // The component a class is the node of, `Duel.Player`; null for every other type
        static string NodeOf(ISymbol symbol) =>
            symbol is INamedTypeSymbol type && type.TypeKind == TypeKind.Class && type.BaseType?.Name == "SimulatedComponent"
                ? type.GetAttributes().FirstOrDefault(a => a.AttributeClass?.Name == "PurrNodeAttribute" && a.ConstructorArguments.Length == 1)?.ConstructorArguments[0].Value as string
                : null;

        // Whether a method is a .purr file's function as it takes a component's node
        static bool TakesNode(IMethodSymbol method) => method.IsStatic && IsGenerated(method) && method.Parameters.Any(p => NodeOf(p.Type) != null);

        // ...which is a call the lowering hands components to, as one of the game's own
        static bool IsWritten(IMethodSymbol method) => method.DeclaringSyntaxReferences.Length > 0 && (!IsGenerated(method) || TakesNode(method));

        // The one beside it that takes the component's struct, `ref` where the function changes it
        static IMethodSymbol OfStructs(IMethodSymbol method) =>
            method.ContainingType.GetMembers(method.Name).OfType<IMethodSymbol>().FirstOrDefault(other => other.Parameters.Length == method.Parameters.Length
                && other.Parameters.Zip(method.Parameters, (a, b) => NodeOf(b.Type) is string node ? Qualified(a.Type) == node && a.Type.IsValueType : Same(a.Type, b.Type)).All(same => same));

        // The command of a .purr file that a method of its component's node sends, `Duel.Heal`; null for every other method
        static string CommandOf(IMethodSymbol method) =>
            method.IsStatic || NodeOf(method.ContainingType) == null ? null
                : method.GetAttributes().FirstOrDefault(a => a.AttributeClass?.Name == "PurrCommandAttribute" && a.ConstructorArguments.Length == 1)?.ConstructorArguments[0].Value as string;

        // `Target.Heal(20)` in the match, which queues it for the entity, as a command of the game's own C# is: `target.Duel.Heal(20)`
        string PurrCommandCall(InvocationExpressionSyntax call, IMethodSymbol method, ExpressionSyntax receiver)
        {
            string sent = CommandOf(method.OriginalDefinition);
            if (sent == null)
                return null;
            if (code == null)
                return RefuseAt(call, "PCS0521", $"`{method.Name}` is a command of `{method.ContainingType.Name}`, sent for an entity. Call it from a method that runs for one.");
            return (SelfEntity(receiver, code) ? code.Own : EntityText(receiver)) + "." + sent + "(" + string.Join(", ", call.ArgumentList.Arguments.Select(Argument)) + ")";
        }

        static bool ChangesNode(IParameterSymbol parameter) =>
            parameter.ContainingSymbol is IMethodSymbol method && OfStructs(method)?.Parameters[parameter.Ordinal].RefKind == RefKind.Ref;

        // The field that a property of a node's class is the Inspector's own for (`target_`, a Node for the Entity `target`;
        // `stats__armor`), as code writes it: null for every other member
        static string InspectorsOwn(ISymbol symbol)
        {
            if (!(symbol is IPropertySymbol || symbol is IFieldSymbol) || symbol.IsStatic || NodeOf(symbol.ContainingType) == null)
                return null;
            string name = symbol.Name;
            int inside = name.IndexOf("__", 1, StringComparison.Ordinal);
            string field = inside > 0 ? name.Substring(0, inside) : name.EndsWith("_", StringComparison.Ordinal) ? name.Substring(0, name.Length - 1) : null;
            return field != null && IsExported(symbol) && symbol.ContainingType.GetMembers(field).OfType<IFieldSymbol>().Any(f => !IsExported(f)) ? name.TrimEnd('_').Replace("__", ".") : null;
        }

        static string InspectorsWords(ISymbol symbol, string field) =>
            $"`{symbol.Name}` is what the Inspector sets `{field}` with, and isn't part of the simulation. Write `{field}`.";

        static bool IsExported(ISymbol member) => member.GetAttributes().Any(a => a.AttributeClass?.Name == "ExportAttribute");

        // What the build reads of a node of one: the fields the Inspector sets
        void NodeRecord(ClassDeclarationSyntax syntax, INamedTypeSymbol symbol)
        {
            var record = new IdentityRecord { Type = symbol, Syntax = syntax };
            var set = new HashSet<string>(symbol.GetMembers().Select(InspectorsOwn).Where(name => name != null).Select(name => name.Split('.')[0]));
            foreach (var field in symbol.GetMembers().OfType<IFieldSymbol>())
                if (InspectorsOwn(field) == null && (IsExported(field) || set.Contains(field.Name)))
                    record.Fields.Add(new FieldRecord { Member = field, Type = field.Type, Kind = "state" });
            identityRecords.Add(record);
        }
    }
}
