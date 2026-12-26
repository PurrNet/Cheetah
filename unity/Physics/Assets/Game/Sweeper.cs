using System.Collections.Generic;
using PurrNet.Cheetah;
using UnityEngine;

namespace Yard
{
    // Asks what its body would meet each way (the Sweeps scene): a box and a ball under it, turned, on a floor, amid
    // walls, a trigger and a layer it passes. Its twin asks Unity's own Rigidbody the same (UnitySweeper)
    public class Sweeper : SimulatedIdentity
    {
        public const int Asks = 10, Ways = 9;

        public int ticks;
        public List<float> first = new List<float>(), solid = new List<float>(), near = new List<float>(), sums = new List<float>();
        public List<Vector3> normals = new List<Vector3>(), solidNormals = new List<Vector3>();
        public List<int> all = new List<int>();

        [Simulate]
        void Ask()
        {
            ticks += 1;
            if (ticks != Asks) return;
            var rb = GetComponent<PurrRigidbody>();
            for (var i = 0; i < Ways; i++)
            {
                var way = Way(i);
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

        public static Vector3 Way(int way)
        {
            if (way == 0) return Vector3.right;
            if (way == 1) return Vector3.left * 5;
            if (way == 2) return Vector3.forward;
            if (way == 3) return Vector3.back;
            if (way == 4) return Vector3.up;
            if (way == 5) return Vector3.down;
            if (way == 6) return new Vector3(1, 0.3f, 0.2f);
            if (way == 7) return new Vector3(-1, -0.2f, 0.1f);
            return Vector3.zero;
        }
    }
}
