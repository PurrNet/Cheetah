// What a plain [View] takes [Verified]: the frame's packet of the world the server confirmed
// (purr_embed_view_verified), laid out as the frame's own and carrying the same types, written and read the first time
// a frame (or a pass of it) asks, and never in a game whose plain views take nothing [Verified]

using System;
using System.Collections.Generic;


namespace PurrNet.Cheetah.Unity
{
    public sealed unsafe partial class PurrRunner
    {
        readonly PurrPacket confirmed = new PurrPacket();
        readonly Dictionary<PurrEntityId, int> confirmedPlaces = new Dictionary<PurrEntityId, int>();
        int[][] confirmedRows = Array.Empty<int[]>();
        int[] confirmedRowsAt = Array.Empty<int>();
        int confirmedAt = -1, confirmedSerial;
        bool confirmedRead;

        // The confirmed packet of the packet in hand: written and read once for it, false where there is none (outside
        // a match, or a build whose schema the packet isn't)
        bool Confirmed()
        {
            if (confirmedAt == packetSerial) return confirmedRead;
            confirmedAt = packetSerial;
            confirmedRead = false;
            if (library == null || embed == IntPtr.Zero || schema == null) return false;
            uint size = 0;
            var bytes = library.ViewVerified(embed, &size);
            if (bytes == null || size == 0 || !confirmed.Read(bytes, size) || confirmed.SchemaHash != schema.Hash) return false;
            confirmedSerial++;
            confirmedPlaces.Clear();
            var count = confirmed.EntityCount;
            for (var i = 0; i < count; i++)
            {
                var row = confirmed.Entity(i);
                if (!row.local) confirmedPlaces[row.Key] = i;
            }
            return confirmedRead = true;
        }

        // Whether the frame has an entity: the match's, as this machine predicts it or as the server confirmed it, or
        // one of this machine's own
        internal bool There(ulong birth, ulong lineage)
        {
            if (PlaceOf(birth, lineage) >= 0) return true;
            var id = new PurrEntityId { birth = birth, lineage = lineage };
            for (int i = 0, count = packet.EntityCount; i < count; i++)
            {
                var row = packet.Entity(i);
                if (row.local && row.Key.Equals(id)) return true;
            }
            return Confirmed() && confirmedPlaces.ContainsKey(id);
        }

        // Each of the confirmed packet's entities' row in type `type`'s section, -1 for one without it
        int[] ConfirmedRowsOf(int type, bool local)
        {
            if (confirmedRows.Length < schema.types.Length)
            {
                Array.Resize(ref confirmedRows, schema.types.Length);
                Array.Resize(ref confirmedRowsAt, schema.types.Length);
            }
            var count = confirmed.EntityCount;
            var table = confirmedRows[type];
            if (table == null || table.Length < count) table = confirmedRows[type] = new int[Math.Max(Math.Max(count, 16), (table?.Length ?? 0) * 2)];
            if (confirmedRowsAt[type] != confirmedSerial)
            {
                confirmedRowsAt[type] = confirmedSerial;
                for (var i = 0; i < count; i++) table[i] = -1;
                var n = confirmed.Rows((uint)type, out _, out var entities, out _, local);
                for (var k = 0; k < n; k++)
                {
                    var e = entities[k];
                    if (e < (uint)count) table[e] = k;
                }
            }
            return table;
        }

        // `T`'s component of the entity of a handle as the server confirmed it, read as Find reads the frame's: false
        // where the confirmed world hasn't the entity or the component. Its local fields are this machine's, as now.
        internal bool FindVerified<T>(ulong birth, ulong lineage, ref T value)
        {
            var type = PurrValue<T>.Index(schema);
            if (type < 0 || !Ask(type) || !Confirmed()) return false;
            if (!confirmedPlaces.TryGetValue(new PurrEntityId { birth = birth, lineage = lineage }, out var place)) return false;
            var row = ConfirmedRowsOf(type, false)[place];
            if (row < 0) return false;
            var bytes = confirmed.Row((uint)type, row, out _);
            if (bytes == null) return false;
            value = PurrValue<T>.Read(schema, bytes, schema.types[type].size, confirmed, this, value);
            var local = PurrValue<T>.LocalIndex(schema);
            if (local < 0) return true;
            var localRow = ConfirmedRowsOf(local, true)[place];
            value = PurrValue<T>.ReadLocal(localRow >= 0 ? confirmed.Row((uint)local, localRow, out _, true) : null, schema.types[local].size, confirmed, this, value);
            return true;
        }

        // The match's singleton `T` as the server confirmed it: zero where there's none confirmed
        internal T GetVerified<T>() where T : struct
        {
            var type = PurrValue<T>.Index(schema);
            if (type < 0 || !Ask(type) || !Confirmed()) return default;
            var bytes = confirmed.Singleton((uint)type, out var stride, PurrValue<T>.Local);
            if (bytes == null) return default;
            var read = PurrValue<T>.Read(schema, bytes, stride, confirmed, this, default(T));
            var local = PurrValue<T>.LocalIndex(schema);
            if (local >= 0) read = PurrValue<T>.ReadLocal(confirmed.Singleton((uint)local, out var localStride, true), localStride, confirmed, this, read);
            return PurrTold<T>.Tell == null ? read : PurrTold<T>.Tell(this, read);
        }

        // The confirmed world's entities with the component of type `type`, in its rows' order
        internal void VerifiedRows(int type, List<PurrEntityId> into)
        {
            if (schema == null || (uint)type >= (uint)schema.types.Length || !Ask(type) || !Confirmed()) return;
            var n = confirmed.Rows((uint)type, out _, out var entities, out _);
            for (var k = 0; k < n; k++)
            {
                var row = confirmed.Entity((int)entities[k]);
                if (!row.local) into.Add(row.Key);
            }
        }
    }
}
