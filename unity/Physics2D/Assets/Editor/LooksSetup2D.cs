using System.Collections.Generic;
using System.Linq;
using PurrNet.Cheetah;
using UnityEditor;
using UnityEditor.Animations;
using UnityEditor.SceneManagement;
using UnityEngine;

namespace Yard2D.Editor
{
    // How the Looks2D scene was made, through Unity's own API: figures whose clips change what the match doesn't have, their
    // sprite, colour, a second sprite turned on and off, and a script's fields. Two controllers have the same states, one
    // with Write Defaults on (On) and one with it off (Off); Bare's moves a bone alone. Each figure is a PurrAnimator's, and
    // beside On and Off is a twin with Unity's own Animator and the same controller, which the test plays by hand
    // (Assets/Tests/Play/Looks2DTests.cs). Setup.Make makes it, so `run.mjs --setup` does: copy Assets/Looks,
    // Assets/Scenes/Looks2D.unity and their .meta back. Not in Build Settings.
    public static class LooksSetup2D
    {
        const string Folder = "Assets/Looks";
        const string ModelPath = Folder + "/PoserModel.prefab";

        static Sprite[] sprites;

        public static void Make()
        {
            System.IO.Directory.CreateDirectory("Assets/Scenes");
            AssetDatabase.DeleteAsset(Folder);
            AssetDatabase.CreateFolder("Assets", "Looks");
            sprites = Enumerable.Range(0, 4).Select(i =>
            {
                var texture = new Texture2D(4, 4) { name = "Look" + i };
                AssetDatabase.CreateAsset(texture, $"{Folder}/Look{i}.asset");
                var sprite = Sprite.Create(texture, new Rect(0, 0, 4, 4), new Vector2(0.5f, 0.5f), 4);
                sprite.name = "Look" + i;
                AssetDatabase.AddObjectToAsset(sprite, texture);
                return sprite;
            }).ToArray();

            var model = Figure("Poser");
            var avatar = AvatarBuilder.BuildGenericAvatar(model, "");
            avatar.name = "PoserAvatar";
            var saved = PrefabUtility.SaveAsPrefabAsset(model, ModelPath);
            Object.DestroyImmediate(model);
            AssetDatabase.AddObjectToAsset(avatar, saved);
            AssetDatabase.SaveAssets();
            AssetDatabase.ImportAsset(ModelPath);
            avatar = AssetDatabase.LoadAssetAtPath<Avatar>(ModelPath);

            var clips = new Dictionary<string, AnimationClip>
            {
                ["Rest"] = Clip("Rest", new[] { (0f, 0), (0.25f, 1), (0.5f, 0), (0.75f, 1) }, ("Art", typeof(SpriteRenderer), "m_Color.r", Line(0, 1))),
                ["Jab"] = Clip("Jab", new[] { (0f, 2), (0.5f, 3) }, ("Art", typeof(SpriteRenderer), "m_Color.g", Line(0.2f, 0.9f)),
                    ("Flash", typeof(GameObject), "m_IsActive", Steps((0, 0), (0.25f, 1), (0.75f, 0))), ("Art", typeof(Heat2D), "mood", Steps((0, 1), (0.1f, 2), (0.3f, 1)))),
                ["Glow"] = Clip("Glow", null, ("Art", typeof(Heat2D), "heat", Line(2, 10)), ("Art", typeof(Heat2D), "lit", Steps((0, 1), (0.5f, 0)))),
                ["Tint"] = Clip("Tint", null, ("Art", typeof(SpriteRenderer), "m_Color.b", Line(0, 0.5f)), ("Art", typeof(SpriteRenderer), "m_Color.g", Line(0.5f, 0))),
                ["Bare"] = Clip("Bare", null),
            };
            var on = Controller("On", clips, true);
            var off = Controller("Off", clips, false);
            var bare = AnimatorController.CreateAnimatorControllerAtPath(Folder + "/Bare.controller");
            bare.layers[0].stateMachine.AddState("Bare").motion = clips["Bare"];
            AssetDatabase.SaveAssets();

            var scene = EditorSceneManager.NewScene(NewSceneSetup.EmptyScene, NewSceneMode.Single);
            foreach (var (name, x, controller) in new[] { ("On", 0f, on), ("Off", 10f, off), ("Bare", 20f, bare) })
            {
                var figure = Figure(name);
                figure.transform.localPosition = new Vector3(x, 0, 0);
                var animator = figure.AddComponent<PurrAnimator>();
                animator.runtimeAnimatorController = controller;
                animator.avatar = avatar;
                figure.AddComponent<Poser2D>();
                if (name == "Bare") continue;
                var twin = Figure(name + "Twin");
                twin.transform.localPosition = new Vector3(x, 5, 0);
                twin.AddComponent<Animator>().runtimeAnimatorController = controller;
            }
            Setup.Simulated(scene);
            EditorSceneManager.SaveScene(scene, "Assets/Scenes/Looks2D.unity");
            AssetDatabase.SaveAssets();
        }

        static GameObject Figure(string name)
        {
            var figure = new GameObject(name);
            GameObject Child(string child, params System.Type[] parts)
            {
                var made = new GameObject(child, parts);
                made.transform.SetParent(figure.transform, false);
                return made;
            }
            Child("Art", typeof(SpriteRenderer), typeof(Heat2D)).GetComponent<SpriteRenderer>().sprite = sprites[3];
            var flash = Child("Flash", typeof(SpriteRenderer));
            flash.GetComponent<SpriteRenderer>().sprite = sprites[2];
            flash.SetActive(false);
            Child("Hips");
            return figure;
        }

        static AnimationCurve Line(float from, float to) => AnimationCurve.Linear(0, from, 1, to);

        static AnimationCurve Steps(params (float at, float value)[] keys) =>
            new AnimationCurve(keys.Append((1, keys[keys.Length - 1].value)).Select(k => new Keyframe(k.Item1, k.Item2, float.PositiveInfinity, float.PositiveInfinity)).ToArray());

        // Of an enum, whose numbers Unity 6 and before keep as the bits of a key's value
        static AnimationCurve Whole(AnimationCurve curve) =>
            new AnimationCurve(curve.keys.Select(k => new Keyframe(k.time, System.BitConverter.Int32BitsToSingle((int)k.value), float.PositiveInfinity, float.PositiveInfinity)).ToArray());

        // A second long, round and round, and every one moves the hips
        static AnimationClip Clip(string name, (float at, int sprite)[] swaps, params (string path, System.Type type, string property, AnimationCurve curve)[] curves)
        {
            var clip = new AnimationClip { name = name, frameRate = 60 };
            clip.SetCurve("Hips", typeof(Transform), "localPosition.y", AnimationCurve.Linear(0, 0, 1, 1));
            foreach (var (path, type, property, curve) in curves)
                AnimationUtility.SetEditorCurve(clip, property == "mood" ? EditorCurveBinding.DiscreteCurve(path, type, property) : EditorCurveBinding.FloatCurve(path, type, property), property == "mood" ? Whole(curve) : curve);
            if (swaps != null)
                AnimationUtility.SetObjectReferenceCurve(clip, EditorCurveBinding.PPtrCurve("Art", typeof(SpriteRenderer), "m_Sprite"),
                    swaps.Append((1f, swaps[swaps.Length - 1].sprite)).Select(s => new ObjectReferenceKeyframe { time = s.Item1, value = sprites[s.Item2] }).ToArray());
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
            foreach (var state in new[] { "Rest", "Jab", "Glow", "Still" }) State(controller.layers[0].stateMachine, state);
            controller.AddLayer("Over");
            foreach (var state in new[] { "None", "Tint" }) State(controller.layers[1].stateMachine, state);
            EditorUtility.SetDirty(controller);
            return controller;
        }
    }
}
