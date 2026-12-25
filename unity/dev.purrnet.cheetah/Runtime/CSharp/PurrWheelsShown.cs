// The match's wheels on screen and to plain C#: each frame, the Wheel Mesh of every PurrWheelCollider whose object shows
// an entity of this runner's is put where the match's wheel is (GetWorldPose: on its suspension, steered and turning, on
// its body as the frame shows it); and plain C#'s reads of a PurrWheelCollider (rpm, isGrounded, GetGroundHit...) are
// answered from the same row, the Box3D package's Wheel.

#if PURR_UNITY_PHYSICS && PURR_UNITY_VEHICLES
using UnityEngine;

namespace PurrNet.Cheetah.Unity
{
    public static unsafe partial class PurrIdentities
    {
        sealed partial class Host
        {
            internal override bool Wheel(Component of, out IdentityWheel wheel) => PurrWheelsShown.Read(Runner, of, out wheel);
            internal override Collider WheelGround(in IdentityWheel wheel) => PurrWheelsShown.Ground(Runner, wheel);
        }
    }

    static unsafe class PurrWheelsShown
    {
        [RuntimeInitializeOnLoadMethod(RuntimeInitializeLoadType.SubsystemRegistration)]
        static void Hook()
        {
            PurrRunner.WheelsPlaced = Place;
            PurrWheelCollider.OnLeft = Left;
            PurrWheelCollider.Meshed.Clear();
            schema = null;
            type = -1;
        }

        // Where the running game's Box3D.Wheel has what is read, found by name once a schema: none (type -1) in a game
        // without the package, or with a Wheel laid out otherwise
        static PurrSchema schema;
        static int type = -1;
        static int center, radius, mass, dampingRate, suspensionDistance, forceAppPointDistance, spring, damper, targetPosition,
            forwardFriction, sidewaysFriction, motorTorque, brakeTorque, steerAngle, mask, enabled, expansionLimited, turned,
            grounded, spin, compression, sprungMass, point, normal, forward, force, forwardSlip, sidewaysSlip, ground;

        static bool Lay(PurrRunner runner)
        {
            var now = runner.schema;
            if (now == null) return false;
            if (now == schema) return type >= 0;
            schema = now;
            type = -1;
            var index = now.TypeIndex("Box3D.Wheel");
            var t = now.Type(index);
            if (t == null) return false;
            bool Laid(PurrSchemaType of, string name, string kind, uint size, out int offset)
            {
                var f = of?.Field(name);
                offset = f != null ? (int)f.offset : 0;
                return f != null && f.type == kind && f.size == size && f.offset + size <= of.size;
            }
            // A curve: the five floats of a WheelFriction in the order Friction reads them
            bool Curve(string name, out int offset)
            {
                var f = t.Field(name);
                offset = f != null ? (int)f.offset : 0;
                var c = f != null && f.kind == "struct" ? now.Type(f.@ref) : null;
                return c != null && c.size == 20 && f.offset + 20 <= t.size
                    && Laid(c, "extremumSlip", "float", 4, out var a) && a == 0 && Laid(c, "extremumValue", "float", 4, out var b) && b == 4
                    && Laid(c, "asymptoteSlip", "float", 4, out var d) && d == 8 && Laid(c, "asymptoteValue", "float", 4, out var e) && e == 12
                    && Laid(c, "stiffness", "float", 4, out var g) && g == 16;
            }
            var turn = t.Field("turned");
            var turns = turn != null && turn.kind == "struct" ? now.Type(turn.@ref) : null;
            if (!Laid(turns, "angle", "float", 4, out var angle) || turn.offset + turns.size > t.size) return false;
            turned = (int)turn.offset + angle;
            if (!Laid(t, "center", "float3", 12, out center) || !Laid(t, "radius", "float", 4, out radius) || !Laid(t, "mass", "float", 4, out mass)
                || !Laid(t, "dampingRate", "float", 4, out dampingRate) || !Laid(t, "suspensionDistance", "float", 4, out suspensionDistance)
                || !Laid(t, "forceAppPointDistance", "float", 4, out forceAppPointDistance) || !Laid(t, "spring", "float", 4, out spring)
                || !Laid(t, "damper", "float", 4, out damper) || !Laid(t, "targetPosition", "float", 4, out targetPosition)
                || !Curve("forwardFriction", out forwardFriction) || !Curve("sidewaysFriction", out sidewaysFriction)
                || !Laid(t, "motorTorque", "float", 4, out motorTorque) || !Laid(t, "brakeTorque", "float", 4, out brakeTorque)
                || !Laid(t, "steerAngle", "float", 4, out steerAngle) || !Laid(t, "mask", "long", 8, out mask)
                || !Laid(t, "enabled", "bool", 1, out enabled) || !Laid(t, "expansionLimited", "bool", 1, out expansionLimited)
                || !Laid(t, "grounded", "bool", 1, out grounded) || !Laid(t, "spin", "float", 4, out spin)
                || !Laid(t, "compression", "float", 4, out compression) || !Laid(t, "sprungMass", "float", 4, out sprungMass)
                || !Laid(t, "point", "float3", 12, out point) || !Laid(t, "normal", "float3", 12, out normal)
                || !Laid(t, "forward", "float3", 12, out forward) || !Laid(t, "force", "float", 4, out force)
                || !Laid(t, "forwardSlip", "float", 4, out forwardSlip) || !Laid(t, "sidewaysSlip", "float", 4, out sidewaysSlip)
                || !Laid(t, "ground", "Entity", 16, out ground))
                return false;
            type = index;
            return true;
        }

        // The PurrEntity on a wheel's object, kept once found: looked for again until then, as the runner adds it to a
        // scene's object when the match first shows its entity
        static PurrEntity EntityOf(PurrWheelCollider w)
        {
            if (w.Entity == null) w.Entity = w.TryGetComponent<PurrEntity>(out var e) ? e : null;
            return w.Entity as PurrEntity;
        }

        /// <summary>How many wheel meshes the last frame moved, of how many it looked at: what they cost is measured by.</summary>
        internal static int MeshesMoved, MeshesSeen;

        // Each frame, once every object is where the match has it: the mesh of each wheel this runner shows
        static void Place(PurrRunner runner)
        {
            MeshesMoved = MeshesSeen = 0;
            var all = PurrWheelCollider.Meshed;
            if (all.Count == 0 || !Lay(runner)) return;
            var now = default(IdentityWheel); // Its pose alone, read of each
            // (one a script destroyed the mesh of, or another runner's, is passed over)
            for (var i = 0; i < all.Count; i++)
            {
                var w = all[i];
                var mesh = w.wheelMesh;
                var at = mesh == null ? null : RowOf(runner, w);
                if (at == null) continue;
                Pose(at, ref now);
                MeshesSeen++;
                w.Seen(now, out var pos, out var quat);
                if (!ReferenceEquals(w.Placed, mesh) || float.IsNaN(w.PutAt.x) && !mesh.localRotation.Equals(w.LeftAs))
                {
                    // The first time, or it was left, turned by something else and given back: how the mesh was turned on
                    // its body, which it keeps (a wheel of the right side is the left's turned about, a model's axes are
                    // its own)
                    var on = w.Body != null ? w.Body.transform : w.transform;
                    w.Placed = mesh;
                    w.Turn = Quaternion.Inverse(on.rotation) * mesh.rotation;
                    w.MeshEntity = null;
                    w.MeshAt = 0;
                }
                if (w.MeshEntity == null && w.MeshAt != PurrIdentities.Binds) // It may have come to show an entity of its own
                {
                    w.MeshAt = PurrIdentities.Binds;
                    w.MeshEntity = mesh.TryGetComponent<PurrEntity>(out var e) ? e : null;
                }
                if (w.MeshEntity is PurrEntity shown && shown != null && !shown.Posed) shown.Posed = true;
                quat *= w.Turn;
                // A car that stands still has its wheels where they were, which writes nothing: unless something else
                // moved the mesh since
                if (pos.Equals(w.PutAt) && quat.Equals(w.Put))
                {
                    mesh.GetPositionAndRotation(out var stands, out var turn);
                    if (stands.Equals(w.HadAt) && turn.Equals(w.Had)) continue;
                }
                mesh.SetPositionAndRotation(pos, quat);
                mesh.GetPositionAndRotation(out w.HadAt, out w.Had);
                w.PutAt = pos;
                w.Put = quat;
                MeshesMoved++;
            }
        }

        // A mesh no longer moved for its wheel: its own entity's again, where it has one
        static void Left(PurrWheelCollider w)
        {
            if (w.MeshEntity is PurrEntity shown && shown != null) shown.Posed = false;
            w.MeshEntity = null;
            w.MeshAt = 0;
            w.LeftAs = w.Placed != null ? w.Placed.localRotation : default;
            w.PutAt = new Vector3(float.NaN, 0, 0);
        }

        // What the frame has of a wheel this runner shows, once it's Laid: null for none
        static byte* RowOf(PurrRunner runner, PurrWheelCollider w)
        {
            var view = EntityOf(w);
            var row = view == null || view.runner != runner || view.Row < 0 ? -1 : runner.RowOf(type, view.Row);
            return row < 0 ? null : runner.packet.Row((uint)type, row, out _);
        }

        // ...what says where it's shown (PurrWheelCollider.Seen)
        static void Pose(byte* at, ref IdentityWheel wheel)
        {
            wheel.Center = Vector(at + center);
            wheel.SuspensionDistance = *(float*)(at + suspensionDistance);
            wheel.TargetPosition = *(float*)(at + targetPosition);
            wheel.SteerAngle = *(float*)(at + steerAngle);
            wheel.Turned = *(float*)(at + turned);
            wheel.Compression = *(float*)(at + compression);
        }

        // What the frame has of the wheel `of` (a PurrWheelCollider) is
        internal static bool Read(PurrRunner runner, Component of, out IdentityWheel wheel)
        {
            wheel = default;
            if (runner == null || !(of is PurrWheelCollider w) || of == null || !Lay(runner)) return false;
            var at = RowOf(runner, w);
            if (at == null) return false;
            Pose(at, ref wheel);
            wheel.Radius = *(float*)(at + radius);
            wheel.Mass = *(float*)(at + mass);
            wheel.DampingRate = *(float*)(at + dampingRate);
            wheel.ForceAppPointDistance = *(float*)(at + forceAppPointDistance);
            wheel.Spring = *(float*)(at + spring);
            wheel.Damper = *(float*)(at + damper);
            wheel.ForwardFriction = Friction((float*)(at + forwardFriction));
            wheel.SidewaysFriction = Friction((float*)(at + sidewaysFriction));
            wheel.MotorTorque = *(float*)(at + motorTorque);
            wheel.BrakeTorque = *(float*)(at + brakeTorque);
            wheel.Mask = *(long*)(at + mask);
            wheel.Enabled = at[enabled] != 0;
            wheel.ExpansionLimited = at[expansionLimited] != 0;
            wheel.Grounded = at[grounded] != 0;
            wheel.Spin = *(float*)(at + spin);
            wheel.SprungMass = *(float*)(at + sprungMass);
            wheel.Point = Vector(at + point);
            wheel.Normal = Vector(at + normal);
            wheel.Forward = Vector(at + forward);
            wheel.Force = *(float*)(at + force);
            wheel.ForwardSlip = *(float*)(at + forwardSlip);
            wheel.SidewaysSlip = *(float*)(at + sidewaysSlip);
            wheel.GroundBirth = *(ulong*)(at + ground);
            wheel.GroundLineage = *(ulong*)(at + ground + 8);
            return true;
        }

        // The collider of what a wheel stands on, as a touch's is found (PurrTouches): null where this machine shows
        // none, and where it can't be told which of an object's it is
        internal static Collider Ground(PurrRunner runner, in IdentityWheel wheel) =>
            runner != null ? PurrTouches.PartOf<Collider>(runner, wheel.GroundBirth, wheel.GroundLineage) : null;

        static Vector3 Vector(byte* at)
        {
            var v = (float*)at;
            return new Vector3(v[0], v[1], v[2]);
        }

        static WheelFrictionCurve Friction(float* at) => new WheelFrictionCurve
        {
            extremumSlip = at[0], extremumValue = at[1], asymptoteSlip = at[2], asymptoteValue = at[3], stiffness = at[4],
        };
    }
}
#endif
