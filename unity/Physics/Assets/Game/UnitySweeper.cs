using System.Collections.Generic;
using UnityEngine;

namespace Yard
{
    // Sweeper's twin on the Sweeps scene's objects that UnityOnlyPhysics keeps Unity's: the same sweeps, by Unity's own
    // Rigidbody. Plain C#, which Unity runs: no simulated class.
    public class UnitySweeper : MonoBehaviour
    {
        public int ticks;
        public List<float> first = new List<float>(), solid = new List<float>(), near = new List<float>(), sums = new List<float>();
        public List<Vector3> normals = new List<Vector3>(), solidNormals = new List<Vector3>();
        public List<int> all = new List<int>();

        void FixedUpdate()
        {
            ticks += 1;
            if (ticks != Sweeper.Asks) return;
            var rb = GetComponent<Rigidbody>();
            for (var i = 0; i < Sweeper.Ways; i++)
            {
                var way = Sweeper.Way(i);
                var met = rb.SweepTest(way, out RaycastHit hit);
                first.Add(met ? hit.distance : -1);
                normals.Add(met ? hit.normal : Vector3.zero);
                met = rb.SweepTest(way, out hit, 20f, QueryTriggerInteraction.Ignore);
                solid.Add(met ? hit.distance : -1);
                solidNormals.Add(met ? hit.normal : Vector3.zero);
                near.Add(rb.SweepTest(way, out hit, 3f) ? hit.distance : -1);
                var hits = rb.SweepTestAll(way);
                all.Add(hits.Length);
                var sum = 0f;
                foreach (var each in hits) sum += each.distance;
                sums.Add(sum);
                all.Add(rb.SweepTestAll(way, 20f, QueryTriggerInteraction.Ignore).Length);
                all.Add(rb.SweepTestAll(way, 3f).Length);
            }
        }
    }
}
