// The scene and what is spawned: seven alarms, each told what to do in which tick, two bells, a siren, a beacon and a
// dawn.

using PurrNet.Cheetah;
using PurrNet.Cheetah.Builtins;
using Unity.Mathematics;
using static PurrNet.Cheetah.Match;

[assembly: Settings(title = "Stops", tickRate = 10, maxPlayers = 1)]

public struct Main : IScene { }

public static class Support
{
    [On<Events.EarlySpawned>, With<Main>]
    static void Setup(Events.EarlySpawned spawned)
    {
        Spawn(new Alarm { again = 5 });                 // Nothing cancelled or stopped
        Spawn(new Alarm { cancelRing = 3, again = 5 }); // The ring cancelled, and asked for again
        Spawn(new Alarm { cancelAll = 4 });             // Every later call cancelled
        Spawn(new Alarm { stopFlash = 3 });             // One coroutine stopped by its name
        Spawn(new Alarm { stopBlink = 4 });             // ...the other, in its wait of seconds
        Spawn(new Alarm { stopBlink = 7 });             // ...and in its WaitUntil
        Spawn(new Alarm { stopAll = 2 });               // Every coroutine stopped
        Spawn(new Bell(), new Transform());
        Spawn(new Bell { cancelAt = 2 }, new Transform());
        Spawn(new Siren());                             // Stopped by a name it wasn't started by
        Spawn(new Beacon());                            // Started by its call and by its name, stopped by the name
        Spawn(new Dawn());                              // Its Start stopped by its name; a value widened, a value left out
    }
}
