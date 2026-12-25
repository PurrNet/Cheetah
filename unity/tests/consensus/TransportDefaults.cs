using System;
using System.IO;
using System.Linq;
using System.Reflection;
using PurrNet.Transports;
using UnityEditor;
using UnityEditor.SceneManagement;
using UnityEngine;
using Object = UnityEngine.Object;

// Copied into the isolated project's Assets/Editor. Do not reference the
// Cheetah assembly, since two runs deliberately omit that package.
public static class TransportDefaults
{
    const string Hosted = "https://purrtransport.purrservers.com/";
    const string Loopback = "http://127.0.0.1:8080/";
    const string Custom = "https://balancer.invalid/";
    static readonly PropertyInfo Selected = typeof(PurrTransport).GetProperty("consensus", BindingFlags.NonPublic | BindingFlags.Instance);

    static void Check(PurrTransport transport, bool expected, string where, string url = Hosted)
    {
        if (!transport || (bool)Selected.GetValue(transport) != expected)
            throw new InvalidOperationException($"{where} expected consensus={expected} before serialization.");
        using var settings = new SerializedObject(transport);
        if (settings.FindProperty("_consensusUrl") != null || settings.FindProperty("_masterServer").stringValue != url ||
            transport.masterServer != url)
            throw new InvalidOperationException($"{where} expected a single Master Server set to {url}.");
        var field = settings.FindProperty("_hostingMode");
        if (field.intValue != (expected ? 1 : 0) || (bool)Selected.GetValue(transport) != expected)
            throw new InvalidOperationException($"{where} serialized mode {field.intValue}, expected consensus={expected}.");
    }

    static void Save(string name, bool installed, bool? choice = null, string url = null)
    {
        var scene = EditorSceneManager.NewScene(NewSceneSetup.EmptyScene);
        foreach (bool active in new[] { false, true })
        {
            var root = new GameObject(name);
            root.SetActive(active);
            var transport = root.AddComponent<PurrTransport>();
            Check(transport, installed, $"New {name} active={active}");
            transport.roomName = name;
            if (choice.HasValue || url != null)
            {
                using var settings = new SerializedObject(transport);
                if (choice.HasValue) settings.FindProperty("_hostingMode").intValue = choice.Value ? 1 : 0;
                if (url != null) settings.FindProperty("_masterServer").stringValue = url;
                settings.ApplyModifiedPropertiesWithoutUndo();
                Check(transport, choice ?? installed, "Explicit " + name, url ?? Hosted);
            }
            if (!active)
            {
                if (!PrefabUtility.SaveAsPrefabAsset(root, $"Assets/{name}.prefab")) throw new IOException(name);
                Object.DestroyImmediate(root);
            }
        }
        if (!EditorSceneManager.SaveScene(scene, $"Assets/{name}.unity")) throw new IOException(name);
    }

    static void Reload(string name, bool expected, string url = Hosted)
    {
        var scene = EditorSceneManager.OpenScene($"Assets/{name}.unity");
        var original = scene.GetRootGameObjects().Single();
        var prefab = AssetDatabase.LoadAssetAtPath<GameObject>($"Assets/{name}.prefab");
        foreach (var source in new[] { original, prefab })
        {
            var path = source == prefab ? name + " prefab" : name + " scene";
            var transport = source.GetComponent<PurrTransport>();
            if (transport.roomName != name) throw new InvalidOperationException("Wrong object in " + path);
            Check(transport, expected, path, url);
            var instance = Object.Instantiate(source);
            Check(instance.GetComponent<PurrTransport>(), expected, path + " clone", url);
            instance.SetActive(true);
            Check(instance.GetComponent<PurrTransport>(), expected, path + " active clone", url);
            Object.DestroyImmediate(instance);
        }
    }

    static void CheckInspector()
    {
        var root = new GameObject("Inspector");
        root.SetActive(false);
        var transport = root.AddComponent<PurrTransport>();
        var inspector = Editor.CreateEditor(transport);
        try
        {
            const BindingFlags flags = BindingFlags.Instance | BindingFlags.NonPublic;
            var type = inspector.GetType();
            if (type.Name != "PurrTransportInspector") throw new InvalidOperationException("Missing custom inspector.");
            var master = (SerializedProperty)type.GetField("_masterServer", flags).GetValue(inspector);
            var mode = (SerializedProperty)type.GetField("_hostingMode", flags).GetValue(inspector);
            var registration = Type.GetType("PurrNet.Cheetah.Unity.PurrConsensusRegistration, PurrNet.Cheetah.Runtime", true);
            var hosted = (Func<GameObject, bool>)registration.GetMethod("Hosted", BindingFlags.Static | BindingFlags.NonPublic)
                .CreateDelegate(typeof(Func<GameObject, bool>));
            if (master.propertyPath != "_masterServer" || master.stringValue != Hosted || !hosted(root))
                throw new InvalidOperationException("Inspector and build registration disagree on the hosted default.");
            master.stringValue = Loopback;
            inspector.serializedObject.ApplyModifiedPropertiesWithoutUndo();
            if (transport.masterServer != Loopback || hosted(root))
                throw new InvalidOperationException("Local override would register a build.");
            mode.intValue = 0;
            inspector.serializedObject.ApplyModifiedPropertiesWithoutUndo();
            Check(transport, false, "Switch to Player Hosted", Loopback);
            transport.masterServer = Custom;
            inspector.serializedObject.Update();
            if (master.stringValue != Custom || hosted(root))
                throw new InvalidOperationException("Player Hosted would register a build.");
            mode.intValue = 1;
            inspector.serializedObject.ApplyModifiedPropertiesWithoutUndo();
            Check(transport, true, "Switch back to Consensus", Custom);
            if (!hosted(root)) throw new InvalidOperationException("Hosted override missed registration.");
        }
        finally
        {
            Object.DestroyImmediate(inspector);
            Object.DestroyImmediate(root);
        }
    }

    static void Package(bool expected)
    {
        if (!Application.isBatchMode || Application.isPlaying ||
            (Type.GetType("PurrNet.Cheetah.Unity.PurrConsensusNetwork, PurrNet.Cheetah.Transports") != null) != expected)
            throw new InvalidOperationException($"Expected batch edit mode with Cheetah installed={expected}.");
    }

    public static void Before()
    {
        Package(false);
        Save("Legacy", false);
        Save("Original", false);
        Save("ExplicitConsensus", false, true, Loopback);
        Console.WriteLine("Transport defaults passed Before");
    }

    public static void Installed()
    {
        Package(true);
        CheckInspector();
        Reload("Legacy", false);
        Reload("Original", false);
        Reload("ExplicitConsensus", true, Loopback);
        Save("New", true);
        Save("CustomEndpoint", true, url: Custom);
        Reload("CustomEndpoint", true, Custom);
        Save("ExplicitHosted", true, false);
        Reload("ExplicitHosted", false);
        Console.WriteLine("Transport defaults passed Installed");
    }

    public static void Removed()
    {
        Package(false);
        Reload("Legacy", false);
        Reload("ExplicitConsensus", true, Loopback);
        Reload("CustomEndpoint", true, Custom);
        Reload("New", true);
        Reload("ExplicitHosted", false);
        Save("AfterRemoval", false);
        Console.WriteLine("Transport defaults passed Removed");
    }
}
