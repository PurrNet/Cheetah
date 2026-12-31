// The match's agents to plain C#: a HUD's, an animation's or a [View]'s reads of a PurrNavMeshAgent (velocity,
// remainingDistance, corners, its settings) are answered from the frame's row of the Navigation package's Agent. How far it
// has to go and where its path's corners are is worked out as the package's functions do (packages/navigation/agent.purr:
// Remaining, StatusOf, CornersOf, Destination), and so is the link it's on or comes to next (link.purr: LinkOf, NextLink).

using System.Collections.Generic;
using UnityEngine;

namespace PurrNet.Cheetah.Unity
{
    public static unsafe partial class PurrIdentities
    {
        sealed partial class Host
        {
            internal override bool Agent(Component of, out IdentityAgent agent) => PurrAgentsShown.Read(Runner, of, out agent);
            internal override string AgentType(Component of, string had) => PurrAgentsShown.TypeOf(Runner, of, had);
            internal override Vector3[] AgentCorners(Component of) => PurrAgentsShown.Corners(Runner, of);
            internal override Navigation.OffMeshLinkData AgentLink(Component of, bool next) => PurrAgentsShown.Link(Runner, of, next);
            internal override bool LinkOpen(in Navigation.OffMeshLinkData link) => PurrLinksShown.Open(Runner, new PurrEntityId { birth = link.link.birth, lineage = link.link.lineage }, link.index, link.surface);
            internal override bool LinkOccupied(Component link, out bool occupied) => PurrAgentsShown.Occupied(Runner, link, out occupied);
        }
    }

    static unsafe class PurrAgentsShown
    {
        // Where the running game's Navigation.Agent has what is read, found by name once a schema: none (type -1) in a game
        // without the package, or with one laid out otherwise
        static PurrSchema schema;
        static int type = -1;
        static int speed, angularSpeed, acceleration, stoppingDistance, autoBraking, baseOffset, radius, height, updatePosition,
            updateRotation, stopped, enabled, velocity, desired, avoidance, priority;
        // ...its Walker, and the walker's Route
        static int agentType, mask, wants, repaths, destination, placed, at, position, groundPosition, groundRotation;
        static int any, status, corners, next, goal, stale;
        // What a game has only with obstacles: how much of a path is behind one that's on it, and the way out of a hole. -1
        // where it has none
        static int beyond, outside, exit;
        // ...and with links: the one it's on, and the parts of its path past the next (link.purr: LinkOver, WayLeg). -1 where
        // it has none
        static int crosses, over, begun, leftPosition, leftRotation, ahead, after;
        static uint leg;
        static int legPosition, legRotation, legCorners;
        static CrossingAt overBy, legBy;

        // A LinkCrossing of the package's: which link, and which way over it
        struct CrossingAt
        {
            internal int Link, Index, Surface, Back, Along, From, Entry, Exit, Kind;
        }

        [RuntimeInitializeOnLoadMethod(RuntimeInitializeLoadType.SubsystemRegistration)]
        static void Hook()
        {
            schema = null;
            type = -1;
        }

        static void Lay(PurrSchema now)
        {
            schema = now;
            type = -1;
            var index = now.TypeIndex("Navigation.Agent");
            var agent = now.Type(index);
            var walker = Struct(now, agent, "way", 0, out var way);
            var path = Struct(now, walker, "route", way, out var route);
            if (path == null) return;
            var laid = Laid(agent, 0, "speed", "float", 4, out speed) && Laid(agent, 0, "angularSpeed", "float", 4, out angularSpeed)
                && Laid(agent, 0, "acceleration", "float", 4, out acceleration) && Laid(agent, 0, "stoppingDistance", "float", 4, out stoppingDistance)
                && Laid(agent, 0, "autoBraking", "bool", 1, out autoBraking) && Laid(agent, 0, "baseOffset", "float", 4, out baseOffset)
                && Laid(agent, 0, "radius", "float", 4, out radius) && Laid(agent, 0, "height", "float", 4, out height)
                && Laid(agent, 0, "updatePosition", "bool", 1, out updatePosition) && Laid(agent, 0, "updateRotation", "bool", 1, out updateRotation)
                && Laid(agent, 0, "stopped", "bool", 1, out stopped) && Laid(agent, 0, "enabled", "bool", 1, out enabled)
                && Laid(agent, 0, "velocity", "float3", 12, out velocity) && Laid(agent, 0, "desired", "float3", 12, out desired)
                && Laid(agent, 0, "priority", "int", 4, out priority)
                && Laid(walker, way, "mask", "int", 4, out mask) && Laid(walker, way, "wants", "bool", 1, out wants) && Laid(walker, way, "repaths", "bool", 1, out repaths)
                && Laid(walker, way, "destination", "float3", 12, out destination) && Laid(walker, way, "placed", "bool", 1, out placed)
                && Laid(walker, way, "at", "float3", 12, out at) && Laid(walker, way, "position", "float3", 12, out position)
                && Laid(walker, way, "groundPosition", "float3", 12, out groundPosition)
                && Laid(walker, way, "groundRotation", "quaternion", 16, out groundRotation)
                && Laid(path, route, "any", "bool", 1, out any) && Laid(path, route, "stale", "bool", 1, out stale)
                && Laid(path, route, "next", "int", 4, out next) && Laid(path, route, "goal", "float3", 12, out goal);
            var named = walker.Field("type");
            var through = path.Field("corners");
            var ends = path.Field("status");
            var avoids = agent.Field("avoidance");
            if (!laid || named == null || named.kind != "text" || through == null || through.kind != "list" || through.element != 12
                || ends == null || ends.kind != "enum" || ends.size != 4 || avoids == null || avoids.kind != "enum" || avoids.size != 4)
                return;
            avoidance = (int)avoids.offset;
            beyond = Has(path, route, "beyond", "float", 4);
            outside = Has(walker, way, "out", "bool", 1);
            exit = Has(walker, way, "exit", "float3", 12);
            LayLinks(now, agent, walker, way, path, route);
            agentType = way + (int)named.offset;
            corners = route + (int)through.offset;
            status = route + (int)ends.offset;
            type = index;
        }

        static void LayLinks(PurrSchema now, PurrSchemaType agent, PurrSchemaType walker, int way, PurrSchemaType path, int route)
        {
            over = ahead = -1;
            crosses = Has(agent, 0, "crossesLinks", "bool", 1);
            var on = Struct(now, walker, "over", way, out var from);
            var legs = path.Field("ahead");
            var part = legs != null && legs.kind == "list" ? now.Type(legs.@ref) : null;
            var through = part?.Field("corners");
            if (crosses < 0 || on == null || through == null || through.kind != "list" || through.element != 12) return;
            var laid = Laid(on, from, "any", "bool", 1, out var isOn) && Laid(on, from, "begun", "bool", 1, out begun)
                && Laid(on, from, "position", "float3", 12, out leftPosition) && Laid(on, from, "rotation", "quaternion", 16, out leftRotation)
                && Laid(path, route, "after", "float", 4, out after)
                && Laid(part, 0, "position", "float3", 12, out legPosition) && Laid(part, 0, "rotation", "quaternion", 16, out legRotation)
                && LayCrossing(now, on, from, out overBy) && LayCrossing(now, part, 0, out legBy);
            if (!laid) return;
            leg = legs.element;
            legCorners = (int)through.offset;
            over = isOn;
            ahead = route + (int)legs.offset;
        }

        static bool LayCrossing(PurrSchema now, PurrSchemaType of, int from, out CrossingAt at)
        {
            at = default;
            var by = Struct(now, of, "by", from, out var own);
            var link = by?.Field("link");
            if (link == null || link.kind != "entity") return false;
            at.Link = own + (int)link.offset;
            return Laid(by, own, "index", "int", 4, out at.Index) && Laid(by, own, "surface", "int", 4, out at.Surface) && Laid(by, own, "back", "bool", 1, out at.Back)
                && Laid(by, own, "along", "float", 4, out at.Along) && Laid(by, own, "from", "float3", 12, out at.From) && Laid(by, own, "entry", "float3", 12, out at.Entry)
                && Laid(by, own, "exit", "float3", 12, out at.Exit) && Laid(by, own, "kind", "int", 4, out at.Kind);
        }

        static int Has(PurrSchemaType of, int from, string name, string kind, uint size) => Laid(of, from, name, kind, size, out var offset) ? offset : -1;

        static PurrSchemaType Struct(PurrSchema now, PurrSchemaType of, string name, int from, out int offset)
        {
            var f = of?.Field(name);
            offset = f != null ? from + (int)f.offset : 0;
            return f != null && f.kind == "struct" ? now.Type(f.@ref) : null;
        }

        static bool Laid(PurrSchemaType of, int from, string name, string kind, uint size, out int offset)
        {
            var f = of?.Field(name);
            offset = f != null ? from + (int)f.offset : 0;
            return f != null && f.type == kind && f.size == size && f.offset + size <= of.size;
        }

        // The frame's bytes of the agent the object of the PurrNavMeshAgent `of` shows: null where no match has it
        static byte* RowOf(PurrRunner runner, Component of)
        {
            if (runner == null || !(of is PurrNavMeshAgent a) || of == null) return null;
            // (kept once found: looked for again until then, as the runner adds it to a scene's object when the match
            // first shows its entity)
            if (a.Entity == null) a.Entity = a.TryGetComponent<PurrEntity>(out var e) ? e : null;
            var view = a.Entity as PurrEntity;
            if (view == null || view.runner != runner || view.Row < 0) return null;
            var now = runner.schema;
            if (now == null) return null;
            if (now != schema) Lay(now);
            if (type < 0) return null;
            var row = runner.RowOf(type, view.Row);
            return row < 0 ? null : runner.packet.Row((uint)type, row, out _);
        }

        internal static bool Read(PurrRunner runner, Component of, out IdentityAgent agent)
        {
            agent = default;
            var row = RowOf(runner, of);
            if (row == null) return false;
            agent.Enabled = row[enabled] != 0;
            agent.Speed = *(float*)(row + speed);
            agent.AngularSpeed = *(float*)(row + angularSpeed);
            agent.Acceleration = *(float*)(row + acceleration);
            agent.StoppingDistance = *(float*)(row + stoppingDistance);
            agent.AutoBraking = row[autoBraking] != 0;
            agent.BaseOffset = *(float*)(row + baseOffset);
            agent.Radius = *(float*)(row + radius);
            agent.Height = *(float*)(row + height);
            agent.Avoidance = *(int*)(row + avoidance); // As Unity numbers its ObstacleAvoidanceType
            agent.Priority = *(int*)(row + priority);
            agent.UpdatePosition = row[updatePosition] != 0;
            agent.UpdateRotation = row[updateRotation] != 0;
            agent.Stopped = row[stopped] != 0;
            agent.AutoRepath = row[repaths] != 0;
            agent.PathStale = row[stale] != 0;
            agent.Velocity = Vector(row + velocity);
            agent.DesiredVelocity = Vector(row + desired);
            agent.AreaMask = *(int*)(row + mask);
            agent.OnNavMesh = row[placed] != 0;
            agent.CrossesLinks = crosses < 0 ? ((PurrNavMeshAgent)of).CrossesAsSaved : row[crosses] != 0;
            var goesOver = over >= 0 && row[over] != 0;
            agent.OnLink = goesOver && (agent.CrossesLinks || row[begun] != 0);
            var escapes = outside >= 0 && exit >= 0 && row[outside] != 0;
            var lift = Lift(of.transform, agent.BaseOffset);
            agent.Position = agent.OnNavMesh ? Vector(row + position) + lift : of.transform.position;
            agent.SteeringTarget = agent.PathEnd = agent.Destination = agent.Position - lift;
            if (goesOver) agent.SteeringTarget = OutOf(row, Vector(row + at));
            else if (escapes) agent.SteeringTarget = OutOf(row, Vector(row + exit));
            var path = Path(runner, row, out var count);
            var goes = row[wants] != 0;
            agent.HasPath = path != null;
            if (path == null)
            {
                var stands = agent.OnNavMesh && !goes;
                agent.Remaining = stands ? 0 : float.PositiveInfinity;
                agent.Status = stands ? Navigation.PathStatus.Complete : Navigation.PathStatus.Invalid;
                if (goes) agent.Destination = Vector(row + destination);
                return true;
            }
            var to = *(int*)(row + next);
            var from = Vector(row + at);
            var left = goesOver ? ToLand(row) : 0;
            if (escapes)
            {
                left += Vector3.Distance(from, Vector(row + exit));
                from = Vector(row + exit);
            }
            left += Vector3.Distance(from, path[to]);
            for (var i = to + 1; i < count; i++) left += Vector3.Distance(path[i - 1], path[i]);
            if (over >= 0) left += *(float*)(row + after);
            if (beyond >= 0) left += *(float*)(row + beyond);
            agent.Remaining = left;
            agent.Status = (Navigation.PathStatus)(*(int*)(row + status)); // Whose members are the package's, in its order
            if (!goesOver && !escapes) agent.SteeringTarget = OutOf(row, path[to]);
            agent.PathEnd = OutOf(row, path[count - 1]);
            var end = OutOf(row, Vector(row + goal));
            var legs = Ahead(runner, row, out var parts);
            if (parts > 0)
            {
                // The goal is on the last ground of its path, in that one's space
                var last = legs + (parts - 1) * leg;
                var its = (Vector3*)runner.packet.List(*(uint*)(last + legCorners), 12, out var points);
                if (points > 0) agent.PathEnd = OutOfLeg(last, its[points - 1]);
                end = OutOfLeg(last, Vector(row + goal));
            }
            agent.Destination = agent.Status == Navigation.PathStatus.Complete ? end : agent.PathEnd;
            return true;
        }

        // How far one that's on a link has to go to the other end of it
        static float ToLand(byte* row)
        {
            var stands = Vector(row + position);
            var end = OutOf(row, Vector(row + at));
            if (row[begun] != 0) return Vector3.Distance(stands, end);
            var mouth = OutOfLeft(row, Vector(row + overBy.From));
            return Vector3.Distance(stands, mouth) + Vector3.Distance(mouth, end);
        }

        internal static string TypeOf(PurrRunner runner, Component of, string had)
        {
            var row = RowOf(runner, of);
            return row == null ? null : runner.packet.Text(*(uint*)(row + agentType), had);
        }

        internal static Vector3[] Corners(PurrRunner runner, Component of)
        {
            var row = RowOf(runner, of);
            if (row == null) return null;
            var path = Path(runner, row, out var count);
            if (path == null) return row[placed] != 0 ? new[] { Vector(row + position) } : null;
            var to = *(int*)(row + next);
            var goesOver = over >= 0 && row[over] != 0;
            var legs = Ahead(runner, row, out var parts);
            if (!goesOver && parts == 0)
            {
                var left = new Vector3[count - to + 1];
                left[0] = Vector(row + position);
                for (var i = to; i < count; i++) left[i - to + 1] = OutOf(row, path[i]);
                return left;
            }
            found.Clear();
            found.Add(Vector(row + position));
            if (goesOver) Add(OutOf(row, Vector(row + at)));
            for (var i = to; i < count; i++) Add(OutOf(row, path[i]));
            for (var k = 0; k < parts; k++)
            {
                var one = legs + k * leg;
                var its = (Vector3*)runner.packet.List(*(uint*)(one + legCorners), 12, out var points);
                for (var i = 0; i < points; i++) Add(OutOfLeg(one, its[i]));
            }
            return found.ToArray();
        }

        // Whether one of the match's agents is on the link that a component of Unity's is: false where that isn't the match's
        internal static bool Occupied(PurrRunner runner, Component link, out bool occupied)
        {
            occupied = false;
            var its = runner == null ? default : runner.LinkEntity(link);
            if (its.IsNull) return false;
            var now = runner.schema;
            if (now != schema) Lay(now);
            if (type < 0 || over < 0) return true;
            var count = runner.FoundRows(type, false, out var stride, out _, out var rows);
            for (var i = 0; i < count && !occupied; i++)
            {
                var row = rows + (long)i * stride;
                occupied = row[over] != 0 && *(int*)(row + overBy.Surface) < 0 && *(int*)(row + overBy.Index) < 0 && *(PurrEntityId*)(row + overBy.Link) == its;
            }
            return true;
        }

        static readonly List<Vector3> found = new List<Vector3>();

        static void Add(Vector3 corner)
        {
            if (!found[found.Count - 1].Equals(corner)) found.Add(corner);
        }

        // The parts of its path past the ground it's on, each with the link that goes there
        static byte* Ahead(PurrRunner runner, byte* row, out int count)
        {
            count = 0;
            return ahead < 0 || row[any] == 0 ? null : (byte*)runner.packet.List(*(uint*)(row + ahead), leg, out count);
        }

        // The link it's on, or the next on its path
        internal static Navigation.OffMeshLinkData Link(PurrRunner runner, Component of, bool ahead)
        {
            var row = RowOf(runner, of);
            if (row == null || over < 0) return default;
            var at = overBy;
            var by = row;
            Vector3 from, to;
            if (ahead)
            {
                by = Ahead(runner, row, out var count);
                if (count == 0) return default;
                at = legBy;
                from = OutOf(row, Vector(by + at.From));
                var its = (Vector3*)runner.packet.List(*(uint*)(by + legCorners), 12, out var points);
                to = points > 0 ? OutOfLeg(by, its[0]) : from;
            }
            else
            {
                if (row[over] == 0 || row[crosses] == 0 && row[begun] == 0) return default;
                from = OutOfLeft(row, Vector(row + at.From));
                to = OutOf(row, Vector(row + PurrAgentsShown.at));
            }
            var link = *(PurrEntityId*)(by + at.Link);
            int index = *(int*)(by + at.Index), surface = *(int*)(by + at.Surface);
            var back = by[at.Back] != 0;
            var along = *(float*)(by + at.Along);
            var data = new Navigation.OffMeshLinkData { valid = true, startPos = from, endPos = to, link = new Entity(link.birth, link.lineage), index = index, surface = surface };
            if (surface >= 0)
            {
                // One of a bake's joins its own ground alone, whose space its ends are in
                data.startPos = OutOf(row, Vector(by + at.Entry));
                data.endPos = OutOf(row, Vector(by + at.Exit));
#if PURR_UNITY_AI
                data.linkType = (UnityEngine.AI.OffMeshLinkType)(*(int*)(by + at.Kind));
#endif
                return data;
            }
            // (what's read now may write the packet again: nothing of the row from here on)
            if (PurrLinksShown.Ends(runner, link, index, along, out var start, out var end, out _))
            {
                data.startPos = back ? end : start;
                data.endPos = back ? start : end;
            }
            Owned(runner, ref data);
            return data;
        }

        // The component it is, where it's one's
        internal static void Owned(PurrRunner runner, ref Navigation.OffMeshLinkData data)
        {
#if PURR_AI_NAVIGATION
            if (data.valid && data.index < 0) data.owner = runner.LinkOn(data.link.birth, data.link.lineage) as global::Unity.AI.Navigation.NavMeshLink;
#elif PURR_UNITY_AI
#pragma warning disable 618
            if (data.valid && data.index < 0) data.owner = runner.LinkOn(data.link.birth, data.link.lineage) as UnityEngine.AI.OffMeshLink;
#pragma warning restore 618
#endif
        }

        // Its path's corners, in its ground's space: null with none
        static Vector3* Path(PurrRunner runner, byte* row, out int count)
        {
            count = 0;
            if (row[any] == 0) return null;
            var path = (Vector3*)runner.packet.List(*(uint*)(row + corners), 12, out count);
            var to = *(int*)(row + next);
            return to >= 0 && to < count ? path : null;
        }

        // ...of the ground it left for the link it's on, and of a part of its path
        static Vector3 OutOfLeft(byte* row, Vector3 p) => *(Quaternion*)(row + leftRotation) * p + Vector(row + leftPosition);

        static Vector3 OutOfLeg(byte* part, Vector3 p) => *(Quaternion*)(part + legRotation) * p + Vector(part + legPosition);

        // A point of its ground's space in the world
        static Vector3 OutOf(byte* row, Vector3 p) => *(Quaternion*)(row + groundRotation) * p + Vector(row + groundPosition);

        static Vector3 Lift(Transform of, float offset) => new Vector3(0, offset * ((Vector3)of.localToWorldMatrix.GetColumn(1)).magnitude, 0);

        static Vector3 Vector(byte* at) => *(Vector3*)at;
    }
}
