// Every setting Unity has of what the match plays counts there, or the developer is told it doesn't. Unity itself is asked
// what there is: each value a component saves is changed on its own, on an object of its own, and what purr makes of the
// object is compared with what it makes of it unchanged. So a setting that a new Unity adds fails here until it's used, said
// (compiler/cli/unity_settings.inc) or listed below as one that needn't be. One that's listed and counts by now fails too.

using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.IO;
using System.Linq;
using System.Text;
using System.Text.RegularExpressions;
using NUnit.Framework;
using PurrNet.Cheetah;
using PurrNet.Cheetah.Editor;
using UnityEditor;
using UnityEditor.Animations;
using UnityEditor.SceneManagement;
using UnityEngine;
using UnityEngine.AI;
using UnityEngine.TestTools;
using UnityEngine.Tilemaps;
using Directory = System.IO.Directory;
using File = System.IO.File;
using Object = UnityEngine.Object;
using Path = System.IO.Path;

public class SettingsTests
{
    const string Folder = "Assets/Settings";

    // A project of its own beside this one, with the objects alone: a bake of it is a quarter of a second
    static string Mini => Path.Combine(PurrSettings.ProjectFolder, "Temp/Settings");

    // What the match has no use for, or what Unity has none for either where it's changed by itself: the class it's of or one it
    // extends, or the file of Project Settings, its settings, and why. A `*` stands for anything
    static readonly (string of, string[] settings, string why)[] harmless =
    {
        ("Collider", new[] { "m_LayerOverridePriority" }, "of Layer Overrides, which are said"),
        ("Collider2D", new[] { "m_LayerOverridePriority" }, "of Layer Overrides, which are said"),
        ("Collider", new[] { "m_ProvidesContacts" }, "what Unity's own physics tells scripts"),
        ("CharacterController", new[] { "m_IsTrigger" }, "the Inspector leaves it out"),
        ("MeshCollider", new[] { "m_CookingOptions" }, "how Unity's physics keeps a mesh"),
        ("WheelCollider", new[] { "m_IncludeLayers*" }, "a wheel stands on every layer but the excluded ones"),
        ("PurrWheelCollider", new[] { "m_WheelMesh" }, "how it's drawn"),
        ("Transform", new[] { "m_ConstrainProportionsScale", "m_LocalEulerAnglesHint*" }, "the editor's"),
        ("GameObject", new[] { "m_NavMeshLayer", "m_StaticEditorFlags", "m_Icon" }, "the editor's"),
        ("GameObject", new[] { "m_TagString" }, "a tag is in the match where simulated code names it"),
        ("GameObject", new[] { "m_IsActive" }, "a prefab is made as its root is active, as what's spawned of one is"),
        ("PurrCharacterController2D", new[] { "m_Enabled" }, "the Inspector has no checkbox of it"),
        ("PurrRigidbody", new[] { "m_Enabled" }, "the Inspector has no checkbox of it"),
        ("PurrRigidbody2D", new[] { "m_Enabled" }, "the Inspector has no checkbox of it"),
        ("PurrJoint", new[] { "m_Enabled" }, "the Inspector has no checkbox of it"),
        ("PurrJoint2D", new[] { "m_Enabled" }, "the Inspector has no checkbox of it"),
        ("PurrCar", new[] { "m_Enabled" }, "the Inspector has no checkbox of it"),
        ("CompositeCollider2D", new[] { "m_Enabled" }, "the Inspector has no checkbox of it"),
        ("PurrFixedJoint", new[] { "m_Anchor", "m_Axis", "m_AutoConfigureConnectedAnchor", "m_ConnectedAnchor" }, "the Inspector leaves them out"),
        ("PurrSpringJoint", new[] { "m_Axis" }, "the Inspector leaves it out"),
        ("Rigidbody", new[] { "m_InertiaTensor", "m_InertiaRotation" }, "of an Automatic Tensor that's off, which is said"),
        ("Rigidbody", new[] { "m_Interpolate" }, "how it's drawn"),
        ("Rigidbody2D", new[] { "m_Interpolate" }, "how it's drawn"),
        ("Joint", new[] { "m_ConnectedArticulationBody" }, "an ArticulationBody is said itself"),
        ("Joint", new[] { "m_EnablePreprocessing", "m_EnableProjection", "m_Projection*" }, "how Unity's physics holds a joint together"),
        ("Joint", new[] { "*.contactDistance" }, "how soon Unity's physics looks at a limit"),
        ("Joint", new[] { "*LimitSpring.damper" }, "of a limit's Spring, which is said"),
        ("Joint", new[] { "m_ConnectedOrientation" }, "of Auto Configure Connected Orientation off, which is said"),
        ("HingeJoint", new[] { "m_Limits.bounceMinVelocity" }, "of a limit's Bounciness, which is said"),
        ("HingeJoint", new[] { "m_ExtendedLimits" }, "limits that go past a half turn are said"),
        ("BoxCollider2D", new[] { "m_SpriteTilingProperty.*" }, "what Unity keeps of the sprite, which Auto Tiling takes from it"),
        ("PolygonCollider2D", new[] { "m_SpriteTilingProperty.*" }, "what Unity keeps of the sprite, which Auto Tiling takes from it"),
        ("PolygonCollider2D", new[] { "m_UseDelaunayMesh" }, "how Unity's physics cuts it up"),
        ("TilemapCollider2D", new[] { "m_UseDelaunayMesh", "m_MaximumTileChangeCount" }, "how Unity's physics makes it, and when"),
        ("CompositeCollider2D", new[] { "m_UseDelaunayMesh", "m_GenerationType" }, "how Unity's physics makes it, and when"),
        ("CompositeCollider2D", new[] { "m_ColliderPaths*", "m_CompositePaths*", "m_CompositeGameObject" }, "what Unity made of the colliders"),
        ("CompositeCollider2D", new[] { "m_CompositeO*", "m_UsedByComposite" }, "no composite takes another"),
        ("CircleCollider2D", new[] { "m_UsedByComposite" }, "no composite takes a circle"),
        ("CapsuleCollider2D", new[] { "m_UsedByComposite" }, "no composite takes a capsule"),
        ("EdgeCollider2D", new[] { "m_CompositeO*", "m_UsedByComposite", "m_Density" }, "no composite takes an edge, and an edge weighs nothing"),
        ("EdgeCollider2D", new[] { "m_AdjacentStartPoint", "m_AdjacentEndPoint" }, "of Use Adjacent Points, which are said"),
        ("TilemapCollider2D", new[] { "m_CompositeOrder" }, "among what it's merged with, which it is alone here"),
        ("Tilemap", new[] { "m_AnimationFrameRate", "m_Color", "m_Origin", "m_Size", "m_AnimatedTiles", "m_Tiles", "m_Tile*Array", "m_TileChunks" }, "how it's drawn, and the tiles, which every map here has"),
        ("Tilemap", new[] { "m_Enabled" }, "its collider stays, as in Unity"),
        ("Tilemap", new[] { "m_TileOrientation*" }, "how the tiles are drawn, which their collider doesn't go by"),
        ("Animator", new[] { "m_CullingMode" }, "the match plays what nobody sees too"),
        ("Animator", new[] { "m_AnimatePhysics" }, "what a bone has always pushes, as with it on"),
        ("Animator", new[] { "m_LinearVelocityBlending", "m_StabilizeFeet", "m_WarningMessage", "m_HasTransformHierarchy", "m_AllowConstantClipSamplingOptimization",
            "m_KeepAnimatorStateOnDisable", "m_WriteDefaultValuesOnDisable" }, "the Inspector leaves them out"),
        ("AnimatorState", new[] { "m_Position" }, "where the Animator window has it"),
        ("AnimatorStateMachine", new[] { "*.m_Position", "m_*Position" }, "where the Animator window has it"),
        ("BlendTree", new[] { "m_MinThreshold", "m_MaxThreshold" }, "what the Inspector sets the thresholds by"),
        ("AnimatorController", new[] { "*.m_Controller" }, "itself"),
        ("AnimatorController", new[] { "m_AnimatorLayers.Array.data[0].m_StateMachine" }, "each layer has one"),
        ("AvatarMask", new[] { "m_Mask.Array.data[9]", "m_Mask.Array.data[10]", "m_Mask.Array.data[11]", "m_Mask.Array.data[12]" }, "the goals of an IK Pass, which is said"),
        ("AnimationClip", new[] { "m_Bounds" }, "how it's drawn"),
        ("AnimationClip", new[] { "m_Compressed", "m_UseHighQualityCurve" }, "how Unity keeps its curves"),
        ("AnimationClip", new[] { "m_HasGenericRootTransform", "m_HasMotionFloatCurves" }, "what Unity made of its curves"),
        ("AnimationClip", new[] { "m_WrapMode" }, "of the old Animation component"),
        ("AnimationClip", new[] { "*.m_AdditiveReferencePoseTime" }, "of its Additive Reference Pose, which is said"),
        ("AnimationClip", new[] { "*.messageOptions" }, "whether Unity has an error for an event nobody hears"),
        ("TimeManager", new[] { "*" }, "the match has a tick rate of its own"),
        ("TagManager", new[] { "*" }, "names, and how things are drawn"),
        ("NavMeshAreas", new[] { "m_LastAgentTypeID", "m_SettingNames*", "areas.*.name" }, "the editor's"),
        ("NavMeshAreas", new[] { "m_Settings.*.agentRadius", "m_Settings.*.agentHeight", "m_Settings.*.agentSlope", "m_Settings.*.ledgeDropHeight", "m_Settings.*.maxJumpAcrossDistance",
            "m_Settings.*.minRegionArea", "m_Settings.*ellSize", "m_Settings.*ileSize", "m_Settings.*.buildHeightMesh", "m_Settings.*.maxJobWorkers",
            "m_Settings.*.preserveTilesOutsideBounds", "m_Settings.*.debug.*" }, "what the editor bakes a NavMesh by, which the match has as baked"),
        ("DynamicsManager", new[] { "m_DefaultContactOffset", "m_ContactsGeneration" }, "how Unity's physics holds shapes apart"),
        ("DynamicsManager", new[] { "m_AutoSyncTransforms", "m_AutoSimulation", "m_SimulationMode", "m_ReuseCollisionCallbacks" }, "when Unity's own physics runs, and how it tells scripts"),
        ("DynamicsManager", new[] { "m_Cloth*" }, "cloth"),
        ("DynamicsManager", new[] { "m_BroadphaseType", "m_World*", "m_CurrentBackendId", "m_EnableEnhancedDeterminism", "m_EnableUnifiedHeightmaps", "m_IncrementalStaticBroadphase",
            "m_LogVerbosity", "m_ReleaseSceneBuffers", "m_SceneBuffersReleaseInterval", "m_ScratchBufferChunkCount", "m_ThreadingMode" }, "how fast Unity's physics is, and what it takes for it"),
        ("Physics2DSettings", new[] { "m_DefaultContactOffset" }, "how Unity's physics holds shapes apart"),
        ("Physics2DSettings", new[] { "m_AutoSyncTransforms", "m_AutoSimulation", "m_SimulationMode", "m_ReuseCollisionCallbacks" }, "when Unity's own physics runs, and how it tells scripts"),
        ("Physics2DSettings", new[] { "m_JobOptions.*" }, "how fast Unity's physics is"),
        ("Physics2DSettings", new[] { "m_PhysicsLowLevelSettings" }, "of Unity's low-level 2D physics, which has worlds of its own"),
        ("Physics2DSettings", new[] { "m_GizmoOptions", "m_AlwaysShowColliders", "m_ShowCollider*", "m_Collider*Color", "m_ContactArrowScale" }, "how it's drawn"),
        ("Physics2DSettings", new[] { "m_MinSubStepFPS", "m_MaxSubStepCount", "m_UseSubStepContacts" }, "of Use Sub Stepping, which is said"),
    };

    static bool Needless(string of, string path) =>
        harmless.Any(h => h.of == of && h.settings.Any(s => Regex.IsMatch(path, "^" + Regex.Escape(s).Replace("\\*", ".*") + "$")));

    static bool Needless(Type of, string path) => of != null && (Needless(of.Name, path) || Needless(of.BaseType, path));

    // One way to have a class in the match, as some of its settings only count beside others
    sealed class Way
    {
        public string name;
        public Type of;
        public Action<GameObject> make;
        public Func<GameObject, Object> asked; // What has the settings: the component, where it's not said
        public bool made; // Asked once Make Simulated has replaced Unity's own
        public int deep; // How many of a list's are asked for what each has

        public Way From(Func<GameObject, Object> asked, int deep = 0)
        {
            this.asked = asked;
            this.deep = deep;
            return this;
        }

        // What purr has the editor export needs its object in the project (the shapes of tiles, and of what's merged)
        public bool Exported => of == typeof(TilemapCollider2D) || of == typeof(Tilemap) || of == typeof(Grid) || of == typeof(CompositeCollider2D) || name == "merged" || name == "cut out"
                                || of.Name.StartsWith("Physic") && of.Name.Contains("Material") || of.Name.StartsWith("Anim") || of.Name.StartsWith("PurrAnim")
                                || of == typeof(BlendTree) || of == typeof(AvatarMask);

        public Object In(GameObject o) => asked != null ? asked(o) : o.GetComponentInChildren(of, true);
    }

    // One value changed, and what became of it
    sealed class Case
    {
        public Way way;
        public string path, shown, value, file, text;
        public bool visible;
        public readonly List<string> said = new List<string>();
        public override string ToString() => $"{way.of.Name} ({way.name}) {path} = {value}";
    }

    static readonly List<Case> cases = new List<Case>();

    static T On<T>(GameObject o, Action<T> with = null) where T : Component
    {
        var c = o.GetComponent<T>();
        if (c == null) c = o.AddComponent<T>();
        with?.Invoke(c);
        return c;
    }

    static GameObject Under(GameObject o, string name, Vector3 at)
    {
        var child = new GameObject(name);
        child.transform.SetParent(o.transform, false);
        child.transform.localPosition = at;
        return child;
    }

    static Way W<T>(string name, Action<GameObject> make) where T : Object => new Way { name = name, of = typeof(T), make = make };

    static IEnumerable<Way> Colliders<T>(Action<T> with = null) where T : Collider
    {
        yield return W<T>("static", o => On(o, with));
        yield return W<T>("on a body", o => { On(o, with); On<Rigidbody>(o); });
        yield return W<T>("trigger", o => { On(o, with); On<T>(o, c => c.isTrigger = true); });
    }

    static Joint Held<T>(GameObject o, Action<T> with) where T : Joint
    {
        On<BoxCollider>(o);
        On<Rigidbody>(o);
        var other = Under(o, "Other", Vector3.right * 2);
        On<BoxCollider>(other);
        var body = On<Rigidbody>(other);
        return On<T>(o, j => { j.connectedBody = body; with?.Invoke(j); });
    }

    static IEnumerable<Way> Joints<T>(string name, Action<T> with = null) where T : Joint
    {
        yield return W<T>(name, o => Held(o, with));
        yield return W<T>(name + ", its anchor set", o => Held<T>(o, j => { with?.Invoke(j); j.autoConfigureConnectedAnchor = false; j.connectedAnchor = Vector3.left; }));
    }

    static IEnumerable<Way> Colliders2D<T>(Action<T> with = null) where T : Collider2D
    {
        yield return W<T>("static", o => On(o, with));
        yield return W<T>("on a body", o => { On(o, with); On<Rigidbody2D>(o); });
        yield return W<T>("trigger", o => { On(o, with); On<T>(o, c => c.isTrigger = true); });
        yield return W<T>("one-way", o => { On(o, with); On<T>(o, c => c.usedByEffector = true); On<PlatformEffector2D>(o); });
        yield return W<T>("auto mass", o => { On(o, with); On<Rigidbody2D>(o, b => b.useAutoMass = true); });
        if (Merges<T>())
        {
            GameObject Both(GameObject o)
            {
                On<Rigidbody2D>(o, b => b.bodyType = RigidbodyType2D.Static);
                On<CompositeCollider2D>(o, c => c.geometryType = CompositeCollider2D.GeometryType.Polygons);
                On<BoxCollider2D>(Merged(Under(o, "First", Vector3.zero)), c =>
                {
                    c.size = new Vector2(3, 1);
#if UNITY_2023_1_OR_NEWER
                    c.compositeOrder = 1;
#endif
                });
                return Merged(On(Under(o, "Second", Vector3.right), with).gameObject);
            }
            Object Second(GameObject o) => o.transform.Find("Second").GetComponent<T>();
            yield return W<T>("merged", o => Both(o)).From(Second);
#if UNITY_2023_1_OR_NEWER
            yield return W<T>("cut out", o => On<T>(Both(o), c => { c.compositeOperation = Collider2D.CompositeOperation.Difference; c.compositeOrder = 2; })).From(Second);
#endif
        }
        if (typeof(T) == typeof(BoxCollider2D) || typeof(T) == typeof(PolygonCollider2D))
            yield return W<T>("tiled", o =>
            {
                On<SpriteRenderer>(o, r => { r.sprite = Asset<Tile>("Floor.asset").sprite; r.drawMode = SpriteDrawMode.Tiled; r.size = new Vector2(3, 2); });
                On(o, with);
            });
    }

    // Which of them a composite takes is this Unity's to say
    static bool Merges<T>() where T : Collider2D
    {
#if UNITY_2023_1_OR_NEWER
        var o = new GameObject("Merges");
        var merges = o.AddComponent<T>().compositeCapable;
        Object.DestroyImmediate(o);
        return merges;
#else
        return typeof(T) == typeof(BoxCollider2D) || typeof(T) == typeof(PolygonCollider2D);
#endif
    }

    static IEnumerable<Way> Joints2D<T>(string name, Action<T> with = null) where T : AnchoredJoint2D
    {
        yield return W<T>(name, o => Held2D(o, with));
        yield return W<T>(name + ", its anchor set", o => Held2D<T>(o, j => { with?.Invoke(j); j.autoConfigureConnectedAnchor = false; j.connectedAnchor = Vector2.left; }));
        if (with == null || typeof(T) != typeof(HingeJoint2D)) yield return W<T>(name + ", breaks", o => Held2D<T>(o, j => { with?.Invoke(j); j.breakForce = j.breakTorque = 100; }));
    }

    static void Held2D<T>(GameObject o, Action<T> with) where T : AnchoredJoint2D
    {
        On<BoxCollider2D>(o);
        On<Rigidbody2D>(o);
        var other = Under(o, "Other", Vector3.right * 2);
        On<BoxCollider2D>(other);
        var body = On<Rigidbody2D>(other);
        On<T>(o, j => { j.connectedBody = body; with?.Invoke(j); });
    }

    static GameObject Merged(GameObject o)
    {
        if (!o.TryGetComponent<Collider2D>(out var c)) c = o.AddComponent<BoxCollider2D>();
#if UNITY_2023_1_OR_NEWER
        c.compositeOperation = Collider2D.CompositeOperation.Merge;
#else
        c.usedByComposite = true;
#endif
        return o;
    }

    static string making; // The file of the object being made
    static Mesh Cube => Resources.GetBuiltinResource<Mesh>("Cube.fbx");
    static T Asset<T>(string name) where T : Object => AssetDatabase.LoadAssetAtPath<T>($"{Folder}/{name}");

    static void Tiles(GameObject o)
    {
        On<Grid>(o);
        var map = Under(o, "Tiles", Vector3.zero);
        On<Tilemap>(map).SetTile(Vector3Int.zero, Asset<Tile>("Floor.asset"));
        On<Tilemap>(map).SetTile(new Vector3Int(3, 1, 0), Asset<Tile>("Rock.asset"));
    }

    static GameObject Map(GameObject o)
    {
        Tiles(o);
        var map = o.transform.Find("Tiles").gameObject;
        On<TilemapCollider2D>(map);
        return map;
    }

    static void Car(GameObject o)
    {
        On<BoxCollider>(o);
        On<Rigidbody>(o, b => b.mass = 1000);
        foreach (var (x, z) in new[] { (1, 1), (-1, 1), (1, -1), (-1, -1) }) On<WheelCollider>(Under(o, "Wheel" + x + z, new Vector3(x, -0.5f, z)));
    }

    static T Own<T>(T asset, string kind) where T : Object
    {
        AssetDatabase.CreateAsset(asset, $"{Folder}/{making}.{kind}");
        return asset;
    }

    // ---- What an Animator plays ----

    static AnimationCurve Line(float from, float to) => AnimationCurve.Linear(0, from, 1, to);

    static AnimationClip Clip(string name, params (string path, string member, AnimationCurve curve)[] curves)
    {
        var clip = new AnimationClip { name = name, frameRate = 50 };
        foreach (var (path, member, curve) in curves) clip.SetCurve(path, member.StartsWith("m_") ? typeof(Transform) : typeof(Animator), member, curve);
        AssetDatabase.CreateAsset(clip, $"{Folder}/{name}.anim");
        return clip;
    }

    // (Unity takes an asset from its file again when another is deleted, so it has to be saved)
    static AnimationClip With(AnimationClip clip, Action<AnimationClipSettings> set)
    {
        var settings = AnimationUtility.GetAnimationClipSettings(clip);
        set(settings);
        AnimationUtility.SetAnimationClipSettings(clip, settings);
        EditorUtility.SetDirty(clip);
        AssetDatabase.SaveAssetIfDirty(clip);
        return clip;
    }

    // A person whose left foot is to stay ahead of where its leg has it
    static AnimationClip Walks(string name) => Clip(name, ("", "Left Arm Down-Up", Line(-0.5f, 0.8f)), ("", "Left Lower Leg Stretch", Line(0.5f, 0.2f)),
        ("", "RootT.x", Line(0.5f, 0.3f)), ("", "RootT.y", Line(1, 0.9f)), ("", "RootT.z", Line(0.2f, 2)), ("", "RootQ.x", Line(0, 0)), ("", "RootQ.y", Line(0.3f, 0.5f)), ("", "RootQ.z", Line(0, 0)), ("", "RootQ.w", Line(0.95f, 0.87f)),
        ("", "LeftFootT.x", Line(-0.1f, -0.1f)), ("", "LeftFootT.y", Line(-0.7f, -0.7f)), ("", "LeftFootT.z", Line(0.3f, 0.3f)),
        ("", "LeftFootQ.x", Line(0, 0)), ("", "LeftFootQ.y", Line(0, 0)), ("", "LeftFootQ.z", Line(0, 0)), ("", "LeftFootQ.w", Line(1, 1)));

    static void Rig(string name, GameObject model, Avatar avatar)
    {
        avatar.name = name;
        PrefabUtility.SaveAsPrefabAsset(model, $"{Folder}/{name}.prefab");
        Object.DestroyImmediate(model);
        AssetDatabase.AddObjectToAsset(avatar, $"{Folder}/{name}.prefab");
        AssetDatabase.SaveAssets();
        AssetDatabase.ImportAsset($"{Folder}/{name}.prefab");
    }

    static void Rigs()
    {
        var model = new GameObject("Rig");
        Under(Under(model, "Arm", Vector3.zero), "Hand", Vector3.up);
        Rig("Rig", model, AvatarBuilder.BuildGenericAvatar(model, ""));
        model = new GameObject("Person");
        var hips = Under(model, "Hips", Vector3.up);
        var spine = Under(hips, "Spine", new Vector3(0, 0.2f));
        Under(spine, "Head", new Vector3(0, 0.5f));
        foreach (var (side, x) in new[] { ("Left", -1f), ("Right", 1f) })
        {
            Under(Under(Under(hips, side + "UpperLeg", new Vector3(0.1f * x, 0)), side + "LowerLeg", new Vector3(0, -0.45f)), side + "Foot", new Vector3(0, -0.45f));
            Under(Under(Under(Under(spine, side + "UpperArm", new Vector3(0.2f * x, 0.4f)), side + "LowerArm", new Vector3(0.25f * x, 0)), side + "Hand", new Vector3(0.25f * x, 0)), side + " Thumb Proximal", new Vector3(0.03f * x, 0.02f));
        }
        var parts = model.GetComponentsInChildren<Transform>();
        Rig("Person", model, AvatarBuilder.BuildHumanAvatar(model, new HumanDescription
        {
            human = parts.Skip(1).Select(t => new HumanBone { boneName = t.name, humanName = t.name, limit = new HumanLimit { useDefaultValues = true } }).ToArray(),
            skeleton = parts.Select(t => new SkeletonBone { name = t.name, position = t.localPosition, rotation = t.localRotation, scale = t.localScale }).ToArray(),
            upperArmTwist = 0.5f, lowerArmTwist = 0.5f, upperLegTwist = 0.5f, lowerLegTwist = 0.5f, armStretch = 0.05f, legStretch = 0.05f,
        }));
        Clip("Slides", ("Arm", "m_LocalPosition.x", Line(0, 1)));
        Clip("Lifts", ("Arm", "m_LocalPosition.y", Line(0, 1)));
        Clip("Grabs", ("Arm/Hand", "m_LocalPosition.z", Line(0, 1)));
        Walks("Walks");
    }

    // A controller of the object's own, which a `rig` plays, with its states A and B and a parameter of each kind
    static AnimatorController Plays(GameObject o, Motion a, Motion b = null, string rig = "Rig")
    {
        var path = $"{Folder}/{making}.controller";
        AssetDatabase.DeleteAsset(path);
        var made = AnimatorController.CreateAnimatorControllerAtPath(path);
        made.AddParameter("speed", AnimatorControllerParameterType.Float);
        made.AddParameter("on", AnimatorControllerParameterType.Bool);
        made.AddParameter("many", AnimatorControllerParameterType.Int);
        made.AddParameter("side", AnimatorControllerParameterType.Float);
        made.layers[0].stateMachine.AddState("A").motion = a;
        made.layers[0].stateMachine.AddState("B").motion = b != null ? b : a;
        On<Animator>(o, c => { c.runtimeAnimatorController = made; c.avatar = Asset<Avatar>(rig + ".prefab"); });
        return made;
    }

    static AnimatorController Played(GameObject o) => (AnimatorController)o.GetComponent<Animator>().runtimeAnimatorController;
    static AnimatorStateMachine Machine(GameObject o, int layer = 0) => Played(o).layers[layer].stateMachine;
    static AnimatorState State(GameObject o, int at = 0) => Machine(o).states[at].state;

    static AnimatorStateTransition When(AnimatorStateTransition way)
    {
        way.AddCondition(AnimatorConditionMode.If, 0, "on");
        return way;
    }

    static void Second(GameObject o, Action<AnimatorControllerLayer> with)
    {
        var of = Played(o);
        of.AddLayer("Upper");
        var layers = of.layers;
        with(layers[1]);
        of.layers = layers;
    }

    static AvatarMask Arm(string rig)
    {
        var mask = new AvatarMask();
        mask.AddTransformPath(Asset<GameObject>(rig + ".prefab").transform.Find(rig == "Rig" ? "Arm" : "Hips"));
        return Own(mask, "mask");
    }

    static IEnumerable<Way> Animated()
    {
        AnimationClip Of(string clip) => Asset<AnimationClip>(clip + ".anim");
        yield return W<Animator>("on a rig", o => Plays(o, Of("Slides")));
        yield return W<AnimatorState>("alone", o => Plays(o, Of("Slides"))).From(o => State(o), 1);
        yield return W<AnimatorState>("by parameters", o =>
        {
            Plays(o, Of("Slides"));
            var s = State(o);
            s.speedParameterActive = s.cycleOffsetParameterActive = s.timeParameterActive = s.mirrorParameterActive = true;
            s.speedParameter = s.cycleOffsetParameter = s.timeParameter = "speed";
            s.mirrorParameter = "on";
            When(s.AddTransition(State(o, 1)));
        }).From(o => State(o), 1);
        yield return W<AnimatorState>("leaves what another moves", o => Plays(o, Of("Slides"), Of("Grabs"))).From(o => State(o), 1);
        yield return W<AnimatorState>("a person's", o => Plays(o, Of("Walks"), null, "Person")).From(o => State(o), 1);
        yield return W<AnimatorStateTransition>("to another", o => { Plays(o, Of("Slides"), Of("Lifts")); When(State(o).AddTransition(State(o, 1))); When(State(o).AddTransition(State(o))); }).From(o => State(o).transitions[0], 1);
        yield return W<AnimatorStateTransition>("from Any State", o => { Plays(o, Of("Slides"), Of("Lifts")); When(Machine(o).AddAnyStateTransition(State(o, 1))); }).From(o => Machine(o).anyStateTransitions[0], 1);
        yield return W<AnimatorStateTransition>("to Exit", o => { Plays(o, Of("Slides"), Of("Lifts")); When(State(o).AddExitTransition()); }).From(o => State(o).transitions[0], 1);
        yield return W<AnimatorStateTransition>("into a machine", o =>
        {
            Plays(o, Of("Slides"), Of("Lifts"));
            var under = Machine(o).AddStateMachine("Under");
            under.AddState("C").motion = Of("Grabs");
            When(State(o).AddTransition(under));
        }).From(o => State(o).transitions[0], 1);
        void Entered(GameObject o)
        {
            Plays(o, Of("Slides"), Of("Lifts"));
            Machine(o).AddEntryTransition(State(o, 1)).AddCondition(AnimatorConditionMode.Greater, 0.5f, "speed");
            Machine(o).AddEntryTransition(State(o)).AddCondition(AnimatorConditionMode.If, 0, "on");
            When(Machine(o).AddAnyStateTransition(State(o, 1)));
            var under = Machine(o).AddStateMachine("Under");
            under.AddState("C").motion = Of("Grabs");
            Machine(o).AddStateMachineTransition(under, State(o, 1)).AddCondition(AnimatorConditionMode.If, 0, "on");
            Machine(o).AddStateMachineExitTransition(under);
            Machine(o).AddEntryTransition(under).AddCondition(AnimatorConditionMode.Less, 0, "speed");
        }
        yield return W<AnimatorTransition>("from Entry", Entered).From(o => Machine(o).entryTransitions[0], 1);
        yield return W<AnimatorTransition>("from Entry into a machine", Entered).From(o => Machine(o).entryTransitions[2], 1);
        yield return W<AnimatorTransition>("out of a machine", Entered).From(o => Machine(o).GetStateMachineTransitions(Machine(o).stateMachines[0].stateMachine)[0], 1);
        yield return W<AnimatorTransition>("out of a machine to Exit", Entered).From(o => Machine(o).GetStateMachineTransitions(Machine(o).stateMachines[0].stateMachine)[1], 1);
        yield return W<AnimatorStateMachine>("with one under it", Entered).From(o => Machine(o), 1);
        yield return W<AnimatorController>("with Entry transitions", Entered).From(Played);
        foreach (BlendTreeType kind in Enum.GetValues(typeof(BlendTreeType)))
        {
            yield return W<BlendTree>(kind.ToString(), o =>
            {
                var tree = new BlendTree { name = "Blend", blendType = kind, blendParameter = "speed", blendParameterY = "side", useAutomaticThresholds = false };
                AssetDatabase.AddObjectToAsset(tree, Plays(o, tree));
                tree.children = new[] { Child(Of("Slides"), 0), Child(Of("Lifts"), 1), Child(Of("Grabs"), 2) };
            }).From(o => State(o).motion, 1);
        }
        ChildMotion Child(Motion motion, float at) => new ChildMotion { motion = motion, threshold = at, position = new Vector2(at, 1), timeScale = 1, directBlendParameter = "speed" };
        yield return W<AnimatorController>("two layers", o =>
        {
            Plays(o, Of("Slides"));
            Second(o, l => { l.defaultWeight = 0.5f; l.avatarMask = Arm("Rig"); l.stateMachine.AddState("C").motion = Of("Lifts"); });
        }).From(Played, 3);
        yield return W<AnimatorController>("a synced layer", o =>
        {
            Plays(o, Of("Slides"));
            Second(o, l => { l.defaultWeight = 0.5f; l.syncedLayerIndex = 0; l.SetOverrideMotion(State(o), Of("Lifts")); l.SetOverrideBehaviours(State(o), new StateMachineBehaviour[] { Behaviour(Played(o)) }); });
        }).From(Played, 3);
        yield return W<AnimatorOverrideController>("over another", o =>
        {
            var over = new AnimatorOverrideController(Plays(o, Of("Slides")));
            over["Slides"] = Of("Lifts");
            o.GetComponent<Animator>().runtimeAnimatorController = Own(over, "overrideController");
        }).From(o => o.GetComponent<Animator>().runtimeAnimatorController, 1);
        yield return W<AvatarMask>("of a rig", o => { Plays(o, Of("Slides")); Second(o, l => { l.avatarMask = Arm("Rig"); l.stateMachine.AddState("C").motion = Of("Lifts"); }); }).From(o => Played(o).layers[1].avatarMask, 1);
        yield return W<AvatarMask>("of a person", o => { Plays(o, Of("Walks"), null, "Person"); Second(o, l => { l.avatarMask = Arm("Person"); l.stateMachine.AddState("C").motion = Of("Walks"); }); }).From(o => Played(o).layers[1].avatarMask, 13);
        AnimationClip Told(AnimationClip clip)
        {
            AnimationUtility.SetAnimationEvents(clip, new[] { new AnimationEvent { time = 0.5f, functionName = "Step" } });
            return clip;
        }
        yield return W<AnimationClip>("a rig's", o => Plays(o, Told(Clip(making, ("Arm", "m_LocalPosition.x", Line(0, 1)))))).From(o => State(o).motion, 1);
        yield return W<AnimationClip>("a person's", o => Plays(o, Told(Walks(making)), null, "Person")).From(o => State(o).motion, 1);
        foreach (var original in new[] { true, false })
        {
            yield return W<AnimationClip>(original ? "a person's that goes round" : "a person's that goes round, by its own root", o => Plays(o, With(Walks(making), s =>
            {
                s.loopTime = s.loopBlend = true;
                s.keepOriginalOrientation = s.keepOriginalPositionXZ = s.keepOriginalPositionY = original;
                s.loopBlendOrientation = s.loopBlendPositionXZ = s.loopBlendPositionY = !original;
            }), null, "Person")).From(o => State(o).motion, 1);
        }
        yield return W<AnimationClip>("added to another", o =>
        {
            Plays(o, Of("Slides"));
            Second(o, l =>
            {
                l.blendingMode = AnimatorLayerBlendingMode.Additive;
                l.stateMachine.AddState("C").motion = With(Clip(making, ("Arm", "m_LocalPosition.x", Line(0, 1))), s =>
                {
                    s.hasAdditiveReferencePose = true;
                    s.additiveReferencePoseClip = Of("Lifts");
                    s.additiveReferencePoseTime = 0.5f;
                });
            });
        }).From(o => Machine(o, 1).states[0].state.motion, 1);
    }

    static StateMachineBehaviour Behaviour(Object of)
    {
        var made = ScriptableObject.CreateInstance<SettingsBehaviour>();
        AssetDatabase.AddObjectToAsset(made, of);
        return made;
    }

    static List<Way> Ways()
    {
        var ways = new List<Way>();
        ways.AddRange(Animated());
        ways.AddRange(Colliders<BoxCollider>());
        ways.AddRange(Colliders<SphereCollider>());
        ways.AddRange(Colliders<CapsuleCollider>(c => c.height = 3));
        ways.Add(W<MeshCollider>("static", o => On<MeshCollider>(o, c => c.sharedMesh = Cube)));
        ways.Add(W<MeshCollider>("on a body", o => { On<MeshCollider>(o, c => { c.sharedMesh = Cube; c.convex = true; }); On<Rigidbody>(o); }));
        ways.Add(W<TerrainCollider>("static", o => On<TerrainCollider>(o, c => c.terrainData = Asset<TerrainData>("Ground.asset"))));
        ways.Add(W<TerrainCollider>("with trees", o => On<TerrainCollider>(o, c => c.terrainData = Asset<TerrainData>("Wood.asset"))));
        ways.Add(W<CharacterController>("alone", o => On<CharacterController>(o)));
        ways.Add(W<Transform>("a crate", o => On<BoxCollider>(o)));
        ways.Add(W<Transform>("a crate on another", o => { On<BoxCollider>(o); On<BoxCollider>(Under(o, "Crate", Vector3.up)); }).From(o => o.transform.Find("Crate")));
        ways.Add(W<GameObject>("a crate", o => On<BoxCollider>(o)).From(o => o));
#if UNITY_6000_0_OR_NEWER
        ways.Add(W<PhysicsMaterial>("on a crate", o => On<BoxCollider>(o, c => c.sharedMaterial = Own(new PhysicsMaterial("Own"), "physicMaterial"))).From(o => o.GetComponent<Collider>().sharedMaterial));
#else
        ways.Add(W<PhysicMaterial>("on a crate", o => On<BoxCollider>(o, c => c.sharedMaterial = Own(new PhysicMaterial("Own"), "physicMaterial"))).From(o => o.GetComponent<Collider>().sharedMaterial));
#endif
        ways.Add(W<PhysicsMaterial2D>("on a crate", o => On<BoxCollider2D>(o, c => c.sharedMaterial = Own(new PhysicsMaterial2D("Own"), "physicsMaterial2D"))).From(o => o.GetComponent<Collider2D>().sharedMaterial));
        ways.Add(W<PurrCar>("a car", o => { Car(o); PurrBodies.MakeSimulated(o); On<PurrCar>(o); }));
        ways.Add(W<PurrCharacterController>("a character", o => On<PurrCharacterController>(o)));
        ways.Add(W<PurrCharacterController>("beside Unity's", o => { On<CharacterController>(o); On<PurrCharacterController>(o); }));
        ways.Add(W<PurrCharacterController2D>("a character", o => { On<CapsuleCollider2D>(o, c => c.size = new Vector2(1, 2)); On<PurrRigidbody2D>(o, b => b.bodyType = RigidbodyType2D.Kinematic); On<PurrCharacterController2D>(o); }));
        ways.Add(W<PurrNavMeshAgent>("an agent", o => On<PurrNavMeshAgent>(o)));
        ways.Add(W<NavMeshObstacle>("in the way", o => On<NavMeshObstacle>(o)));
        ways.Add(W<NavMeshObstacle>("carving", o => On<NavMeshObstacle>(o, c => c.carving = true)));
        ways.Add(W<Unity.AI.Navigation.NavMeshLink>("a link", o => On<Unity.AI.Navigation.NavMeshLink>(o)));
        ways.Add(W<Unity.AI.Navigation.NavMeshLink>("a dear link", o => On<Unity.AI.Navigation.NavMeshLink>(o, l => l.costModifier = 3)));
#if UNITY_6000_0_OR_NEWER
        ways.Add(W<Unity.AI.Navigation.NavMeshLink>("a link between two", o => On<Unity.AI.Navigation.NavMeshLink>(o, l => { l.startTransform = Under(o, "From", Vector3.left).transform; l.endTransform = Under(o, "To", Vector3.right * 3).transform; })));
#endif
        ways.Add(W<Rigidbody>("dynamic", o => { On<BoxCollider>(o); On<Rigidbody>(o); }));
        ways.Add(W<Rigidbody>("kinematic", o => { On<BoxCollider>(o); On<Rigidbody>(o, b => b.isKinematic = true); }));
        ways.Add(W<Rigidbody>("own mass", o => { On<BoxCollider>(o); On<Rigidbody>(o, b => { b.centerOfMass = Vector3.up; b.inertiaTensor = Vector3.one; }); }));
        ways.Add(W<WheelCollider>("on a car", Car));
        ways.AddRange(Joints<HingeJoint>("free"));
        ways.AddRange(Joints<HingeJoint>("limits", j => { j.useLimits = true; j.limits = new JointLimits { min = -30, max = 45 }; }));
        ways.AddRange(Joints<HingeJoint>("motor", j => { j.useMotor = true; j.motor = new JointMotor { force = 10, targetVelocity = 90 }; }));
        ways.AddRange(Joints<HingeJoint>("spring", j => { j.useSpring = true; j.spring = new JointSpring { spring = 10, damper = 1, targetPosition = 20 }; }));
        ways.AddRange(Joints<FixedJoint>("weld"));
        ways.AddRange(Joints<FixedJoint>("breaks", j => { j.breakForce = 100; j.breakTorque = 100; }));
        ways.AddRange(Joints<SpringJoint>("spring", j => j.maxDistance = 1));
        ways.AddRange(Joints<CharacterJoint>("limb"));
        ways.AddRange(Joints<ConfigurableJoint>("weld", j => Motions(j, ConfigurableJointMotion.Locked, ConfigurableJointMotion.Locked, ConfigurableJointMotion.Locked)));
        ways.AddRange(Joints<ConfigurableJoint>("hinge", j => Motions(j, ConfigurableJointMotion.Locked, ConfigurableJointMotion.Limited, ConfigurableJointMotion.Locked)));
        ways.AddRange(Joints<ConfigurableJoint>("ball", j => Motions(j, ConfigurableJointMotion.Locked, ConfigurableJointMotion.Limited, ConfigurableJointMotion.Limited)));
        ways.AddRange(Joints<ConfigurableJoint>("slider", j => Motions(j, ConfigurableJointMotion.Limited, ConfigurableJointMotion.Locked, ConfigurableJointMotion.Locked)));
        var drive = new JointDrive { positionSpring = 10, positionDamper = 1, maximumForce = 50 };
        ways.AddRange(Joints<ConfigurableJoint>("driven hinge", j => { Motions(j, ConfigurableJointMotion.Locked, ConfigurableJointMotion.Limited, ConfigurableJointMotion.Locked); j.angularXDrive = drive; j.targetAngularVelocity = Vector3.right; }));
        ways.AddRange(Joints<ConfigurableJoint>("driven ball", j => { Motions(j, ConfigurableJointMotion.Locked, ConfigurableJointMotion.Free, ConfigurableJointMotion.Free); j.rotationDriveMode = RotationDriveMode.Slerp; j.slerpDrive = drive; j.angularXDrive = j.angularYZDrive = drive; }));
        ways.AddRange(Joints<ConfigurableJoint>("driven slider", j => { Motions(j, ConfigurableJointMotion.Limited, ConfigurableJointMotion.Locked, ConfigurableJointMotion.Locked); j.xDrive = drive; j.targetVelocity = Vector3.right; }));
        ways.AddRange(Joints<ConfigurableJoint>("driven slider along y", j => { Motions(j, ConfigurableJointMotion.Locked, ConfigurableJointMotion.Locked, ConfigurableJointMotion.Locked); j.yMotion = ConfigurableJointMotion.Limited; j.yDrive = drive; }));
        ways.AddRange(Joints<ConfigurableJoint>("driven slider along z", j => { Motions(j, ConfigurableJointMotion.Locked, ConfigurableJointMotion.Locked, ConfigurableJointMotion.Locked); j.zMotion = ConfigurableJointMotion.Limited; j.zDrive = drive; }));
        ways.AddRange(Joints<ConfigurableJoint>("ball driven by X and YZ", j => { Motions(j, ConfigurableJointMotion.Locked, ConfigurableJointMotion.Free, ConfigurableJointMotion.Free); j.angularXDrive = j.angularYZDrive = drive; }));
        ways.AddRange(Joints<ConfigurableJoint>("turned", j => { Motions(j, ConfigurableJointMotion.Locked, ConfigurableJointMotion.Limited, ConfigurableJointMotion.Locked); j.transform.rotation = Quaternion.Euler(10, 20, 30); j.axis = Vector3.up; j.secondaryAxis = Vector3.right; }));

        ways.AddRange(Colliders2D<BoxCollider2D>(c => c.size = new Vector2(2, 1)));
        ways.AddRange(Colliders2D<CircleCollider2D>());
        ways.AddRange(Colliders2D<CapsuleCollider2D>(c => c.size = new Vector2(1, 2)));
        ways.AddRange(Colliders2D<PolygonCollider2D>());
        ways.AddRange(Colliders2D<EdgeCollider2D>());
        ways.Add(W<Rigidbody2D>("dynamic", o => { On<BoxCollider2D>(o, c => c.size = new Vector2(2, 1)); On<Rigidbody2D>(o); }));
        ways.Add(W<Rigidbody2D>("kinematic", o => { On<BoxCollider2D>(o); On<Rigidbody2D>(o, b => b.bodyType = RigidbodyType2D.Kinematic); }));
        ways.Add(W<Rigidbody2D>("auto mass", o => { On<BoxCollider2D>(o); On<Rigidbody2D>(o, b => b.useAutoMass = true); }));
        ways.Add(W<PlatformEffector2D>("one-way", o => { On<BoxCollider2D>(o, c => c.usedByEffector = true); On<PlatformEffector2D>(o); }));
        ways.Add(W<PlatformEffector2D>("one-way for some", o => { On<BoxCollider2D>(o, c => c.usedByEffector = true); On<PlatformEffector2D>(o, p => p.colliderMask = 1); }));
        ways.AddRange(Joints2D<HingeJoint2D>("free"));
        ways.AddRange(Joints2D<HingeJoint2D>("limits", j => { j.useLimits = true; j.limits = new JointAngleLimits2D { min = -30, max = 45 }; }));
        ways.AddRange(Joints2D<HingeJoint2D>("motor", j => { j.useMotor = true; j.motor = new JointMotor2D { motorSpeed = 90, maxMotorTorque = 10 }; }));
        ways.AddRange(Joints2D<FixedJoint2D>("weld"));
        ways.AddRange(Joints2D<FixedJoint2D>("soft", j => j.frequency = 2));
        ways.AddRange(Joints2D<DistanceJoint2D>("rod", j => { j.autoConfigureDistance = false; j.distance = 3; }));
        ways.AddRange(Joints2D<SpringJoint2D>("spring", j => { j.autoConfigureDistance = false; j.distance = 3; }));
        ways.AddRange(Joints2D<SliderJoint2D>("free", j => { j.autoConfigureAngle = false; j.angle = 30; }));
        ways.AddRange(Joints2D<SliderJoint2D>("limits", j => { j.useLimits = true; j.limits = new JointTranslationLimits2D { min = -1, max = 2 }; }));
        ways.AddRange(Joints2D<SliderJoint2D>("motor", j => { j.useMotor = true; j.motor = new JointMotor2D { motorSpeed = 2, maxMotorTorque = 10 }; }));
        ways.AddRange(Joints2D<WheelJoint2D>("free"));
        ways.AddRange(Joints2D<WheelJoint2D>("motor", j => { j.useMotor = true; j.motor = new JointMotor2D { motorSpeed = 90, maxMotorTorque = 10 }; }));
        ways.AddRange(Joints2D<FrictionJoint2D>("friction", j => { j.maxForce = 5; j.maxTorque = 5; }));
        ways.Add(W<TilemapCollider2D>("static", o => Map(o)));
        ways.Add(W<TilemapCollider2D>("one-way", o => { On<PlatformEffector2D>(Map(o)); On<TilemapCollider2D>(o.transform.Find("Tiles").gameObject, c => c.usedByEffector = true); }));
        ways.Add(W<TilemapCollider2D>("auto mass", o => On<Rigidbody2D>(Map(o), b => b.useAutoMass = true)));
        ways.Add(W<Tilemap>("static", o => Map(o)));
        ways.Add(W<Grid>("static", o => Map(o)));
        foreach (var kind in new[] { CompositeCollider2D.GeometryType.Polygons, CompositeCollider2D.GeometryType.Outlines })
        {
            void Whole(GameObject o)
            {
                var map = Map(o);
                On<Rigidbody2D>(map, b => b.bodyType = RigidbodyType2D.Static);
                On<CompositeCollider2D>(map, c => c.geometryType = kind);
                Merged(map);
            }
            ways.Add(W<CompositeCollider2D>(kind.ToString(), Whole));
            ways.Add(W<CompositeCollider2D>(kind + ", one-way", o => { Whole(o); On<PlatformEffector2D>(o.transform.Find("Tiles").gameObject); On<CompositeCollider2D>(o.transform.Find("Tiles").gameObject, c => c.usedByEffector = true); }));
            ways.Add(W<CompositeCollider2D>(kind + ", auto mass", o => { Whole(o); On<Rigidbody2D>(o.transform.Find("Tiles").gameObject, b => { b.bodyType = RigidbodyType2D.Dynamic; b.useAutoMass = true; }); }));
            ways.Add(W<TilemapCollider2D>("merged, " + kind, Whole));
        }
        return ways;
    }

    static void Motions(ConfigurableJoint j, ConfigurableJointMotion x, ConfigurableJointMotion turnX, ConfigurableJointMotion turn)
    {
        j.xMotion = x;
        j.yMotion = j.zMotion = ConfigurableJointMotion.Locked;
        j.angularXMotion = turnX;
        j.angularYMotion = j.angularZMotion = turn;
        j.linearLimit = new SoftJointLimit { limit = 1 };
        j.lowAngularXLimit = new SoftJointLimit { limit = -30 };
        j.highAngularXLimit = new SoftJointLimit { limit = 40 };
        j.angularYLimit = j.angularZLimit = new SoftJointLimit { limit = 25 };
    }

    // What Unity keeps of every component, which is no setting
    static readonly HashSet<string> notSettings = new HashSet<string>
    {
        "m_ObjectHideFlags", "m_CorrespondingSourceObject", "m_PrefabInstance", "m_PrefabAsset", "m_GameObject", "m_EditorHideFlags",
        "m_Script", "m_Name", "m_EditorClassIdentifier", "m_CorrespondingSourceObjectOwner", "serializedVersion", "m_Father", "m_Children", "m_RootOrder",
        "m_Component",
        // What a clip moves, which Unity plays for the match to have
        "m_RotationCurves", "m_CompressedRotationCurves", "m_EulerCurves", "m_PositionCurves", "m_ScaleCurves", "m_FloatCurves", "m_PPtrCurves", "m_DiscreteCurves",
        "m_EditorCurves", "m_EulerEditorCurves", "m_ClipBindingConstant",
    };

    static Type Twin(Type of) => of.Namespace == "UnityEngine" ? Type.GetType($"PurrNet.Cheetah.Purr{of.Name}, PurrNet.Cheetah.Api") : null;

    // The values a component saves, each by its path. What's in an array is one value with it, but for the first `deep` of it
    static List<(string path, string shown, bool visible)> Saved(Object of, int deep = 0)
    {
        var serialized = new SerializedObject(of);
        var visible = new HashSet<string>();
        var p = serialized.GetIterator();
        for (var enter = true; p.NextVisible(enter); enter = true) visible.Add(p.propertyPath);
        var all = new List<(string, string, bool)>();
        p = serialized.GetIterator();
        for (var enter = true; p.Next(enter);)
        {
            enter = false;
            if (notSettings.Contains(p.propertyPath)) continue;
            if (p.propertyType == SerializedPropertyType.ArraySize) continue;
            var at = Regex.Match(p.propertyPath, @"\.data\[(\d+)\]$");
            if (at.Success && int.Parse(at.Groups[1].Value) >= System.Math.Max(1, deep)) continue;
            if (p.propertyType == SerializedPropertyType.Generic && (!p.isArray || deep > 0 && p.arraySize > 0)) enter = true;
            else all.Add((p.propertyPath, p.displayName, visible.Contains(p.propertyPath)));
        }
        return all;
    }

    // Other values for a setting, each as what sets it
    static IEnumerable<(string value, Action<SerializedProperty> set)> Others(SerializedProperty p)
    {
        // (Unity crashes on a layer with no machine, or one synced to one that isn't there)
        if (p.name == "m_StateMachine" && p.serializedObject.targetObject is AnimatorController) yield break;
        if (p.name == "m_SyncedLayerIndex")
        {
            if (p.propertyPath.Contains("data[1]")) yield return ("the other", q => q.intValue = -1 - q.intValue);
            yield break;
        }
        switch (p.propertyType)
        {
            case SerializedPropertyType.Boolean:
                var on = p.boolValue;
                yield return ((!on).ToString(), q => q.boolValue = !on);
                break;
            case SerializedPropertyType.Enum:
                var now = p.enumValueIndex;
                for (var i = 0; i < p.enumDisplayNames.Length && i < 8; i++)
                {
                    var index = i;
                    if (index != now) yield return (p.enumDisplayNames[index], q => q.enumValueIndex = index);
                }
                break;
            case SerializedPropertyType.Integer:
            case SerializedPropertyType.LayerMask:
                var whole = p.intValue;
                foreach (var other in new[] { 0, 1, 2, 8 })
                    if (other != whole) yield return (other.ToString(), q => q.intValue = other);
                break;
            case SerializedPropertyType.Float:
                var number = p.floatValue;
                foreach (var other in p.name == "m_SampleRate" ? new[] { 120f } : new[] { 0f, 0.3f, 1.5f })
                    if (other != number) yield return (other.ToString(System.Globalization.CultureInfo.InvariantCulture), q => q.floatValue = other);
                break;
            case SerializedPropertyType.Vector2:
                var flat = p.vector2Value;
                yield return ("moved", q => q.vector2Value = flat + new Vector2(0.5f, 0.25f));
                break;
            case SerializedPropertyType.Vector3:
                var solid = p.vector3Value;
                yield return ("moved", q => q.vector3Value = solid + new Vector3(0.5f, 0.25f, 0.125f));
                break;
            case SerializedPropertyType.Vector2Int:
                var flatInt = p.vector2IntValue;
                yield return ("moved", q => q.vector2IntValue = flatInt + new Vector2Int(1, 2));
                break;
            case SerializedPropertyType.Vector3Int:
                var solidInt = p.vector3IntValue;
                yield return ("moved", q => q.vector3IntValue = solidInt + new Vector3Int(1, 2, 0));
                break;
            case SerializedPropertyType.Quaternion:
                yield return ("turned", q => q.quaternionValue = Quaternion.Euler(0, 0, 30));
                break;
            case SerializedPropertyType.Color:
                yield return ("red", q => q.colorValue = Color.red);
                break;
            case SerializedPropertyType.String when Animates(p.serializedObject.targetObject):
                foreach (var name in new[] { "side", "many" })
                    if (name != p.stringValue) yield return (name, q => q.stringValue = name);
                break;
            case SerializedPropertyType.Generic when p.isArray && p.arraySize == 0 && p.name == "m_StateMachineBehaviours":
                yield return ("one", q =>
                {
                    q.arraySize = 1;
                    q.GetArrayElementAtIndex(0).objectReferenceValue = Behaviour(q.serializedObject.targetObject);
                });
                break;
            case SerializedPropertyType.Generic when p.isArray && p.arraySize > 0:
                var first = p.GetArrayElementAtIndex(0);
                while (first.isArray && first.arraySize > 0) first = first.GetArrayElementAtIndex(0);
                if (first.propertyType != SerializedPropertyType.Vector2) break;
                var at = first.propertyPath;
                var point = first.vector2Value;
                yield return ("moved", q => q.serializedObject.FindProperty(at).vector2Value = point + new Vector2(-0.5f, 0.25f));
                break;
            case SerializedPropertyType.ObjectReference:
                var had = p.objectReferenceValue;
                if (had != null) yield return ("None", q => q.objectReferenceValue = null);
                var other2 = p.type.Contains("PhysicsMaterial2D") ? Asset<Object>("Ice.physicsMaterial2D")
                           : p.type.Contains("Physic") && p.type.Contains("Material") ? Asset<Object>("Ice.physicMaterial")
                           : p.type.Contains("$Mesh>") || p.name == "objectReferenceParameter" ? Resources.GetBuiltinResource<Mesh>("Sphere.fbx")
                           : null;
                if (other2 != null) yield return (other2.name, q => q.objectReferenceValue = other2);
                if (p.name == "m_DefaultState") yield return ("B", q => q.objectReferenceValue = ((AnimatorStateMachine)q.serializedObject.targetObject).states[1].state);
                break;
        }
    }

    static bool Animates(Object o) => o is AnimatorState || o is AnimatorTransitionBase || o is AnimatorStateMachine || o is BlendTree || o is AnimatorController || o is AnimationClip || o is AvatarMask;

    static void MakeSimulated(GameObject o)
    {
        PurrBodies.MakeSimulated(o);
        foreach (var animator in o.GetComponentsInChildren<Animator>(true)) PurrAnimatorMenu.MakeSimulated(animator, false);
    }

    // The object as the match has it, saved: Unity's body, joints and animator are made the package's, as Make Simulated does
    static string Save(Way way, string file, string path, Action<SerializedProperty> set, List<string> said)
    {
        var o = new GameObject("Thing");
        making = file;
        void Heard(string text, string trace, LogType type)
        {
            if (type != LogType.Log && text.StartsWith("Purr:")) said.Add(text);
        }
        void Change()
        {
            if (path == null) return;
            var serialized = new SerializedObject(way.In(o));
            set(serialized.FindProperty(path));
            serialized.ApplyModifiedPropertiesWithoutUndo();
        }
        Application.logMessageReceived += Heard;
        try
        {
            way.make(o);
            if (!way.made) Change();
            MakeSimulated(o);
            if (way.made) Change();
            PrefabUtility.SaveAsPrefabAsset(o, $"{Folder}/{file}.prefab");
        }
        finally
        {
            Application.logMessageReceived -= Heard;
            Object.DestroyImmediate(o);
        }
        return file;
    }

    [Serializable]
    sealed class Said
    {
        public string @event = "", severity = "", file = "", text = "";
    }

    // purr's bake of the project beside this one: what it said, each with its file
    static List<Said> Bake(string project)
    {
        var start = new ProcessStartInfo
        {
            FileName = PurrSettings.Find(out _),
            Arguments = "unity Assets -o Library/Out --assets Assets --messages json --declarations",
            WorkingDirectory = project,
            UseShellExecute = false,
            CreateNoWindow = true,
            RedirectStandardOutput = true,
            RedirectStandardError = true,
        };
        using (var purr = new Process { StartInfo = start })
        {
            var errors = new StringBuilder();
            purr.ErrorDataReceived += (_, e) => { lock (errors) errors.AppendLine(e.Data); };
            purr.Start();
            purr.BeginErrorReadLine();
            var text = purr.StandardOutput.ReadToEnd();
            purr.WaitForExit();
            var all = (text + "\n" + errors).Split('\n').Where(l => l.StartsWith("{\"event\":\"message\"")).Select(JsonUtility.FromJson<Said>).ToList();
            if (purr.ExitCode != 0 && !all.Any(s => s.severity == "error")) Assert.Fail("purr bakes the objects:\n" + text + errors);
            return all;
        }
    }

    static void CopyFolder(string from, string to)
    {
        Directory.CreateDirectory(to);
        foreach (var file in Directory.GetFiles(from)) File.Copy(file, Path.Combine(to, Path.GetFileName(file)), true);
        foreach (var folder in Directory.GetDirectories(from)) CopyFolder(folder, Path.Combine(to, Path.GetFileName(folder)));
    }

    // What purr wrote of an object, without the names and numbers that are the file's own
    static string Written(string file)
    {
        var path = Path.Combine(Mini, $"Library/Out/prefabs/{Folder}/{file}.prefab.tprefab");
        if (!File.Exists(path)) return "not in the match";
        var text = File.ReadAllText(path);
        text = Regex.Replace(text, @"^\[Numbered\(.*?\)\]$", "", RegexOptions.Multiline | RegexOptions.Singleline);
        text = Regex.Replace(text, @"asset = \d+", "asset");
        text = Regex.Replace(text, @"\b[0-9a-f]{32}_-?\d+", m => Exported(m.Value));
        text = Regex.Replace(text, @"Animator\.Controller\.(K_\w+)", m => animated.TryGetValue(m.Groups[1].Value, out var row) ? row : "(no export)");
        return text.Replace(file, "Thing");
    }

    // What purr wrote of each controller and clip, by its name there: a clip's without that name, as its samples are
    static readonly Dictionary<string, string> animated = new Dictionary<string, string>();

    static void ReadAnimated()
    {
        animated.Clear();
        var text = File.ReadAllText(Directory.GetFiles(Path.Combine(Mini, "Library/Out"), "UnityAnimators.purr", SearchOption.AllDirectories).Single());
        var rows = Regex.Matches(text, @"^data Animator\.\w+ (\w+)\s*\{.*?^\}", RegexOptions.Multiline | RegexOptions.Singleline).Cast<System.Text.RegularExpressions.Match>().ToDictionary(m => m.Groups[1].Value, m => m.Value);
        foreach (var clip in rows.Where(r => r.Key.StartsWith("C_")))
        {
            var name = clip.Key.Substring(2);
            animated[clip.Key] = Regex.Replace(clip.Value.Replace(name, ""), @"\bhash = -?\d+", "hash") + Hash128.Compute(File.ReadAllBytes(Path.Combine(Mini, $"Library/Purr/animators/{name}.clip")));
        }
        foreach (var controller in rows.Where(r => r.Key.StartsWith("K_")))
            animated[controller.Key] = Regex.Replace(controller.Value.Replace(controller.Key, ""), @"\bC_\w+", m => animated[m.Value]);
    }

    static string Exported(string name)
    {
        var file = Directory.GetFiles(Path.Combine(Mini, "Library/Purr/meshes"), name + ".*").FirstOrDefault(f => !f.EndsWith(".txt"));
        return file == null ? "(no export)" : Hash128.Compute(File.ReadAllBytes(file)).ToString();
    }

    [OneTimeSetUp]
    public void EachIsBaked()
    {
        LogAssert.ignoreFailingMessages = true; // Unity's own, of a value it can't have beside the others (a trigger of a mesh)
        AssetDatabase.CreateFolder("Assets", "Settings");
        var tile = ScriptableObject.CreateInstance<Tile>();
        tile.sprite = AssetDatabase.GetBuiltinExtraResource<Sprite>("UI/Skin/UISprite.psd");
        tile.colliderType = Tile.ColliderType.Grid;
        AssetDatabase.CreateAsset(tile, Folder + "/Floor.asset");
        tile = ScriptableObject.CreateInstance<Tile>();
        tile.sprite = AssetDatabase.GetBuiltinExtraResource<Sprite>("UI/Skin/UISprite.psd");
        tile.colliderType = Tile.ColliderType.Sprite;
        AssetDatabase.CreateAsset(tile, Folder + "/Rock.asset");
        AssetDatabase.CreateAsset(new TerrainData { heightmapResolution = 33 }, Folder + "/Ground.asset");
        var tree = new GameObject("Tree", typeof(CapsuleCollider), typeof(MeshFilter), typeof(MeshRenderer));
        tree.GetComponent<MeshFilter>().sharedMesh = Cube;
        var wood = new TerrainData { heightmapResolution = 33 };
        AssetDatabase.CreateAsset(wood, Folder + "/Wood.asset");
        wood.treePrototypes = new[] { new TreePrototype { prefab = PrefabUtility.SaveAsPrefabAsset(tree, Folder + "/Tree.prefab") } };
        wood.RefreshPrototypes();
        wood.SetTreeInstances(new[] { new TreeInstance { position = new Vector3(0.5f, 0, 0.5f), widthScale = 1, heightScale = 1, color = Color.white, lightmapColor = Color.white } }, false);
        Object.DestroyImmediate(tree);
#if UNITY_6000_0_OR_NEWER
        AssetDatabase.CreateAsset(new PhysicsMaterial("Ice") { dynamicFriction = 0.1f }, Folder + "/Ice.physicMaterial");
#else
        AssetDatabase.CreateAsset(new PhysicMaterial("Ice") { dynamicFriction = 0.1f }, Folder + "/Ice.physicMaterial");
#endif
        AssetDatabase.CreateAsset(new PhysicsMaterial2D("Ice") { friction = 0.1f }, Folder + "/Ice.physicsMaterial2D");
        Rigs();
        EditorSceneManager.NewScene(NewSceneSetup.EmptyScene, NewSceneMode.Single);

        cases.Clear();
        var ways = Ways();
        // The package's own settings beside Unity's, on what Make Simulated made of one
        ways.AddRange(ways.Where(w => w.asked == null && Twin(w.of) != null).Select(w => new Way { name = w.name, of = Twin(w.of), make = w.make, made = true }).ToList());
        AssetDatabase.StartAssetEditing(); // An import of each object takes longer than all else, and few need one
        try
        {
            Make(ways, false);
        }
        finally
        {
            if (Directory.Exists(Mini)) Directory.Delete(Mini, true);
            Directory.CreateDirectory(Path.Combine(Mini, Folder));
            foreach (var file in Directory.GetFiles(Folder, "Way*.prefab"))
            {
                File.Move(file, Path.Combine(Mini, file));
                File.WriteAllText(Path.Combine(Mini, file + ".meta"), $"fileFormatVersion: 2\nguid: {Hash128.Compute(file)}\n");
                if (File.Exists(file + ".meta")) File.Delete(file + ".meta");
            }
            AssetDatabase.StopAssetEditing();
        }
        Make(ways, true);
        AssetDatabase.SaveAssets();

        // The project as it is with its code as purr has it, which walks its NavMeshes, and code that asks the physics
        CopyFolder("Assets", Path.Combine(Mini, "Assets"));
        CopyFolder("ProjectSettings", Path.Combine(Mini, "ProjectSettings"));
        CopyFolder("Library/Purr/csharp", Path.Combine(Mini, "Library/Purr/csharp"));
        File.WriteAllText(Path.Combine(Mini, "Library/Purr/csharp/Asks.purr"), "// UnityQueryFilter( UnityQueryFilter2D(\n");
        // What purr refuses is said, and the others are baked without it
        var refused = new List<Said>();
        List<Said> BakeTheOthers()
        {
            for (var tries = 0;; tries++)
            {
                var all = Bake(Mini);
                var errors = all.Where(s => s.severity == "error").ToList();
                if (errors.Count == 0) return all;
                Assert.Less(tries, 3, "purr bakes the others:\n" + string.Join("\n", errors.Select(s => s.file + ": " + s.text)));
                refused.AddRange(errors);
                foreach (var name in errors.Select(s => Path.GetFileNameWithoutExtension(s.file)).Distinct()) File.Delete(Path.Combine(Mini, $"{Folder}/{name}.prefab"));
            }
        }
        BakeTheOthers();
        // What the editor exports of them (meshes, terrains, tiles, animators), then the bake with those. It says itself what an
        // event of a clip has that isn't carried, as it's the one to see it
        const string exports = "Library/Purr/meshes";
        void Heard(string text, string trace, LogType type)
        {
            var of = Regex.Match(text, @"\bWay\d+(Case\d+)?\b");
            if (type != LogType.Log && text.StartsWith("purr:") && of.Success) cases.FirstOrDefault(c => c.file == of.Value)?.said.Add(text.Replace(of.Value, "Thing"));
        }
        Directory.CreateDirectory(exports);
        var wanted = File.Exists(exports + "/wanted.txt") ? File.ReadAllText(exports + "/wanted.txt") : null;
        File.Copy(Path.Combine(Mini, "Library/Out/meshes/wanted.txt"), exports + "/wanted.txt", true);
        Application.logMessageReceived += Heard;
        PurrMeshes.Export();
        Application.logMessageReceived -= Heard;
        CopyFolder(exports, Path.Combine(Mini, exports));
        CopyFolder("Library/Purr/animators", Path.Combine(Mini, "Library/Purr/animators"));
        if (wanted != null) File.WriteAllText(exports + "/wanted.txt", wanted);
        var others = BakeTheOthers();
        var said = refused.Concat(others).GroupBy(s => Path.GetFileNameWithoutExtension(s.file)).ToDictionary(g => g.Key, g => g.Select(s => s.text).ToList());
        ReadAnimated();
        foreach (var one in cases)
        {
            if (one.file == null) continue;
            one.text = Written(one.file);
            if (said.TryGetValue(one.file, out var heard)) one.said.AddRange(heard.Select(h => h.Replace(one.file, "Thing")));
        }
    }

    // The objects of the ways that are exported, or of those that aren't: each unchanged, and with each of its values changed
    static void Make(List<Way> ways, bool exported)
    {
        for (var i = 0; i < ways.Count; i++)
        {
            var way = ways[i];
            if (way.Exported != exported) continue;
            var plain = new Case { way = way };
            plain.file = Save(way, $"Way{i}", null, null, plain.said);
            cases.Add(plain);
            var o = new GameObject("Asked");
            making = "Asked";
            way.make(o);
            var known = new HashSet<string>();
            if (way.made)
            {
                var unitys = ways.First(w => !w.made && w.make == way.make);
                foreach (var (path, _, _) in Saved(unitys.In(o))) known.Add(path);
                MakeSimulated(o);
            }
            var of = way.In(o);
            if (of == null && way.made) // Make Simulated leaves Unity's own where it is
            {
                cases.Remove(plain);
                Object.DestroyImmediate(o);
                continue;
            }
            var serialized = new SerializedObject(of);
            var n = 0;
            foreach (var (path, shown, visible) in Saved(of, way.deep))
            {
                if (known.Contains(path)) continue;
                var others = Others(serialized.FindProperty(path)).ToList();
                if (others.Count == 0) cases.Add(new Case { way = way, path = path, shown = shown, visible = visible, value = "untried: " + serialized.FindProperty(path).type });
                foreach (var (value, set) in others)
                {
                    var one = new Case { way = way, path = path, shown = shown, visible = visible, value = value };
                    one.file = Save(way, $"Way{i}Case{n++}", path, set, one.said);
                    cases.Add(one);
                }
            }
            Object.DestroyImmediate(o);
        }
    }

    // Every file purr wrote but the objects' numbers
    static string Whole(string project) => string.Join("\n", Directory.GetFiles(Path.Combine(project, "Library/Out"), "*.purr")
        .Concat(Directory.GetFiles(Path.Combine(project, "Library/Out/prefabs"), "*", SearchOption.AllDirectories)).OrderBy(f => f, StringComparer.Ordinal).Select(File.ReadAllText));

    // A setting of each in a list is one, but of a mask, whose list is a person's parts
    static string Setting(string path) => path.StartsWith("m_Mask.") ? path : Regex.Replace(path, @"data\[\d+\]", "data[0]");

    [Test]
    public void EachOfAnObjectCountsOrIsSaid()
    {
        var wrong = new List<string>();
        foreach (var setting in cases.Where(c => c.path != null).GroupBy(c => (c.way.of, Setting(c.path))))
        {
            var (of, path) = setting.Key;
            // A list that's empty in one way is asked of where another has something in it
            if (setting.All(c => c.file == null) && cases.Any(c => c.path != null && c.way.of == of && Setting(c.path).StartsWith(path + ".Array.data[0]"))) continue;
            bool Counts(Case one)
            {
                var plain = cases.First(c => c.way == one.way);
                return one.file != null && (one.text != plain.text || !one.said.OrderBy(s => s).SequenceEqual(plain.said.OrderBy(s => s)));
            }
            var counts = setting.FirstOrDefault(Counts);
            if (Needless(of, path)) { if (counts != null) wrong.Add($"{counts} counts, so it mustn't be listed:\n{counts.text}\n{string.Join("\n", counts.said)}"); }
            else if (counts == null) wrong.Add($"{of.Name}'s {setting.First().shown} ({path}) " + (setting.All(c => c.file == null) ? setting.First().value : "does nothing in the match, and nobody is told"));
        }
        Assert.IsEmpty(string.Join("\n", wrong));
        Assert.Greater(cases.Count, 1000, "objects made");
    }

    [Test]
    [Timeout(600000)] // A bake for each setting: two minutes, and twice that on a slow machine
    public void EachOfTheProjectCountsOrIsSaid()
    {
        LogAssert.ignoreFailingMessages = true; // Unity's own, of a value it doesn't take
        // The same project with one object of each way
        var small = Path.Combine(PurrSettings.ProjectFolder, "Temp/Settings1");
        if (Directory.Exists(small)) Directory.Delete(small, true);
        CopyFolder(Path.Combine(Mini, "Assets"), Path.Combine(small, "Assets"));
        CopyFolder(Path.Combine(Mini, "Library/Purr"), Path.Combine(small, "Library/Purr"));
        CopyFolder("ProjectSettings", Path.Combine(small, "ProjectSettings"));
        foreach (var file in Directory.GetFiles(Path.Combine(small, Folder), "Way*Case*")) File.Delete(file);
        // What's asked of settings that matter to some code alone
        File.WriteAllText(Path.Combine(small, "Library/Purr/csharp/Asks.purr"), "// UnityQueryFilter( UnityQueryFilter2D( _OnTriggerStay( _OnCollisionEnter( _OnCollisionExit2D(\n");

        var files = new[] { "DynamicsManager", "Physics2DSettings", "TimeManager", "TagManager", "NavMeshAreas" };
        var assets = files.Select(f => AssetDatabase.LoadAllAssetsAtPath($"ProjectSettings/{f}.asset")[0]).ToList();
        var all = files.SelectMany((f, i) => Saved(assets[i], 1).Select(s => (file: f, asset: assets[i], s.path, s.shown))).ToList();
        // purr's bake of the project with these changed: what it said, and all it made
        (List<string> said, string text) With(IEnumerable<(Object asset, string path, Action<SerializedProperty> set)> changes)
        {
            var were = assets.Select(a => EditorJsonUtility.ToJson(a)).ToList();
            try
            {
                foreach (var of in changes.GroupBy(c => c.asset))
                {
                    var serialized = new SerializedObject(of.Key);
                    foreach (var (_, path, set) in of) set(serialized.FindProperty(path));
                    serialized.ApplyModifiedPropertiesWithoutUndo();
                }
                AssetDatabase.SaveAssets();
                foreach (var f in files) File.Copy($"ProjectSettings/{f}.asset", Path.Combine(small, $"ProjectSettings/{f}.asset"), true);
            }
            finally
            {
                for (var i = 0; i < assets.Count; i++)
                {
                    EditorJsonUtility.FromJsonOverwrite(were[i], assets[i]);
                    EditorUtility.SetDirty(assets[i]);
                }
                AssetDatabase.SaveAssets();
            }
            return (Bake(small).Select(s => s.text).ToList(), Whole(small));
        }
        List<(string value, Action<SerializedProperty> set)> Values((string file, Object asset, string path, string shown) s) => Others(new SerializedObject(s.asset).FindProperty(s.path)).ToList();
        bool Same((List<string> said, string text) one, (List<string> said, string text) other) => one.text == other.text && one.said.SequenceEqual(other.said);

        var wrong = new List<string>();
        var plain = With(new (Object, string, Action<SerializedProperty>)[0]);
        Assert.IsEmpty(string.Join("\n", plain.said.Where(s => s.Contains("Project Settings > Physics"))), "what Unity makes a project with is said");
        // Those that are listed, all at once, and one by one where that isn't nothing
        var listed = all.Where(s => Needless(s.file, s.path) && Values(s).Count > 0).ToList();
        if (!Same(plain, With(listed.Select(s => (s.asset, s.path, Values(s)[0].set)))))
            foreach (var s in listed)
                if (!Same(plain, With(new[] { (s.asset, s.path, Values(s)[0].set) }))) wrong.Add($"{s.file}'s {s.shown} ({s.path}) counts, so it mustn't be listed");
        // The others all at once, as purr says all that a file has in one, and by itself each that it didn't name there
        var others = all.Where(s => !Needless(s.file, s.path)).ToList();
        var saidOfAll = With(others.Where(s => Values(s).Count > 0).Select(s => (s.asset, s.path, Values(s)[0].set))).said;
        bool Named((string file, Object asset, string path, string shown) s) => saidOfAll.Any(t => Regex.IsMatch(t, $@"^Project Settings > Physics{(s.file == "Physics2DSettings" ? " 2D" : "")} has (.+, |.+ and )?{Regex.Escape(s.shown)}(,| and| changed)"));
        foreach (var s in others)
        {
            if (Named(s)) continue;
            if (!Values(s).Any(v => !Same(plain, With(new[] { (s.asset, s.path, v.set) })))) wrong.Add($"{s.file}'s {s.shown} ({s.path}) does nothing in the match, and nobody is told");
        }
        Assert.IsEmpty(string.Join("\n", wrong));
    }

    // Make Simulated says what it leaves behind once for all alike, and with a name to find one by
    [Test]
    public void WhatABodyLeavesBehindIsSaidOnce()
    {
        var said = new List<string>();
        void Heard(string text, string trace, LogType type) { if (type == LogType.Warning) said.Add(text); }
        var all = new GameObject("All");
        foreach (var i in Enumerable.Range(1, 40))
        {
            var crate = Under(all, "Crate" + i, Vector3.right * i * 2);
            On<BoxCollider>(crate);
            On<Rigidbody>(crate, b => b.excludeLayers = 1 << 4);
        }
        On<Rigidbody>(Under(all, "Plain", Vector3.up * 5));
        On<Rigidbody>(Under(all, "Both", Vector3.up * 9), b => { b.includeLayers = 2; b.excludeLayers = 1; });
        Application.logMessageReceived += Heard;
        try { PurrBodies.MakeSimulated(all); }
        finally
        {
            Application.logMessageReceived -= Heard;
            Object.DestroyImmediate(all);
        }
        CollectionAssert.AreEquivalent(new[]
        {
            "Purr: Crate1's Rigidbody and 39 more had Exclude Layers set, which the match has no equal of. Use the Layer Collision Matrix (Project Settings > Physics) instead.",
            "Purr: Both's Rigidbody had Include Layers and Exclude Layers set, which the match has no equal of. Use the Layer Collision Matrix (Project Settings > Physics) instead.",
        }, said);
    }

    [OneTimeTearDown]
    public void TheFolderGoes()
    {
        EditorSceneManager.NewScene(NewSceneSetup.EmptyScene, NewSceneMode.Single);
        AssetDatabase.DeleteAsset(Folder);
    }
}
