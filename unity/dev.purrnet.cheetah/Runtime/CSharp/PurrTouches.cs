// The physics' events in Unity's words (Runtime/Api/PurrNet.Cheetah.Touches.cs) as this machine hears them: a
// simulated class's [On<T>, Local] method of one is plain C# that Unity's runner calls with what was heard
// (Api/PurrNet.Cheetah.Identity.Views.cs, IdentityHearing). Each struct is read from the package's event by the
// package's name (Box3D.Touched, Box2D.Hit), its fields found by name in the schema: an entity the GameObject showing
// it, null where this machine shows none; a part's entity the Collider showing it. What only the step that found the
// touch had (`relativeVelocity`, `contacts`) and the joint a break destroyed are the lowering's to refuse there
// (compiler/csharp/Lowering/Lowerer.Touches.cs, PlainTouchReads): here they are left empty. In this assembly, which
// sees the API's structs and the runner both, compiled where the project has Unity's physics module, and 2D's where it
// has the 2D one (its asmdef's versionDefines).

#if PURR_UNITY_PHYSICS || PURR_UNITY_PHYSICS2D
using System.Collections.Generic;
using UnityEngine;

namespace PurrNet.Cheetah.Unity
{
    internal static unsafe class PurrTouches
    {
        [RuntimeInitializeOnLoadMethod(RuntimeInitializeLoadType.SubsystemRegistration)]
        static void Register()
        {
#if PURR_UNITY_PHYSICS
            PurrTypes.Data<Events.Touched>("Box3D.Touched", (bytes, packet, runner, had) =>
            {
                var at = touched3D.Of(runner, "Box3D.Touched");
                return at == null ? default : new Events.Touched
                {
                    other = Shown(runner, bytes, at[0]), collider = PartOf<Collider>(runner, bytes, at[2]),
                    thisCollider = PartOf<Collider>(runner, bytes, at[1]), trigger = Bool(bytes, at[3]),
                };
            });
            PurrTypes.Data<Events.Parted>("Box3D.Parted", (bytes, packet, runner, had) =>
            {
                var at = parted3D.Of(runner, "Box3D.Parted");
                return at == null ? default : new Events.Parted
                {
                    other = Shown(runner, bytes, at[0]), collider = PartOf<Collider>(runner, bytes, at[2]),
                    thisCollider = PartOf<Collider>(runner, bytes, at[1]), trigger = Bool(bytes, at[3]),
                };
            });
            PurrTypes.Data<Events.Hit>("Box3D.Hit", (bytes, packet, runner, had) =>
            {
                var at = hit3D.Of(runner, "Box3D.Hit");
                return at == null ? default : new Events.Hit
                {
                    other = Shown(runner, bytes, at[0]), point = Vector3At(bytes, at[1]), normal = Vector3At(bytes, at[2]), speed = Float(bytes, at[3]),
                };
            });
            PurrTypes.Data<Events.JointBroke>("Box3D.JointBroke", (bytes, packet, runner, had) =>
            {
                var at = broke3D.Of(runner, "Box3D.JointBroke");
                return at == null ? default : new Events.JointBroke
                {
                    other = Shown(runner, bytes, at[0]), force = Vector3At(bytes, at[1]), torque = Vector3At(bytes, at[2]),
                };
            });
#endif
#if PURR_UNITY_PHYSICS2D
            PurrTypes.Data<Events.Touched2D>("Box2D.Touched", (bytes, packet, runner, had) =>
            {
                var at = touched2D.Of(runner, "Box2D.Touched");
                return at == null ? default : new Events.Touched2D
                {
                    other = Shown(runner, bytes, at[0]), collider = PartOf<Collider2D>(runner, bytes, at[2]),
                    thisCollider = PartOf<Collider2D>(runner, bytes, at[1]), trigger = Bool(bytes, at[3]),
                };
            });
            PurrTypes.Data<Events.Parted2D>("Box2D.Parted", (bytes, packet, runner, had) =>
            {
                var at = parted2D.Of(runner, "Box2D.Parted");
                return at == null ? default : new Events.Parted2D
                {
                    other = Shown(runner, bytes, at[0]), collider = PartOf<Collider2D>(runner, bytes, at[2]),
                    thisCollider = PartOf<Collider2D>(runner, bytes, at[1]), trigger = Bool(bytes, at[3]),
                };
            });
            PurrTypes.Data<Events.Hit2D>("Box2D.Hit", (bytes, packet, runner, had) =>
            {
                var at = hit2D.Of(runner, "Box2D.Hit");
                return at == null ? default : new Events.Hit2D
                {
                    other = Shown(runner, bytes, at[0]), collider = PartOf<Collider2D>(runner, bytes, at[2]),
                    thisCollider = PartOf<Collider2D>(runner, bytes, at[1]), point = Vector2At(bytes, at[3]),
                    normal = Vector2At(bytes, at[4]), speed = Float(bytes, at[5]),
                };
            });
#endif
        }

        // The package's fields each struct reads, by name and kind, in the order its reader takes them
        static readonly Fields touched3D = new Fields(("other", "entity", 16), ("part", "entity", 16), ("otherPart", "entity", 16), ("sensor", "bool", 1));
        static readonly Fields parted3D = new Fields(("other", "entity", 16), ("part", "entity", 16), ("otherPart", "entity", 16), ("sensor", "bool", 1));
        static readonly Fields hit3D = new Fields(("other", "entity", 16), ("point", "float", 12), ("normal", "float", 12), ("speed", "float", 4));
        static readonly Fields broke3D = new Fields(("other", "entity", 16), ("force", "float", 12), ("torque", "float", 12));
        static readonly Fields touched2D = new Fields(("other", "entity", 16), ("part", "entity", 16), ("otherPart", "entity", 16), ("sensor", "bool", 1));
        static readonly Fields parted2D = new Fields(("other", "entity", 16), ("part", "entity", 16), ("otherPart", "entity", 16), ("sensor", "bool", 1));
        static readonly Fields hit2D = new Fields(("other", "entity", 16), ("part", "entity", 16), ("otherPart", "entity", 16), ("point", "float", 8), ("normal", "float", 8), ("speed", "float", 4));

        // Where an event's fields are in its bytes, found once for a schema: null where the running game's event hasn't
        // them as the package declares them (a package of another version), and the struct is then read empty
        sealed class Fields
        {
            readonly (string name, string kind, uint size)[] wanted;
            PurrSchema seen;
            uint[] offsets;

            internal Fields(params (string, string, uint)[] wanted)
            {
                this.wanted = wanted;
            }

            internal uint[] Of(PurrRunner runner, string type)
            {
                var schema = runner != null ? runner.schema : null;
                if (schema == null) return null;
                if (schema == seen) return offsets;
                seen = schema;
                offsets = null;
                var found = schema.Type(schema.TypeIndex(type));
                if (found == null || found.kind != "event") return null;
                var at = new uint[wanted.Length];
                for (var i = 0; i < wanted.Length; i++)
                {
                    var field = found.Field(wanted[i].name);
                    if (field == null || field.kind != wanted[i].kind || field.size != wanted[i].size || field.offset + field.size > found.size) return null;
                    at[i] = field.offset;
                }
                offsets = at;
                return offsets;
            }
        }

        static bool Bool(byte* bytes, uint at) => bytes[at] != 0;
        static float Float(byte* bytes, uint at) => *(float*)(bytes + at);
        static Vector3 Vector3At(byte* bytes, uint at) => new Vector3(Float(bytes, at), Float(bytes, at + 4), Float(bytes, at + 8));
        static Vector2 Vector2At(byte* bytes, uint at) => new Vector2(Float(bytes, at), Float(bytes, at + 4));
        static ulong Birth(byte* bytes, uint at) => *(ulong*)(bytes + at);
        static ulong Lineage(byte* bytes, uint at) => *(ulong*)(bytes + at + 8);

        // The GameObject showing the entity at `at`: null where none does on this machine
        static GameObject Shown(PurrRunner runner, byte* bytes, uint at)
        {
            var view = runner.ShownAs(Birth(bytes, at), Lineage(bytes, at));
            return ReferenceEquals(view, null) ? null : view.gameObject;
        }

        static readonly List<Component> colliders = new List<Component>();
        static readonly HashSet<System.Type> firsts = new HashSet<System.Type>();

        // The collider showing the part's entity at `at` (`C`, Collider or Collider2D), where only one can; null where
        // none does on this machine, and where more than one could, rather than a guess. The
        // bake makes the first collider of each kind on an object its entity's, and each after it a part of its own
        // under the object's entity, which no GameObject shows (BoxCollider_2):
        //   - a part a GameObject shows is that object's collider, where it has colliders of one kind; one with a box
        //     and a sphere has two on one entity, which a touch doesn't tell apart;
        //   - a part no GameObject shows is its object's collider after the first of its kind, where the object has one
        //     such collider and the part is the one entity under the object's that no GameObject shows: the packet
        //     doesn't keep the order the bake made two parts in, nor say which of such entities is a part.
        // From the packet's entities and what shows them alone: nothing here asks for a type the packet doesn't carry.
        static C PartOf<C>(PurrRunner runner, byte* bytes, uint at) where C : Component => PartOf<C>(runner, Birth(bytes, at), Lineage(bytes, at));

        internal static C PartOf<C>(PurrRunner runner, ulong birth, ulong lineage) where C : Component
        {
            var view = runner.ShownAs(birth, lineage);
            if (!ReferenceEquals(view, null)) return Only<C>(view.gameObject, false);
            var place = runner.PlaceOf(birth, lineage);
            var packet = runner.packet;
            if (place < 0 || packet == null) return null;
            var row = packet.Entity(place);
            if (!row.hasParent || row.parent >= (uint)packet.EntityCount) return null;
            var above = packet.Entity((int)row.parent);
            var holder = runner.ShownAs(above.birth, above.lineage);
            if (ReferenceEquals(holder, null)) return null;
            // The entities under the object's that no GameObject shows: this one alone
            for (var i = 0; i < packet.EntityCount; i++)
            {
                if (i == place) continue;
                var sibling = packet.Entity(i);
                if (sibling.parent == row.parent && !sibling.local && ReferenceEquals(runner.ShownAs(sibling.birth, sibling.lineage), null)) return null;
            }
            return Only<C>(holder.gameObject, true);
        }

        // The object's one collider of `C`: of its first of each kind (`after` false), or of those after the first of
        // their kind (`after` true). Null where it has none or more than one.
        static C Only<C>(GameObject on, bool after) where C : Component
        {
            colliders.Clear();
            firsts.Clear();
            on.GetComponents(typeof(C), colliders);
            C found = null;
            var count = 0;
            foreach (var collider in colliders)
            {
                if (firsts.Add(collider.GetType()) == after) continue;
                found = (C)collider;
                count++;
            }
            colliders.Clear();
            firsts.Clear();
            return count == 1 ? found : null;
        }
    }
}
#endif
