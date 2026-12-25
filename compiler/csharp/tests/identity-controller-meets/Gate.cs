// A trigger the strider walks through: it hears it come in and go out, once each
using PurrNet.Cheetah;

public class Gate : SimulatedIdentity
{
    public int entered, left;

    [On<Events.Touched>]
    void OnTouched(Events.Touched t)
    {
        if (t.trigger && t.other.GetComponent<Strider>() != null)
            entered += 1;
    }

    [On<Events.Parted>]
    void OnParted(Events.Parted p)
    {
        if (p.trigger && p.other.GetComponent<Strider>() != null)
            left += 1;
    }
}
