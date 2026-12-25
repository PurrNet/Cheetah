using PurrNet;
using PurrNet.Cheetah;

public struct Name : IComponent
{
    public string value;
}

public static class Names
{
    [Command]
    static void Rename(string name, ref Name mine, [Sender] PlayerID sender) => mine.value = name;

    [View, Native]
    static void Menu(in Name name)
    {
        if (name.value.Length == 0) PurrCommands.Rename("Ada");
    }
}
