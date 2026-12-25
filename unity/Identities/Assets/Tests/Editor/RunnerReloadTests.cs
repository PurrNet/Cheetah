// A runner somebody added stays one through a script reload (a package update, a compile), with its settings in the
// Inspector, and one Cheetah made for a scene stays that: Unity brings a private null string back as "".

using System.Collections;
using NUnit.Framework;
using PurrNet.Cheetah.Unity;
using UnityEditor;
using UnityEditor.SceneManagement;
using UnityEngine;
using UnityEngine.TestTools;

namespace Identities.EditorTests
{
    public class RunnerReloadTests
    {
        const string Added = "RunnerReloadTests.Added", Made = "RunnerReloadTests.Made";

        [UnityTest]
        public IEnumerator OnlyARunnerCheetahMadeIsOneAfterAScriptReload()
        {
            var scene = EditorSceneManager.NewScene(NewSceneSetup.EmptyScene, NewSceneMode.Single);
            new GameObject(Added).AddComponent<PurrRunner>();
            PurrRunner.MakeFor(scene);
            GameObject.Find("Purr").name = Made;
            Assert.IsNull(Of(Added));
            Assert.AreEqual("", Of(Made), "a scene not saved yet");

            EditorUtility.RequestScriptReload();
            yield return new WaitForDomainReload();

            Assert.IsNull(Of(Added), "a runner somebody added isn't one Cheetah made");
            Assert.AreEqual("", Of(Made), "one Cheetah made still is");
            EditorSceneManager.NewScene(NewSceneSetup.EmptyScene, NewSceneMode.Single);
        }

        static string Of(string name) => GameObject.Find(name).GetComponent<PurrRunner>().madeFor;
    }
}
