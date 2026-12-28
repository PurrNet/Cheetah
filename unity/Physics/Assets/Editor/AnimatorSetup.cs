using PurrNet.Cheetah;
using UnityEditor;
using UnityEditor.Animations;
using UnityEditor.SceneManagement;
using UnityEngine;

namespace Yard.Editor
{
    // How the Animator scene was made, through Unity's own API: a fighter played by the
    // match's animator, PurrAnimator, from the editor's export of its controller to what the scene shows.
    //
    // A model of three Transforms, FighterModel (Fighter, Hips a meter up, Hips/Hand half a meter along x), saved as a
    // prefab with its generic avatar in it, which the editor samples the clips on. A controller, Fighter: a Float Speed
    // and a Trigger Punch; Move, a 1D tree of Idle at 0 and Walk at 1 on Speed, and Jab, which Punch takes Move to and
    // whose exit time takes it back. Idle raises the hand a meter in a second, round and round; Walk moves the model a
    // meter forward in a second, round and round, which is root motion; Jab puts the hand out from half a meter to a
    // meter in half a second, with an event at its half whose Function is HitboxOn, the game's IEvent struct
    // (Assets/Game/Boxer.cs), its Float 0.25 and its String "Hand".
    //
    // The Fighter prefab: the model's Transforms, a PurrAnimator of the controller on the model's avatar with Apply Root
    // Motion on, a kinematic PurrRigidbody, a BoxCollider on the hand's bone 0.2 across, and the game's Boxer. The
    // scene has an instance of it at the origin, and a Dancer 5 meters along x, the same with no body and no collider,
    // which root motion moves by its Transform, and the Brawler 5 meters along -x, an instance of an FBX written here
    // (Brawler.fbx) and never unpacked, to which the scene adds a PurrAnimator playing the model's own take. And the
    // Planter 5 meters along z, a leg for IK: a model of its own (PlanterModel: Planter, Hips a meter up, and a thigh, a
    // shin and a foot under it, the knee a little forward), its generic avatar, and a controller, Planter, of one state
    // with no clip, which plays the leg's rest; with the game's Planter (Assets/Game/Planter.cs), whose [View] plants its
    // foot. The Hooker 5 meters along -z, the fighter again on a kinematic body with a Convex MeshCollider, a cube 0.2
    // across (Knuckle.asset), on its hand's bone, and the game's Hooker, whose rays look for it. And the Gazer 5 meters
    // along x and z, a humanoid of its own (GazerModel: Hips, legs, spine, chest, neck, head and arms, at no turn), its
    // human avatar, and a controller, Gazer, that plays its rest; with the game's Gazer (Assets/Game/Gazer.cs), whose
    // [View] has its head look. Setup.Make makes it after the Bodies scene, so `run.mjs --setup` makes it: copy
    // Assets/Animator, Assets/Prefabs/Fighter.prefab, Assets/Scenes/Animator.unity and their .meta back. Not in Build
    // Settings: its tests open it by its path (Assets/Tests/Play/AnimatorPlayTests.cs).
    public static class AnimatorSetup
    {
        const string Folder = "Assets/Animator";
        const string ModelPath = Folder + "/FighterModel.prefab";
        const string ControllerPath = Folder + "/Fighter.controller";
        const string PrefabPath = "Assets/Prefabs/Fighter.prefab";
        const string ScenePath = "Assets/Scenes/Animator.unity";

        public static void Make()
        {
            System.IO.Directory.CreateDirectory("Assets/Scenes"); // (PurrNet.Cheetah has a Directory of its own)
            System.IO.Directory.CreateDirectory("Assets/Prefabs");
            AssetDatabase.DeleteAsset(Folder);
            AssetDatabase.CreateFolder("Assets", "Animator");
            AssetDatabase.Refresh();

            // The model and its avatar
            var model = Skeleton("Fighter");
            var avatar = AvatarBuilder.BuildGenericAvatar(model, "Hips");
            avatar.name = "FighterAvatar";
            var modelAsset = PrefabUtility.SaveAsPrefabAsset(model, ModelPath);
            Object.DestroyImmediate(model);
            AssetDatabase.AddObjectToAsset(avatar, modelAsset);
            AssetDatabase.SaveAssets();
            AssetDatabase.ImportAsset(ModelPath);
            avatar = AssetDatabase.LoadAssetAtPath<Avatar>(ModelPath);

            // The clips
            var idle = Clip("Idle", true, 1, "Hips/Hand", new Vector3(0.5f, 0, 0), new Vector3(0.5f, 1, 0));
            var walk = Clip("Walk", true, 1, "", Vector3.zero, new Vector3(0, 0, 1));
            var jab = Clip("Jab", false, 0.5f, "Hips/Hand", new Vector3(0.5f, 0, 0), new Vector3(1, 0, 0));
            AnimationUtility.SetAnimationEvents(jab, new[] { new AnimationEvent { time = 0.25f, functionName = "HitboxOn", floatParameter = 0.25f, stringParameter = "Hand" } });
            AssetDatabase.SaveAssets();

            // The controller
            var controller = AnimatorController.CreateAnimatorControllerAtPath(ControllerPath);
            controller.AddParameter("Speed", AnimatorControllerParameterType.Float);
            controller.AddParameter("Punch", AnimatorControllerParameterType.Trigger);
            var root = controller.layers[0].stateMachine;
            var move = controller.CreateBlendTreeInController("Move", out var tree, 0);
            tree.blendType = BlendTreeType.Simple1D;
            tree.blendParameter = "Speed";
            tree.useAutomaticThresholds = false;
            tree.AddChild(idle, 0);
            tree.AddChild(walk, 1);
            var jabState = root.AddState("Jab");
            jabState.motion = jab;
            root.defaultState = move;
            var punch = move.AddTransition(jabState);
            punch.AddCondition(AnimatorConditionMode.If, 0, "Punch");
            punch.hasExitTime = false;
            punch.duration = 0;
            var back = jabState.AddTransition(move);
            back.hasExitTime = true;
            back.exitTime = 1;
            back.duration = 0.1f;
            EditorUtility.SetDirty(controller);
            AssetDatabase.SaveAssets();

            // The fighter's prefab
            var fighter = Skeleton("Fighter");
            Animated(fighter, controller, avatar);
            var body = fighter.AddComponent<PurrRigidbody>();
            body.isKinematic = true;
            fighter.transform.Find("Hips/Hand").gameObject.AddComponent<BoxCollider>().size = new Vector3(0.2f, 0.2f, 0.2f);
            fighter.AddComponent<Boxer>().arm.hand = fighter.transform.Find("Hips/Hand");
            PrefabUtility.SaveAsPrefabAsset(fighter, PrefabPath);
            Object.DestroyImmediate(fighter);

            var scene = EditorSceneManager.NewScene(NewSceneSetup.EmptyScene, NewSceneMode.Single);
            PrefabUtility.InstantiatePrefab(AssetDatabase.LoadAssetAtPath<GameObject>(PrefabPath), scene);
            var dancer = Skeleton("Dancer");
            dancer.transform.localPosition = new Vector3(5, 0, 0);
            Animated(dancer, controller, avatar);
            dancer.AddComponent<Boxer>();

            // An imported model, Brawler.fbx, whose instance is never unpacked: the scene adds a PurrAnimator and the
            // game's Boxer to the instance's root, 5 meters along -x, and its controller, Brawler, plays the model's own
            // clip
            var brawler = Model();
            var instance = (GameObject)PrefabUtility.InstantiatePrefab(brawler.model, scene);
            instance.transform.localPosition = new Vector3(-5, 0, 0);
            var steps = AnimatorController.CreateAnimatorControllerAtPath(Folder + "/Brawler.controller");
            // Boxer's parameters and the state it names, Jab, which nothing here goes to: Step is its first state
            steps.AddParameter("Speed", AnimatorControllerParameterType.Float);
            steps.AddParameter("Punch", AnimatorControllerParameterType.Trigger);
            steps.layers[0].stateMachine.AddState("Step").motion = brawler.clip;
            steps.layers[0].stateMachine.AddState("Jab").motion = jab;
            EditorUtility.SetDirty(steps);
            AssetDatabase.SaveAssets();
            Animated(instance, steps, brawler.avatar);
            instance.AddComponent<Boxer>();

            // The leg, its avatar, and a controller that plays its rest
            var legModel = Leg("Planter");
            var legAvatar = AvatarBuilder.BuildGenericAvatar(legModel, "Hips");
            legAvatar.name = "PlanterAvatar";
            var legAsset = PrefabUtility.SaveAsPrefabAsset(legModel, LegPath);
            Object.DestroyImmediate(legModel);
            AssetDatabase.AddObjectToAsset(legAvatar, legAsset);
            AssetDatabase.SaveAssets();
            AssetDatabase.ImportAsset(LegPath);
            legAvatar = AssetDatabase.LoadAssetAtPath<Avatar>(LegPath);
            var stand = AnimatorController.CreateAnimatorControllerAtPath(Folder + "/Planter.controller");
            stand.layers[0].stateMachine.AddState("Stand");
            EditorUtility.SetDirty(stand);
            AssetDatabase.SaveAssets();
            var planter = Leg("Planter");
            planter.transform.localPosition = new Vector3(0, 0, 5);
            Animated(planter, stand, legAvatar);
            planter.GetComponent<PurrAnimator>().applyRootMotion = false;
            planter.AddComponent<Planter>();

            // The hooker: the fighter's Transforms, controller and avatar on a kinematic body, its hand a Convex
            // MeshCollider of a cube 0.2 across (Knuckle.asset) that follows the hand's bone
            var knuckle = Object.Instantiate(PrimitiveMesh(PrimitiveType.Cube));
            var corners = knuckle.vertices;
            for (var i = 0; i < corners.Length; i++) corners[i] *= 0.2f;
            knuckle.vertices = corners;
            knuckle.RecalculateBounds();
            knuckle.name = "Knuckle";
            AssetDatabase.CreateAsset(knuckle, Folder + "/Knuckle.asset");
            var hooker = Skeleton("Hooker");
            hooker.transform.localPosition = new Vector3(0, 0, -5);
            Animated(hooker, controller, avatar);
            hooker.AddComponent<PurrRigidbody>().isKinematic = true;
            var hull = hooker.transform.Find("Hips/Hand").gameObject.AddComponent<MeshCollider>();
            hull.convex = true;
            hull.sharedMesh = knuckle;
            hooker.AddComponent<Hooker>();

            // The gazer: a humanoid of its own (GazerModel), its avatar, and a controller that plays its rest
            var bodyModel = Humanoid("Gazer");
            var bodyAvatar = AvatarBuilder.BuildHumanAvatar(bodyModel, Described(bodyModel));
            if (!bodyAvatar.isValid || !bodyAvatar.isHuman) throw new System.InvalidOperationException("GazerModel's avatar isn't a valid humanoid");
            bodyAvatar.name = "GazerAvatar";
            var bodyAsset = PrefabUtility.SaveAsPrefabAsset(bodyModel, GazerPath);
            Object.DestroyImmediate(bodyModel);
            AssetDatabase.AddObjectToAsset(bodyAvatar, bodyAsset);
            AssetDatabase.SaveAssets();
            AssetDatabase.ImportAsset(GazerPath);
            bodyAvatar = AssetDatabase.LoadAssetAtPath<Avatar>(GazerPath);
            var still = AnimatorController.CreateAnimatorControllerAtPath(Folder + "/Gazer.controller");
            still.layers[0].stateMachine.AddState("Stand");
            EditorUtility.SetDirty(still);
            AssetDatabase.SaveAssets();
            var gazer = Humanoid("Gazer");
            gazer.transform.localPosition = new Vector3(5, 0, 5);
            Animated(gazer, still, bodyAvatar);
            gazer.GetComponent<PurrAnimator>().applyRootMotion = false;
            gazer.AddComponent<Gazer>();

            EditorSceneManager.SaveScene(scene, ScenePath);
            AssetDatabase.SaveAssets();
        }

        const string BrawlerPath = Folder + "/Brawler.fbx";
        const string LegPath = Folder + "/PlanterModel.prefab";
        const string GazerPath = Folder + "/GazerModel.prefab";

        // A humanoid's Transforms, facing +z with its left along -x, each at no turn: the object, Hips a meter up, legs
        // 0.1 to each side of it down to the feet, and a spine, chest, neck and head up to 1.6 m, the arms out along x
        // from the chest
        static GameObject Humanoid(string name)
        {
            var o = new GameObject(name);
            Transform Bone(string bone, Transform parent, float x, float y)
            {
                var t = new GameObject(bone).transform;
                t.SetParent(parent, false);
                t.localPosition = new Vector3(x, y, 0);
                return t;
            }
            var hips = Bone("Hips", o.transform, 0, 1);
            foreach (var (side, x) in new[] { ("Left", -1f), ("Right", 1f) })
                Bone(side + "Foot", Bone(side + "LowerLeg", Bone(side + "UpperLeg", hips, 0.1f * x, 0), 0, -0.45f), 0, -0.45f);
            var chest = Bone("Chest", Bone("Spine", hips, 0, 0.15f), 0, 0.15f);
            Bone("Head", Bone("Neck", chest, 0, 0.2f), 0, 0.1f);
            foreach (var (side, x) in new[] { ("Left", -1f), ("Right", 1f) })
                Bone(side + "Hand", Bone(side + "LowerArm", Bone(side + "UpperArm", chest, 0.2f * x, 0.15f), 0.3f * x, 0), 0.25f * x, 0);
            return o;
        }

        // The humanoid's description: each bone its HumanBodyBones of the same name, and every Transform's rest
        static HumanDescription Described(GameObject model)
        {
            var human = new System.Collections.Generic.List<HumanBone>();
            var skeleton = new System.Collections.Generic.List<SkeletonBone>();
            foreach (var t in model.GetComponentsInChildren<Transform>())
            {
                skeleton.Add(new SkeletonBone { name = t.name, position = t.localPosition, rotation = t.localRotation, scale = t.localScale });
                if (t != model.transform && System.Enum.TryParse(t.name, out HumanBodyBones which))
                    human.Add(new HumanBone { boneName = t.name, humanName = HumanTrait.BoneName[(int)which], limit = new HumanLimit { useDefaultValues = true } });
            }
            return new HumanDescription
            {
                human = human.ToArray(), skeleton = skeleton.ToArray(), upperArmTwist = 0.5f, lowerArmTwist = 0.5f,
                upperLegTwist = 0.5f, lowerLegTwist = 0.5f, armStretch = 0.05f, legStretch = 0.05f, feetSpacing = 0,
            };
        }

        static Mesh PrimitiveMesh(PrimitiveType type)
        {
            var made = GameObject.CreatePrimitive(type);
            var mesh = made.GetComponent<MeshFilter>().sharedMesh;
            Object.DestroyImmediate(made);
            return mesh;
        }

        // A leg's Transforms: the object, Hips a meter up, Hips/Thigh 0.1 along x, and the shin and the foot each 0.45
        // under the last, the knee 0.05 forward of the line from the hip to the foot (which has it bend that way)
        static GameObject Leg(string name)
        {
            var o = new GameObject(name);
            var hips = new GameObject("Hips").transform;
            hips.SetParent(o.transform, false);
            hips.localPosition = new Vector3(0, 1, 0);
            var thigh = new GameObject("Thigh").transform;
            thigh.SetParent(hips, false);
            thigh.localPosition = new Vector3(0.1f, 0, 0);
            var shin = new GameObject("Shin").transform;
            shin.SetParent(thigh, false);
            shin.localPosition = new Vector3(0, -0.45f, 0.05f);
            var foot = new GameObject("Foot").transform;
            foot.SetParent(shin, false);
            foot.localPosition = new Vector3(0, -0.45f, -0.05f);
            return o;
        }

        // An FBX of three nodes, Brawler, Brawler/Hips a meter up and Brawler/Hips/Hand half a meter along x, and one take,
        // Step, which moves Brawler a meter forward in a second; written as ASCII FBX 7.4, in meters, which Unity's FBX
        // importer reads as it reads a modeller's. Imported with a Generic rig, its avatar made from it, Step looping.
        // A take's animation of the model's root is what Unity's import makes its root motion of.
        static (GameObject model, Avatar avatar, AnimationClip clip) Model()
        {
            const long second = 46186158000; // FBX's time: ticks a second
            var fbx = new System.Text.StringBuilder();
            fbx.Append("; FBX 7.4.0 project file\n")
                .Append("FBXHeaderExtension:  {\n\tFBXHeaderVersion: 1003\n\tFBXVersion: 7400\n\tCreator: \"PurrNet Cheetah's physics project\"\n}\n")
                .Append("GlobalSettings:  {\n\tVersion: 1000\n\tProperties70:  {\n")
                .Append("\t\tP: \"UpAxis\", \"int\", \"Integer\", \"\",1\n\t\tP: \"UpAxisSign\", \"int\", \"Integer\", \"\",1\n")
                .Append("\t\tP: \"FrontAxis\", \"int\", \"Integer\", \"\",2\n\t\tP: \"FrontAxisSign\", \"int\", \"Integer\", \"\",1\n")
                .Append("\t\tP: \"CoordAxis\", \"int\", \"Integer\", \"\",0\n\t\tP: \"CoordAxisSign\", \"int\", \"Integer\", \"\",1\n")
                .Append("\t\tP: \"UnitScaleFactor\", \"double\", \"Number\", \"\",100\n\t\tP: \"OriginalUnitScaleFactor\", \"double\", \"Number\", \"\",100\n")
                .Append("\t\tP: \"TimeMode\", \"enum\", \"\", \"\",6\n")
                .Append("\t\tP: \"TimeSpanStart\", \"KTime\", \"Time\", \"\",0\n")
                .Append($"\t\tP: \"TimeSpanStop\", \"KTime\", \"Time\", \"\",{second}\n\t}}\n}}\n")
                .Append("Definitions:  {\n\tVersion: 100\n\tCount: 9\n\tObjectType: \"GlobalSettings\" {\n\t\tCount: 1\n\t}\n")
                .Append("\tObjectType: \"Model\" {\n\t\tCount: 3\n\t}\n\tObjectType: \"AnimationStack\" {\n\t\tCount: 1\n\t}\n")
                .Append("\tObjectType: \"AnimationLayer\" {\n\t\tCount: 1\n\t}\n\tObjectType: \"AnimationCurveNode\" {\n\t\tCount: 1\n\t}\n")
                .Append("\tObjectType: \"AnimationCurve\" {\n\t\tCount: 3\n\t}\n}\n")
                .Append("Objects:  {\n");
            void Node(long id, string name, float x, float y, float z) =>
                fbx.Append($"\tModel: {id}, \"Model::{name}\", \"Null\" {{\n\t\tVersion: 232\n\t\tProperties70:  {{\n")
                    .Append($"\t\t\tP: \"Lcl Translation\", \"Lcl Translation\", \"\", \"A\",{x},{y},{z}\n\t\t}}\n\t\tShading: Y\n\t\tCulling: \"CullingOff\"\n\t}}\n");
            Node(1000, "Brawler", 0, 0, 0);
            Node(1001, "Hips", 0, 1, 0);
            Node(1002, "Hand", -0.5f, 0, 0); // Unity's x is the FBX's turned around
            fbx.Append($"\tAnimationStack: 2000, \"AnimStack::Step\", \"\" {{\n\t\tProperties70:  {{\n")
                .Append($"\t\t\tP: \"LocalStop\", \"KTime\", \"Time\", \"\",{second}\n\t\t\tP: \"ReferenceStop\", \"KTime\", \"Time\", \"\",{second}\n\t\t}}\n\t}}\n")
                .Append("\tAnimationLayer: 2001, \"AnimLayer::BaseLayer\", \"\" {\n\t}\n")
                .Append("\tAnimationCurveNode: 2002, \"AnimCurveNode::T\", \"\" {\n\t\tProperties70:  {\n")
                .Append("\t\t\tP: \"d|X\", \"Number\", \"\", \"A\",0\n\t\t\tP: \"d|Y\", \"Number\", \"\", \"A\",0\n\t\t\tP: \"d|Z\", \"Number\", \"\", \"A\",0\n\t\t}\n\t}\n");
            void Curve(long id, float from, float to) =>
                fbx.Append($"\tAnimationCurve: {id}, \"AnimCurve::\", \"\" {{\n\t\tDefault: {from}\n\t\tKeyVer: 4009\n")
                    .Append($"\t\tKeyTime: *2 {{\n\t\t\ta: 0,{second}\n\t\t}}\n\t\tKeyValueFloat: *2 {{\n\t\t\ta: {from},{to}\n\t\t}}\n")
                    .Append("\t\tKeyAttrFlags: *1 {\n\t\t\ta: 4\n\t\t}\n\t\tKeyAttrDataFloat: *4 {\n\t\t\ta: 0,0,0,0\n\t\t}\n")
                    .Append("\t\tKeyAttrRefCount: *1 {\n\t\t\ta: 2\n\t\t}\n\t}\n");
            Curve(2003, 0, 0);
            Curve(2004, 0, 0);
            Curve(2005, 0, 1);
            fbx.Append("}\nConnections:  {\n\tC: \"OO\",1000,0\n\tC: \"OO\",1001,1000\n\tC: \"OO\",1002,1001\n")
                .Append("\tC: \"OO\",2001,2000\n\tC: \"OO\",2002,2001\n\tC: \"OP\",2002,1000, \"Lcl Translation\"\n")
                .Append("\tC: \"OP\",2003,2002, \"d|X\"\n\tC: \"OP\",2004,2002, \"d|Y\"\n\tC: \"OP\",2005,2002, \"d|Z\"\n}\n")
                .Append($"Takes:  {{\n\tCurrent: \"Step\"\n\tTake: \"Step\" {{\n\t\tFileName: \"Step.tak\"\n\t\tLocalTime: 0,{second}\n\t\tReferenceTime: 0,{second}\n\t}}\n}}\n");
            System.IO.File.WriteAllText(BrawlerPath, fbx.ToString());
            AssetDatabase.ImportAsset(BrawlerPath, ImportAssetOptions.ForceSynchronousImport);
            var importer = (ModelImporter)AssetImporter.GetAtPath(BrawlerPath);
            importer.animationType = ModelImporterAnimationType.Generic;
            importer.avatarSetup = ModelImporterAvatarSetup.CreateFromThisModel;
            importer.importAnimation = true;
            var clips = importer.defaultClipAnimations;
            foreach (var c in clips)
            {
                c.name = "Step";
                c.loopTime = true;
            }
            importer.clipAnimations = clips;
            importer.SaveAndReimport();
            AnimationClip clip = null;
            Avatar avatar = null;
            foreach (var o in AssetDatabase.LoadAllAssetsAtPath(BrawlerPath))
            {
                if (o is AnimationClip a && !a.name.StartsWith("__preview__")) clip = a;
                if (o is Avatar v) avatar = v;
            }
            Debug.Log($"[setup] Brawler.fbx: {clips.Length} clip(s), clip {(clip != null ? clip.name + " " + clip.length + " s" : "none")}, avatar {(avatar != null ? avatar.name : "none")}");
            return (AssetDatabase.LoadAssetAtPath<GameObject>(BrawlerPath), avatar, clip);
        }

        // The model's Transforms: the object, Hips a meter up, and Hips/Hand half a meter along x, turned 90 degrees
        // about z
        static GameObject Skeleton(string name)
        {
            var o = new GameObject(name);
            var hips = new GameObject("Hips").transform;
            hips.SetParent(o.transform, false);
            hips.localPosition = new Vector3(0, 1, 0);
            var hand = new GameObject("Hand").transform;
            hand.SetParent(hips, false);
            hand.localPosition = new Vector3(0.5f, 0, 0);
            hand.localRotation = Quaternion.Euler(0, 0, 90);
            return o;
        }

        static void Animated(GameObject o, RuntimeAnimatorController controller, Avatar avatar)
        {
            var animator = o.AddComponent<PurrAnimator>();
            animator.runtimeAnimatorController = controller;
            animator.avatar = avatar;
            animator.applyRootMotion = true;
        }

        // A clip of one Transform's position going from one place to another, its three curves as Unity's Animation
        // window writes them
        static AnimationClip Clip(string name, bool loop, float length, string path, Vector3 from, Vector3 to)
        {
            var clip = new AnimationClip { name = name, frameRate = 30 };
            for (var i = 0; i < 3; i++)
                AnimationUtility.SetEditorCurve(clip, EditorCurveBinding.FloatCurve(path, typeof(Transform), "m_LocalPosition." + "xyz"[i]), AnimationCurve.Linear(0, from[i], length, to[i]));
            var settings = AnimationUtility.GetAnimationClipSettings(clip);
            settings.loopTime = loop;
            AnimationUtility.SetAnimationClipSettings(clip, settings);
            AssetDatabase.CreateAsset(clip, $"{Folder}/{name}.anim");
            return clip;
        }
    }
}
