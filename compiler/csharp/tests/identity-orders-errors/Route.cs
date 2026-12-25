// The hierarchies of Steps.cs where an identity keeps them.

using System.Collections.Generic;
using PurrNet.Cheetah;
using UnityEngine;
using static PurrNet.Cheetah.Match;

public class Route : SimulatedIdentity
{
    [SerializeReference] public IStep picked; // expect: PCS0570
    public Walk walked; // expect: PCS0570
    public List<IStep> steps = new List<IStep>();
    public IStep last;
    IStep unset;
    public Shape shape;
    public int total;

    [Simulate] public void OnTick()
    {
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
