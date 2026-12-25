using System.Collections.Generic;
using UnityEngine;

namespace PurrNet.Cheetah.Unity
{
    // A player of the match as PurrNet has it. Game C# has one type for a player, PurrNet's
    // PlayerID: the match keeps a player as its place (1 and up), and plain C# reads the PurrNet player of that
    // place, by the numbers the match's world keeps (PlayerNumber). Every read of a
    // simulated PlayerID in plain C# (a field, an event's, a View's) and every one plain C# hands the match (a
    // command's, Session.Kick) goes through these two.
    public sealed unsafe partial class PurrRunner
    {
        /// <summary>
        /// The PurrNet player with this number in the match (1 and up). Returns <c>default</c> if there is no such
        /// player, outside a match, or on the first frame you ask. Without a PurrNet connection, the player's id is the
        /// same number.
        /// </summary>
        public PlayerID PlayerOf(uint place)
        {
            if (place == 0) return default;
            if (!(networkNow is IPurrNetworkPlayers)) return new PlayerID(place, false);
            return PlayerNumber(place, out var number) ? new PlayerID(number, false) : default;
        }

        /// <summary>
        /// A PurrNet player's number in the match, or 0 for the server and for a player who isn't in the match.
        /// </summary>
        public uint PlaceOf(PlayerID player)
        {
            var id = player.id.value;
            if (id == 0 || id > uint.MaxValue) return 0;
            if (!(networkNow is IPurrNetworkPlayers)) return (uint)id;
            if (!Numbers()) return 0;
            for (var i = 0; i < numbersCount; i++)
            {
                if (numbers[i * 2 + 1] == (uint)id) return numbers[i * 2];
            }
            return 0;
        }

        // The match player place (1 and up, 0 when unowned) in the entity's Owner component, as this frame's packet
        // has it. Subscribes Owner via purr_embed_view_want on the first read and allocates nothing.
        internal uint OwnerPlaceOf(int entity)
        {
            if (!Stands(owners) && !OwnersTaken()) return 0;
            var row = owners.Row(entity);
            return row >= 0 ? *(uint*)(owners.values + (long)row * owners.stride + ownerAt) : 0;
        }

        bool OwnersTaken()
        {
            if (schema == null) return false;
            if (!ReferenceEquals(ownerSchema, schema))
            {
                ownerSchema = schema;
                ownerType = schema.TypeIndex("Owner");
                var field = ownerType >= 0 ? schema.Type(ownerType).Field("player") : null;
                ownerAt = field != null && field.size >= 4 && field.offset + 4 <= schema.Type(ownerType).size ? (int)field.offset : -1;
            }
            return ownerAt >= 0 && Take(ref owners, ownerType, false);
        }

        // The players in the match the frame shows (their places, in order), on whichever machine: the match keeps them
        // (PurrEmbedPlayers.present). False outside a match, and in the first frame they are
        // asked in.
        internal bool PlayersPresent(List<uint> places)
        {
            places.Clear();
            var type = schema != null ? schema.TypeIndex("PurrEmbedPlayers") : -1;
            var field = type >= 0 ? schema.Type(type).Field("present") : null;
            if (field == null || !Ask(type)) return false;
            var value = packet.Singleton((uint)type, out _);
            if (value == null) return false;
            var count = PurrSetCodec<int>.Counted(packet, *(uint*)(value + field.offset), 4, 0, out var keys, out _);
            for (var i = 0; i < count; i++) places.Add(((uint*)keys)[i]);
            places.Sort();
            return true;
        }

        // The entities of the match each player owns: its place, and the GameObject that shows it (null for none)
        internal void OwnedNow(List<(uint place, GameObject shown)> owned)
        {
            owned.Clear();
            if (!Stands(owners) && !OwnersTaken()) return;
            var count = packet.Rows((uint)ownerType, out var stride, out var rows, out var values);
            for (var i = 0; i < count; i++)
            {
                var view = rows[i] < (uint)shownCount ? byRow[rows[i]] : null;
                owned.Add((*(uint*)(values + (long)i * stride + ownerAt), view != null ? view.gameObject : null));
            }
        }

        // A player's PurrNet id as PurrNet writes it, null where PurrNet doesn't carry the match (the editor's assembly
        // doesn't know PlayerID)
        internal string PurrNetIdOf(uint place) => networkNow is IPurrNetworkPlayers ? PlayerOf(place).ToString() : null;

        TypeRows owners; // The packet's Owner rows
        PurrSchema ownerSchema;
        int ownerType = -1, ownerAt = -1;

        // The same for what has no runner in hand (a codec that writes, the API's own calls): the running game's
        internal static PlayerID PlayerAt(uint place)
        {
            var runner = current;
            return runner != null ? runner.PlayerOf(place) : default;
        }

        internal static uint PlaceAt(PlayerID player)
        {
            var runner = current;
            return runner != null ? runner.PlaceOf(player) : 0;
        }
    }
}
