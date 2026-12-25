using PurrNet.Cheetah;

// What the Inspector wires the gauges' events to
public class Panel : SimulatedIdentity
{
    public int flashes, counted;

    public void Flash() => flashes += 1;

    public void Count(int turns) => counted += turns;
}
