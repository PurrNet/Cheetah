using System;
using System.IO;
using UnityEditor;
using UnityEditor.SceneManagement;
using UnityEngine;

namespace Identities.Editor
{
    // How the Views scene was made: through Unity's own API, as BellsSetup.cs makes the Bells scene, so every byte of it
    // and of its .meta file is Unity's. A Knight and a Brawler (Assets/Game/Views), each with an Animator of the
    // controller Setup.Make makes (its "Hit" trigger, which nothing takes, stays set for a test to read) and an
    // AudioSource; the panel the Knight's [View] turns on and off, saved on; the screen the Brawler's confirmed View
    // opens, saved off; a Crate with the Model its [View] shakes, a child with nothing on it; and two Heralds. Run again
    // when Knight.cs, Brawler.cs, Crate.cs or Herald.cs change what they hold, in a batch editor, and commit what it
    // writes:
    //   Unity -batchmode -nographics -quit -projectPath <project> -executeMethod Identities.Editor.ViewsSetup.Make
    // The scene is not in Build Settings: its tests open it by its path (ViewsTests.cs).
    public static class ViewsSetup
    {
        const string ScenePath = "Assets/Scenes/Views.unity";
        const string ControllerPath = "Assets/Shown/Target.controller";

        public static void Make()
        {
            Directory.CreateDirectory("Assets/Scenes");
            AssetDatabase.Refresh();
            var controller = AssetDatabase.LoadAssetAtPath<RuntimeAnimatorController>(ControllerPath);
            if (controller == null) throw new InvalidOperationException($"{ControllerPath} isn't made: Identities.Editor.Setup.Make makes it");
            var scene = EditorSceneManager.NewScene(NewSceneSetup.EmptyScene, NewSceneMode.Single);

            var panel = new GameObject("GameOver");
            var knight = new GameObject("Knight").AddComponent<Views.Knight>();
            knight.animator = Animated(knight.gameObject, controller);
            knight.hitSound = Sounding(knight.gameObject);
            knight.gameOverPanel = panel;

            var screen = new GameObject("DeathScreen").AddComponent<Views.DeathScreen>();
            screen.gameObject.SetActive(false);
            var brawler = new GameObject("Brawler").AddComponent<Views.Brawler>();
            brawler.animator = Animated(brawler.gameObject, controller);
            brawler.hitSound = Sounding(brawler.gameObject);
            brawler.deathScreen = screen;

            var crate = new GameObject("Crate").AddComponent<Views.Crate>();
            crate.model = new GameObject("Model").transform;
            crate.model.SetParent(crate.transform, false);

            new GameObject("Herald").AddComponent<Views.Herald>();
            new GameObject("Herald (2)").AddComponent<Views.Herald>();

            EditorSceneManager.SaveScene(scene, ScenePath);
            AssetDatabase.SaveAssets();
        }

        static Animator Animated(GameObject on, RuntimeAnimatorController controller)
        {
            var animator = on.AddComponent<Animator>();
            animator.runtimeAnimatorController = controller;
            return animator;
        }

        static AudioSource Sounding(GameObject on)
        {
            var source = on.AddComponent<AudioSource>();
            source.playOnAwake = false;
            return source;
        }
    }
}
