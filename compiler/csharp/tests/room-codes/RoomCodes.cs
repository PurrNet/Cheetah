// A room of the code the game gives: `Session.Open(code: ...)`, in what is this machine's own

using PurrNet.Cheetah;

public struct Main : IScene { }

public static class RoomCodes
{
    [On<Events.Connected>, Local]
    static void Arrived(Events.Connected connected)
    {
        Session.Open(code: "K7QF2M");
        Session.Open("FRXDAY");
        Session.Open(7777);
        Session.Open();
    }
}
