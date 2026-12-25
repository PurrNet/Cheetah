using System;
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
        siren.Rang += Quiet; // expect: PCS0581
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

    // Changes the object it is handed
    void Quiet(Siren s)
    {
        s.level = 0;
    }

    int Answer()
    {
        return heard;
    }
}
