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
            SimulatedIdentity found = null;
            if (place != 0)
                foreach (var one in host.ShownOf(typeof(T)))
                    if (OwnerPlaceOf(host, one) == place && (found is null || Older(one, found)))
                        found = one;
            return (T)found;
        }

        static uint OwnerPlaceOf(IdentityHost host, SimulatedIdentity one) => one != null && one.view != null && !one.lost ? host.OwnerPlace(one.view) : 0;

        // As the simulation's code has it: made in an earlier tick, and of two made in one, the lesser key
        static bool Older(SimulatedIdentity a, SimulatedIdentity b) =>
            a.shown.birth != b.shown.birth ? a.shown.birth < b.shown.birth : a.shown.lineage < b.shown.lineage;

        // The array last given for each class: given again while it holds the same, so asking each frame makes nothing
        static class Players<T>
        {
            internal static T[] Kept = Array.Empty<T>();
            internal static readonly List<T> Found = new List<T>();
        }

        internal static T[] AllPlayers<T>() where T : SimulatedIdentity
        {
            var found = Players<T>.Found;
            found.Clear();
            if (Current is IdentityHost host)
                foreach (var shown in host.ShownOf(typeof(T)))
                {
                    var place = OwnerPlaceOf(host, shown);
                    if (place == 0) continue;
                    var one = (T)shown;
                    var beside = found.Count - 1;
                    while (beside >= 0 && OwnerPlaceOf(host, found[beside]) != place) beside--;
                    if (beside >= 0 && !Older(one, found[beside])) continue;
                    if (beside >= 0) found.RemoveAt(beside);
                    var at = found.Count;
                    while (at > 0 && Older(one, found[at - 1])) at--;
                    found.Insert(at, one);
                }
            var kept = Players<T>.Kept;
            var same = kept.Length == found.Count;
            for (var i = 0; same && i < kept.Length; i++) same = ReferenceEquals(kept[i], found[i]);
            if (!same) Players<T>.Kept = kept = found.ToArray();
            found.Clear();
            return kept;
        }
    }
}
