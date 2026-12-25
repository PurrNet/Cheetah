using PurrNet.Cheetah;
using PurrNet.Cheetah.Editor;
using PurrNet.Cheetah.Unity;
using UnityEditor;
using UnityEditor.SceneManagement;
using UnityEngine;

namespace Yard.Editor
{
    // How the Wheels scene was made, through Unity's own API: cars as a Unity project has them, a Rigidbody with an object
    // under it for each WheelCollider and one for each wheel's mesh, made the match's by Make Bodies Simulated
    // (PurrBodies), each beside its twin left on Unity's own physics (UnityOnlyPhysics), Twin meters on along x:
    //   Car: 1500 kilograms, its center of mass lowered, driven on Course by a Driver (UnityDriver, the twin);
    //   Big: the same at 1.5 times the size, which only stands, whose wheels' meshes are entities of their own (each has
    //   a trigger).
    // Both on one Floor, a BoxCollider of 300 meters whose top is at y = 0. Setup.Make makes it after the Joints3D scene:
    // copy Assets/Scenes/Wheels.unity and its .meta back. Not in Build Settings: its tests open it by its path
    // (Assets/Tests/Play/WheelsTests.cs).
    public static class WheelsSetup
    {
        const string ScenePath = "Assets/Scenes/Wheels.unity";
        public const float Twin = 60;
        static readonly string[] Names = { "FrontLeft", "FrontRight", "RearLeft", "RearRight" };

        public static void Make()
        {
            var scene = EditorSceneManager.NewScene(NewSceneSetup.EmptyScene, NewSceneMode.Single);
            var floor = new GameObject("Floor");
            floor.transform.localPosition = new Vector3(0, -0.5f, 0);
            floor.transform.localScale = new Vector3(300, 1, 300);
            floor.AddComponent<BoxCollider>();

            var car = Car("Car", new Vector3(0, 1, 0), 1, false);
            var meshes = Meshes(car);
            PurrBodies.MakeSimulated(car);
            var driver = car.AddComponent<Driver>();
            driver.frontLeft = Wheel<PurrWheelCollider>(car, 0);
            driver.frontRight = Wheel<PurrWheelCollider>(car, 1);
            driver.rearLeft = Wheel<PurrWheelCollider>(car, 2);
            driver.rearRight = Wheel<PurrWheelCollider>(car, 3);
            driver.byHand = new GameObject("ByHand").transform;
            driver.byHand.SetParent(car.transform, false);
            for (var i = 0; i < 4; i++) Wheel<PurrWheelCollider>(car, i).wheelMesh = meshes[i];
            Wheel<PurrWheelCollider>(car, 2).gameObject.AddComponent<Skid>();

            var twin = Car("UnityCar", new Vector3(Twin, 1, 0), 1, false);
            twin.AddComponent<UnityOnlyPhysics>();
            var drives = twin.AddComponent<UnityDriver>();
            drives.frontLeft = Wheel<WheelCollider>(twin, 0);
            drives.frontRight = Wheel<WheelCollider>(twin, 1);
            drives.rearLeft = Wheel<WheelCollider>(twin, 2);
            drives.rearRight = Wheel<WheelCollider>(twin, 3);

            var big = Car("Big", new Vector3(0, 1.5f, -40), 1.5f, true);
            meshes = Meshes(big);
            PurrBodies.MakeSimulated(big);
            for (var i = 0; i < 4; i++) Wheel<PurrWheelCollider>(big, i).wheelMesh = meshes[i];
            Car("UnityBig", new Vector3(Twin, 1.5f, -40), 1.5f, true).AddComponent<UnityOnlyPhysics>();

            EditorSceneManager.SaveScene(scene, ScenePath);
            AssetDatabase.SaveAssets();
        }

        static T Wheel<T>(GameObject car, int i) where T : Component => car.transform.Find("Wheels/" + Names[i]).GetComponent<T>();

        static Transform[] Meshes(GameObject car)
        {
            var found = new Transform[4];
            for (var i = 0; i < 4; i++) found[i] = car.transform.Find("Meshes/" + Names[i] + "Mesh");
            return found;
        }

        // A car of Unity's: its body and hull on the root, its wheels under Wheels and their meshes under Meshes, those of
        // the right side turned about, as one model for both sides is. `solid`, its meshes each have a trigger
        static GameObject Car(string name, Vector3 at, float size, bool solid)
        {
            var car = new GameObject(name);
            car.transform.localPosition = at;
            car.transform.localScale = Vector3.one * size;
            car.AddComponent<BoxCollider>().size = new Vector3(1.8f, 0.6f, 4);
            var body = car.AddComponent<Rigidbody>();
            body.mass = 1500;
            body.centerOfMass = new Vector3(0, -0.3f, 0);
            var wheels = new GameObject("Wheels").transform;
            wheels.SetParent(car.transform, false);
            var meshes = new GameObject("Meshes").transform;
            meshes.SetParent(car.transform, false);
            for (var i = 0; i < 4; i++)
            {
                var place = new Vector3(i % 2 == 0 ? -0.9f : 0.9f, -0.1f, i < 2 ? 1.4f : -1.4f);
                var holder = new GameObject(Names[i]);
                holder.transform.SetParent(wheels, false);
                holder.transform.localPosition = place;
                var wheel = holder.AddComponent<WheelCollider>();
                wheel.radius = 0.4f;
                wheel.suspensionDistance = 0.3f;
                wheel.mass = 25;
                wheel.forceAppPointDistance = 0.1f;
                var mesh = new GameObject(Names[i] + "Mesh");
                mesh.transform.SetParent(meshes, false);
                mesh.transform.localPosition = place;
                mesh.transform.localRotation = Quaternion.Euler(0, i % 2 == 0 ? 0 : 180, 0);
                if (!solid) continue;
                var trigger = mesh.AddComponent<SphereCollider>();
                trigger.radius = 0.4f;
                trigger.isTrigger = true;
            }
            return car;
        }
    }
}
