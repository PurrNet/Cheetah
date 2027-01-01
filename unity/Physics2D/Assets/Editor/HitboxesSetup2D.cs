using System.Collections.Generic;
using System.Linq;
using PurrNet.Cheetah;
using PurrNet.Cheetah.Unity;
using UnityEditor;
using UnityEditor.Animations;
using UnityEditor.SceneManagement;
using UnityEngine;

namespace Yard2D.Editor
{
    // How the Hitboxes2D scene was made, through Unity's own API: figures whose clips set what the match has of 2D colliders.
    // The Fist, a trigger on the Hips' bone, is off in the scene and turned on by object; the Foot's box is turned off and on
    // by its Enabled, sized and moved; and the Head's circle is sized and made a trigger. Two controllers have the same states,
    // one with Write Defaults on (On) and one with it off (Off). Each figure is a PurrAnimator's with the game's Hitter2D, and
    // beside each is a twin with Unity's own Animator, the same controller and UnityHitter2D, whose colliders UnityOnlyPhysics
    // keeps Unity's; the test plays it by hand (Assets/Tests/Play/Hitboxes2DTests.cs). A Dummy stands in each Fist. Keys are
    // between two ticks of the 40 a second, so each is in the same tick in both. Setup.Make makes it, so `run.mjs --setup`
    // does: copy Assets/Hitboxes, Assets/Scenes/Hitboxes2D.unity and their .meta back. Not in Build Settings.
    public static class HitboxesSetup2D
    {
        const string Folder = "Assets/Hitboxes";
        const string ModelPath = Folder + "/HitterModel2D.prefab";

        public static void Make()
        {
            System.IO.Directory.CreateDirectory("Assets/Scenes");
            AssetDatabase.DeleteAsset(Folder);
            AssetDatabase.CreateFolder("Assets", "Hitboxes");

            var model = Figure("Hitter2D");
            var avatar = AvatarBuilder.BuildGenericAvatar(model, "");
            avatar.name = "HitterAvatar";
            var saved = PrefabUtility.SaveAsPrefabAsset(model, ModelPath);
            Object.DestroyImmediate(model);
            AssetDatabase.AddObjectToAsset(avatar, saved);
            AssetDatabase.SaveAssets();
            AssetDatabase.ImportAsset(ModelPath);
            avatar = AssetDatabase.LoadAssetAtPath<Avatar>(ModelPath);

            const string fist = "Hips/Fist";
            var clips = new Dictionary<string, AnimationClip>
            {
                ["Rest"] = Clip("Rest"),
                ["Jab"] = Clip("Jab", (fist, typeof(GameObject), "m_IsActive", Steps((0, 0), (0.2125f, 1), (0.6125f, 0))), ("Foot", typeof(BoxCollider2D), "m_Enabled", Steps((0, 1), (0.3125f, 0), (0.5125f, 1))),
                    ("Foot", typeof(BoxCollider2D), "m_Size.x", Line(1, 3))),
                ["Kick"] = Clip("Kick", ("Head", typeof(CircleCollider2D), "m_Radius", Curve((0, 0.5f), (0.5f, 1.5f), (Length, 0.5f))), ("Head", typeof(CircleCollider2D), "m_IsTrigger", Steps((0, 0), (0.1625f, 1), (0.8125f, 0))),
                    ("Foot", typeof(BoxCollider2D), "m_Offset.y", Line(0, 0.4f))),
                ["Guard"] = Clip("Guard", ("Foot", typeof(BoxCollider2D), "m_Size.x", Line(2, 0.5f))),
            };
            var on = Controller("On", clips, true);
            var off = Controller("Off", clips, false);
            AssetDatabase.SaveAssets();

            var scene = EditorSceneManager.NewScene(NewSceneSetup.EmptyScene, NewSceneMode.Single);
            foreach (var (name, up, controller) in new[] { ("On", 0f, on), ("Off", 10f, off) })
            {
                var figure = Figure(name);
                figure.transform.localPosition = new Vector3(0, up, 0);
                var animator = figure.AddComponent<PurrAnimator>();
                animator.runtimeAnimatorController = controller;
                animator.avatar = avatar;
                var hitter = figure.AddComponent<Hitter2D>();
                var parts = Parts(figure);
                (hitter.fist, hitter.foot, hitter.head) = parts;
                parts.Item1.AddComponent<Fist2D>();
                var twin = Figure(name + "Twin");
                twin.transform.localPosition = new Vector3(0, up + 20, 0);
                twin.AddComponent<Animator>().runtimeAnimatorController = controller;
                var unitys = twin.AddComponent<UnityHitter2D>();
                (unitys.fist, unitys.foot, unitys.head) = Parts(twin);
                unitys.fist.AddComponent<UnityFist2D>();
                foreach (var collider in twin.GetComponentsInChildren<Collider2D>(true)) collider.gameObject.AddComponent<UnityOnlyPhysics>();
                foreach (var of in new[] { figure, twin })
                {
                    var dummy = new GameObject(of.name + "Dummy", typeof(CircleCollider2D), typeof(Rigidbody2D));
                    dummy.transform.localPosition = of.transform.localPosition + new Vector3(0, 2, 0);
                    dummy.GetComponent<CircleCollider2D>().radius = 0.1f;
                    dummy.GetComponent<Rigidbody2D>().bodyType = RigidbodyType2D.Kinematic;
                    if (of == twin) dummy.AddComponent<UnityOnlyPhysics>();
                }
            }
            Setup.Simulated(scene);
            EditorSceneManager.SaveScene(scene, "Assets/Scenes/Hitboxes2D.unity");
            AssetDatabase.SaveAssets();
        }

        static (GameObject, BoxCollider2D, CircleCollider2D) Parts(GameObject figure) =>
            (figure.transform.Find("Hips/Fist").gameObject, figure.transform.Find("Foot").GetComponent<BoxCollider2D>(), figure.transform.Find("Head").GetComponent<CircleCollider2D>());

        static GameObject Figure(string name)
        {
            var figure = new GameObject(name);
            GameObject Child(Transform on, string child, float up, params System.Type[] parts)
            {
                var made = new GameObject(child, parts);
                made.transform.SetParent(on, false);
                made.transform.localPosition = new Vector3(0, up, 0);
                return made;
            }
            var hips = Child(figure.transform, "Hips", 0);
            var fist = Child(hips.transform, "Fist", 2, typeof(BoxCollider2D));
            fist.GetComponent<BoxCollider2D>().isTrigger = true;
            fist.SetActive(false);
            Child(figure.transform, "Foot", 0, typeof(BoxCollider2D));
            Child(figure.transform, "Head", 5, typeof(CircleCollider2D));
            return figure;
        }

        const float Length = 1.01f;

        static AnimationCurve Line(float from, float to) => AnimationCurve.Linear(0, from, Length, to);

        static AnimationCurve Curve(params (float at, float value)[] keys) => new AnimationCurve(keys.Select(k => new Keyframe(k.at, k.value, 0, 0)).ToArray());

        static AnimationCurve Steps(params (float at, float value)[] keys) =>
            new AnimationCurve(keys.Append((Length, keys[keys.Length - 1].value)).Select(k => new Keyframe(k.Item1, k.Item2, float.PositiveInfinity, float.PositiveInfinity)).ToArray());

        // A little over a second long, so that no round of it ends on a tick, round and round, and every one moves the hips.
        static AnimationClip Clip(string name, params (string path, System.Type type, string property, AnimationCurve curve)[] curves)
        {
            var clip = new AnimationClip { name = name, frameRate = 60 };
            clip.SetCurve("Hips", typeof(Transform), "localPosition.x", Line(0, 0.3f));
            foreach (var (path, type, property, curve) in curves)
                AnimationUtility.SetEditorCurve(clip, EditorCurveBinding.FloatCurve(path, type, property), curve);
            var settings = AnimationUtility.GetAnimationClipSettings(clip);
            settings.loopTime = true;
            AnimationUtility.SetAnimationClipSettings(clip, settings);
            AssetDatabase.CreateAsset(clip, $"{Folder}/{name}.anim");
            return clip;
        }

        static AnimatorController Controller(string name, Dictionary<string, AnimationClip> clips, bool defaults)
        {
            var controller = AnimatorController.CreateAnimatorControllerAtPath($"{Folder}/{name}.controller");
            void State(AnimatorStateMachine machine, string state)
            {
                var made = machine.AddState(state);
                made.motion = clips.TryGetValue(state, out var clip) ? clip : null;
                made.writeDefaultValues = defaults;
            }
            foreach (var state in new[] { "Rest", "Jab", "Kick", "Still" }) State(controller.layers[0].stateMachine, state);
            controller.AddLayer("Over");
            foreach (var state in new[] { "None", "Guard" }) State(controller.layers[1].stateMachine, state);
            EditorUtility.SetDirty(controller);
            return controller;
        }
    }
}
