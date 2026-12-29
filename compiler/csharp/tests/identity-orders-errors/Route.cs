// The hierarchies of Steps.cs where an identity keeps them.

using System.Collections.Generic;
using PurrNet.Cheetah;
using UnityEngine;
using static PurrNet.Cheetah.Match;

public class Route : SimulatedIdentity
{
    [SerializeReference] public IStep picked; // expect: PCS0570
    public Walk walked; // expect: PCS0570
    [SerializeReference] public List<IStep> several = new List<IStep>(); // expect: PCS0570
    public Walk[] row; // expect: PCS0570
    [field: SerializeReference] public IStep Next { get; set; } // expect: PCS0570
    [SerializeReference] public Leg leg; // expect: PCS0570
    public List<Trip> trips = new List<Trip>();
    public Gate gate;
    public Sign sign;
    public List<IStep> steps = new List<IStep>();
    public IStep last;
    IStep unset;
    public Shape shape;
    public int total;

    [Simulate] public void OnTick()
    {
        total += picked.Size() + several.Count + row.Length + Next.Size() + leg.length + trips.Count;
        total += sign.cost + gate.toll.cost;
        total += sign.step.Size(); // expect: PCS0566
        total += sign.walk.length; // expect: PCS0566
        total += sign.toll.cost; // expect: PCS0566
        total += sign.leg.length; // expect: PCS0566
        total += sign.Steps();
        steps.Add(new Walk { length = 2 });
        steps.Add(new Jump(3));
        last = steps[0];
        if (last is Jump jump) // expect: PCS0130
            total += jump.height;
        var walk = last as Walk; // expect: PCS0130
        var some = last ?? new Hop(); // expect: PCS0535
        last ??= new Hop(); // expect: PCS0535
        total += last?.Size() ?? 0; // expect: PCS0535
        total += unset.Size(); // expect: PCS0942
        IStep none = null;
        total += none.Size(); // expect: PCS0942
        steps.Add(new Jump(1) { height = 2 }); // expect: PCS0109
        total += walk.length + some.Size() + walked.Size() + shape.Area; // expect: PCS0547
    }
}
