using System.IO;
using PurrNet.Cheetah.Unity;
using UnityEditor;
using UnityEditor.SceneManagement;
using UnityEngine;

namespace Yard2D.Editor
{
    // How the Sizes2D scene was made, through Unity's own API: 2D colliders whose own size code sets, the simulation's from
    // x = 0 (Shaper2D) and Unity's own from x = 100 (UnityShaper2D, each object kept Unity's by UnityOnlyPhysics), 10 meters
    // between them: a box, a ball and a capsule of scaled objects, a crate on a floor, and a box over one tile of a sprite
    // that's drawn 10 meters wide, whose Auto Tiling makes it as wide and which no code sets. Setup.Make makes it, so
    // `run.mjs --setup` does: copy Assets/Scenes/Sizes2D.unity and its .meta back. Not in Build Settings: its test opens it
    // by its path (Assets/Tests/Play/Sizes2DTests.cs).
    public static class SizesSetup2D
    {
        const string ScenePath = "Assets/Scenes/Sizes2D.unity";

        public static void Make()
        {
            Directory.CreateDirectory("Assets/Scenes");
            AssetDatabase.Refresh();
            var scene = EditorSceneManager.NewScene(NewSceneSetup.EmptyScene, NewSceneMode.Single);
            foreach (var (prefix, x) in new[] { ("", 0f), ("Unity", 100f) })
            {
                T Made<T>(string name, Vector3 at, Vector3 scale) where T : Collider2D
                {
                    var item = new GameObject(prefix + name);
                    item.transform.localPosition = at;
                    item.transform.localScale = scale;
                    if (prefix != "") item.AddComponent<UnityOnlyPhysics>();
                    return item.AddComponent<T>();
                }

                var box = Made<BoxCollider2D>("ShapedBox", new Vector3(x, 0, 0), new Vector3(1, 2, 1));
                box.size = Vector2.one;
                var ball = Made<CircleCollider2D>("ShapedBall", new Vector3(x + 10, 0, 0), new Vector3(1, 2, 1));
                ball.radius = 0.5f;
                var pill = Made<CapsuleCollider2D>("ShapedPill", new Vector3(x + 20, 0, 0), new Vector3(1, 1.5f, 1));
                pill.size = new Vector2(1, 2);
                Made<BoxCollider2D>("ShapedFloor", new Vector3(x + 30, -0.5f, 0), Vector3.one).size = new Vector2(8, 1);
                var crate = Made<BoxCollider2D>("ShapedCrate", new Vector3(x + 30, 0.5f, 0), Vector3.one);
                crate.size = Vector2.one;
                crate.gameObject.AddComponent<Rigidbody2D>().mass = 2;
                var tile = Made<BoxCollider2D>("ShapedTile", new Vector3(x + 40, 0, 0), Vector3.one);
                var drawn = tile.gameObject.AddComponent<SpriteRenderer>();
                drawn.sprite = AssetDatabase.GetBuiltinExtraResource<Sprite>("UI/Skin/UISprite.psd");
                drawn.drawMode = SpriteDrawMode.Tiled;
                drawn.size = new Vector2(10, 1);
                tile.size = drawn.sprite.bounds.size;
                tile.autoTiling = true;
                var kind = 0;
                foreach (var one in new Collider2D[] { box, ball, pill, crate, tile })
                {
                    if (prefix == "") one.gameObject.AddComponent<Shaper2D>().kind = kind++;
                    else one.gameObject.AddComponent<UnityShaper2D>().kind = kind++;
                }
            }
            Setup.Simulated(scene);
            EditorSceneManager.SaveScene(scene, ScenePath);
            AssetDatabase.SaveAssets();
        }
    }
}
