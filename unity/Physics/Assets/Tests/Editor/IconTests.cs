// The package's components have icons of their own: each script names its picture (the `icon:` of its `.cs.meta`,
// a PNG of the component's name in the package's Editor/Icons), drawn from tools/icons.

using NUnit.Framework;
using UnityEditor;
using UnityEngine;

namespace Yard.EditorTests
{
    public class IconTests
    {
        const string Package = "Packages/dev.purrnet.cheetah/";

        static readonly string[] Scripts =
        {
            "Runtime/Api/PurrRigidbody", "Runtime/Api/PurrRigidbody2D", "Runtime/Api/PurrWheelCollider",
            "Runtime/Api/PurrHingeJoint", "Runtime/Api/PurrFixedJoint", "Runtime/Api/PurrSpringJoint", "Runtime/Api/PurrCharacterJoint", "Runtime/Api/PurrConfigurableJoint",
            "Runtime/Api/PurrHingeJoint2D", "Runtime/Api/PurrFixedJoint2D", "Runtime/Api/PurrDistanceJoint2D", "Runtime/Api/PurrSpringJoint2D",
            "Runtime/Api/PurrSliderJoint2D", "Runtime/Api/PurrWheelJoint2D", "Runtime/Api/PurrFrictionJoint2D",
            "Runtime/Api/PurrAnimator",
            "Runtime/UnityOnlyPhysics", "Runtime/PurrEntity", "Runtime/PurrRunner", "Runtime/Components/PlayerSpawner", "Runtime/CheetahStatistics",
            "Runtime/Api/PurrCharacterController", "Runtime/Api/PurrMeshCollider", "Runtime/Api/PurrChunkViewer", "Runtime/Transports/PurrMatchTransport",
        };

        static void CheckIcon(string name, Texture2D icon)
        {
            Assert.IsNotNull(icon, $"{name} has an icon");
            var path = Package + "Editor/Icons/" + name + ".png";
            Assert.AreEqual(path, AssetDatabase.GetAssetPath(icon));
            Assert.AreEqual(128, icon.width, $"{name}'s icon is as wide as it was drawn");
            Assert.IsFalse(((TextureImporter)AssetImporter.GetAtPath(path)).mipmapEnabled, path);
            Assert.AreEqual(1, icon.mipmapCount, $"{name}'s icon has only the original level");
        }

        [Test]
        public void EachComponentHasItsIcon()
        {
            foreach (var script in Scripts)
            {
                var importer = AssetImporter.GetAtPath(Package + script + ".cs") as MonoImporter;
                Assert.IsNotNull(importer, $"{script}.cs is a script of the package's");
                var name = script.Substring(script.LastIndexOf('/') + 1);
                CheckIcon(name, importer.GetIcon());
            }
        }

        // Each window of the package's has the picture of its class on its tab, set as it is enabled
        [Test]
        public void EachWindowHasItsIcon()
        {
            foreach (var name in new[] { "PurrTimeTravelWindow", "PurrProfilerWindow", "PurrScheduleWindow", "PurrServerBuildWindow", "PurrPortWindow" })
            {
                EditorWindow window = null;
                foreach (var type in TypeCache.GetTypesDerivedFrom<EditorWindow>())
                {
                    if (type.Name == name) window = (EditorWindow)ScriptableObject.CreateInstance(type);
                }
                Assert.IsNotNull(window, $"{name} is a window of the package's");
                try
                {
                    CheckIcon(name, window.titleContent.image as Texture2D);
                }
                finally { Object.DestroyImmediate(window); }
            }
        }

        // A component on an object shows its script's icon: what the Inspector's header and the Hierarchy draw
        [Test]
        public void AComponentOnAnObjectShowsIt()
        {
            var o = new GameObject("Ball");
            try
            {
                var body = o.AddComponent<PurrNet.Cheetah.PurrRigidbody>();
                var shown = EditorGUIUtility.ObjectContent(body, body.GetType()).image;
                Assert.IsNotNull(shown);
                Assert.AreEqual(Package + "Editor/Icons/PurrRigidbody.png", AssetDatabase.GetAssetPath(shown));
            }
            finally { Object.DestroyImmediate(o); }
        }
    }
}
