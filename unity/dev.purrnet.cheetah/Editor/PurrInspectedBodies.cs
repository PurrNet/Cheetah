// A PurrRigidbody's, a PurrRigidbody2D's, a PurrWheelCollider's, a PurrCar's and a PurrNavMeshAgent's own fields in an
// Inspector in Play, and those of Unity's NavMeshObstacle: what the match has of the body, the wheel, the car, the agent or
// the obstacle, as the bake wrote each from them (compiler/cli/unity_physics.inc, unity_physics2d.inc and
// unity_navmeshes.inc, which the table here is the other way round), and one changed there written into the match. A field
// the bake only reads as it makes the object is put back where it was, and said. (Unity's links: PurrInspectedLinks)

using System;
using System.Collections.Generic;
using System.Globalization;
using PurrNet.Cheetah.Unity;
using UnityEditor;
using UnityEngine;
using Object = UnityEngine.Object;

namespace PurrNet.Cheetah.Editor
{
    static unsafe class PurrInspectedBodies
    {
        // One number, flag or bit that Unity saves at `path`, and the match's field of it
        sealed class Setting
        {
            public string path;
            public int bit;            // The bit of it that this is, 0 for all of it
            public string type, field; // The match's
            public int axis;           // ...a vector's
            public string part;        // ...a struct's, by its name
            public bool long_;         // A length of the object's, which the match has as large as the object is
            public bool placed;        // A point of the object's, which the match has from its body
            public Func<PurrValue, double, double> shown;   // What Unity saves for the match's value, from what is saved now
            public Func<PurrValue, double, double> written; // The match's value for what Unity saves
        }

        static Setting Same(string path, string type, string field, int axis = 0) => new Setting
        {
            path = path, type = type, field = field, axis = axis, shown = (v, had) => Get(v, axis), written = (v, now) => now,
        };

        static Setting Part(string path, string type, string field, string part) => new Setting
        {
            path = path, type = type, field = field, part = part, shown = (v, had) => Get(v, At(v, part)), written = (v, now) => now,
        };

        // An obstacle's is kept as half of it
        static Setting Half(string path, string field, int axis = 0) => new Setting
        {
            path = path, type = Obstacle, field = field, axis = axis, shown = (v, had) => Get(v, axis) / 2, written = (v, now) => now * 2,
        };

        static Setting Bit(string path, int bit, string type, string field) => new Setting
        {
            path = path, bit = bit, type = type, field = field, shown = (v, had) => Get(v, 0), written = (v, now) => now,
        };

        // Collision Detection, whose mode `fast` alone is a bullet: the others are one to the match, and stay as chosen
        static Setting Bullet(string type, int fast) => new Setting
        {
            path = "m_CollisionDetection", type = type, field = "bullet",
            shown = (v, had) => Get(v, 0) != 0 ? fast : had == fast ? 0 : had, written = (v, now) => now == fast ? 1 : 0,
        };

        static Setting Length(string path, string type, string field) => new Setting
        {
            path = path, type = type, field = field, long_ = true, shown = (v, had) => Get(v, 0), written = (v, now) => now,
        };

        // One axis of a wheel's center, which lies on its object as the match has it on its body
        static Setting Center(string path, int axis) => new Setting
        {
            path = path, type = Wheel, field = "center", axis = axis, placed = true, shown = (v, had) => Get(v, axis), written = (v, now) => now,
        };

        const string Wheel = "Box3D.Wheel", Car = "Box3D.Car", Agent = "Navigation.Agent", Obstacle = "Navigation.Obstacle";
        static readonly string[] Driven = { "Rear", "Front", "All" }; // As PurrNet.Cheetah.CarDrive has them
        const string Body = "Box3D.Body", Locks = "Box3D.BodySettings", Body2D = "Box2D.Body", Controller2D = "Box2D.CharacterController";

        static readonly Dictionary<string, Setting[]> Settings = new Dictionary<string, Setting[]>
        {
            ["PurrNet.Cheetah.PurrRigidbody"] = new[]
            {
                Same("m_Mass", Body, "mass"),
                Same("m_LinearDamping", Body, "linearDamping"),
                Same("m_AngularDamping", Body, "angularDamping"),
                Same("m_ImplicitCom", Body, "automaticCenterOfMass"),
                Same("m_CenterOfMass.x", Body, "centerOfMass"),
                Same("m_CenterOfMass.y", Body, "centerOfMass", 1),
                Same("m_CenterOfMass.z", Body, "centerOfMass", 2),
                // A scale code gave it that isn't none is gravity on, and stays where the box is only looked at
                new Setting { path = "m_UseGravity", type = Body, field = "gravityScale", shown = (v, had) => Get(v, 0) != 0 ? 1 : 0, written = (v, now) => now == 0 ? 0 : Get(v, 0) != 0 ? Get(v, 0) : 1 },
                new Setting { path = "m_IsKinematic", type = Body, field = "type", shown = (v, had) => Get(v, 0) == Member(v, "Kinematic") ? 1 : 0, written = (v, now) => Member(v, now != 0 ? "Kinematic" : "Dynamic") },
                Bullet(Body, 2), // Continuous Dynamic
                Bit("m_Constraints", 2, Locks, "lockPositionX"),
                Bit("m_Constraints", 4, Locks, "lockPositionY"),
                Bit("m_Constraints", 8, Locks, "lockPositionZ"),
                Bit("m_Constraints", 16, Locks, "lockRotationX"),
                Bit("m_Constraints", 32, Locks, "lockRotationY"),
                Bit("m_Constraints", 64, Locks, "lockRotationZ"),
                Same("m_Rewind", Body, "rewind"),
            },
            ["PurrNet.Cheetah.PurrRigidbody2D"] = new[]
            {
                // Unity's Dynamic, Kinematic, Static
                new Setting { path = "m_BodyType", type = Body2D, field = "type", shown = (v, had) => Get(v, 0) == Member(v, "Static") ? 2 : Get(v, 0) == Member(v, "Kinematic") ? 1 : 0, written = (v, now) => Member(v, now == 2 ? "Static" : now == 1 ? "Kinematic" : "Dynamic") },
                new Setting { path = "m_Simulated", type = Body2D, field = "paused", shown = (v, had) => Get(v, 0) != 0 ? 0 : 1, written = (v, now) => now != 0 ? 0 : 1 },
                Same("m_Mass", "Box2D.Weight", "mass"),
                Same("m_LinearDamping", Body2D, "linearDamping"),
                Same("m_AngularDamping", Body2D, "angularDamping"),
                Same("m_GravityScale", Body2D, "gravityScale"),
                Bullet(Body2D, 1), // Continuous
                Bit("m_Constraints", 1, Body2D, "lockPositionX"),
                Bit("m_Constraints", 2, Body2D, "lockPositionY"),
                Bit("m_Constraints", 4, Body2D, "fixedRotation"),
                Same("m_Rewind", Body2D, "rewind"),
            },
            ["PurrNet.Cheetah.PurrWheelCollider"] = new[]
            {
                Same(Enabled, Wheel, "enabled"),
                Same("m_Mass", Wheel, "mass"),
                Length("m_Radius", Wheel, "radius"),
                Same("m_WheelDampingRate", Wheel, "dampingRate"),
                Length("m_SuspensionDistance", Wheel, "suspensionDistance"),
                Length("m_ForceAppPointDistance", Wheel, "forceAppPointDistance"),
                Center("m_Center.x", 0),
                Center("m_Center.y", 1),
                Center("m_Center.z", 2),
                Same("m_SuspensionSpring.spring", Wheel, "spring"),
                Same("m_SuspensionSpring.damper", Wheel, "damper"),
                Same("m_SuspensionSpring.targetPosition", Wheel, "targetPosition"),
                Same("m_ForwardFriction.m_ExtremumSlip", Wheel, "forwardFriction"),
                Same("m_ForwardFriction.m_ExtremumValue", Wheel, "forwardFriction", 1),
                Same("m_ForwardFriction.m_AsymptoteSlip", Wheel, "forwardFriction", 2),
                Same("m_ForwardFriction.m_AsymptoteValue", Wheel, "forwardFriction", 3),
                Same("m_ForwardFriction.m_Stiffness", Wheel, "forwardFriction", 4),
                Same("m_SidewaysFriction.m_ExtremumSlip", Wheel, "sidewaysFriction"),
                Same("m_SidewaysFriction.m_ExtremumValue", Wheel, "sidewaysFriction", 1),
                Same("m_SidewaysFriction.m_AsymptoteSlip", Wheel, "sidewaysFriction", 2),
                Same("m_SidewaysFriction.m_AsymptoteValue", Wheel, "sidewaysFriction", 3),
                Same("m_SidewaysFriction.m_Stiffness", Wheel, "sidewaysFriction", 4),
                // The layers it doesn't stand on, where the match has those it does (its bits past the layers' are kept on)
                new Setting { path = "m_ExcludeLayers.m_Bits", type = Wheel, field = "mask", shown = (v, had) => (uint)~(long)Get(v, 0), written = (v, now) => ~(long)(uint)(long)now },
            },
            ["PurrNet.Cheetah.PurrCar"] = new[]
            {
                new Setting { path = "m_Drive", type = Car, field = "drive", shown = (v, had) => Array.IndexOf(Driven, Name(v)), written = (v, now) => Member(v, Driven[(int)now]) },
                Same("m_TopSpeed", Car, "topSpeed"),
                Same("m_ReverseSpeed", Car, "reverseSpeed"),
                Same("m_Acceleration", Car, "acceleration"),
                Same("m_BrakeForce", Car, "brakeForce"),
                Same("m_SteerAngle", Car, "steerAngle"),
                Same("m_SteerAngleAtTopSpeed", Car, "steerAngleAtTopSpeed"),
                Same("m_SteerSpeed", Car, "steerSpeed"),
                Same("m_AntiRoll", Car, "antiRoll"),
                Same("m_Downforce", Car, "downforce"),
            },
            ["PurrNet.Cheetah.PurrCharacterController2D"] = new[]
            {
                Same("m_SlopeLimit", Controller2D, "slopeLimit"),
                Same("m_StickSpeed", Controller2D, "stickSpeed"),
                Same("m_GravityScale", Controller2D, "gravityScale"),
                // (its 32 bits, which the match has as a signed number)
                new Setting { path = "m_LayerMask.m_Bits", type = Controller2D, field = "layerMask", shown = (v, had) => (uint)(int)Get(v, 0), written = (v, now) => (int)(uint)(long)now },
            },
            ["PurrNet.Cheetah.PurrNavMeshAgent"] = new[]
            {
                Same(Enabled, Agent, "enabled"),
                Same("m_Speed", Agent, "speed"),
                Same("m_AngularSpeed", Agent, "angularSpeed"),
                Same("m_Acceleration", Agent, "acceleration"),
                Same("m_StoppingDistance", Agent, "stoppingDistance"),
                Same("m_AutoBraking", Agent, "autoBraking"),
                Same("m_BaseOffset", Agent, "baseOffset"),
                Same("m_Radius", Agent, "radius"),
                Same("m_Height", Agent, "height"),
                Same("m_ObstacleAvoidanceType", Agent, "avoidance"),
                Same("m_AvoidancePriority", Agent, "priority"),
                Same("m_AutoTraverseOffMeshLink", Agent, "crossesLinks"),
                Part("m_WalkableMask", Agent, "way", "mask"),
                Part("m_AutoRepath", Agent, "way", "repaths"),
                Same("m_UpdatePosition", Agent, "updatePosition"),
                Same("m_UpdateRotation", Agent, "updateRotation"),
            },
            [UnitysObstacle] = new[]
            {
                Same(Enabled, Obstacle, "enabled"),
                new Setting { path = "m_Shape", type = Obstacle, field = "shape", shown = (v, had) => Get(v, 0) == Member(v, "Box") ? 1 : 0, written = (v, now) => Member(v, now == 1 ? "Box" : "Round") },
                // (it has one size, whatever its shape)
                Same("m_Extents.x", Obstacle, "radius"),
                Half("m_Extents.x", "size"),
                Half("m_Extents.y", "height"),
                Half("m_Extents.y", "size", 1),
                Half("m_Extents.z", "size", 2),
                Same("m_Center.x", Obstacle, "center"),
                Same("m_Center.y", Obstacle, "center", 1),
                Same("m_Center.z", Obstacle, "center", 2),
                Same("m_Carve", Obstacle, "carves"),
                Same("m_CarveOnlyStationary", Obstacle, "onlyStationary"),
                Same("m_MoveThreshold", Obstacle, "moveThreshold"),
                Same("m_TimeToStationary", Obstacle, "timeToStationary"),
            },
        };

        const string Enabled = "m_Enabled", UnitysObstacle = "UnityEngine.AI.NavMeshObstacle";

        internal static bool Is(Component one) => PurrInspectedLinks.Is(one) || (Settings.ContainsKey(one.GetType().FullName) && IsTheMatchs(one));

        // An obstacle is Unity's own component: where the match has none of it, it's only this machine's
        static bool IsTheMatchs(Component one)
        {
            if (one.GetType().FullName != UnitysObstacle) return true;
            if (!one.TryGetComponent<PurrEntity>(out var view) || !view.showing) return false;
            var type = view.runner.schema?.TypeIndex(Obstacle) ?? -1;
            return type >= 0 && view.runner.RowOf(type, view.Row) >= 0;
        }

        // Whether a change of what Unity saves at `path` is the match's to take: a wheel's checkbox is, which a body has
        // none of; its Wheel Mesh is this machine's own
        internal static bool Takes(Component one, string path) => PurrInspectedLinks.Takes(one) ||
            Settings.TryGetValue(one.GetType().FullName, out var settings) && path != "m_WheelMesh" && (path != Enabled || settings[0].path == Enabled) && IsTheMatchs(one);

        static readonly Type BodyClass = Type.GetType("PurrNet.Cheetah.PurrRigidbody, PurrNet.Cheetah.Api");

        // How large an object is along its suspension, which its lengths are sized by in the match (PurrWheelCollider)
        static double Size(Component one) => Mathf.Abs(one.transform.lossyScale.y);

        // The object's body, the nearest above it, whose frame the match has a center in, by the size that is in the world
        static Transform On(Component one)
        {
            var body = BodyClass != null ? one.GetComponentInParent(BodyClass, true) : null;
            return body != null ? body.transform : one.transform;
        }

        static Vector3 FromBody(Component one, Vector3 at)
        {
            var on = On(one);
            var size = on.lossyScale;
            for (var i = 0; i < 3; i++) at[i] = size[i] == 0 ? 0 : at[i] / size[i];
            return one.transform.InverseTransformPoint(on.TransformPoint(at));
        }

        static Vector3 ToBody(Component one, Vector3 at)
        {
            var on = On(one);
            return Vector3.Scale(on.InverseTransformPoint(one.transform.TransformPoint(at)), on.lossyScale);
        }

        static Vector3 Point(PurrValue v) => new Vector3((float)Get(v, 0), (float)Get(v, 1), (float)Get(v, 2));

        static int At(PurrValue v, string part) => v.fields.FindIndex(one => one.field.name == part);

        internal static double Get(PurrValue v, int axis)
        {
            switch (v.type.kind)
            {
                case PurrValueType.Kind.Float: return BitConverter.ToSingle(v.bytes, axis * 4);
                case PurrValueType.Kind.Bool: return v.bytes[0];
                case PurrValueType.Kind.Long: return BitConverter.ToInt64(v.bytes, axis * 8);
                case PurrValueType.Kind.Struct: return Get(v.fields[axis].value, 0);
                default: // An enum
                    var whole = 0;
                    for (var i = v.bytes.Length - 1; i >= 0; i--) whole = (whole << 8) | v.bytes[i];
                    return whole;
            }
        }

        internal static void Set(PurrValue v, int axis, double to)
        {
            if (v.type.kind == PurrValueType.Kind.Float) BitConverter.GetBytes((float)to).CopyTo(v.bytes, axis * 4);
            else if (v.type.kind == PurrValueType.Kind.Long) BitConverter.GetBytes((long)to).CopyTo(v.bytes, axis * 8);
            else if (v.type.kind == PurrValueType.Kind.Struct) Set(v.fields[axis].value, 0, to);
            else
            {
                for (var i = 0; i < v.bytes.Length; i++) v.bytes[i] = (byte)((int)to >> (i * 8));
            }
        }

        static double Member(PurrValue v, string name)
        {
            var e = v.type.@enum;
            return e.values[Array.IndexOf(e.members, name)];
        }

        static string Name(PurrValue v)
        {
            var e = v.type.@enum;
            var at = Array.FindIndex(e.values, one => one == Get(v, 0));
            return at < 0 ? null : e.members[at];
        }

        // What a setting is saved as, as a number
        static double Saved(SerializedProperty p) => p.propertyType == SerializedPropertyType.Boolean ? p.boolValue ? 1 : 0 : p.propertyType == SerializedPropertyType.Float ? p.floatValue : p.longValue;

        static void Save(SerializedProperty p, double to)
        {
            if (Saved(p) == to) return;
            if (p.propertyType == SerializedPropertyType.Boolean) p.boolValue = to != 0;
            else if (p.propertyType == SerializedPropertyType.Float) p.floatValue = (float)to;
            else p.longValue = (long)to;
        }

        static PurrValueTypes types;

        // Has the component hold what the frame has of the body
        internal static void Fill(Component one, PurrEntity view)
        {
            var runner = view.runner;
            if (runner == null || runner.schema == null || PurrInspectedLinks.Is(one)) return; // (a link holds it already)
            if (types == null || types.schema != runner.schema) types = new PurrValueTypes(runner.schema);
            var serialized = new SerializedObject(one);
            foreach (var setting in Settings[one.GetType().FullName])
            {
                var type = runner.schema.TypeIndex(setting.type);
                var f = type >= 0 ? runner.schema.Type(type).Field(setting.field) : null;
                var p = serialized.FindProperty(setting.path);
                if (f == null || p == null) continue;
                var row = runner.RowOf(type, view.Row);
                // The build gives a body what locks it only where something does: without it, nothing is locked
                if (row < 0 && setting.bit == 0) continue;
                double to = 0;
                if (row >= 0)
                {
                    var v = PurrValue.Read(types, types.Of(f), runner.packet.Row((uint)type, row, out _) + f.offset, runner.packet);
                    to = setting.placed ? FromBody(one, Point(v))[setting.axis] : setting.shown(v, Saved(p));
                    if (setting.long_) to = Size(one) == 0 ? 0 : to / Size(one);
                }
                if (setting.bit != 0)
                {
                    var bits = (int)Saved(p);
                    to = to != 0 ? bits | setting.bit : bits & ~setting.bit;
                }
                Save(p, to);
            }
            serialized.ApplyModifiedPropertiesWithoutUndo();
        }

        // Writes what was changed of the component into the match; what can't be is as it was, and said
        internal static void Write(Component one, PurrEntity view, UndoPropertyModification changed)
        {
            var path = changed.currentValue.propertyPath;
            var p = new SerializedObject(one).FindProperty(path);
            var why = "the simulation only reads it when it makes the object. Set it outside Play";
            var done = false;
            if (PurrInspectedLinks.Takes(one)) done = PurrInspectedLinks.Write(one, view, out why);
            else foreach (var setting in Settings[one.GetType().FullName])
            {
                if (setting.path != path || p == null) continue;
                var type = view.runner.schema.TypeIndex(setting.type);
                var f = type >= 0 ? view.runner.schema.Type(type).Field(setting.field) : null;
                why = setting.type == Agent ? "no simulated code sends an agent anywhere, so the match has none. Set it outside Play" : "the game was built without this physics. Set it outside Play";
                if (done = f != null && PurrInspectedEdits.Write(one, view, type, f, view.local, v =>
                {
                    var now = Saved(p);
                    if (setting.bit != 0) now = ((int)now & setting.bit) != 0 ? 1 : 0;
                    if (setting.long_) now *= Size(one);
                    if (setting.placed)
                    {
                        var at = FromBody(one, Point(v));
                        at[setting.axis] = (float)now;
                        at = ToBody(one, at);
                        for (var i = 0; i < 3; i++) Set(v, i, at[i]);
                    }
                    else Set(v, setting.part != null ? At(v, setting.part) : setting.axis, setting.written(v, now));
                    return null;
                }, out why)) continue;
                break;
            }
            if (done) return;
            Debug.LogWarning($"purr: {p?.displayName ?? path} of {one.name}'s {one.GetType().Name} wasn't changed in the match: {why}", one);
            Restore(one, changed.previousValue);
        }

        static void Restore(Object of, PropertyModification was)
        {
            var serialized = new SerializedObject(of);
            var p = was != null ? serialized.FindProperty(was.propertyPath) : null;
            if (p == null) return;
            if (p.propertyType == SerializedPropertyType.ObjectReference) p.objectReferenceValue = was.objectReference;
            else if (double.TryParse(was.value, NumberStyles.Float, CultureInfo.InvariantCulture, out var number)) Save(p, number);
            serialized.ApplyModifiedPropertiesWithoutUndo();
        }
    }
}
