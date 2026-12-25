using System.Collections;
using PurrNet;
using PurrNet.Cheetah;

public class Listener : SimulatedIdentity
{
    public Siren siren;
    public int heard;
    public UnityEngine.UI.Button buy;

    [On<Events.Spawned>]
    void OnSpawned(Events.Spawned e)
    {
        int later = 1;
        siren.Rang += s => heard += later; // expect: PCS0580
        later = 2;
        for (int i = 0; i < 3; i++)
            siren.Rang += s => heard += i; // expect: PCS0580
        int bumped = 0;
        siren.Rang += s => heard += bumped; // expect: PCS0580
        Bump();
        int[] counts = { 1, 2 };
        siren.Rang += s => heard += counts[0]; // expect: PCS0580
        siren.Rang += s => StartCoroutine(Fading()); // expect: PCS0581
        // A lambda of its own, which no subscription is: taking it off would take off nothing, as in C#
        siren.Rang -= s => heard += 1; // expect: PCS0580
        // A Button's: Unity raises it on one machine, and its listeners are plain C#'s
        buy.onClick.AddListener(() => Buy(3)); // expect: PCS0108

        void Bump()
        {
            bumped += 1;
        }
    }

    [Command]
    void Buy(int price, [Sender] PlayerID sender = default)
    {
        heard -= price;
    }

    IEnumerator Fading()
    {
        yield return null;
    }
}
