using System.Collections;
using System.Collections.Generic;
using NUnit.Framework;
using PurrNet.Cheetah.Unity;
using UnityEngine;

namespace Yard.Tests
{
    // Two balls that roll down two grounds alike, the match's and its twin that UnityOnlyPhysics keeps Unity's own. Each is
    // timed by the clock of the physics that rolls it, the match's ticks and Unity's fixed steps, between two places on
    // its own ground: after a frame that took long the match and Unity each drop another part of the time that went by,
    // so by the machine's clock the two are only as alike as its frames were short.
    static class Rollers
    {
        const double Alike = 0.1; // Seconds: a tick and a fixed step, 0.045, and what the two physics differ by

        // `rollers` and `grounds`: the match's first, then Unity's. `home`: where the scene has a ball, of its ground's
        // place, and `from` and `to`: how far along `way` of that place one is as its time begins and ends. `above`: the
        // height a ball that rolls on `ground` stays over
        public static IEnumerator RollAlike(PurrRunner runner, GameObject[] rollers, GameObject[] grounds, Vector3 home, Vector3 way, float from, float to, float above, string ground)
        {
            // Unity's has rolled since the scene loaded, however long the match took to start: it starts again
            var twin = rollers[1].GetComponent<Rigidbody>();
            twin.position = twin.transform.position = grounds[1].transform.position + home;
            twin.linearVelocity = twin.angularVelocity = Vector3.zero;
            var marks = new[] { from, to };
            var passed = new[] { new List<double>(), new List<double>() }; // By roller: its clock at each mark
            var last = new (float along, double clock)[2];
            float Along(int i) => Vector3.Dot(rollers[i].transform.position - grounds[i].transform.position, way);
            double Clock(int i) => i == 0 ? runner.status.predictedTick / (double)Runners.TickRate : Time.fixedTimeAsDouble;
            for (var i = 0; i < 2; i++)
            {
                last[i] = (Along(i), Clock(i));
                Assert.Less(last[i].along, from, $"{rollers[i].name} hasn't rolled past where its time begins");
            }
            var started = Time.realtimeSinceStartup;
            while (passed[0].Count < marks.Length || passed[1].Count < marks.Length)
            {
                if (Time.realtimeSinceStartup - started > 20) Assert.Fail($"the rollers didn't roll to {to} m along {ground} in 20 seconds; they're at {last[0].along:F2} m and {last[1].along:F2} m");
                yield return null;
                for (var i = 0; i < 2; i++)
                {
                    var now = (along: Along(i), clock: Clock(i));
                    if (passed[i].Count < marks.Length) Assert.Greater(rollers[i].transform.position.y, above, $"{rollers[i].name} stays on {ground}");
                    // A mark lies between two frames: its time is as far between theirs
                    while (passed[i].Count < marks.Length && now.along >= marks[passed[i].Count])
                    {
                        var part = (marks[passed[i].Count] - last[i].along) / (now.along - last[i].along);
                        passed[i].Add(last[i].clock + (now.clock - last[i].clock) * part);
                    }
                    last[i] = now;
                }
            }
            double ours = passed[0][1] - passed[0][0], unitys = passed[1][1] - passed[1][0];
            Debug.Log($"[measured] {rollers[0].name} rolled {to - from} m along {ground} in {ours:F3} s of the match, Unity's in {unitys:F3} s of its own");
            Assert.AreEqual(unitys, ours, Alike, $"the two roll down {ground} alike");
        }
    }
}
