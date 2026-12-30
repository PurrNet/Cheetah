// A simulated class whose object is a player's: found by the player who owns it, in the simulation's code and in plain
// C#. The lowering reads these declarations and writes its own search of the match (Lowerer.Identity.Players.cs); plain
// C# goes through the objects the frame shows. Match has the same for a class that derives from another.

using System;
using System.Collections.Generic;

namespace PurrNet.Cheetah
{
    /// <summary>
    /// The base of the class on each player's object: <c>public class Player : SimulatedPlayerIdentity&lt;Player&gt;</c>.
    /// Give the object an owner with <c>GiveOwnership</c>, then find it with <c>Player.TryGetPlayer(id, out var player)</c>,
    /// or take it in a command: <c>[Command] void Buy([Sender] Player buyer = null)</c>.
    /// </summary>
    public abstract class SimulatedPlayerIdentity<T> : SimulatedIdentity where T : SimulatedPlayerIdentity<T>
    {
        /// <summary>
        /// Each player's object, the oldest first, in simulated code and in plain C#. One for each player, and none for
        /// objects nobody owns.
        /// </summary>
        public static T[] allPlayers => Match.AllPlayers<T>();

        /// <summary>
        /// The object that <paramref name="id"/> owns, in simulated code and in plain C#. If they own several, the
        /// oldest. <c>false</c> and <c>null</c> if they own none.
        /// </summary>
        public static bool TryGetPlayer(PlayerID id, out T player) => Match.TryGetPlayer(id, out player);

        /// <summary>
        /// The object that this machine's player owns, in <c>[View]</c> methods and plain C#. Can't be used in simulated
        /// code, because it differs between machines: take <c>[Sender]</c> in a <c>[Command]</c>.
        /// </summary>
        public static bool TryGetLocal(out T player) => Match.TryGetLocalPlayer(out player);
    }

    internal abstract partial class IdentityHost
    {
        internal static bool TryGetPlayer<T>(PlayerID id, out T player) where T : SimulatedIdentity
        {
            var host = Current;
            player = host == null ? null : OwnedBy<T>(host, host.Place(id));
            return !(player is null);
        }

        internal static bool TryGetLocalPlayer<T>(out T player) where T : SimulatedIdentity
        {
            var host = Current;
            player = host == null ? null : OwnedBy<T>(host, host.LocalPlace());
            return !(player is null);
        }

        static T OwnedBy<T>(IdentityHost host, uint place) where T : SimulatedIdentity
        {
            if (place == 0) return null;
            Find<T>(host);
            if (!Players<T>.Of.TryGetValue(place, out var found)) return null;
            if (found != null) return found;
            Players<T>.At = 0; // Destroyed by something else since: the oldest of the ones left
            Find<T>(host);
            return Players<T>.Of.TryGetValue(place, out found) ? found : null;
        }

        static uint OwnerPlaceOf(IdentityHost host, SimulatedIdentity one) => one != null && one.view != null && !one.lost ? host.OwnerPlace(one.view) : 0;

        // As the simulation's code has it: made in an earlier tick, and of two made in one, the lesser key
        static bool Older(SimulatedIdentity a, SimulatedIdentity b) =>
            a.shown.birth != b.shown.birth ? a.shown.birth < b.shown.birth : a.shown.lineage < b.shown.lineage;

        // Each player's object of a class, found once and good until the objects or their owners can be others (ShownAt),
        // so that every object of a scene can ask in one frame. The array is given again while it holds the same.
        static class Players<T>
        {
            internal static int At; // ShownAt when they were found, 0 for not at all
            internal static int Listed; // ...and when `Kept` was made of them
            internal static readonly Dictionary<uint, T> Of = new Dictionary<uint, T>(); // By the owner's place
            internal static T[] Kept = Array.Empty<T>();
            internal static readonly List<T> Found = new List<T>();
            internal static readonly Comparison<T> OldestFirst = (a, b) => ReferenceEquals(a, b) ? 0 : Older((SimulatedIdentity)(object)a, (SimulatedIdentity)(object)b) ? -1 : 1;
        }

        static void Find<T>(IdentityHost host) where T : SimulatedIdentity
        {
            var at = host.ShownAt;
            if (at != 0 && Players<T>.At == at) return;
            var of = Players<T>.Of;
            of.Clear();
            foreach (var shown in host.ShownOf(typeof(T)))
            {
                var place = OwnerPlaceOf(host, shown);
                if (place != 0 && (!of.TryGetValue(place, out var had) || Older(shown, had))) of[place] = (T)shown;
            }
            Players<T>.At = at;
        }

        internal static T[] AllPlayers<T>() where T : SimulatedIdentity
        {
            var kept = Players<T>.Kept;
            if (!(Current is IdentityHost host)) return kept.Length == 0 ? kept : Players<T>.Kept = Array.Empty<T>();
            var at = host.ShownAt;
            if (at != 0 && Players<T>.At == at && Players<T>.Listed == at)
            {
                var whole = true;
                for (var i = 0; whole && i < kept.Length; i++) whole = kept[i] != null;
                if (whole) return kept;
                Players<T>.At = 0; // One was destroyed by something else since
            }
            Find<T>(host);
            var found = Players<T>.Found;
            found.Clear();
            foreach (var one in Players<T>.Of.Values) found.Add(one);
            found.Sort(Players<T>.OldestFirst);
            var same = kept.Length == found.Count;
            for (var i = 0; same && i < kept.Length; i++) same = ReferenceEquals(kept[i], found[i]);
            if (!same) Players<T>.Kept = kept = found.ToArray();
            found.Clear();
            Players<T>.Listed = Players<T>.At;
            return kept;
        }
    }
}
