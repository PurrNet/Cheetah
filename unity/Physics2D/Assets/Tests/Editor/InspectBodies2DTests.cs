// A PurrRigidbody2D in an Inspector in Play (PurrInspectedBodies): its saved fields hold the
// match's body, and one changed there is the match's. What the bake alone reads is put back, and said.

using System;
using System.Collections;
using System.Linq;
using System.Text.RegularExpressions;
using NUnit.Framework;
using PurrNet.Cheetah;
using PurrNet.Cheetah.Editor;
using PurrNet.Cheetah.Unity;
using UnityEditor;
using UnityEditor.SceneManagement;
using UnityEngine;
using UnityEngine.TestTools;
using Object = UnityEngine.Object;

namespace Yard2D.EditorTests
{
    public class InspectBodies2DTests
    {
        static IEnumerator Frames(int count)
        {
            for (var i = 0; i < count; i++) yield return null;
        }

        static void Change(Object of, Action<SerializedObject> change)
        {
            var serialized = new SerializedObject(of);
            change(serialized);
            serialized.ApplyModifiedProperties();
            Undo.FlushUndoRecordObjects();
        }

        [UnityTest]
        public IEnumerator ABodyInTheInspectorIsTheMatchs()
        {
            Assert.IsTrue(PurrBuild.Now(), "the game builds: " + string.Join("\n", PurrBuild.Messages.Select(m => m.text)));
            EditorSceneManager.OpenScene("Assets/Scenes/Bodies2D.unity", OpenSceneMode.Single);
            yield return new EnterPlayMode();
            Session.Start(); // The scene has no runner of its own, and the one made for it starts no match by itself
            {
                // Its own scope: what a lambda holds of one open before Play goes as the scripts load again
                PurrRigidbody2D puck = null;
                var started = EditorApplication.timeSinceStartup;
                while (true)
                {
                    var shown = GameObject.Find("Puck");
                    puck = shown != null ? shown.GetComponent<PurrRigidbody2D>() : null;
                    var r = PurrRunner.current;
                    if (r != null && r.running && puck != null && !r.EntityOf(shown).IsNull) break;
                    Assert.Less(EditorApplication.timeSinceStartup - started, 60, "the match shows the Puck");
                    yield return null;
                }
                var runner = PurrRunner.current;
                Assert.IsTrue(runner.Pause(), $"the match pauses: {runner.travel.why}");
                yield return Frames(2);
                PurrInspected.Fill(puck.gameObject);

                Change(puck, s =>
                {
                    s.FindProperty("m_Mass").floatValue = 7;
                    s.FindProperty("m_GravityScale").floatValue = 0.25f;
                    s.FindProperty("m_AngularDamping").floatValue = 0.5f;
                    s.FindProperty("m_BodyType").intValue = (int)RigidbodyType2D.Kinematic;
                    s.FindProperty("m_Constraints").intValue = (int)(RigidbodyConstraints2D.FreezePositionY | RigidbodyConstraints2D.FreezeRotation);
                });
                yield return Frames(2);
                Assert.AreEqual(0.25f, puck.gravityScale, "the match's gravity scale");
                Assert.AreEqual(0.5f, puck.angularDamping);
                Assert.AreEqual(RigidbodyType2D.Kinematic, puck.bodyType);

                var stale = new SerializedObject(puck);
                stale.FindProperty("m_Mass").floatValue = 1;
                stale.FindProperty("m_Constraints").intValue = 0;
                stale.FindProperty("m_BodyType").intValue = 0;
                stale.ApplyModifiedPropertiesWithoutUndo();
                PurrInspected.Fill(puck.gameObject);
                stale.Update();
                Assert.AreEqual(7f, stale.FindProperty("m_Mass").floatValue, "the mass, which its code reads");
                Assert.AreEqual((int)(RigidbodyConstraints2D.FreezePositionY | RigidbodyConstraints2D.FreezeRotation), stale.FindProperty("m_Constraints").intValue);
                Assert.AreEqual((int)RigidbodyType2D.Kinematic, stale.FindProperty("m_BodyType").intValue);

                LogAssert.Expect(LogType.Warning, new Regex("Sleeping Mode of Puck's PurrRigidbody2D wasn't changed in the match: .*Set it outside Play"));
                Change(puck, s => s.FindProperty("m_SleepingMode").intValue = (int)RigidbodySleepMode2D.NeverSleep);
                Assert.AreEqual((int)RigidbodySleepMode2D.StartAwake, new SerializedObject(puck).FindProperty("m_SleepingMode").intValue);
                runner.Resume();
            }
            yield return new ExitPlayMode();
        }
    }
}
