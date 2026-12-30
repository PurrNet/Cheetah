// A player's object, by the player who owns it: what SimulatedPlayerIdentity<T> and Match give, in the simulation's code
//
// `Player.TryGetPlayer(id, out var player)`, `Player.allPlayers` and a command's `[Sender] Player buyer` go through the
// entities that have the class's component and an Owner, in a function made for the class. The match's state holds
// nothing for them, so an object that changes hands is its new owner's at once, and a rollback has nothing to restore.
// The list of them all is `cached`: thousands of enemies that each look for the nearest player share one, made again
// only when an object of the class comes, goes or changes hands. A query's rows come the oldest first, so of several
// objects one player owns, the oldest is theirs (of two made in one tick, the lesser by its key, which says nothing of
// which was made first): the same on every machine. An object that is off (SetActive(false)) is still its owner's.
//
// Code that gives an object an owner, or takes it away, has that at once, and the entity's row once the tick's changes
// are done (Purr's Add). So where such code may have run before the lookup in one go, the functions ask the World for
// each owner instead, and keep nothing: ObjectsOfPlayerNow (HandsOver).
//
// Which player this machine's is differs between machines, so TryGetLocal is refused, as isOwner is.

using System;
using System.Collections.Generic;
using System.Linq;
using Microsoft.CodeAnalysis;
using Microsoft.CodeAnalysis.CSharp.Syntax;

namespace PurrNet.Cheetah.CSharp
{
    public sealed partial class Lowerer
    {
        enum PlayerLookup { None, One, Local, All }

        // What a call or a property asks of the players' objects, and of which class.
        static PlayerLookup PlayerLookupOf(ISymbol symbol, out ITypeSymbol type)
        {
            type = null;
            switch (symbol?.Name)
            {
                case "TryGetPlayer": case "TryGetLocal": case "TryGetLocalPlayer": case "allPlayers": case "AllPlayers":
                    break;
                default:
                    return PlayerLookup.None;
            }
            var owner = symbol.ContainingType;
            if (IsPurr(owner, "SimulatedPlayerIdentity") && owner.TypeArguments.Length == 1)
                type = owner.TypeArguments[0];
            else if (IsPurr(owner, "Match") && IsPurrApi(symbol) && symbol is IMethodSymbol method && method.TypeArguments.Length == 1)
                type = method.TypeArguments[0];
            if (type == null)
                return PlayerLookup.None;
            return symbol.Name == "TryGetPlayer" ? PlayerLookup.One : symbol.Name.StartsWith("TryGetLocal", StringComparison.Ordinal) ? PlayerLookup.Local : PlayerLookup.All;
        }

        // A command's `[Sender] Player buyer`: the object of whoever sent it.
        static bool IsSenderObject(IParameterSymbol p) => p != null && IsIdentity(p.Type) && Has(p, "Sender");

        FoundQuery PlayersQuery(Facts f, INamedTypeSymbol type) => QueryOf(f, type, null, LeavesOff, owned: !HandsOver(f));

        void PlayersUsed(Facts f, INamedTypeSymbol type)
        {
            PlayersQuery(f, type);
            if (HandsOver(f))
                f.World = Max(f.World, Access.Read);
        }

        HashSet<string> handing; // The names HandsOver goes by: null until it is asked

        // Whether a method can run after code that gave an object an owner or took one away, in the same go: that code
        // itself, what it calls and what is called beside it by whatever calls it, however far. It goes by names, before
        // anything is learned of what calls what, so another method of the same name is taken for it: a list made again.
        bool HandsOver(Facts f)
        {
            handing ??= HandingNames();
            return handing.Count > 0 && handing.Contains(NameSaid(f.Method));
        }

        HashSet<string> HandingNames()
        {
            var named = new Dictionary<string, HashSet<string>>(StringComparer.Ordinal); // What the code of each name's names
            foreach (var tree in compilation.SyntaxTrees)
                foreach (var node in tree.GetRoot().DescendantNodes(inside => !(inside is MethodDeclarationSyntax || inside is PropertyDeclarationSyntax)))
                {
                    string name = node is MethodDeclarationSyntax method ? method.Identifier.ValueText : node is PropertyDeclarationSyntax property ? property.Identifier.ValueText : null;
                    if (name == null)
                        continue;
                    if (!named.TryGetValue(name, out var names))
                        named[name] = names = new HashSet<string>(StringComparer.Ordinal);
                    foreach (var said in node.DescendantNodes().OfType<SimpleNameSyntax>())
                        names.Add(said.Identifier.ValueText);
                }
            var gives = new HashSet<string>(named.Where(one => one.Value.Contains("GiveOwnership") || one.Value.Contains("RemoveOwnership")).Select(one => one.Key), StringComparer.Ordinal);
            for (int had = 0; had != gives.Count;)
            {
                had = gives.Count;
                gives.UnionWith(named.Where(one => one.Value.Overlaps(gives)).Select(one => one.Key).ToList());
            }
            var left = new Stack<string>(gives);
            while (left.Count > 0)
                foreach (var name in named[left.Pop()])
                    if (named.ContainsKey(name) && gives.Add(name))
                        left.Push(name);
            return gives;
        }

        // Whether the command's code names it: one it doesn't is looked up by nothing.
        static bool SenderRead(IParameterSymbol p) =>
            p.DeclaringSyntaxReferences[0].GetSyntax().FirstAncestorOrSelf<MethodDeclarationSyntax>() is MethodDeclarationSyntax method
            && ((SyntaxNode)method.Body ?? method.ExpressionBody)?.DescendantNodes().OfType<IdentifierNameSyntax>().Any(id => id.Identifier.ValueText == p.Name) == true;

        // What a method's code asks of the players' objects: a query for each class, and the World where it says who owns each.
        void PlayersUsed(Facts f)
        {
            foreach (var p in f.Method.Parameters)
                if (IsSenderObject(p) && SenderRead(p))
                    PlayersUsed(f, (INamedTypeSymbol)p.Type);
            foreach (var node in Seen(f))
                if (node is SimpleNameSyntax { Identifier: { ValueText: "TryGetPlayer" or "allPlayers" or "AllPlayers" } } name
                    && PlayerLookupOf(f.Model.GetSymbolInfo(name).Symbol, out var type) is PlayerLookup.One or PlayerLookup.All
                    && type is INamedTypeSymbol identity && IsIdentity(identity))
                    PlayersUsed(f, identity);
        }

        // `TryGetPlayer(id, out var player)`, `AllPlayers<Player>()`. Null for any other call.
        string PlayerCall(InvocationExpressionSyntax call, IMethodSymbol method)
        {
            var lookup = PlayerLookupOf(method, out var type);
            if (lookup == PlayerLookup.None)
                return null;
            if (lookup == PlayerLookup.One)
                return PlayersAsked(call, method.Name, lookup, type) is string asked
                    ? asked + ", " + string.Join(", ", call.ArgumentList.Arguments.Select(Argument)) + ")"
                    : "default";
            return PlayersValue(call, method.Name, lookup, type);
        }

        // `Player.allPlayers`. Null for any other static.
        string PlayersProperty(ExpressionSyntax at, ISymbol symbol) =>
            symbol is IPropertySymbol && PlayerLookupOf(symbol, out var type) is PlayerLookup.All ? PlayersValue(at, symbol.Name, PlayerLookup.All, type) : null;

        string PlayersValue(ExpressionSyntax at, string said, PlayerLookup lookup, ITypeSymbol type)
        {
            if (lookup == PlayerLookup.Local)
                return RefuseAt(at, "PCS0587", $"`{said}` differs between machines, so simulated code can't use it. In a [Command], take the sender's object: `[Sender] {type.Name} player = null`. Elsewhere, look up a known player: `TryGetPlayer(owner, out var player)`.");
            return PlayersAsked(at, said, lookup, type) is string asked ? asked + ")" : "default";
        }

        // The call of the class's function, up to what it is handed of the code's own. Null where it was refused.
        string PlayersAsked(ExpressionSyntax at, string said, PlayerLookup lookup, ITypeSymbol type)
        {
            if (code == null)
            {
                RefuseAt(at, "PCS0521", $"`{said}` only works in a method. Move it into one, out of the property, operator or constant.");
                return null;
            }
            if (!(type is INamedTypeSymbol identity) || !IsIdentity(identity))
            {
                NotAComponent(at, type, said);
                return null;
            }
            var query = PlayersQuery(code, identity);
            // Learned as the code is written (a function nothing had called): the study settles it
            if (query.Name == null)
                Settle();
            return PlayersHelper(identity, lookup, query.Owned) + "(" + (query.Owned ? "" : TheWorld(at) + ", ") + query.Name;
        }

        // (`rows`: the owners are the rows' own; else the World's, as the code has them now)
        string PlayersHelper(INamedTypeSymbol type, PlayerLookup lookup, bool rows)
        {
            // (named in full: the functions are in no namespace)
            string label = Qualified(type).Replace(".", "") + (rows ? "" : "Now"), entity = "Entity<" + Qualified(type) + ">";
            string takes = (rows ? "query (Owner owner, with " : "World world, query (with ") + Qualified(type) + ") rows";
            string owner = rows ? "row.owner.player" : "world.Get<Owner>(row.entity).player", passes = rows ? "rows" : "world, rows";
            string one = "ObjectOf" + label, tried = "TryObjectOf" + label, all = "ObjectsOf" + label;
            string late = rows ? "" : ", where the code may have just given one an owner";
            if (lookup != PlayerLookup.All)
                helpers[one] = $"// The {type.Name} a player owns, the oldest where they own several: no entity where they own none{late}\n" +
                    $"{entity} {one}({takes}, PlayerID id)\n" +
                    "{\n" +
                    $"    mut {entity} found = default;\n" +
                    "    if (id == default) return found;\n" +
                    "    foreach (var row in rows)\n" +
                    "    {\n" +
                    $"        if ({owner} != id) continue;\n" +
                    "        found = row.entity;\n" +
                    "        break;\n" +
                    "    }\n" +
                    "    return found;\n" +
                    "}\n";
            if (lookup == PlayerLookup.One)
            {
                helpers[tried] = $"bool {tried}({takes}, PlayerID id, out {entity} player)\n" +
                    "{\n" +
                    $"    player = {one}({passes}, id);\n" +
                    "    return player != default;\n" +
                    "}\n";
                return tried;
            }
            if (lookup == PlayerLookup.All)
            {
                helpers[all] = $"// Each player's {type.Name}, the oldest first: " + (rows ? "one list, kept until they or their owners change" : "a list made where it is asked for" + late) + "\n" +
                    (rows ? "cached " : "") + $"List<{entity}> {all}({takes})\n" +
                    "{\n" +
                    $"    mut List<{entity}> found = [];\n" +
                    "    mut Set<PlayerID> seen = [];\n" +
                    "    foreach (var row in rows)\n" +
                    "    {\n" +
                    (rows ? "        if (row.owner.player != default && seen.Add(row.owner.player)) found.Add(row.entity);\n"
                        : $"        var owner = {owner};\n        if (owner != default && seen.Add(owner)) found.Add(row.entity);\n") +
                    "    }\n" +
                    "    return found;\n" +
                    "}\n";
                return all;
            }
            return one;
        }

        // ---- A command's sender, as their object ----

        // The parameter that names the sender: the command's own `[Sender] PlayerID`, or one made for the first object
        string SenderName(IParameterSymbol p)
        {
            var senders = ((IMethodSymbol)p.ContainingSymbol).Parameters.Where(q => Has(q, "Sender")).ToList();
            var named = senders.FirstOrDefault(q => IsPurr(q.Type, "PlayerID"));
            return named != null ? named.Name : FreshName(p.DeclaringSyntaxReferences[0].GetSyntax(), senders[0].Name + "Id");
        }

        // The parameter a command is handed for `[Sender] Player buyer`: none where another names the sender already.
        string SenderBinding(IParameterSymbol p)
        {
            var senders = ((IMethodSymbol)p.ContainingSymbol).Parameters.Where(q => Has(q, "Sender")).ToList();
            return Same(senders[0], p) && !senders.Any(q => IsPurr(q.Type, "PlayerID")) ? "PlayerID " + SenderName(p) : null;
        }

        void SenderMisplaced(IParameterSymbol p, string kind) =>
            Report(p.DeclaringSyntaxReferences[0].GetSyntax(), "PCS0027", $"[Sender] only works in a [Command], and `{p.ContainingSymbol.Name}` is {Attributed(kind)}. Remove `{p.Name}`, or use `owner`.");

        void SenderPrelude(SyntaxNode syntax, int depth)
        {
            if (!(syntax is MethodDeclarationSyntax) || code == null)
                return;
            foreach (var p in code.Method.Parameters.Where(p => IsSenderObject(p) && SenderRead(p)))
                if (PlayersAsked(((MethodDeclarationSyntax)syntax).ReturnType, p.Name, PlayerLookup.None, p.Type) is string asked)
                    Line(depth, "var " + p.Name + " = " + asked + ", " + SenderName(p) + ");");
        }
    }
}
