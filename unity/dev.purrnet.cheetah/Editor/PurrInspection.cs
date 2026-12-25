using System;
using System.Collections.Generic;
using PurrNet.Cheetah.Unity;
using UnityEngine;

namespace PurrNet.Cheetah.Editor
{
    // The state the last frame showed, indexed once a frame: the inspected packet's entities with the components each
    // has and what each local part holds. What an Inspector changes is changed from it (PurrInspectedEdits).
    internal sealed unsafe class PurrInspection
    {
        internal struct Part
        {
            public int type;      // The component's type
            public int local;     // ...its local part's, -1 for none
            public byte* value;   // Its value in the packet, null for none (a local part alone)
            public byte* locals;  // ...and its local fields', null for none
        }

        public PurrRunner runner;
        public PurrPacket packet;
        public PurrSchema schema;
        public PurrValueTypes types;
        public readonly List<List<Part>> entities = new List<List<Part>>(); // By the packet's entity
        readonly Dictionary<PurrEntityId, int> places = new Dictionary<PurrEntityId, int>();

        static PurrInspection last;
        static int lastFrame = -1;

        // The runner's state this frame: null outside Play or a running game
        public static PurrInspection Now()
        {
            var runner = PurrRunner.current;
            if (!Application.isPlaying || runner == null || !runner.running) return null;
            var frame = Time.frameCount;
            if (last != null && lastFrame == frame && last.runner == runner) return last;
            var packet = runner.Inspect();
            if (packet == null) return null;
            lastFrame = frame;
            if (last == null || last.schema != runner.schema) last = new PurrInspection { schema = runner.schema, types = new PurrValueTypes(runner.schema) };
            last.runner = runner;
            last.Index(packet);
            return last;
        }

        // Read again at the next Now, after a change
        public static void Again()
        {
            lastFrame = -1;
            PurrRunner.current?.InspectAgain();
        }

        void Index(PurrPacket p)
        {
            packet = p;
            places.Clear();
            while (entities.Count < p.EntityCount) entities.Add(new List<Part>());
            for (var i = 0; i < entities.Count; i++) entities[i].Clear();
            for (var i = 0; i < p.EntityCount; i++)
            {
                var row = p.Entity(i);
                if (!row.local) places[new PurrEntityId { birth = row.birth, lineage = row.lineage }] = i; // A local entity's handle is its own world's
            }
            for (var t = 0; t < schema.types.Length; t++)
            {
                var laid = schema.types[t];
                if (laid.name.StartsWith("purr_", StringComparison.Ordinal)) continue; // The engine's own
                if (laid.kind == "component")
                {
                    var count = p.Rows((uint)t, out var stride, out var rows, out var values);
                    for (var r = 0; r < count; r++)
                    {
                        if (rows[r] >= (uint)p.EntityCount) continue;
                        entities[(int)rows[r]].Add(new Part { type = t, local = laid.local, value = values + r * stride });
                    }
                    if (laid.local < 0) continue;
                    var localCount = p.Rows((uint)laid.local, out var localStride, out var localRows, out var localValues, true);
                    for (var r = 0; r < localCount; r++)
                    {
                        if (localRows[r] >= (uint)p.EntityCount) continue;
                        var parts = entities[(int)localRows[r]];
                        var found = false;
                        for (var k = 0; k < parts.Count && !found; k++)
                        {
                            if (parts[k].type != t) continue;
                            var part = parts[k];
                            part.locals = localValues + r * localStride;
                            parts[k] = part;
                            found = true;
                        }
                        if (!found) parts.Add(new Part { type = t, local = laid.local, locals = localValues + r * localStride });
                    }
                }
            }
        }

        // Where the match's entity is among the packet's, -1 for none
        public int PlaceOf(PurrEntityId id)
        {
            return places.TryGetValue(id, out var i) ? i : -1;
        }

        public int PlaceOfLocal(PurrLocalEntityId id)
        {
            if (id.IsNull) return -1;
            for (var i = 0; i < packet.EntityCount; i++)
            {
                var row = packet.Entity(i);
                if (row.local && row.birth == id.birth && row.lineage == id.lineage) return i;
            }
            return -1;
        }

        // The field `f` of a part's value, or of its local fields: null where the packet hasn't them
        public PurrValue Read(Part part, bool local, PurrSchemaField f)
        {
            var at = local ? part.locals : part.value;
            return at == null ? null : PurrValue.Read(types, types.Of(f), at + f.offset, packet);
        }

        // A type's name as a developer wrote it: its last part ("Game.Enemy" is Enemy)
        public string Name(int type)
        {
            var name = schema.types[type].name;
            var dot = name.LastIndexOf('.');
            return dot >= 0 ? name.Substring(dot + 1) : name;
        }

        // Whether this machine can change the match's state: it runs the match, and no recording shows
        public static bool MatchEditable(PurrRunner runner, out string why)
        {
            why = "";
            if (runner.travel.state == PurrTravelState.Replay)
            {
                why = "Recordings can't be changed";
                return false;
            }
            if (runner.status.server == 0)
            {
                why = "Another machine runs the match. Change it there";
                return false;
            }
            if (runner.travel.followed != 0)
            {
                why = "This machine only follows the match";
                return false;
            }
            return true;
        }
    }
}
