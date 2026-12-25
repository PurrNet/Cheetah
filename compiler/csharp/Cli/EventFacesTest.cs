// Built-in events live in `PurrNet.Cheetah.Events`, handled with `[On<T>]`:
// no `IOn*` interfaces remain, no non-generic `OnAttribute` remains, `OnAttribute<T>` is constrained to
// `struct, IEvent`, and every built-in `IEvent` struct is declared inside `Events`.

using System.Collections.Generic;
using System.Linq;
using Microsoft.CodeAnalysis;
using Microsoft.CodeAnalysis.CSharp;

static partial class Program
{
    static List<string> EventFacesProblems()
    {
        var problems = new List<string>();
        var compilation = CSharpCompilation.Create("Faces", new SyntaxTree[0], References());
        var api = compilation.GlobalNamespace.GetNamespaceMembers().FirstOrDefault(n => n.Name == "PurrNet")
            ?.GetNamespaceMembers().FirstOrDefault(n => n.Name == "Cheetah");
        if (api == null)
            return new List<string> { "no namespace PurrNet.Cheetah in the API" };
        var types = api.GetTypeMembers().ToList();
        foreach (var type in types.Where(t => t.Name.StartsWith("IOn")))
            problems.Add($"`{type.Name}` is an old IOn* interface; events use `[On<T>]` and ticks use `[Simulate]`");
        if (types.Any(t => t.Name == "OnAttribute" && t.Arity == 0))
            problems.Add("non-generic `OnAttribute` is still declared; only `OnAttribute<T>` should exist");
        var onGeneric = types.FirstOrDefault(t => t.Name == "OnAttribute" && t.Arity == 1);
        if (onGeneric == null)
            problems.Add("`OnAttribute<T>` is missing from PurrNet.Cheetah");
        else if (!onGeneric.TypeParameters[0].HasValueTypeConstraint || !onGeneric.TypeParameters[0].ConstraintTypes.Any(c => c.Name == "IEvent"))
            problems.Add("`OnAttribute<T>` must constrain `T` to `struct, IEvent`");
        foreach (var e in types.Where(t => t.TypeKind == TypeKind.Struct && t.AllInterfaces.Any(i => i.Name == "IEvent")))
            problems.Add($"`{e.Name}` is a top-level built-in event; built-in events belong inside `PurrNet.Cheetah.Events`");
        var events = types.FirstOrDefault(t => t.Name == "Events" && t.IsStatic);
        if (events == null)
            problems.Add("`PurrNet.Cheetah.Events` static class is missing");
        else if (!events.GetTypeMembers().Any(t => t.Name == "Spawned" && t.AllInterfaces.Any(i => i.Name == "IEvent")))
            problems.Add("`PurrNet.Cheetah.Events.Spawned` is missing");
        return problems;
    }
}
