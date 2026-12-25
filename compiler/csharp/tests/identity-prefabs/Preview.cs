// Plain C# beside the simulation's: what it makes is Unity's own object, from the prefab the Inspector set.

using UnityEngine;

public class Preview : MonoBehaviour
{
    public Spawner spawner;

    void Start()
    {
        // A GameObject's field of an identity that only plain C# makes objects from stays Unity's
        Instantiate(spawner.sparksPrefab);
        // What plain C# asks of an object it makes from a prefab's field counts: a test says not every prefab has one
        var seen = Instantiate(spawner.maybePrefab);
        var body = seen.GetComponent<Body>();
        if (body != null) Debug.Log("has a body");
    }
}
