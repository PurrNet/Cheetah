// What purr made of the physics project as Unity built it: the
// project's gravity as the match's, the Box3D package in the build with no line of purr.packages,
// and what the simulation can't carry yet said of the object that has it, in the Console, at its scene.

using System;
using System.Collections;
using System.IO;
using System.Linq;
using NUnit.Framework;
using PurrNet.Cheetah.Editor;
using UnityEditor;
using UnityEngine.TestTools;

namespace Yard.EditorTests
{
    public class ProjectTests
    {
        static string Project => PurrSettings.ProjectFolder;

        // A build that changed nothing says nothing of the assets (purr: "nothing changed since the last build"), and
        // the run that built the game before these tests started was such a build's last: the scenes are touched so
        // this one bakes them again, and says what it says of them
        [OneTimeSetUp]
        public void TheGameIsBuiltFromTheScene()
        {
            File.SetLastWriteTimeUtc(Path.Combine(Project, "Assets/Scenes/Physics.unity"), DateTime.UtcNow);
            File.SetLastWriteTimeUtc(Path.Combine(Project, "Assets/Scenes/Hits.unity"), DateTime.UtcNow);
            Assert.IsTrue(PurrBuild.Now(), "the game builds: " + string.Join("\n", PurrBuild.Messages.Select(m => m.text)));
        }

        // The project's own settings, as purr wrote them for the match: gravity 12 down
        [Test]
        public void TheProjectsGravityIsTheMatchs()
        {
            var said = File.ReadAllText(Path.Combine(Project, "Library/Purr/UnityProject.purr"));
            StringAssert.DoesNotContain("tickRate", said, "the match's rate is the runner's, and not Fixed Timestep");
            StringAssert.Contains("physics.gravity = float3(0, -12, 0);", said, "ProjectSettings/DynamicsManager.asset's Gravity");
        }

        static void TheMatchFallsBy(int gravity, string what)
        {
            StringAssert.Contains($"physics.gravity = float3(0, {gravity}, 0);", File.ReadAllText(Path.Combine(Project, "Library/Purr/UnityProject.purr")), what);
        }

        // ...as the editor has it before the project is saved. What a script sets while it plays is none of the project's
        [UnityTest]
        public IEnumerator AnUnsavedGravityIsTheMatchsAndOneSetInPlayIsNot()
        {
            void Set(float y)
            {
                var settings = new SerializedObject(AssetDatabase.LoadAllAssetsAtPath("ProjectSettings/DynamicsManager.asset")[0]);
                settings.FindProperty("m_Gravity.y").floatValue = y;
                settings.ApplyModifiedProperties();
            }
            Set(-33);
            PurrBuild.ForPlay();
            TheMatchFallsBy(-33, "changed in Project Settings");
            yield return new EnterPlayMode();
            UnityEngine.Physics.gravity = new UnityEngine.Vector3(0, -5, 0);
            Assert.IsTrue(PurrBuild.Now());
            TheMatchFallsBy(-33, "a build while it plays");
            yield return new ExitPlayMode();
            PurrBuild.ForPlay();
            TheMatchFallsBy(-33, "the next Play");
            Set(-12);
            EditorUtility.ClearDirty(AssetDatabase.LoadAllAssetsAtPath("ProjectSettings/DynamicsManager.asset")[0]);
            PurrBuild.ForPlay();
            TheMatchFallsBy(-12, "put back");
        }

        // Box3D is the simulation's physics, which purr adds to a Unity project's build by itself: the project lists
        // no package, and the schedule has Box3D's step
        [Test]
        public void Box3DIsInTheBuildWithNoLineOfPurrPackages()
        {
            Assert.IsFalse(File.Exists(Path.Combine(Project, "Assets/purr.packages")), "the build wrote no purr.packages");
            Assert.IsTrue(PurrSchedule.Now(), "purr gives the schedule:\n" + PurrSchedule.Text);
            StringAssert.Contains("Box3D.Simulate", PurrSchedule.Text);
        }

        // The Statue's MeshCollider has no mesh, so nothing to collide with: the build says so of the Statue, at its
        // scene, as a warning, and goes on. The MeshColliders that have meshes (MeshFloor, MeshRamp) and the Hill's
        // TerrainCollider say nothing: the editor exported their meshes and terrain, building once more where the first
        // build had none (PurrMeshes)
        [Test]
        public void WhatCantBeCarriedIsSaidOfItsObject()
        {
            var said = PurrBuild.Messages.Where(m => m.text.Contains("Statue")).ToList();
            Assert.AreEqual(1, said.Count, "one message of the Statue:\n" + string.Join("\n", PurrBuild.Messages.Select(m => m.text)));
            Assert.IsFalse(said[0].error, "a warning");
            Assert.AreEqual("Assets/Scenes/Physics.unity", said[0].file?.Replace('\\', '/'));
            StringAssert.Contains("MeshCollider", said[0].text);
            Assert.IsFalse(PurrBuild.Messages.Any(m => m.error), "nothing else needs fixing");
            // (and of the Hitboxes scene's state that has no clip and leaves its bones as they were)
            Assert.AreEqual(1, PurrBuild.Messages.Count(m => m.text.Contains("Off has Write Defaults off in the state Still, ")), "Still's");
            var physics = PurrBuild.Messages.Where(m => m.file?.Replace('\\', '/') != Hits).ToList();
            Assert.AreEqual(2, physics.Count, "the Statue's and Still's are the only messages but the Hits scene's:\n" + string.Join("\n", PurrBuild.Messages.Select(m => m.text)));
        }

        const string Hits = "Assets/Scenes/Hits.unity";

        // The Hits scene's scripts on child colliders' objects (Assets/Editor/HitsSetup.cs)
        // that hear what Unity's PhysX never tells them: the Edge's OnCollisionEnter and OnCollisionExit, on a trigger's
        // object, and every message the Boot's hears, on a solid collider's. A warning of each at its scene, which says
        // where to hear it, and nothing else of the scene
        [Test]
        public void WhatAChildCollidersScriptNeverHearsIsSaid()
        {
            var said = PurrBuild.Messages.Where(m => m.file?.Replace('\\', '/') == Hits).ToList();
            var all = string.Join("\n", PurrBuild.Messages.Select(m => m.text));
            Assert.AreEqual(2, said.Count, "the Edge's and the Boot's:\n" + all);
            Assert.IsFalse(said.Any(m => m.error), "warnings");
            Assert.IsTrue(said.Any(m => m.text.Contains("Edge (\"Carrier/Edge\") has Yard.Hearer, whose OnCollisionEnter and OnCollisionExit never run on a collider's object under a PurrRigidbody")
                                        && m.text.Contains("Move it to a script on Carrier")), "the Edge's:\n" + all);
            Assert.IsTrue(said.Any(m => m.text.Contains("Boot (\"Hiker/Boot\") has Yard.Hearer, whose OnCollisionEnter and OnCollisionExit never run on a solid collider's object under a PurrRigidbody")
                                        && m.text.Contains("because only scripts on the body's object, Hiker, get collisions")
                                        && m.text.Contains("Move it to a script on Hiker") && m.text.Contains("make this collider a trigger")), "the Boot's:\n" + all);
        }

        // What Unity's own Rigidbody keeps of a mass code sets, which the lowering's UnityMass keeps the same of:
        // from 1e-7 to 1e9 kilograms, an
        // infinity the nearer end. A NaN UnityMass leaves the mass as it was, where Unity 6 keeps it,
        // which no step of a body could take: what Unity keeps of it is said, not held to. Unity 7000.0.0a22 turns a
        // NaN and an infinity down, leaving the mass as it was, which the test takes of an infinity too, and logs an
        // error for each that the logger turned off doesn't keep from the test framework, which fails a test on an error
        // it wasn't told to expect: told to let them by while the mass is set. Each is set on a Rigidbody of 3
        // kilograms made for it
        [Test]
        public void AMassCodeSetsIsKeptAsUnityKeepsIt()
        {
            var made = new UnityEngine.GameObject("Weighed");
            try
            {
                var body = made.AddComponent<UnityEngine.Rigidbody>();
                var said = new System.Text.StringBuilder();
                foreach (var (set, kept) in new[] { (0f, 1e-7f), (-5f, 1e-7f), (1e-9f, 1e-7f), (float.NaN, float.NaN), (float.PositiveInfinity, 1e9f), (float.NegativeInfinity, 1e-7f), (2e9f, 1e9f), (8f, 8f) })
                {
                    body.mass = 3;
                    UnityEngine.Debug.unityLogger.logEnabled = false; // What Unity says of a mass it doesn't take
                    UnityEngine.TestTools.LogAssert.ignoreFailingMessages = true; // ...which 7000.0.0a22 logs as an error
                    body.mass = set;
                    UnityEngine.TestTools.LogAssert.ignoreFailingMessages = false;
                    UnityEngine.Debug.unityLogger.logEnabled = true;
                    said.Append($"{set} kept as {body.mass:R}; ");
                    bool refused = float.IsInfinity(set) && body.mass == 3; // 7000.0.0a22 turns an infinity down, as a NaN
                    if (!float.IsNaN(kept) && !refused && !(System.Math.Abs(body.mass - kept) <= kept * 1e-6f)) Assert.Fail($"Unity keeps a mass of {set} as {body.mass:R}, and UnityMass as {kept:R}: {said}");
                }
                UnityEngine.Debug.Log("[mass] " + said);
            }
            finally
            {
                UnityEngine.TestTools.LogAssert.ignoreFailingMessages = false;
                UnityEngine.Debug.unityLogger.logEnabled = true;
                UnityEngine.Object.DestroyImmediate(made);
            }
        }
    }
}
