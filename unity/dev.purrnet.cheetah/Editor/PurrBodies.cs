using System;
using System.Collections.Generic;
using System.Linq;
using PurrNet.Cheetah.Unity;
using UnityEditor;
using UnityEngine;
using UnityEngine.SceneManagement;

namespace PurrNet.Cheetah.Editor
{
    // "Make bodies simulated": a right-click on an object in the Hierarchy (PurrNet Cheetah > Make Bodies Simulated,
    // which Unity lists in its GameObject menu too), and a right-click on a Rigidbody, a Rigidbody2D, a WheelCollider or
    // a joint of Unity's in the Inspector (Make Simulated (PurrRigidbody)), which makes that object's alone. The match's
    // body is the package's PurrRigidbody (PurrRigidbody2D), its wheel the PurrWheelCollider, and what holds a body the
    // package's joint of Unity's name (PurrHingeJoint...): Unity's own are Unity's physics'. This makes an object's, and
    // those of the objects under it, the package's: each of Unity's is replaced by the package's of its name with its
    // values, a joint's Connected Body the body's replacement. What is on an object with UnityOnlyPhysics, or under one,
    // is left Unity's. A rig is made whole: the body a joint holds its own to, the joints of the scene that hold to a
    // body made, a wheel's body and a body's wheels are made with them, so a Connected Body is never lost and a car never
    // left on half its wheels. A field of a script that names a Rigidbody or a WheelCollider replaced is not followed:
    // its type is Unity's, and the code that reads it is to name the package's.
    public static class PurrBodies
    {
        const string ObjectMenu = "GameObject/PurrNet Cheetah/Make Bodies Simulated";

        // Unity's kinds that have one of the package's of the name, the bodies first: a joint requires its body
        static readonly string[] Bodies = { "Rigidbody", "Rigidbody2D" };
        static readonly string[] Wheels = { "WheelCollider" };
        static readonly string[] Joints =
        {
            "HingeJoint", "FixedJoint", "SpringJoint", "CharacterJoint", "ConfigurableJoint",
            "HingeJoint2D", "FixedJoint2D", "DistanceJoint2D", "SpringJoint2D", "SliderJoint2D", "WheelJoint2D", "FrictionJoint2D",
        };

        // The package's component of one of Unity's, by its name: the editor's assembly is built without the game's API,
        // which has them where the project has Unity's physics modules
        static Type TwinOf(Type unitys)
        {
            if (unitys.Namespace != "UnityEngine") return null;
            return Type.GetType("PurrNet.Cheetah.Purr" + unitys.Name + ", PurrNet.Cheetah.Api");
        }

        // The objects selected, and all under them. Under GameObject, so that a right-click in the Hierarchy has it
        [MenuItem(ObjectMenu, false, 20)]
        static void MakeSelected(MenuCommand command)
        {
            // A right-click in the Hierarchy calls this once for each object selected: the first's call makes them all
            if (command.context != null && Selection.objects.Length > 1 && command.context != Selection.objects[0]) return;
            var made = MakeSimulated(Selection.gameObjects, true);
            Debug.Log(made == 0
                ? "Purr: the selection has no Rigidbody, Rigidbody2D, WheelCollider or joint to convert outside UnityOnlyPhysics."
                : $"Purr: converted {made} bodies, wheels and joints on the selected and connected objects. Undo to revert.");
        }

        [MenuItem(ObjectMenu, true)]
        static bool CanMakeSelected() => Selection.gameObjects.Length > 0;

        // One component's own menu in the Inspector (a right-click on its header): its object's bodies, wheels and
        // joints, what those joints hold it to and the car those wheels are on, and nothing else under it
        [MenuItem("CONTEXT/Rigidbody/Make Simulated (PurrRigidbody)")]
        [MenuItem("CONTEXT/Rigidbody2D/Make Simulated (PurrRigidbody2D)")]
        [MenuItem("CONTEXT/WheelCollider/Make Simulated (PurrWheelCollider)")]
        [MenuItem("CONTEXT/HingeJoint/Make Simulated (PurrHingeJoint)")]
        [MenuItem("CONTEXT/FixedJoint/Make Simulated (PurrFixedJoint)")]
        [MenuItem("CONTEXT/SpringJoint/Make Simulated (PurrSpringJoint)")]
        [MenuItem("CONTEXT/CharacterJoint/Make Simulated (PurrCharacterJoint)")]
        [MenuItem("CONTEXT/ConfigurableJoint/Make Simulated (PurrConfigurableJoint)")]
        [MenuItem("CONTEXT/HingeJoint2D/Make Simulated (PurrHingeJoint2D)")]
        [MenuItem("CONTEXT/FixedJoint2D/Make Simulated (PurrFixedJoint2D)")]
        [MenuItem("CONTEXT/DistanceJoint2D/Make Simulated (PurrDistanceJoint2D)")]
        [MenuItem("CONTEXT/SpringJoint2D/Make Simulated (PurrSpringJoint2D)")]
        [MenuItem("CONTEXT/SliderJoint2D/Make Simulated (PurrSliderJoint2D)")]
        [MenuItem("CONTEXT/WheelJoint2D/Make Simulated (PurrWheelJoint2D)")]
        [MenuItem("CONTEXT/FrictionJoint2D/Make Simulated (PurrFrictionJoint2D)")]
        static void MakeThis(MenuCommand command)
        {
            // (several objects inspected call this for each, and one a joint brought is made already)
            if (!(command.context is Component of) || of == null) return;
            var name = of.name;
            var made = MakeSimulatedOn(of.gameObject, true);
            if (made > 0)
                Debug.Log($"Purr: converted {made} bodies, wheels and joints on {name} and its connected objects. Undo to revert.");
        }

        [MenuItem("CONTEXT/Rigidbody/Make Simulated (PurrRigidbody)", true)]
        [MenuItem("CONTEXT/Rigidbody2D/Make Simulated (PurrRigidbody2D)", true)]
        [MenuItem("CONTEXT/WheelCollider/Make Simulated (PurrWheelCollider)", true)]
        [MenuItem("CONTEXT/HingeJoint/Make Simulated (PurrHingeJoint)", true)]
        [MenuItem("CONTEXT/FixedJoint/Make Simulated (PurrFixedJoint)", true)]
        [MenuItem("CONTEXT/SpringJoint/Make Simulated (PurrSpringJoint)", true)]
        [MenuItem("CONTEXT/CharacterJoint/Make Simulated (PurrCharacterJoint)", true)]
        [MenuItem("CONTEXT/ConfigurableJoint/Make Simulated (PurrConfigurableJoint)", true)]
        [MenuItem("CONTEXT/HingeJoint2D/Make Simulated (PurrHingeJoint2D)", true)]
        [MenuItem("CONTEXT/FixedJoint2D/Make Simulated (PurrFixedJoint2D)", true)]
        [MenuItem("CONTEXT/DistanceJoint2D/Make Simulated (PurrDistanceJoint2D)", true)]
        [MenuItem("CONTEXT/SpringJoint2D/Make Simulated (PurrSpringJoint2D)", true)]
        [MenuItem("CONTEXT/SliderJoint2D/Make Simulated (PurrSliderJoint2D)", true)]
        [MenuItem("CONTEXT/WheelJoint2D/Make Simulated (PurrWheelJoint2D)", true)]
        [MenuItem("CONTEXT/FrictionJoint2D/Make Simulated (PurrFrictionJoint2D)", true)]
        static bool CanMakeThis(MenuCommand command) => command.context is Component of && of != null && TwinOf(of.GetType()) != null && !Kept(of);

        /// <summary>
        /// Replaces Unity's Rigidbody, Rigidbody2D, WheelColliders and joints on <paramref name="root"/> and its children
        /// with the Purr components, keeping their values. Skips objects under a UnityOnlyPhysics, and includes connected
        /// bodies and joints elsewhere in the scene, and the rest of a car one of its wheels is on. Returns how many it
        /// replaced.
        /// </summary>
        public static int MakeSimulated(GameObject root, bool undo = false) => MakeSimulated(new[] { root }, undo);

        /// <summary>Replaces the physics components on several objects.</summary>
        public static int MakeSimulated(IReadOnlyList<GameObject> roots, bool undo = false) => Make(roots, undo, true);

        // One object's own, and nothing under it: what a component's menu makes
        internal static int MakeSimulatedOn(GameObject one, bool undo = false) => Make(new[] { one }, undo, false);

        static int Make(IReadOnlyList<GameObject> roots, bool undo, bool under)
        {
            List<Component> bodies = new List<Component>(), wheels = new List<Component>(), joints = new List<Component>();
            foreach (var root in roots)
            {
                if (root == null) continue;
                Of(root, Bodies, bodies, under);
                Of(root, Wheels, wheels, under);
                Of(root, Joints, joints, under);
            }
            if (bodies.Count == 0 && wheels.Count == 0 && joints.Count == 0) return 0;
            Joined(roots, bodies, wheels, joints);
            // Each body's replacement first, so a joint's Connected Body finds the one it is to name
            var replaced = new Dictionary<UnityEngine.Object, Component>();
            foreach (var body in bodies) replaced[body] = Replacement(body, undo, true);
            foreach (var wheel in wheels) replaced[wheel] = Replacement(wheel, undo, true);
            foreach (var joint in joints) replaced[joint] = Replacement(joint, undo, false);
            var made = 0;
            var layered = new List<(GameObject on, string set)>();
            var turned = new List<(GameObject on, string kind)>();
            var swaps = new List<PurrReplaced.Swap>();
            foreach (var pair in replaced)
            {
                if (pair.Value == null) continue;
                var fields = Copy((Component)pair.Key, pair.Value, replaced);
                swaps.Add(PurrOverrides.Of((Component)pair.Key, pair.Value, fields, HoldsAComposite((Component)pair.Key)));
                // A Rigidbody's own Inertia Tensor is the one value the package's has no field for
                var tensor = new SerializedObject(pair.Key).FindProperty("m_ImplicitTensor");
                if (tensor != null && tensor.propertyType == SerializedPropertyType.Boolean && !tensor.boolValue)
                    Debug.LogWarning($"Purr: {pair.Key.name}'s Rigidbody had a custom Inertia Tensor, which isn't supported. Its PurrRigidbody computes it from its colliders. " +
                                     "Change the colliders to adjust it.", pair.Value.gameObject);
                var set = LayersSet((Component)pair.Key);
                if (set != "") layered.Add((pair.Value.gameObject, set));
                if (Turned((Component)pair.Key)) turned.Add((pair.Value.gameObject, pair.Key.GetType().Name));
            }
            foreach (var alike in layered.GroupBy(l => l.set))
            {
                var first = alike.First().on;
                Debug.LogWarning($"Purr: {first.name}'s Rigidbody{(alike.Count() > 1 ? $" and {alike.Count() - 1} more" : "")} had {alike.Key} set, which the match has no equal of. " +
                                 "Use the Layer Collision Matrix (Project Settings > Physics) instead.", first);
            }
            foreach (var alike in turned.GroupBy(t => t.kind))
            {
                var first = alike.First().on;
                Debug.LogWarning($"Purr: {first.name}'s {alike.Key}{(alike.Count() > 1 ? $" and {alike.Count() - 1} more" : "")} had Auto Configure Connected Orientation off, which the match has no equal of. " +
                                 "Turn the two objects as the joint should hold them instead.", first);
            }
            // A prefab's variants, and those of it placed in scenes, keep what they changed on each
            using var going = PurrOverrides.Replacing(swaps);
            // The joints go before the bodies they require
            foreach (var old in joints.Concat(wheels).Concat(bodies))
            {
                if (replaced[old] == null) continue;
                if (KeptForAComposite(old, undo))
                {
                    made++;
                    continue;
                }
                var blocking = RequiredBy(old);
                if (blocking != null)
                {
                    Debug.LogWarning($"Purr: {old.name}'s {old.GetType().Name} wasn't removed, because {blocking.GetType().Name} requires it. " +
                                     $"If {blocking.GetType().Name} is a simulated class, use `GetComponent<{replaced[old].GetType().Name}>()` in it and remove the {old.GetType().Name}.", old.gameObject);
                    continue;
                }
                if (undo) Undo.DestroyObjectImmediate(old);
                else UnityEngine.Object.DestroyImmediate(old, true);
                made++;
            }
            return made;
        }

        // Which of a Rigidbody's Layer Overrides are set, that a PurrRigidbody has none of: "Exclude Layers", or "" for none
        static string LayersSet(Component body)
        {
            if (body.GetType().Name != "Rigidbody") return ""; // (a type of a module the project can be without)
            using var saved = new SerializedObject(body);
            return string.Join(" and ", new[] { ("m_IncludeLayers.m_Bits", "Include Layers"), ("m_ExcludeLayers.m_Bits", "Exclude Layers") }
                .Where(one => saved.FindProperty(one.Item1) is SerializedProperty bits && bits.longValue != 0).Select(one => one.Item2));
        }

        // Whether a joint has a Connected Orientation of its own (Unity 7)
        static bool Turned(Component joint)
        {
            using var saved = new SerializedObject(joint);
            return saved.FindProperty("m_AutoConfigureConnectedOrientation") is SerializedProperty auto && !auto.boolValue;
        }

        // Whether a component is one of Unity's of the kinds named that the package has one for
        static bool Is(Component c, string[] kinds)
        {
            var type = c.GetType();
            return type.Namespace == "UnityEngine" && Array.IndexOf(kinds, type.Name) >= 0 && TwinOf(type) != null;
        }

        // Whether a type of the name is one of Unity's bodies, or joints or wheels: of a component that is only in a file
        internal static bool IsBody(string type) => Array.IndexOf(Bodies, type) >= 0;
        internal static bool IsJointOrWheel(string type) => Array.IndexOf(Joints, type) >= 0 || Array.IndexOf(Wheels, type) >= 0;
        internal static bool IsJoint(Component c) => Is(c, Joints);

        // The package's component of a body's kind on its object, or null
        internal static Component TwinOn(Component body) => TwinOf(body.GetType()) is Type twin && body.TryGetComponent(twin, out var on) ? on : null;

        // Whether a UnityOnlyPhysics on its object or above it keeps it Unity's
        static bool Kept(Component c) => c.GetComponentInParent<UnityOnlyPhysics>(true) != null;

        /// <summary>
        /// Whether a component is a Rigidbody2D that is only there because Unity requires one beside a
        /// CompositeCollider2D: a Static one, whose object is the simulation's scenery, or one beside a PurrRigidbody2D,
        /// whose object is that one's. It keeps nothing Unity's (PurrRunner.HoldsAComposite).
        /// </summary>
        internal static bool HoldsAComposite(Component c)
        {
#if PURR_UNITY_PHYSICS2D
            return c is Rigidbody2D body && PurrRunner.HoldsAComposite(body);
#else
            return false;
#endif
        }

        // A Rigidbody2D whose object has its PurrRigidbody2D now, but which a CompositeCollider2D requires, so Unity
        // won't remove it: it stays, where it moves nothing by itself any more. Whether it is one
        static bool KeptForAComposite(Component old, bool undo)
        {
#if PURR_UNITY_PHYSICS2D
            if (!(old is Rigidbody2D body) || !PurrRunner.HoldsAComposite(body)) return false;
            if (body.bodyType != RigidbodyType2D.Dynamic) return true;
            if (undo) Undo.RecordObject(body, "Make Simulated");
            body.bodyType = RigidbodyType2D.Kinematic;
            EditorUtility.SetDirty(body);
            PrefabUtility.RecordPrefabInstancePropertyModifications(body);
            return true;
#else
            return false;
#endif
        }

        // Unity's components of the kinds named, on the object and (asked) under it, that no UnityOnlyPhysics keeps
        // Unity's
        static void Of(GameObject root, string[] kinds, List<Component> found, bool under)
        {
            foreach (var c in under ? root.GetComponentsInChildren<Component>(true) : root.GetComponents<Component>())
            {
                if (c == null || !Is(c, kinds) || Kept(c) || HoldsAComposite(c)) continue;
                if (!found.Contains(c)) found.Add(c); // (one object selected with one above it is read twice)
            }
        }

        // The body a joint of Unity's holds its own to (its Connected Body; a 2D joint's Connected Rigid Body), or null
        internal static Component Connected(Component joint)
        {
            var read = new SerializedObject(joint);
            return (read.FindProperty("m_ConnectedBody") ?? read.FindProperty("m_ConnectedRigidBody"))?.objectReferenceValue as Component;
        }

        // The body of Unity's a wheel of Unity's holds up: the nearest above it, or null where that is the package's
        static Component HeldUp(Component wheel)
        {
#if PURR_UNITY_PHYSICS
            for (var at = wheel.transform; at != null; at = at.parent)
            {
                foreach (var c in at.GetComponents<Component>())
                {
                    if (c is Rigidbody) return c;
                    if (c != null && c.GetType() == TwinOf(typeof(Rigidbody))) return null;
                }
            }
#endif
            return null;
        }

        // With them, what joints and wheels tie to them, until nothing more is: the body a joint among them holds to,
        // each joint of their scenes that holds to a body among them with its own body, every joint on a body's object,
        // the body a wheel among them holds up and every wheel of a body among them. A rig is made whole: a joint of the
        // package's names no body of Unity's, and one of Unity's whose Connected Body is removed would hold to the world
        // without a word, as a wheel of Unity's under a PurrRigidbody holds up nothing. What UnityOnlyPhysics keeps is
        // not brought, and is said
        static void Joined(IReadOnlyList<GameObject> roots, List<Component> bodies, List<Component> wheels, List<Component> joints)
        {
            var others = new List<Component>(); // Unity's joints of the objects' scenes that aren't among them
            var scenes = new List<Scene>();
            foreach (var root in roots)
            {
                if (root == null || !root.scene.IsValid() || scenes.Contains(root.scene)) continue;
                scenes.Add(root.scene);
                foreach (var top in root.scene.GetRootGameObjects())
                {
                    foreach (var c in top.GetComponentsInChildren<Component>(true))
                    {
                        if (c != null && Is(c, Joints) && !joints.Contains(c)) others.Add(c);
                    }
                }
            }
            var left = new HashSet<Component>(); // The wheels UnityOnlyPhysics keeps, said once
            for (var more = true; more;)
            {
                more = false;
                for (var i = 0; i < joints.Count; i++)
                {
                    var to = Connected(joints[i]);
                    if (to == null || !Is(to, Bodies) || bodies.Contains(to) || Kept(to)) continue;
                    bodies.Add(to);
                    more = true;
                }
                foreach (var wheel in wheels)
                {
                    var holds = HeldUp(wheel);
                    if (holds == null || bodies.Contains(holds) || Kept(holds)) continue;
                    bodies.Add(holds);
                    more = true;
                }
                for (var i = 0; i < bodies.Count; i++)
                {
                    foreach (var c in bodies[i].GetComponentsInChildren<Component>(true))
                    {
                        if (c == null || !Is(c, Wheels) || wheels.Contains(c) || HeldUp(c) != bodies[i]) continue;
                        if (Kept(c))
                        {
                            if (!left.Add(c)) continue;
                            Debug.LogWarning($"Purr: {c.name}'s WheelCollider holds nothing up now: it stays Unity's (UnityOnlyPhysics), but {bodies[i].name}'s Rigidbody is simulated. " +
                                             $"Add UnityOnlyPhysics to {bodies[i].name} too, or remove it above {c.name}.", c.gameObject);
                            continue;
                        }
                        wheels.Add(c);
                        more = true;
                    }
                    foreach (var c in bodies[i].GetComponents<Component>())
                    {
                        if (c == null || !Is(c, Joints) || joints.Contains(c)) continue;
                        joints.Add(c);
                        others.Remove(c);
                        more = true;
                    }
                }
                for (var i = others.Count - 1; i >= 0; i--)
                {
                    var joint = others[i];
                    var to = Connected(joint);
                    if (to == null || !bodies.Contains(to)) continue;
                    others.RemoveAt(i);
                    if (Kept(joint))
                    {
                        Debug.LogWarning($"Purr: {joint.name}'s {joint.GetType().Name} is disconnected: it stays Unity's (UnityOnlyPhysics), but {to.name}'s {to.GetType().Name} is now simulated. " +
                                         $"Add UnityOnlyPhysics to {to.name} too, or remove it above {joint.name}.", joint.gameObject);
                        continue;
                    }
                    joints.Add(joint);
                    foreach (var c in joint.GetComponents<Component>())
                    {
                        if (c != null && Is(c, Bodies) && !bodies.Contains(c)) bodies.Add(c);
                    }
                    more = true;
                }
            }
        }

        // The package's component for one of Unity's, on the same object: the one the object has where a body has one
        // already (a class that requires it brought it), else added
        static Component Replacement(Component old, bool undo, bool one)
        {
            var twin = TwinOf(old.GetType());
            if (one && old.TryGetComponent(twin, out var had)) return had;
            return undo ? Undo.AddComponent(old.gameObject, twin) : old.gameObject.AddComponent(twin);
        }

        // A component on the object that requires `old` beside it, which Unity won't remove it under
        static Component RequiredBy(Component old)
        {
            foreach (var c in old.GetComponents<Component>())
            {
                if (c == null || c == old) continue;
                foreach (RequireComponent need in c.GetType().GetCustomAttributes(typeof(RequireComponent), true))
                {
                    foreach (var type in new[] { need.m_Type0, need.m_Type1, need.m_Type2 })
                    {
                        if (type != null && type.IsInstanceOfType(old)) return c;
                    }
                }
            }
            return null;
        }

        // What Unity keeps of every component: its script, its object, and which of a prefab's it came from. The package's
        // isn't that one, and a scene that says so has lost it once it's opened again. (The last is of Unity 7000)
        static readonly string[] UnitysOwn = { "m_Script", "m_GameObject", "m_CorrespondingSourceObject", "m_PrefabInstance", "m_PrefabAsset", "m_CorrespondingSourceObjectOwner" };

        // Each value of `from` that `to` saves under the same name, as the package's components save Unity's. Returns the
        // fields' names, Unity's and the package's
        static List<(string, string)> Copy(Component from, Component to, Dictionary<UnityEngine.Object, Component> replaced)
        {
            var source = new SerializedObject(from);
            var target = new SerializedObject(to);
            var fields = new List<(string, string)>();
            var p = source.GetIterator();
            for (var enter = true; p.Next(enter); enter = p.propertyType == SerializedPropertyType.Generic && !p.isArray)
            {
                if (p.propertyType == SerializedPropertyType.Generic || Array.IndexOf(UnitysOwn, p.propertyPath) >= 0) continue;
                // (Unity's editors before 6000.1 save a body's dampings as its drags)
                var q = target.FindProperty(p.propertyPath) ?? target.FindProperty(p.propertyPath switch
                {
                    "m_Drag" => "m_LinearDamping",
                    "m_LinearDrag" => "m_LinearDamping",
                    "m_AngularDrag" => "m_AngularDamping",
                    var other => other,
                });
                if (q == null) continue;
                fields.Add((p.propertyPath, q.propertyPath));
                switch (p.propertyType)
                {
                    case SerializedPropertyType.Float when q.propertyType == SerializedPropertyType.Float: q.doubleValue = p.doubleValue; break;
                    case SerializedPropertyType.Boolean when q.propertyType == SerializedPropertyType.Boolean: q.boolValue = p.boolValue; break;
                    case SerializedPropertyType.Boolean when Whole(q): q.intValue = p.boolValue ? 1 : 0; break;
                    case SerializedPropertyType.Integer:
                    case SerializedPropertyType.Enum:
                    case SerializedPropertyType.LayerMask:
                        if (q.propertyType == SerializedPropertyType.Boolean) q.boolValue = p.intValue != 0;
                        else if (Whole(q)) q.intValue = p.intValue;
                        break;
                    case SerializedPropertyType.Vector2 when q.propertyType == SerializedPropertyType.Vector2: q.vector2Value = p.vector2Value; break;
                    case SerializedPropertyType.Vector3 when q.propertyType == SerializedPropertyType.Vector3: q.vector3Value = p.vector3Value; break;
                    case SerializedPropertyType.Quaternion when q.propertyType == SerializedPropertyType.Quaternion: q.quaternionValue = p.quaternionValue; break;
                    case SerializedPropertyType.ObjectReference when q.propertyType == SerializedPropertyType.ObjectReference:
                        var named = p.objectReferenceValue;
                        // A body replaced is named by its replacement; one kept Unity's can't be the package's joint's
                        if (named != null && replaced.TryGetValue(named, out var twin)) q.objectReferenceValue = twin;
                        else if (!(named is Component other) || TwinOf(named.GetType()) == null || Array.IndexOf(Bodies, named.GetType().Name) < 0) q.objectReferenceValue = named;
                        // A body that isn't among those made: the package's beside it where its object has one already,
                        // else one UnityOnlyPhysics keeps (Joined brings any other)
                        else if (other.TryGetComponent(TwinOf(named.GetType()), out var beside)) q.objectReferenceValue = beside;
                        else
                            Debug.LogWarning($"Purr: {to.name}'s {to.GetType().Name} is disconnected: its {p.displayName}, {other.name}'s {named.GetType().Name}, stays Unity's (UnityOnlyPhysics). " +
                                             $"Remove the UnityOnlyPhysics above {other.name}, or add one to {to.name}.", to.gameObject);
                        break;
                }
            }
            target.ApplyModifiedPropertiesWithoutUndo();
            // (Unity's wheel is a collider, which has its own enabled)
            if (to is Behaviour now && source.FindProperty("m_Enabled") is SerializedProperty on) now.enabled = on.boolValue;
            return fields;
        }

        static bool Whole(SerializedProperty p) =>
            p.propertyType == SerializedPropertyType.Integer || p.propertyType == SerializedPropertyType.Enum || p.propertyType == SerializedPropertyType.LayerMask;
    }
}
