// Text handed to a View and to a [ViewCall]: the event that carries the line's values carries its text too, as the
// line had it. A local, the class's own field the simulation writes, another entity's field read through a
// reference, text put together at the line, a parameter's default.
using PurrNet.Cheetah;
using UnityEngine.UI;

public partial class Herald : SimulatedIdentity
{
    public Herald rival;
    public string title = "Herald";
    public int beaten;
    public Text log;
    public Text banner;

    [Simulate]
    void Update()
    {
        beaten++;
        if (beaten == 2)
        {
            title = "Herald the " + beaten;
            View(() => banner.text = title);                          // its own field, as this line has it
        }
        string local = "beaten " + beaten;
        if (beaten == 3) View(() => log.text = local);                // a local
        if (rival != null && beaten == 4) // expect: PCS0902
            View(() => log.text = rival.title + " fell");             // another entity's, through a reference // expect: PCS0902
        if (beaten == 5) Announce(title, loud: true);
        if (beaten == 6) Announce("a draw");                          // ...the defaults of the two left out
        if (beaten == 7 && rival != null) rival.Announce(local + "!", by: title); // expect: PCS0902
        if (beaten == 8) Town.Cry(title + " is done", beaten);        // a static one
        char mark = title[0];
        if (beaten == 9) View(() => log.text = "Signed " + mark);     // a character, and one as a [ViewCall]'s value
        if (beaten == 10) Sign(mark);                                 // ...its default a character, and several members at once
    }

    [ViewCall]
    public void Announce(string words, bool loud = false, string by = "the herald") => log.text = by + (loud ? " shouts " : " says ") + words;

    [ViewCall]
    public void Sign(char mark, char after = '.', Inks inks = Inks.Red | Inks.Blue) => log.text = mark.ToString() + after + inks;
}

[System.Flags]
public enum Inks { None, Red, Blue, Gold = 4 }

public static partial class Town
{
    public static string last = "";
    public static int cries;

    [ViewCall]
    public static void Cry(string words, int times)
    {
        last = words;
        cries += times;
    }
}
