// A static [Simulate] method reads and sets where the object of a component it takes is: with a body of the
// simulation's own, with none, and of a class some of whose objects have one.

using PurrNet.Cheetah;
using UnityEngine;

[assembly: Settings(title = "Static ticks that move", tickRate = 50, maxPlayers = 1)]

public struct Main : IScene { }

public static class Rules
{
    [Simulate]
    static void MoveSign(Sign sign)
    {
        sign.seen = sign.transform.position.x + sign.transform.rotation.y;
        sign.transform.position = new Vector3(1, 2, 3);
        sign.transform.position += Vector3.up;
        sign.transform.rotation = Quaternion.identity;
    }

    [Simulate]
    static void MoveCar(Car car)
    {
        car.seen = car.transform.position.x + car.transform.rotation.y;
        car.transform.position = new Vector3(1, 2, 3);
        car.transform.position += Vector3.up;
        car.transform.rotation = Quaternion.identity;
    }

    [Simulate]
    static void MoveCrate(Crate crate)
    {
        crate.seen = crate.transform.position.x + crate.transform.rotation.y;
        crate.transform.position = new Vector3(1, 2, 3);
        crate.transform.position += Vector3.up;
        crate.transform.rotation = Quaternion.identity;
    }
}
