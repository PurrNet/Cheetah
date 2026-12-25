using PurrNet.Cheetah;

// How a command is sent, said of what isn't one
public class Bell : SimulatedIdentity
{
    public int rung;

    [Simulate, Secret]
    void Swing() => rung++; // expect: PCS0009

    [Unordered]
    void Strike() => rung++; // expect: PCS0009

    [Dev, Command, Local, Secret]
    void Ring() { } // expect: PCS0009

    [Simulate]
    void Tick() => Strike();
}
