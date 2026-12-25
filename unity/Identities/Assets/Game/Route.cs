using PurrNet.Cheetah;
using UnityEngine;

namespace Identities
{
    // What is under an object, as a Unity developer writes it (the Route scene, made by Assets/Editor/RouteSetup.cs;
    // RouteTests.cs plays it and asks Unity the same of the same objects). The route's points are its children, empty
    // objects with no script, which the bake makes entities because this class asks what is under its own object; its
    // OnEarlySpawned keeps them in a static array, as the corpus's TowerDefense/Waypoints.cs does. The Stops are found depth
    // first, in Unity's order. Each number is the Stops' own, as digits in the order found: no point's Transform is
    // read, which would keep every Transform of the match. And objects are found by
    // their names: a path under its own object, a Stop of the scene's, Loose, an empty object at the scene's top that
    // the bake makes an entity because the code finds it, and a point's place among its siblings. The goal is an empty
    // object under a plain one, an entity because the field is set to it.
    public class Route : SimulatedIdentity
    {
        public static Transform[] points;
        public Transform goal;
        public int goalAt;
        public int count, kept, children, kepts, stops, nearest, post, far, loose, at;

        [On<Events.EarlySpawned>]
        void OnEarlySpawned(Events.EarlySpawned e)
        {
            points = new Transform[transform.childCount];
            for (int i = 0; i < points.Length; i++) points[i] = transform.GetChild(i);
        }

        [Simulate]
        void Look()
        {
            count = transform.childCount;
            kept = points.Length;
            children = 0;
            for (int i = 0; i < count; i++) children = children * 10 + transform.GetChild(i).GetComponentInChildren<Stop>(true).n;
            kepts = 0;
            foreach (var point in points) kepts = kepts * 10 + point.GetComponentInChildren<Stop>().n;
            stops = 0;
            foreach (var stop in GetComponentsInChildren<Stop>()) stops = stops * 10 + stop.n;
            var near = GetComponentInChildren<Stop>();
            nearest = near != null ? near.n : 0;
            post = transform.Find("P2/Post").GetComponent<Stop>().n;
            far = GameObject.Find("Far").GetComponent<Stop>().n;
            loose = GameObject.Find("/Loose") != null ? 1 : 0;
            at = transform.Find("P1").GetSiblingIndex();
            goalAt = goal != null ? Mathf.RoundToInt(goal.position.x) : -1;
        }
    }
}
