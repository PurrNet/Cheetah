using UnityEditor;
using UnityEditor.SceneManagement;
using UnityEngine;

namespace Identities.Editor
{
    // How the Curves scene was made: through Unity's own API, as WorkshopSetup.cs makes the Workshop, so every byte of it
    // is Unity's. Its one object is a Grader (Assets/Game/Grader.cs) whose curves have each kind of key Unity keeps:
    // tangents of their own, stepped (an infinite tangent), weighted on one side and on both; and each kind of end:
    // held, over the keys again, back and forth. Its gradients blend and step between three colors and three alphas.
    // Run again when Grader.cs changes what it holds, in a batch editor, and commit what it writes:
    //   Unity -batchmode -nographics -quit -projectPath <project> -executeMethod Identities.Editor.CurvesSetup.Make
    // The scene is not in Build Settings: its tests open it by its path (CurveTests.cs).
    public static class CurvesSetup
    {
        const string ScenePath = "Assets/Scenes/Curves.unity";

        public static void Make()
        {
            var scene = EditorSceneManager.NewScene(NewSceneSetup.EmptyScene, NewSceneMode.Single);
            var grader = new GameObject("Grader").AddComponent<Grader>();
            grader.smooth = Smooth();
            grader.smooth.preWrapMode = WrapMode.Clamp;
            grader.smooth.postWrapMode = WrapMode.Clamp;
            grader.stepped = new AnimationCurve(new Keyframe(0, 1, 0, float.PositiveInfinity),
                new Keyframe(1, 3, float.PositiveInfinity, float.PositiveInfinity), new Keyframe(2, 2, float.PositiveInfinity, 0));
            grader.weighted = new AnimationCurve(
                new Keyframe(0, 0, 0, 2, 0, 0.8f) { weightedMode = WeightedMode.Out },
                new Keyframe(1, 1, -1, 1, 0.2f, 0.6f) { weightedMode = WeightedMode.Both },
                new Keyframe(2, 0, 0, 0, 0.5f, 0) { weightedMode = WeightedMode.In });
            grader.looped = Smooth();
            grader.looped.preWrapMode = WrapMode.Loop;
            grader.looped.postWrapMode = WrapMode.Loop;
            grader.bounced = Smooth();
            grader.bounced.preWrapMode = WrapMode.PingPong;
            grader.bounced.postWrapMode = WrapMode.PingPong;
            grader.blended = Gradient(GradientMode.Blend);
            grader.steps = Gradient(GradientMode.Fixed);
            EditorSceneManager.SaveScene(scene, ScenePath);
            AssetDatabase.SaveAssets();
        }

        // Three keys, with tangents of their own, from 0 to 2
        static AnimationCurve Smooth()
        {
            return new AnimationCurve(new Keyframe(0, 0, 0, 1.5f), new Keyframe(0.75f, 2, -1, -1), new Keyframe(2, 1, 0.5f, 0));
        }

        // Red to green at 0.4 to blue; opaque to a quarter at 0.7 to opaque
        static Gradient Gradient(GradientMode mode)
        {
            var made = new Gradient { mode = mode };
            made.SetKeys(
                new[] { new GradientColorKey(Color.red, 0), new GradientColorKey(Color.green, 0.4f), new GradientColorKey(Color.blue, 1) },
                new[] { new GradientAlphaKey(1, 0), new GradientAlphaKey(0.25f, 0.7f), new GradientAlphaKey(1, 1) });
            return made;
        }
    }
}
