using System.Collections;
using PurrNet.Cheetah;
using UnityEngine;

// Tags whose names are no name the simulation could write as they are: a space, a digit first, underscores, a word of
// its own language, and Unity's own for an object with no tag. Each is given in one tick and the object's in the next.
public class Odd : SimulatedIdentity
{
    public int seen;
    public int step;
    public int late;

    // A `Start` that waits is a coroutine too, and searches as one does: after its wait, what is there then
    [On<Events.Spawned>]
    IEnumerator OnSpawned(Events.Spawned e)
    {
        yield return null;
        late = FindObjectsOfType<Unit>().Length;
        if (GameObject.FindWithTag("Player") != null) late += 10;
        yield return null;
        late += 100 * GameObject.FindGameObjectsWithTag("Dead").Length;
    }

    [Simulate] public void OnTick()
    {
        if (CompareTag("Player 1")) seen += 1;
        if (CompareTag("2nd")) seen += 10;
        if (CompareTag("_hidden_")) seen += 100;
        if (CompareTag("event")) seen += 1000;
        if (CompareTag("Untagged")) seen += 10000;
        step++;
        if (step == 1) tag = "Player 1";
        if (step == 2) tag = "2nd";
        if (step == 3) tag = "_hidden_";
        if (step == 4) tag = "event";
        if (step == 5) tag = "Untagged";
        // The tag it has already: nothing changes
        if (step == 6) tag = "Untagged";
    }
}
