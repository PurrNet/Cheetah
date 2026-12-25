// An identity that hears the match's events: `[On<Events.PlayerJoined>] void Join(Events.PlayerJoined joined)` on a scene's one `Lobby`.
//
// A player joining is sent to the match, not to an entity, and what a Unity developer means is "every Lobby hears it",
// which Purr's `[Each]` says: the method is an ordinary handler, run for each entity that has the class.
//
// A [Local] method is this machine's handler of the same event, which [Each] isn't for: its rows are the match's as that
// tick left it, and it changes the fields that are this machine's where they are. It's written as two declarations:
//
//   void Lobby_Show_Each(PlayerJoined joined, mut Lobby lobby)          the method's body, for one entity
//   local event(PlayerJoined joined) Lobby_Show(query (mut Lobby lobby) everyLobby)
//   {
//       foreach (var each in everyLobby)                                 every entity that has the class,
//           Lobby_Show_Each(joined, each.lobby);                         in the entities' order
//   }
//
// Everything else it is handed (a singleton, a query, the clock, the World) the handler takes and passes on. `this` is no
// entity in a function: the body is handed the row's. A class's [View, Native] is written so too (Identity.Views).

using System;
using System.Collections.Generic;
using System.Linq;
using System.Text.RegularExpressions;
using Microsoft.CodeAnalysis;
using Microsoft.CodeAnalysis.CSharp.Syntax;

namespace PurrNet.Cheetah.CSharp
{
    public sealed partial class Lowerer
    {
        // Filled during Reached, before Study learns any handler. A bare Purr Send needs a
        // target-free handler even when the sender is in another file or a helper.
        readonly HashSet<ITypeSymbol> broadcasts = new HashSet<ITypeSymbol>(SymbolEqualityComparer.Default);
        readonly HashSet<ITypeSymbol> targetedSends = new HashSet<ITypeSymbol>(SymbolEqualityComparer.Default);

        bool MatchEvent(ITypeSymbol type) =>
            type is INamedTypeSymbol sent && (IsPurrApi(sent) && MatchEvents.Contains(sent.Name) || IsChunksEvent(sent) || broadcasts.Contains(sent));

        // The event of the match's own an identity's [On<T>] method hears, or null.
        INamedTypeSymbol HeardEvent(IMethodSymbol method) =>
            !method.IsStatic && Has(method, "On") && IsIdentity(method.ContainingType)
            && OnEventType(method) is INamedTypeSymbol sent && MatchEvent(sent)
                ? sent
                : null;

        // Why such a method can't run for each of its class's entities, with what to write; null where it can.
        string NotHeard(IMethodSymbol method, INamedTypeSymbol sent)
        {
            string type = method.ContainingType.Name;
            if (broadcasts.Contains(sent))
                return IsWaiting(method) ? $"`{method.Name}` can't wait inside a match broadcast. Send a separate event to each entity and wait in its handler." : null;
            // This machine joining or leaving a match is no event of the match's: its handler is handed none of the
            // match's entities (purrc: "a handler of a local event only queries local entities")
            if (sent.Name == "Connected" || sent.Name == "Disconnected")
                return $"`Events.{sent.Name}` happens on this machine only, so it can't run for each `{type}`. Make the method static and keep the result in a `[Local]` singleton: `[On<Events.{sent.Name}>, Local] static void {method.Name}(Events.{sent.Name} e, ref Hud hud)`.";
            if (method.IsAsync)
                return $"`{method.Name}` can't `await`, because `Events.{sent.Name}` isn't sent to one entity. Send the entity an event (`{EntityWord}.Send(new Seated());`) and wait in the method that hears it: `[On<Seated>] async PurrTask Seat(Seated seated)`.";
            return null;
        }

        // What a handler of an event sent to the match can't be, said where it's written
        bool EachRefused(MethodDeclarationSyntax syntax, IMethodSymbol method, ITypeSymbol eventType)
        {
            if (eventType != null && broadcasts.Contains(eventType) && targetedSends.Contains(eventType))
            {
                Report(syntax.Identifier, "PCS0531", $"`{eventType.Name}` reaches `{method.Name}` through both Match.Send and an entity's Send. Use separate event types for broadcasts and targeted sends.");
                return true;
            }
            if (method.IsStatic && (method.IsAsync || (eventType?.Name is "Connected" or "Disconnected") && !broadcasts.Contains(eventType)))
            {
                Report(syntax.Identifier, "PCS0531", method.IsAsync
                    ? $"`{method.Name}` can't `await`, because `{EventDisplay(eventType)}` isn't sent to one entity. Send each entity an event and `await` in its [On<T>] method."
                    : $"`Events.{eventType.Name}` happens on this machine only, so it has no entities. Remove the component parameters.");
                return true;
            }
            return false;
        }

        // This machine's method, or a [View, Native], as Purr has it: its body as a function for one entity, and the
        // handler or the view that calls it for each
        void Heard(MethodDeclarationSyntax syntax, IMethodSymbol method, ITypeSymbol eventType, IParameterSymbol handled, List<IParameterSymbol> parameters, string head, OnChangedInfo changedInfo)
        {
            var f = code;
            string row = f.HeardRow;
            // The entities of a class's [View, Native] go at once, a parallel loop's steps (Identity.Views, NativeEach)
            bool native = NativeEach(method);
            if (native && !NativeEachKept(syntax, method))
                return;
            // One that waits is a task its view starts for each entity, and isn't started again until it is done: the
            // class keeps the task (Identity.Workers)
            bool waits = native && method.IsAsync;
            var rows = new List<string>();      // What the query hands of each entity
            var filters = new List<string>();
            var taken = new List<string>();     // The function's parameters
            var passed = new List<string>();    // ...and what the handler passes for each
            var shared = new List<string>();    // What the handler is handed once, for every entity
            var bound = new HashSet<string>(StringComparer.Ordinal);

            void each(string type, string name, Access use)
            {
                if (use == Access.None)
                {
                    filters.Add("with " + type);
                    return;
                }
                taken.Add((use == Access.Write ? "mut " : "") + type + " " + name);
                rows.Add((use == Access.Write ? "mut " : "") + type + " " + name);
                bound.Add(type);
                passed.Add(row + "." + name);
            }

            if (handled != null && Reads(syntax, handled))
            {
                taken.Add(Reference(eventType) + " " + handled.Name);
                passed.Add(handled.Name);
            }
            if (changedInfo != null)
            {
                var values = changedInfo.ValueParams;
                for (int i = 0; i < values.Count; i++)
                {
                    var p = values[i];
                    taken.Add(TypeName(p.Type, syntax) + " " + p.Name);
                    passed.Add(i == 0 && values.Count == 2 ? "purrChange.old" : "purrChange.value");
                }
            }
            if (IsGodotHost) GodotEachBinding(f, each);
            if (f.Transform != Access.None)
                each("Transform", f.TransformName, f.Transform);
            // The class itself is what the query is over, whatever the method reads of it
            if (f.Self != null)
                each(ComponentName(f.Self.Type), f.Self.Name, waits ? Access.Write : f.Self.Use);
            var handed = new HashSet<Bound>();
            foreach (var p in parameters)
            {
                if (IsPurr(p.Type, "World"))
                    continue;
                if ((IsIdentity(p.Type) || IsOwnParameter(p)) && f.Aliases.TryGetValue(p, out var component))
                {
                    if (p.RefKind == RefKind.Out)
                    {
                        Report(p.DeclaringSyntaxReferences[0].GetSyntax(), "PCS0028", $"`{p.Name}` can't be `out` in an [On<T>] method. Use `{p.Type.Name} {p.Name}`.");
                        return;
                    }
                    if (ConfirmedRefused(p, "event"))
                        return;
                    if (component != f.Self && handed.Add(component))
                        each(ComponentName(component.Type), component.Name, component.Use);
                    continue;
                }
                if ((method.IsStatic || broadcasts.Contains(eventType)) && IsComponent(p.Type) && p.Type.IsValueType && p.RefKind != RefKind.Out)
                {
                    Reach(p.Type);
                    each(TypeName(p.Type, syntax), p.Name, !Reads(syntax, p) ? Access.None : Changes(p) ? Access.Write : Access.Read);
                    continue;
                }
                var binding = BindingParameter(p, "event");
                if (binding == null)
                    return;
                shared.Add(binding);
                taken.Add(binding);
                passed.Add(p.Name);
            }
            foreach (var component in f.Components.Where(b => b.Parameter == null))
                each(ComponentName(component.Type), component.Name, component.Use);
            foreach (var query in f.Queries)
            {
                string binding = QueryParameter(query);
                shared.Add(binding);
                taken.Add(binding);
                passed.Add(query.Name);
            }
            // The statics the body uses: each class's singleton, the handler's to pass on (Identity.Statics)
            foreach (var owner in f.Statics.Keys.OrderBy(Qualified, StringComparer.Ordinal))
            {
                string binding = (f.Statics[owner] == Access.Write ? "mut " : "") + StaticsType(owner) + " " + f.StaticsNames[owner];
                shared.Add(binding);
                taken.Add(binding);
                passed.Add(f.StaticsNames[owner]);
            }
            if (f.Time && f.TimeParameter == null)
            {
                shared.Add("Time " + f.TimeName);
                taken.Add("Time " + f.TimeName);
                passed.Add(f.TimeName);
            }
            if (PhysicsParameter(f) is string physics)
            {
                shared.Add(physics);
                taken.Add(physics);
                passed.Add(f.PhysicsName);
            }
            if (Physics2DParameter(f) is string physics2D)
            {
                shared.Add(physics2D);
                taken.Add(physics2D);
                passed.Add(f.Physics2DName);
            }
            if (f.ViewTime && f.ViewTimeParameter == null)
            {
                shared.Add("ViewTime " + f.ViewTimeName);
                taken.Add("ViewTime " + f.ViewTimeName);
                passed.Add(f.ViewTimeName);
            }
            PackageAddHeardShared(f, shared, taken, passed);
            if (f.World != Access.None || f.WorldParameter != null)
            {
                string binding = (f.World == Access.Write || f.WorldParameter?.RefKind == RefKind.Ref ? "mut " : "") + "World " + f.WorldName;
                shared.Add(binding);
                taken.Add(binding);
                passed.Add(f.WorldName);
            }
            foreach (var filter in f.Filters)
                filters.Add((filter.With ? "with " : "without ") + ComponentName(filter.Type));
            filters.AddRange(f.BodyFilters);
            filters.AddRange(Filters(method));
            var said = new HashSet<string>(StringComparer.Ordinal);
            foreach (var filter in filters)
            {
                if (filter.StartsWith("with ", StringComparison.Ordinal) && bound.Contains(filter.Substring(5)))
                    continue;
                if (said.Add(filter))
                    rows.Add(filter);
            }

            // The function, named after the handler; a name of the game's own that it would take is left alone
            string name = PurrName(method), one = name + "_Each";
            for (int n = 2; names.ContainsKey(space + "/" + one) || names.ContainsKey(SpaceOf(method) + "/" + one); n++)
                one = name + "_Each" + n;
            Declare(method, syntax, syntax.Identifier);
            names[space + "/" + one] = method;
            if (!method.IsStatic)
                Line(0, $"// What `{method.ContainingType.Name}.{method.Name}` does for one entity: `{name}`, below, {(waits ? "starts" : "runs")} it for each that has a {method.ContainingType.Name}{(waits ? ", and not again until it is done" : native ? ", at once" : "")}");
            int headAt = output.Length;
            Line(0, (waits ? "async void " : "void ") + one + "(" + string.Join(", ", taken) + ")");
            int bodyAt = output.Length;
            Body(syntax, 0);
            // The entity the body runs for, where it names it: `this` is nothing in a function
            bool named = Regex.IsMatch(output.ToString(bodyAt, output.Length - bodyAt), @"(?<![A-Za-z0-9_])" + Regex.Escape(f.EntityName) + @"(?![A-Za-z0-9_])");
            if (named)
            {
                taken.Add("Entity " + f.EntityName);
                passed.Add(row + ".entity");
                string with = devWord + (waits ? "async void " : "void ") + one + "(" + string.Join(", ", taken) + ")\n";
                WriteOver(headAt, bodyAt - headAt, with);
            }

            output.Append('\n');
            if (waits)
            {
                // Each entity's own view, as Purr runs one for a component: a task keeps the component it was handed,
                // which a row of a loop isn't. The class keeps the task, and the view starts none while one runs.
                if (f.Queries.Count > 0)
                {
                    Report(syntax.Identifier, "PCS0598", $"`{method.Name}` waits, and what `{f.Queries[0].Name}` finds changes while it does, so it can't look for objects. "
                        + $"Keep what it needs of them in a [Local] field, set in a [View, Native] that doesn't wait.");
                    return;
                }
                var own = passed.Select(p => p == row + ".entity" ? "this" : p.StartsWith(row + ".", StringComparison.Ordinal) ? p.Substring(row.Length + 1) : p).ToList();
                string kept = f.Self.Name + "." + WaitsField(method);
                Order(method);
                identityNames.Add(name);
                Line(0, head + " " + name + "(" + string.Join(", ", rows.Concat(shared)) + ")");
                Line(0, "{");
                Line(1, "if (" + kept + ".isRunning) return;");
                Line(1, kept + " = " + one + "(" + string.Join(", ", own) + ");");
                Line(0, "}");
                return;
            }
            Order(method);
            identityNames.Add(name);
            Line(0, head + " " + name + "(" + string.Join(", ", new[] { "query (" + string.Join(", ", rows) + ") " + f.HeardRows }.Concat(shared)) + ")");
            Line(0, "{");
            Line(1, (native ? "parallel" : "foreach") + " (var " + row + " in " + f.HeardRows + ")");
            Line(2, one + "(" + string.Join(", ", passed) + ");");
            Line(0, "}");
        }
    }
}
