// A player's object, by the player who owns it: what SimulatedPlayerIdentity<T> and Match give, in the simulation's code
//
// `Player.TryGetPlayer(id, out var player)`, `Player.allPlayers` and a command's `[Sender] Player buyer` go through the
// entities that have the class's component and ask each one's Owner, in a function made for the class. Nothing is kept
// for them, so an object that changes hands is its new owner's at once, and a rollback has nothing to restore. Of
// several objects one player owns, the oldest is theirs (of two made in one tick, the lesser by its key, which says
// nothing of which was made first): the same on every machine, whatever order the entities are kept in. An object that
// is off (SetActive(false)) is still its owner's.
//
// Which player this machine's is differs between machines, so TryGetLocal is refused, as isOwner is.

using System;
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

        FoundQuery PlayersQuery(Facts f, INamedTypeSymbol type) => QueryOf(f, type, null, LeavesOff);

        void PlayersUsed(Facts f, INamedTypeSymbol type)
        {
            PlayersQuery(f, type);
            f.World = Max(f.World, Access.Read);
        }

        // Whether the command's code names it: one it doesn't is looked up by nothing.
        static bool SenderRead(IParameterSymbol p) =>
            p.DeclaringSyntaxReferences[0].GetSyntax().FirstAncestorOrSelf<MethodDeclarationSyntax>() is MethodDeclarationSyntax method
            && ((SyntaxNode)method.Body ?? method.ExpressionBody)?.DescendantNodes().OfType<IdentifierNameSyntax>().Any(id => id.Identifier.ValueText == p.Name) == true;

        // What a method's code asks of the players' objects: a query for each class, and the World for who owns each.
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
            return PlayersHelper(identity, lookup) + "(" + TheWorld(at) + ", " + query.Name;
        }

        string PlayersHelper(INamedTypeSymbol type, PlayerLookup lookup)
        {
            // (named in full: the functions are in no namespace)
            string label = Qualified(type).Replace(".", ""), entity = "Entity<" + Qualified(type) + ">", rows = "query (with " + Qualified(type) + ") rows";
            string one = "ObjectOf" + label, tried = "TryObjectOf" + label, all = "ObjectsOf" + label;
            helpers[one] = $"// The {type.Name} a player owns, the oldest where they own several: no entity where they own none\n" +
                $"{entity} {one}(World world, {rows}, PlayerID id)\n" +
                "{\n" +
                $"    mut {entity} found = default;\n" +
                "    if (id == default) return found;\n" +
                "    foreach (var row in rows)\n" +
                "    {\n" +
                "        if (world.Get<Owner>(row.entity).player == id && (found == default || row.entity < found)) found = row.entity;\n" +
                "    }\n" +
                "    return found;\n" +
                "}\n";
            if (lookup == PlayerLookup.One)
            {
                helpers[tried] = $"bool {tried}(World world, {rows}, PlayerID id, out {entity} player)\n" +
                    "{\n" +
                    $"    player = {one}(world, rows, id);\n" +
                    "    return player != default;\n" +
                    "}\n";
                return tried;
            }
            if (lookup == PlayerLookup.All)
            {
                helpers[all] = $"// Each player's {type.Name}, the oldest first: a list made where it is asked for\n" +
                    $"List<{entity}> {all}(World world, {rows})\n" +
                    "{\n" +
                    $"    mut List<{entity}> found = [];\n" +
                    "    foreach (var row in rows)\n" +
                    "    {\n" +
                    $"        if ({one}(world, rows, world.Get<Owner>(row.entity).player) != row.entity) continue;\n" +
                    "        mut var at = found.count;\n" +
                    "        while (at > 0 && row.entity < found[at - 1]) at -= 1;\n" +
                    "        found.Insert(at, row.entity);\n" +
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
