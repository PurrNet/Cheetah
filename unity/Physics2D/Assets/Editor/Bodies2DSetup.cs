using PurrNet.Cheetah;
using UnityEditor;
using UnityEditor.SceneManagement;
using UnityEngine;

namespace Yard2D.Editor
{
    // How the Bodies2D scene was made, through Unity's own API: objects whose body is the package's PurrRigidbody2D,
    // with Unity's 2D colliders and no Rigidbody2D of Unity's, held by the package's 2D joints.
    // A floor of a BoxCollider2D, scenery, its top at y = 0; a Stone, a disc a meter
    // across 5 up with no script, which falls; a Puck of 2 kilograms that floats, which its own code pushes (Puck2D);
    // a Swing, a ball a meter right of where a PurrHingeJoint2D holds it to the world, added by the joint alone (which
    // brings its PurrRigidbody2D); two boxes, WeldedTo held to Welded by a PurrFixedJoint2D; and two of the prefab Doll2D,
    // a limb on a PurrHingeJoint2D to the body of its prefab's root: one placed, and one its code spawns (DollMaker2D).
    // Setup.Make makes them after the Physics2D scene, so `run.mjs --setup` does: copy Assets/Scenes/Bodies2D.unity,
    // Assets/Prefabs and their .meta files back. Not in Build Settings: its tests open it by its path
    // (Assets/Tests/Play/Bodies2DTests.cs).
    public static class Bodies2DSetup
    {
        const string ScenePath = "Assets/Scenes/Bodies2D.unity";
        const string DollPath = "Assets/Prefabs/Doll2D.prefab";

        public static void Make()
        {
            System.IO.Directory.CreateDirectory("Assets/Scenes"); // (PurrNet.Cheetah has a Directory of its own)
            System.IO.Directory.CreateDirectory("Assets/Prefabs");
            AssetDatabase.Refresh();
            var scene = EditorSceneManager.NewScene(NewSceneSetup.EmptyScene, NewSceneMode.Single);

            var floor = new GameObject("Floor");
            floor.transform.localPosition = new Vector3(0, -0.5f, 0);
            floor.AddComponent<BoxCollider2D>().size = new Vector2(40, 1);

            var stone = new GameObject("Stone");
            stone.transform.localPosition = new Vector3(0, 5, 0);
            stone.AddComponent<CircleCollider2D>();
            stone.AddComponent<PurrRigidbody2D>();

            var puck = new GameObject("Puck");
            puck.transform.localPosition = new Vector3(-8, 3, 0);
            puck.AddComponent<CircleCollider2D>();
            var body = puck.AddComponent<PurrRigidbody2D>();
            body.mass = 2;
            body.gravityScale = 0;
            body.angularDamping = 0;
            puck.AddComponent<Puck2D>();

            // A pendulum: a ball half a meter across a meter right of its pivot, which it swings down about. The joint
            // is added and nothing else: it requires its body
            var swing = new GameObject("Swing");
            swing.transform.localPosition = new Vector3(6, 8, 0);
            swing.AddComponent<CircleCollider2D>().radius = 0.25f;
            swing.AddComponent<PurrHingeJoint2D>().anchor = new Vector2(-1, 0);

            // Two boxes of a meter 1.5 apart, the second welded to the first, which fall onto the floor as one
            var welded = Box("Welded", new Vector2(12, 3));
            Box("WeldedTo", new Vector2(13.5f, 3)).gameObject.AddComponent<PurrFixedJoint2D>().connectedBody = welded;

            // A doll: a root that stays where it is, and a limb a meter right of it, which swings down about it
            var doll = new GameObject("Doll2D");
            var root = doll.AddComponent<PurrRigidbody2D>();
            root.bodyType = RigidbodyType2D.Kinematic;
            var limb = new GameObject("Limb");
            limb.transform.SetParent(doll.transform, false);
            limb.transform.localPosition = new Vector3(1, 0, 0);
            limb.AddComponent<CircleCollider2D>().radius = 0.25f;
            var hinge = limb.AddComponent<PurrHingeJoint2D>();
            hinge.anchor = new Vector2(-1, 0);
            hinge.connectedBody = root;
            limb.AddComponent<Limb2D>();
            var dollPrefab = PrefabUtility.SaveAsPrefabAsset(doll, DollPath);
            Object.DestroyImmediate(doll);
            var placed = (GameObject)PrefabUtility.InstantiatePrefab(dollPrefab);
            placed.name = "PlacedDoll";
            placed.transform.localPosition = new Vector3(-12, 8, 0);
            new GameObject("DollMaker").AddComponent<DollMaker2D>().dollPrefab = dollPrefab;

            EditorSceneManager.SaveScene(scene, ScenePath);
            AssetDatabase.SaveAssets();
        }

        // A box a meter across at `at` whose body is a PurrRigidbody2D
        static PurrRigidbody2D Box(string name, Vector2 at)
        {
            var box = new GameObject(name);
            box.transform.localPosition = at;
            box.AddComponent<BoxCollider2D>();
            return box.AddComponent<PurrRigidbody2D>();
        }
    }
}
