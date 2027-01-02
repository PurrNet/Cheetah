using System.IO;
using UnityEditor;
using UnityEditor.SceneManagement;
using UnityEngine;
using PurrRigidbody = PurrNet.Cheetah.PurrRigidbody;

namespace Yard.Editor
{
    // How the prefabs of the project's package com.studio.props and the Packaged scene, which uses them, were made, through
    // Unity's own API. Setup.Make makes them, so `run.mjs --setup` does: copy Packages/com.studio.props,
    // Assets/Prefabs/BigCrate.prefab, Assets/Scenes/Packaged.unity and their .meta files back. Not in Build Settings: its
    // test opens it by its path (Assets/Tests/Play/PackagedTests.cs).
    public static class PackagedSetup
    {
        const string Package = "Packages/com.studio.props";
        const string VariantPath = "Assets/Prefabs/BigCrate.prefab";
        const string ScenePath = "Assets/Scenes/Packaged.unity";

        public static void Make()
        {
            Directory.CreateDirectory("Assets/Prefabs");
            Directory.CreateDirectory("Assets/Scenes");
            AssetDatabase.Refresh();
            // A box a meter across, and a ball as wide of the package's own physics material, which bounces
            var box = new GameObject("Crate");
            box.AddComponent<BoxCollider>();
            box.AddComponent<PurrRigidbody>();
            var crate = PrefabUtility.SaveAsPrefabAsset(box, Package + "/Crate.prefab");
            Object.DestroyImmediate(box);
            var sphere = new GameObject("Ball");
            var collider = new SerializedObject(sphere.AddComponent<SphereCollider>());
            collider.FindProperty("m_Material").objectReferenceValue = AssetDatabase.LoadMainAssetAtPath(Package + "/Bouncy.physicMaterial");
            collider.ApplyModifiedPropertiesWithoutUndo();
            sphere.AddComponent<PurrRigidbody>();
            var ball = PrefabUtility.SaveAsPrefabAsset(sphere, Package + "/Ball.prefab");
            Object.DestroyImmediate(sphere);

            var scene = EditorSceneManager.NewScene(NewSceneSetup.EmptyScene, NewSceneMode.Single);
            // A floor whose top is at y = 0, and 3 meters over it the package's crate, a variant of it in Assets, twice as
            // large, and what drops the package's ball
            var floor = new GameObject("Floor");
            floor.transform.localPosition = new Vector3(0, -0.5f, 0);
            floor.transform.localScale = new Vector3(20, 1, 20);
            floor.AddComponent<BoxCollider>();
            var placed = (GameObject)PrefabUtility.InstantiatePrefab(crate);
            placed.transform.localScale = new Vector3(2, 2, 2);
            var variant = PrefabUtility.SaveAsPrefabAsset(placed, VariantPath);
            Object.DestroyImmediate(placed);
            ((GameObject)PrefabUtility.InstantiatePrefab(crate)).transform.localPosition = new Vector3(0, 3, 0);
            ((GameObject)PrefabUtility.InstantiatePrefab(variant)).transform.localPosition = new Vector3(5, 3, 0);
            var launcher = new GameObject("Launcher").AddComponent<Launcher>();
            launcher.transform.localPosition = new Vector3(-5, 3, 0);
            launcher.ballPrefab = ball.GetComponent<PurrRigidbody>();
            EditorSceneManager.SaveScene(scene, ScenePath);
            AssetDatabase.SaveAssets();
        }
    }
}
