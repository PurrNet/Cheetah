using System;
using System.IO;
using UnityEditor;
using UnityEditor.SceneManagement;
using UnityEngine;
using Object = UnityEngine.Object;

namespace Identities.Editor
{
    // How the Medic prefab and the Barracks scene were made: through Unity's own API, as HatcherySetup.cs makes the
    // Hatchery, so every byte of them is Unity's. Classes under classes and an interface, set as the Inspector sets
    // them: a Medic (a Soldier) prefab with its Soldier's health set on its one script, two of it in the scene (one
    // with a health of its own over the prefab's), a plain Soldier, a Barrel, and a Sergeant that names them by the
    // class above the Medic's and by the interface IHittable, alone and in a list. Unity doesn't save a field typed by
    // an interface: the package's post-processor gives the class one it does (`<mark>k__BackingField`), which the
    // Inspector shows as `mark`, and the bake reads. Run again when Soldier.cs, Medic.cs, Barrel.cs, Sergeant.cs or
    // Roster.cs change what they hold, in a batch editor, and commit what it writes:
    //   Unity -batchmode -nographics -quit -projectPath <project> -executeMethod Identities.Editor.BarracksSetup.Make
    // The scene is not in Build Settings: its tests open it by its path (BarracksTests.cs).
    public static class BarracksSetup
    {
        const string MedicPath = "Assets/Prefabs/Medic.prefab";
        const string ScenePath = "Assets/Scenes/Barracks.unity";

        public static void Make()
        {
            Directory.CreateDirectory("Assets/Prefabs");
            Directory.CreateDirectory("Assets/Scenes");
            AssetDatabase.Refresh();

            // The prefab: a Medic whose Soldier's health is 35 over the class's 50, on its one script
            var made = new GameObject("Medic");
            made.AddComponent<Medic>().health = 35;
            PrefabUtility.SaveAsPrefabAsset(made, MedicPath);
            Object.DestroyImmediate(made);
            var prefab = AssetDatabase.LoadAssetAtPath<GameObject>(MedicPath);

            var scene = EditorSceneManager.NewScene(NewSceneSetup.EmptyScene, NewSceneMode.Single);
            // Two of it: one with a health of its own over the prefab's (a change of a field of the class above, in
            // the scene's instance), one as the prefab has it
            var medic = ((GameObject)PrefabUtility.InstantiatePrefab(prefab, scene)).GetComponent<Medic>();
            medic.transform.localPosition = new Vector3(-2, 0, 0);
            medic.health = 30;
            PrefabUtility.RecordPrefabInstancePropertyModifications(medic);
            var reserve = (GameObject)PrefabUtility.InstantiatePrefab(prefab, scene);
            reserve.name = "Reserve";
            reserve.transform.localPosition = new Vector3(-4, 0, 0);
            var rookie = new GameObject("Rookie").AddComponent<Soldier>();
            rookie.transform.localPosition = new Vector3(0, 0, 0);
            rookie.health = 45;
            var barrel = new GameObject("Barrel").AddComponent<Barrel>();
            barrel.transform.localPosition = new Vector3(2, 0, 0);

            var sergeant = new GameObject("Sergeant").AddComponent<Sergeant>();
            sergeant.transform.localPosition = new Vector3(0, 0, -3);
            sergeant.squad = medic;   // A Medic in a field typed by the class above its own
            sergeant.rookie = rookie;
            var saved = new SerializedObject(sergeant);
            Saved(saved, "mark").objectReferenceValue = barrel;
            Saved(saved, "patient").objectReferenceValue = medic;
            var targets = Saved(saved, "targets");
            targets.arraySize = 2;
            targets.GetArrayElementAtIndex(0).objectReferenceValue = barrel;
            targets.GetArrayElementAtIndex(1).objectReferenceValue = rookie;
            saved.ApplyModifiedPropertiesWithoutUndo();

            var roster = new GameObject("Roster").AddComponent<Roster>();
            roster.medic = medic;
            roster.sergeant = sergeant;
            roster.barrel = barrel.gameObject;

            EditorSceneManager.SaveScene(scene, ScenePath);
            AssetDatabase.SaveAssets();
        }

        // The field Unity saves an interface field's object in, which the post-processor gave the class
        static SerializedProperty Saved(SerializedObject of, string field)
        {
            return of.FindProperty("<" + field + ">k__BackingField")
                   ?? throw new InvalidOperationException($"{of.targetObject.GetType().Name} has no field Unity saves `{field}` in: the package's post-processor gave it none");
        }
    }
}
