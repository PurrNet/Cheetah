using System.IO;
using UnityEditor;
using UnityEditor.SceneManagement;
using UnityEngine;

namespace Identities.Editor
{
    // How the Stall and Cart prefabs and the Market scene were made: through Unity's own API, as HatcherySetup.cs makes
    // the Chick and the Hatchery, so every byte of them and of their .meta files is Unity's: an array of numbers (which
    // Unity writes as one run of hexadecimal), of texts, of a [Serializable] class's rows, of prefabs and of the scene's
    // objects, an array emptied in the Inspector, a private one, a prefab's tag and a scene's tag over its prefab's.
    // Run again when Market.cs or Stall.cs change what they hold, in a batch editor, and commit what it writes:
    //   Unity -batchmode -nographics -quit -projectPath <project> -executeMethod Identities.Editor.MarketSetup.Make
    // The tags are Unity's built-in ones ("Respawn", "Finish"), which every project has: this project keeps no
    // ProjectSettings/TagManager.asset. The scene is not in Build Settings: the game starts in the Arena, and the
    // tests of this scene open it by its path (MarketTests.cs).
    public static class MarketSetup
    {
        const string StallPath = "Assets/Prefabs/Stall.prefab";
        const string CartPath = "Assets/Prefabs/Cart.prefab";
        const string ScenePath = "Assets/Scenes/Market.unity";

        public static void Make()
        {
            Directory.CreateDirectory("Assets/Prefabs");
            Directory.CreateDirectory("Assets/Scenes");
            AssetDatabase.Refresh();

            // The prefabs: a stall saved with a tag, and a cart saved with none
            Save("Stall", StallPath, "Respawn", 7);
            Save("Cart", CartPath, null, 30);

            // A new scene unloads what no scene uses, the prefabs among it: they are loaded after it is made
            var scene = EditorSceneManager.NewScene(NewSceneSetup.EmptyScene, NewSceneMode.Single);
            var stall = AssetDatabase.LoadAssetAtPath<GameObject>(StallPath).GetComponent<Stall>();
            var cart = AssetDatabase.LoadAssetAtPath<GameObject>(CartPath).GetComponent<Stall>();

            // Three stalls of the scene: the prefab's tag kept and a stock of its own; the cart's prefab with a tag the
            // scene gives it; and the stall's prefab with its tag taken off in the scene
            var corner = Placed(stall, scene, "Corner", new Vector3(-4, 0, 3));
            corner.stock = 11;
            var barrow = Placed(cart, scene, "Barrow", new Vector3(-2, 0, 3));
            barrow.stock = 6;
            barrow.gameObject.tag = "Respawn";
            var shed = Placed(stall, scene, "Shed", new Vector3(0, 0, 3));
            shed.gameObject.tag = "Untagged";

            var home = new GameObject("Market");
            var market = home.AddComponent<Market>();
            market.prices = new[] { 3, 5, 8 };
            market.weights = new[] { 0.5f, 1.5f };
            market.signs = new[] { "north", "" };
            market.offers = new[]
            {
                new Offer { cost = 2, weight = 0.25f, prefab = stall, sizes = new[] { 1, 2 } },
                new Offer { cost = 4, weight = 0.75f, prefab = cart, sizes = new[] { 10 } },
            };
            market.stallPrefabs = new[] { stall, cart };
            market.placed = new[] { corner, barrow, shed };
            // Emptied in the Inspector, where the class declares two
            market.emptied = new int[0];
            // A private field Unity saves, set as the Inspector sets it
            var serialized = new SerializedObject(market);
            var hidden = serialized.FindProperty("hidden");
            hidden.arraySize = 1;
            hidden.GetArrayElementAtIndex(0).intValue = 42;
            serialized.ApplyModifiedPropertiesWithoutUndo();

            // The plain script that reads the market, on an object of its own
            new GameObject("Board").AddComponent<Board>();

            EditorSceneManager.SaveScene(scene, ScenePath);
            AssetDatabase.SaveAssets();
        }

        // A prefab whose root is a Stall, saved with `tag` (none for null) and `stock`
        static void Save(string name, string path, string tag, int stock)
        {
            var made = new GameObject(name);
            if (tag != null) made.tag = tag;
            made.AddComponent<Stall>().stock = stock;
            PrefabUtility.SaveAsPrefabAsset(made, path);
            Object.DestroyImmediate(made);
        }

        // An instance of `prefab` in `scene`, named and placed
        static Stall Placed(Stall prefab, UnityEngine.SceneManagement.Scene scene, string name, Vector3 at)
        {
            var made = (GameObject)PrefabUtility.InstantiatePrefab(prefab.gameObject, scene);
            made.name = name;
            made.transform.localPosition = at;
            return made.GetComponent<Stall>();
        }
    }
}
