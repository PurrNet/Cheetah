// The match's character controllers to plain C#: a HUD's, a sound's or a [View]'s reads of a PurrCharacterController
// (isGrounded, velocity, collisionFlags, its settings and its size) are answered from the frame's row of the Box3D
// package's CharacterController, and of its Capsule.

#if PURR_UNITY_PHYSICS
using UnityEngine;

namespace PurrNet.Cheetah.Unity
{
    public static unsafe partial class PurrIdentities
    {
        sealed partial class Host
        {
            internal override bool Controller(Component of, out IdentityController controller) => PurrControllersShown.Read(Runner, of, out controller);
            internal override bool ControllerSize(Component of, out IdentityControllerSize size) => PurrControllersShown.Read(Runner, of, out size);
        }
    }

    static unsafe class PurrControllersShown
    {
        // Where the running game's Box3D.CharacterController and Box3D.Capsule have what is read, found by name once a
        // schema: none (-1) in a game without the package, or with one laid out otherwise
        static PurrSchema schema;
        static int type = -1, capsule = -1;
        static int slopeLimit, stepOffset, skinWidth, minMoveDistance, velocity, collisionFlags, enabled, detectCollisions, scale;
        static int radius, height, offset;

        [RuntimeInitializeOnLoadMethod(RuntimeInitializeLoadType.SubsystemRegistration)]
        static void Hook()
        {
            schema = null;
            type = capsule = -1;
        }

        static void Lay(PurrSchema now)
        {
            schema = now;
            var index = now.TypeIndex("Box3D.CharacterController");
            var t = now.Type(index);
            type = Laid(t, "slopeLimit", "float", 4, out slopeLimit) && Laid(t, "stepOffset", "float", 4, out stepOffset)
                && Laid(t, "skinWidth", "float", 4, out skinWidth) && Laid(t, "minMoveDistance", "float", 4, out minMoveDistance)
                && Laid(t, "velocity", "float3", 12, out velocity) && Laid(t, "collisionFlags", "int", 4, out collisionFlags)
                && Laid(t, "enabled", "bool", 1, out enabled) && Laid(t, "detectCollisions", "bool", 1, out detectCollisions)
                && Laid(t, "scale", "float3", 12, out scale) ? index : -1;
            index = now.TypeIndex("Box3D.Capsule");
            t = now.Type(index);
            capsule = Laid(t, "radius", "float", 4, out radius) && Laid(t, "height", "float", 4, out height)
                && Laid(t, "offset", "float3", 12, out offset) ? index : -1;
        }

        static bool Laid(PurrSchemaType of, string name, string kind, uint size, out int offset)
        {
            var f = of?.Field(name);
            offset = f != null ? (int)f.offset : 0;
            return f != null && f.type == kind && f.size == size && f.offset + size <= of.size;
        }

        // The frame's bytes of the entity that the object of the PurrCharacterController `of` shows, in its component
        // of the package's: null where no match has it
        static byte* RowOf(PurrRunner runner, Component of, bool size)
        {
            if (runner == null || !(of is PurrCharacterController c) || of == null) return null;
            // (kept once found: looked for again until then, as the runner adds it to a scene's object when the match
            // first shows its entity)
            if (c.Entity == null) c.Entity = c.TryGetComponent<PurrEntity>(out var e) ? e : null;
            var view = c.Entity as PurrEntity;
            if (view == null || view.runner != runner || view.Row < 0) return null;
            var now = runner.schema;
            if (now == null) return null;
            if (now != schema) Lay(now);
            var kind = size ? capsule : type;
            if (kind < 0) return null;
            var row = runner.RowOf(kind, view.Row);
            return row < 0 ? null : runner.packet.Row((uint)kind, row, out _);
        }

        internal static bool Read(PurrRunner runner, Component of, out IdentityController controller)
        {
            controller = default;
            var at = RowOf(runner, of, false);
            if (at == null) return false;
            controller.SlopeLimit = *(float*)(at + slopeLimit);
            controller.StepOffset = *(float*)(at + stepOffset);
            controller.SkinWidth = *(float*)(at + skinWidth);
            controller.MinMoveDistance = *(float*)(at + minMoveDistance);
            controller.Velocity = Vector(at + velocity);
            controller.Flags = (CollisionFlags)(*(int*)(at + collisionFlags));
            controller.Enabled = at[enabled] != 0;
            controller.DetectCollisions = at[detectCollisions] != 0;
            return true;
        }

        internal static bool Read(PurrRunner runner, Component of, out IdentityControllerSize size)
        {
            size = default;
            byte* at = RowOf(runner, of, true), sized = at == null ? null : RowOf(runner, of, false);
            if (sized == null) return false;
            size.Scale = Vector(sized + scale);
            size.Radius = *(float*)(at + radius);
            size.Height = *(float*)(at + height);
            size.Center = Vector(at + offset);
            return true;
        }

        static Vector3 Vector(byte* at)
        {
            var v = (float*)at;
            return new Vector3(v[0], v[1], v[2]);
        }
    }
}
#endif
