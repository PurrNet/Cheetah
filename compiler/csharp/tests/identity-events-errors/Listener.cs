using System;
using System.Collections;
using PurrNet.Cheetah;
using UnityEngine;
using static PurrNet.Cheetah.Match;

public class Listener : SimulatedIdentity
{
    public Siren siren;
    public int heard;

    [On<Events.Spawned>]
    void OnSpawned(Events.Spawned e)
    {
        siren.Rang += Count; // expect: PCS0581
        siren.Rang += Quiet; // expect: PCS0581
        siren.Rang += Fade; // expect: PCS0581
        Action<Siren> kept = Heard;
        siren.Rang += kept; // expect: PCS0580
        siren.Asked += Answer; // expect: PCS0581
        siren.Rang += Heard;
        siren.Tolled += Toll;
    }

    void Heard(Siren s)
    {
        heard += 1;
    }

    void Toll(int times)
    {
        heard += times;
    }

    // This machine's code (a [View] is plain C#): the list is the match's, said of the event, not of `siren`
    [View]
    void Look()
    {
        siren.Rang += Heard; // expect: PCS0506
    }

    // What FindAll finds
    void Count(Siren s)
    {
        foreach (var other in FindAll<Listener>())
            heard += other.heard;
    }

    // Changes the object it is handed
    void Quiet(Siren s)
    {
        s.level = 0;
    }

    // Starts a coroutine
    void Fade(Siren s)
    {
        StartCoroutine(Fading());
    }

    IEnumerator Fading()
    {
        yield return null;
        heard -= 1; // expect: PCS0506
    }

    int Answer()
    {
        return heard;
    }
}
