// The match's 2D characters to plain C#: its reads of a PurrCharacterController2D (groundSpeed, isGrounded...) are answered
// from the row the frame has of the entity its object shows, the Box2D package's CharacterController.

#if PURR_UNITY_PHYSICS2D
using UnityEngine;

namespace PurrNet.Cheetah.Unity
{
    public static unsafe partial class PurrIdentities
    {
        sealed partial class Host
        {
            internal override bool Controller2D(Component of, out IdentityController2D controller) => PurrControllers2DShown.Read(Runner, of, out controller);
        }
    }

    static unsafe class PurrControllers2DShown
    {
        [RuntimeInitializeOnLoadMethod(RuntimeInitializeLoadType.SubsystemRegistration)]
        static void Hook()
        {
            schema = null;
            type = -1;
        }

        // Where the running game's Box2D.CharacterController has what is read, found by name once a schema: none (type -1)
        // in a game without the package, or with one laid out otherwise
        static PurrSchema schema;
        static int type = -1;
        static int slopeLimit, stickSpeed, gravityScale, layerMask, velocity, groundNormal, groundSpeed, isGrounded;

        static bool Lay(PurrRunner runner)
        {
            var now = runner.schema;
            if (now == null) return false;
            if (now == schema) return type >= 0;
            schema = now;
            type = -1;
            var index = now.TypeIndex("Box2D.CharacterController");
            var t = now.Type(index);
            if (t == null) return false;
            bool Laid(string name, string kind, uint size, out int offset)
            {
                var f = t.Field(name);
                offset = f != null ? (int)f.offset : 0;
                return f != null && f.kind == kind && f.size == size && f.offset + size <= t.size;
            }
            if (!Laid("slopeLimit", "float", 4, out slopeLimit) || !Laid("stickSpeed", "float", 4, out stickSpeed)
                || !Laid("gravityScale", "float", 4, out gravityScale) || !Laid("layerMask", "int", 4, out layerMask)
                || !Laid("velocity", "float2", 8, out velocity) || !Laid("groundNormal", "float2", 8, out groundNormal)
                || !Laid("groundSpeed", "float", 4, out groundSpeed) || !Laid("isGrounded", "bool", 1, out isGrounded))
                return false;
            type = index;
            return true;
        }

        // What the frame has of the character `of` (a PurrCharacterController2D) is
        internal static bool Read(PurrRunner runner, Component of, out IdentityController2D controller)
        {
            controller = default;
            if (runner == null || of == null || !(of is PurrCharacterController2D) || !of.TryGetComponent<PurrEntity>(out var view)
                || view.runner != runner || view.Row < 0 || !Lay(runner))
                return false;
            var row = runner.RowOf(type, view.Row);
            if (row < 0) return false;
            var at = runner.packet.Row((uint)type, row, out _);
            if (at == null) return false;
            controller.SlopeLimit = *(float*)(at + slopeLimit);
            controller.StickSpeed = *(float*)(at + stickSpeed);
            controller.GravityScale = *(float*)(at + gravityScale);
            controller.LayerMask = *(int*)(at + layerMask);
            controller.Velocity = *(Vector2*)(at + velocity);
            controller.GroundNormal = *(Vector2*)(at + groundNormal);
            controller.GroundSpeed = *(float*)(at + groundSpeed);
            controller.Grounded = at[isGrounded] != 0;
            return true;
        }
    }
}
#endif
