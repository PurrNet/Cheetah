// Objects turned off and on through methods of the game's own, as a script calls them: an extension method on
// GameObject, a helper that asks with `?.`, one called on a reference with `?.`, a method of the script's own and one of
// the object's, each the simulation's code as the `SetActive` in it is. A menu's own code turns its panel by the same
// ones (Menu.cs). compiler/tests/e2e/identity_active_helpers_test.c ticks the Purr this lowers to.

using PurrNet.Cheetah;
using UnityEngine;
using static PurrNet.Cheetah.Match;

[assembly: Settings(title = "Active helpers", tickRate = 30, maxPlayers = 1)]

public struct Main : IScene { }

public static class Game
{
    [On<Events.EarlySpawned>, With<Main>]
    static void Setup(Events.EarlySpawned spawned)
    {
        var extended = Spawn(new Lamp()).GetComponent<Lamp>();
        var asked = Spawn(new Lamp()).GetComponent<Lamp>();
        var given = Spawn(new Lamp()).GetComponent<Lamp>();
        var own = Spawn(new Lamp()).GetComponent<Lamp>();
        var itself = Spawn(new Lamp()).GetComponent<Lamp>();
        var named = Spawn(new Lamp()).GetComponent<Lamp>();
        Spawn(new Switch { extended = extended, asked = asked, given = given, own = own, itself = itself, named = named });
    }
}

public static class Turns
{
    // On GameObject, called on the object: what it is called on is its first parameter
    public static void Turn(this GameObject obj, bool on) => obj.SetActive(on); // expect: PCS0938

    // ...one that takes another, whose arguments are one along
    public static void TurnBoth(this GameObject obj, GameObject other, bool on)
    {
        obj.SetActive(on); // expect: PCS0938
        other.SetActive(on); // expect: PCS0938
    }

    // `?.` asks whether there is one, as `if (obj != null)` does
    public static void TurnAny(GameObject obj, bool on) => obj?.SetActive(on);
}
