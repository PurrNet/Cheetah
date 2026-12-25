// A muzzle flash as a Unity developer writes it: the coroutine and the `Coroutine` that stops it are this machine's
// ([Local], [View]), so the match starts no coroutine at all and the game still has to compile.

using System.Collections;
using PurrNet.Cheetah;
using UnityEngine;

[assembly: Settings(title = "A [Local] Coroutine", tickRate = 50, maxPlayers = 1)]

public struct Main : IScene { }

public struct Fired : IEvent { }

public partial class Gun : SimulatedIdentity
{
    public int shots;
    [Local] int flashes;
    [Local] private Coroutine _muzzleFlashCoroutine;

    [Simulate]
    void Tick()
    {
        shots += 1;
        if (shots % 10 == 0)
            Send(new Fired());
    }

    [On<Fired>, Local]
    void OnFired()
    {
        if (_muzzleFlashCoroutine != null)
            StopCoroutine(_muzzleFlashCoroutine);
        _muzzleFlashCoroutine = StartCoroutine(MuzzleFlash());
    }

    IEnumerator MuzzleFlash()
    {
        flashes += 1;
        yield return new WaitForSeconds(0.05f);
        flashes -= 1;
    }
}
