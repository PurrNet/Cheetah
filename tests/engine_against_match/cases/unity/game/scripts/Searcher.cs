using PurrNet.Cheetah;
using UnityEngine;

// The searches a script makes of its own object and the scene
public class Searcher : SimulatedIdentity
{
    public int inChildren, coins, all, ticks;
    public bool found, foundDeep, foundNone, ofParent, tagged, byName;
    public Vector3 childAt, firstAt;

    [Simulate]
    void FixedUpdate()
    {
        ticks++;
        inChildren = GetComponentsInChildren<Named>().Length;
        Transform child = transform.Find("Child");
        found = child != null;
        Transform deep = transform.Find("Child/Deep");
        foundDeep = deep != null;
        foundNone = transform.Find("Deep") == null;
        if (child != null) childAt = child.position;
        ofParent = GetComponentInParent<Mover>() != null;
        coins = GameObject.FindGameObjectsWithTag("Coin").Length;
        tagged = GameObject.FindWithTag("Coin") != null;
        all = FindObjectsByType<Named>(FindObjectsSortMode.None).Length;
        if (transform.childCount > 0) firstAt = transform.GetChild(0).position;
    }
}
