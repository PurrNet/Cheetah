// What a handler of an event that comes to this machine alone can't do, each with what to write: hand the reason to code
// of the engine's (a [ViewCall] can't be sent from there either), or set one of the engine's objects itself. A [Local]
// static field takes it to a script.

using PurrNet.Cheetah;
using UnityEngine;

public static class Banner
{
    public static UnityEngine.UI.Text text;

    public static void Show(string what) => text.text = what;
}

public class Lobby : SimulatedIdentity
{
    [Local] public static string why = "";

    [On<Events.Disconnected>, Local]
    static void Gone(Events.Disconnected gone)
    {
        why = gone.message;
        Banner.Show(gone.message); // expect: PCS0548
        Object.FindAnyObjectByType<UnityEngine.UI.Text>().text = gone.message; // expect: PCS0510
    }

    [On<Events.Disconnected>, Local]
    void Mine(Events.Disconnected gone) => why = gone.message; // expect: PCS0531
}
