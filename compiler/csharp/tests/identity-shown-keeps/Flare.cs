// Views in Unity's own ways to wait: a coroutine, with a View before each wait and a View after it, and a method
// `Invoke` calls. A coroutine with a View is handed its entity, which the made event names, and keeps it and a count
// for each View it sends in its frame while it waits; with the Views deleted it keeps neither (nothing else of this
// coroutine asks for the entity). A flare is lit again while the coroutine of the time before still
// waits, and is destroyed by the invoked method while later coroutines of it wait.
using System.Collections;
using PurrNet.Cheetah;
using UnityEngine;

public partial class Flare : SimulatedIdentity
{
    public int flashes;
    public float heat = 1;
    public Light lamp;
    public AudioSource pop;

    [On<Lit>]
    void OnLit(Lit lit)
    {
        StartCoroutine(Flash(2));
        Invoke("Cool", 0.7f);
    }

    IEnumerator Flash(int times)
    {
        for (int i = 0; i < times; i++)
        {
            flashes += 1;
            View(() => pop.Play());
            yield return new WaitForSeconds(0.2f);
            heat += 0.5f;
            View(() => lamp.intensity = heat * times);
        }
    }

    void Cool()
    {
        heat -= 0.25f;
        View(() => lamp.enabled = false);
        if (heat > 3)
            Destroy(gameObject);
    }
}
