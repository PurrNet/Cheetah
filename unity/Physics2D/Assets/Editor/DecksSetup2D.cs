using System.Collections.Generic;
using System.IO;
using PurrNet.Cheetah.Unity;
using UnityEditor;
using UnityEditor.SceneManagement;
using UnityEngine;

namespace Yard2D.Editor
{
    // How the Decks2D scene was made, through Unity's own API: the simulation's at x = 0
    // (Decker2D) and Unity's own at x = 60 (UnityDecker2D, every object kept Unity's by UnityOnlyPhysics). On each, over a
    // floor whose top is at y = 0, one-way platforms: a DeckMasked 2 up with a crate over it on Default and another on layer
    // 4; a DeckSolid 6 along with a crate under it; a DeckGrouped 12 along, two boxes, the second over
    // the first by less than the body of two boxes under it is high; a crate 24 along on a Rigidbody2D whose
    // material is Grip; and a body 34 along of a box to each side of it, that nothing pulls. Setup.Make makes it:
    // `run.mjs --setup`, then copy Assets/Scenes/Decks2D.unity, Assets/Materials and their .meta files back. Not in Build
    // Settings: its test opens it by its path.
    public static class DecksSetup2D
    {
        const string ScenePath = "Assets/Scenes/Decks2D.unity";

        static PhysicsMaterial2D Material(string name, float friction)
        {
            var path = $"Assets/Materials/{name}.physicsMaterial2D";
            var had = AssetDatabase.LoadAssetAtPath<PhysicsMaterial2D>(path);
            if (had != null) return had;
            var made = new PhysicsMaterial2D(name) { friction = friction, bounciness = 0 };
            AssetDatabase.CreateAsset(made, path);
            return made;
        }

        public static void Make()
        {
            Directory.CreateDirectory("Assets/Scenes");
            Directory.CreateDirectory("Assets/Materials");
            AssetDatabase.Refresh();
            var scene = EditorSceneManager.NewScene(NewSceneSetup.EmptyScene, NewSceneMode.Single);
            var (ice, grip) = (Material("Ice2D", 0), Material("Grip2D", 0.9f));
            foreach (var (prefix, x) in new[] { ("", 0f), ("Unity", 60f) })
            {
                var made = new List<GameObject>();
                GameObject Made(string name, Vector3 at)
                {
                    var item = new GameObject(prefix + name);
                    item.transform.localPosition = at;
                    made.Add(item);
                    return item;
                }
                PlatformEffector2D Deck(string name, Vector3 at, params float[] up)
                {
                    var deck = Made(name, at);
                    foreach (var y in up)
                    {
                        var box = deck.AddComponent<BoxCollider2D>();
                        box.size = new Vector2(3, 0.5f);
                        box.offset = new Vector2(0, y);
                        box.usedByEffector = true;
                    }
                    return deck.AddComponent<PlatformEffector2D>();
                }
                GameObject Body(string name, Vector3 at, params Vector2[] boxes)
                {
                    var body = Made(name, at);
                    foreach (var offset in boxes)
                    {
                        var box = body.AddComponent<BoxCollider2D>();
                        box.size = new Vector2(0.5f, 0.5f);
                        box.offset = offset;
                    }
                    body.AddComponent<Rigidbody2D>().constraints = RigidbodyConstraints2D.FreezeRotation;
                    return body;
                }

                Made("DeckFloor", new Vector3(x + 17, -0.5f, 0)).AddComponent<BoxCollider2D>().size = new Vector2(44, 1);
                var masked = Deck("DeckMasked", new Vector3(x, 2, 0), 0);
                Body("DeckHeld", new Vector3(x - 0.6f, 4, 0), Vector2.zero);
                Body("DeckLetThrough", new Vector3(x + 0.6f, 4, 0), Vector2.zero).layer = 4;
                var solid = Deck("DeckSolid", new Vector3(x + 6, 2, 0), 0);
                var riser = Body("DeckRiser", new Vector3(x + 6, 0.25f, 0), Vector2.zero);
                var grouped = Deck("DeckGrouped", new Vector3(x + 12, 3, 0), 0, 1.35f);
                var climber = Body("DeckClimber", new Vector3(x + 12, 0.25f, 0), Vector2.zero, new Vector2(0, 0.6f));
                var slider = Body("DeckSlider", new Vector3(x + 24, 0.25f, 0), Vector2.zero);
                slider.GetComponent<Rigidbody2D>().sharedMaterial = grip;
                var scale = Body("DeckScale", new Vector3(x + 34, 3, 0), new Vector2(-1, 0), new Vector2(1, 0));
                scale.GetComponent<Rigidbody2D>().constraints = RigidbodyConstraints2D.None;
                scale.GetComponent<Rigidbody2D>().gravityScale = 0;
                scale.GetComponent<Rigidbody2D>().mass = 2;
                var sides = scale.GetComponents<BoxCollider2D>();
                var code = Made("Decker", new Vector3(x, 0, 0));
                if (prefix == "")
                {
                    var decker = code.AddComponent<Decker2D>();
                    (decker.masked, decker.solid, decker.grouped, decker.ice) = (masked, solid, grouped, ice);
                    (decker.riser, decker.climber, decker.slider, decker.scale) = (riser, climber, slider, scale);
                    (decker.left, decker.right) = (sides[0], sides[1]);
                }
                else
                {
                    var decker = code.AddComponent<UnityDecker2D>();
                    (decker.masked, decker.solid, decker.grouped, decker.ice) = (masked, solid, grouped, ice);
                    (decker.riser, decker.climber, decker.slider, decker.scale) = (riser, climber, slider, scale);
                    (decker.left, decker.right) = (sides[0], sides[1]);
                    foreach (var item in made) item.AddComponent<UnityOnlyPhysics>();
                }
            }
            Setup.Simulated(scene);
            EditorSceneManager.SaveScene(scene, ScenePath);
            AssetDatabase.SaveAssets();
        }
    }
}
