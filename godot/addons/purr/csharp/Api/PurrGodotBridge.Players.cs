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
            if (id == default) return false;
            foreach (var one in FindAll<T>())
                if (one.Alive && one.OwnerId == id && (player == null || Older(one, player))) player = one;
            return player != null;
        }

        internal static bool TryGetLocalPlayer<T>(out T player) where T : class, ISimulatedNode
        {
            player = null;
            foreach (var one in FindAll<T>())
                if (one.Alive && one.IsOwner && (player == null || Older(one, player))) player = one;
            return player != null;
        }

        // As the simulation's code has it: made in an earlier tick, and of two made in one, the lesser key
        static bool Older(ISimulatedNode a, ISimulatedNode b) =>
            a.Entity.birth != b.Entity.birth ? a.Entity.birth < b.Entity.birth : a.Entity.lineage < b.Entity.lineage;

        // The array last given for each class: given again while it holds the same
        static class Players<T>
        {
            internal static T[] Kept = Array.Empty<T>();
            internal static readonly List<T> Found = new List<T>();
        }

        internal static T[] AllPlayers<T>() where T : class, ISimulatedNode
        {
            var found = Players<T>.Found;
            found.Clear();
            foreach (var one in FindAll<T>())
            {
                if (!one.Alive || one.OwnerId == default) continue;
                int beside = found.Count - 1;
                while (beside >= 0 && found[beside].OwnerId != one.OwnerId) beside--;
                if (beside >= 0 && !Older(one, found[beside])) continue;
                if (beside >= 0) found.RemoveAt(beside);
                int at = found.Count;
                while (at > 0 && Older(one, found[at - 1])) at--;
                found.Insert(at, one);
            }
            var kept = Players<T>.Kept;
            bool same = kept.Length == found.Count;
            for (int i = 0; same && i < kept.Length; i++) same = ReferenceEquals(kept[i], found[i]);
            if (!same) Players<T>.Kept = kept = found.ToArray();
            found.Clear();
            return kept;
        }
    }
}
