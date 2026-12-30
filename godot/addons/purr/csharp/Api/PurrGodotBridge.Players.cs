// Match.TryGetPlayer, TryGetLocalPlayer and AllPlayers in plain C#: the nodes of a simulated class the match has, by who
// owns each as this frame shows it.
using System;
using System.Collections.Generic;

namespace PurrNet.Cheetah
{
    internal static partial class PurrGodotBridge
    {
        internal static bool TryGetPlayer<T>(PlayerID id, out T player) where T : class, ISimulatedNode
        {
            player = null;
            return id != default && Find<T>().TryGetValue(id, out player);
        }

        internal static bool TryGetLocalPlayer<T>(out T player) where T : class, ISimulatedNode
        {
            player = null;
            foreach (var one in Find<T>().Values)
                if (one.IsOwner) player = one;
            return player != null;
        }

        // As the simulation's code has it: made in an earlier tick, and of two made in one, the lesser key
        static bool Older(ISimulatedNode a, ISimulatedNode b) =>
            a.Entity.birth != b.Entity.birth ? a.Entity.birth < b.Entity.birth : a.Entity.lineage < b.Entity.lineage;

        // Counted as a node is told its entity or its owner (_PurrSetEntity)
        internal static int OwnersAt;

        // Each player's node of a class, found once and good while FindAll gives the same nodes and none was told of an
        // owner since, so that every node of a scene can ask in one frame. The array is given again while it holds the same
        static class Players<T>
        {
            internal static T[] From; // FindAll's, which is another where the match's nodes are
            internal static int At;
            internal static readonly Dictionary<PlayerID, T> Of = new Dictionary<PlayerID, T>();
            internal static bool Listed; // `Kept` is made of them
            internal static T[] Kept = Array.Empty<T>();
            internal static readonly List<T> Found = new List<T>();
            internal static readonly Comparison<T> OldestFirst = (a, b) => ReferenceEquals(a, b) ? 0 : Older((ISimulatedNode)a, (ISimulatedNode)b) ? -1 : 1;
        }

        static Dictionary<PlayerID, T> Find<T>() where T : class, ISimulatedNode
        {
            var from = FindAll<T>().Items;
            var of = Players<T>.Of;
            if (from != null && ReferenceEquals(Players<T>.From, from) && Players<T>.At == OwnersAt) return of;
            of.Clear();
            Players<T>.Listed = false;
            if (from != null)
                foreach (var one in from)
                    if (one.Alive && one.OwnerId != default && (!of.TryGetValue(one.OwnerId, out var had) || Older(one, had))) of[one.OwnerId] = one;
            Players<T>.From = from;
            Players<T>.At = OwnersAt;
            return of;
        }

        internal static T[] AllPlayers<T>() where T : class, ISimulatedNode
        {
            var of = Find<T>();
            var kept = Players<T>.Kept;
            if (Players<T>.Listed) return kept;
            var found = Players<T>.Found;
            found.Clear();
            foreach (var one in of.Values) found.Add(one);
            found.Sort(Players<T>.OldestFirst);
            bool same = kept.Length == found.Count;
            for (int i = 0; same && i < kept.Length; i++) same = ReferenceEquals(kept[i], found[i]);
            if (!same) Players<T>.Kept = kept = found.ToArray();
            found.Clear();
            Players<T>.Listed = true;
            return kept;
        }
    }
}
