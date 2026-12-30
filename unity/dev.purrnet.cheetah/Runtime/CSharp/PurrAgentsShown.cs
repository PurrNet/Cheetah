// The match's agents to plain C#: a HUD's, an animation's or a [View]'s reads of a PurrNavMeshAgent (velocity,
// remainingDistance, corners, its settings) are answered from the frame's row of the Navigation package's Agent. How far it
// has to go and where its path's corners are is worked out as the package's functions do (packages/navigation/agent.purr:
// Remaining, StatusOf, CornersOf, Destination).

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
            agentType = way + (int)named.offset;
            corners = route + (int)through.offset;
            status = route + (int)ends.offset;
            type = index;
        }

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
            var lift = Lift(of.transform, agent.BaseOffset);
            agent.Position = agent.OnNavMesh ? Vector(row + position) + lift : of.transform.position;
            agent.SteeringTarget = agent.PathEnd = agent.Destination = agent.Position - lift;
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
            var left = Vector3.Distance(Vector(row + at), path[to]);
            for (var i = to + 1; i < count; i++) left += Vector3.Distance(path[i - 1], path[i]);
            agent.Remaining = left;
            agent.Status = (Navigation.PathStatus)(*(int*)(row + status)); // Whose members are the package's, in its order
            agent.SteeringTarget = OutOf(row, path[to]);
            agent.PathEnd = OutOf(row, path[count - 1]);
            agent.Destination = agent.Status == Navigation.PathStatus.Complete ? OutOf(row, Vector(row + goal)) : agent.PathEnd;
            return true;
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
            var left = new Vector3[count - to + 1];
            left[0] = Vector(row + position);
            for (var i = to; i < count; i++) left[i - to + 1] = OutOf(row, path[i]);
            return left;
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

        // A point of its ground's space in the world
        static Vector3 OutOf(byte* row, Vector3 p) => *(Quaternion*)(row + groundRotation) * p + Vector(row + groundPosition);

        static Vector3 Lift(Transform of, float offset) => new Vector3(0, offset * ((Vector3)of.localToWorldMatrix.GetColumn(1)).magnitude, 0);

        static Vector3 Vector(byte* at) => *(Vector3*)at;
    }
}
