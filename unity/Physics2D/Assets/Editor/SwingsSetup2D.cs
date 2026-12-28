using PurrNet.Cheetah;
using UnityEditor;
using UnityEditor.Animations;
using UnityEditor.SceneManagement;
using UnityEngine;

namespace Yard2D.Editor
{
    // How the Swings2D scene was made, through Unity's own API: 2D colliders on the bones of figures a PurrAnimator plays.
    // A model of four Transforms, FigureModel (Figure, Hips a meter up, Hips/Arm, and Hips/Arm/Fist a meter along x),
    // saved with its generic avatar in it, and a controller, Figure, of one state, Swing, whose clip turns the arm about z
    // from 0 to 90 degrees in a second, round and round. Each figure has a BoxCollider2D 0.2 across on its fist and the
    // game's Swinger2D: the Boxer at x = 0 is a kinematic body, the Turned at 10 has no body and is flipped (a scale of -1
    // along x), and the Armed at 20 has its body on the fist itself. Setup.Make makes it, so `run.mjs --setup` does:
    // copy Assets/Swings, Assets/Scenes/Swings2D.unity and their .meta back. Not in Build Settings: its test opens it by its
    // path (Assets/Tests/Play/Swings2DTests.cs).
    public static class SwingsSetup2D
    {
        const string Folder = "Assets/Swings";
        const string ModelPath = Folder + "/FigureModel.prefab";
        const string ScenePath = "Assets/Scenes/Swings2D.unity";

        public static void Make()
        {
            System.IO.Directory.CreateDirectory("Assets/Scenes"); // (PurrNet.Cheetah has a Directory of its own)
            AssetDatabase.DeleteAsset(Folder);
            AssetDatabase.CreateFolder("Assets", "Swings");
            AssetDatabase.Refresh();

            var model = Figure("Figure");
            var avatar = AvatarBuilder.BuildGenericAvatar(model, "");
            avatar.name = "FigureAvatar";
            var saved = PrefabUtility.SaveAsPrefabAsset(model, ModelPath);
            Object.DestroyImmediate(model);
            AssetDatabase.AddObjectToAsset(avatar, saved);
            AssetDatabase.SaveAssets();
            AssetDatabase.ImportAsset(ModelPath);
            avatar = AssetDatabase.LoadAssetAtPath<Avatar>(ModelPath);

            var swing = new AnimationClip { name = "Swing", frameRate = 30 };
            for (var i = 0; i < 3; i++)
                AnimationUtility.SetEditorCurve(swing, EditorCurveBinding.FloatCurve("Hips/Arm", typeof(Transform), "localEulerAnglesRaw." + "xyz"[i]), AnimationCurve.Linear(0, 0, 1, i == 2 ? 90 : 0));
            var settings = AnimationUtility.GetAnimationClipSettings(swing);
            settings.loopTime = true;
            AnimationUtility.SetAnimationClipSettings(swing, settings);
            AssetDatabase.CreateAsset(swing, Folder + "/Swing.anim");
            var controller = AnimatorController.CreateAnimatorControllerAtPath(Folder + "/Figure.controller");
            controller.layers[0].stateMachine.AddState("Swing").motion = swing;
            EditorUtility.SetDirty(controller);
            AssetDatabase.SaveAssets();

            var scene = EditorSceneManager.NewScene(NewSceneSetup.EmptyScene, NewSceneMode.Single);
            foreach (var (name, x) in new[] { ("Boxer", 0f), ("Turned", 10f), ("Armed", 20f) })
            {
                var figure = Figure(name);
                figure.transform.localPosition = new Vector3(x, 0, 0);
                if (name == "Turned") figure.transform.localScale = new Vector3(-1, 1, 1);
                var animator = figure.AddComponent<PurrAnimator>();
                animator.runtimeAnimatorController = controller;
                animator.avatar = avatar;
                var arm = figure.transform.Find("Hips/Arm");
                var fist = arm.Find("Fist");
                fist.gameObject.AddComponent<BoxCollider2D>().size = new Vector2(0.2f, 0.2f);
                if (name != "Turned")
                    (name == "Boxer" ? figure : fist.gameObject).AddComponent<Rigidbody2D>().bodyType = RigidbodyType2D.Kinematic;
                var swinger = figure.AddComponent<Swinger2D>();
                swinger.arm = arm;
                swinger.fist = fist;
            }
            Setup.Simulated(scene);
            EditorSceneManager.SaveScene(scene, ScenePath);
            AssetDatabase.SaveAssets();
        }

        static GameObject Figure(string name)
        {
            var figure = new GameObject(name);
            var above = figure.transform;
            foreach (var (part, at) in new[] { ("Hips", Vector3.up), ("Arm", Vector3.zero), ("Fist", Vector3.right) })
            {
                var made = new GameObject(part).transform;
                made.SetParent(above, false);
                made.localPosition = at;
                above = made;
            }
            return figure;
        }
    }
}
