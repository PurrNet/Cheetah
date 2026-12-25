// A static [View]: plain C# Unity's runner calls after the objects' views, handed what a static [Simulate] is (the
// facts' `staticViews`): once a frame with the singletons alone, or once for each entity that has the components and
// classes it takes and its filters keep. It writes no Purr, and reaches Unity's objects as a class's [View] does; with
// [Native] it would be the simulation's code instead.
using UnityEngine;
using PurrNet.Cheetah;
using PurrNet.Cheetah.Builtins;

public struct Banner : IComponent { public float hue; }

// This machine's own singleton, which a static [View] keeps what it counts in
[Local] public struct Hud : ISingleton { public int knights; }

public static class Board
{
    [View]
    static void ShowTick(in PurrNet.Cheetah.Builtins.Time time, Session session)
    {
        Camera.main.fieldOfView = 60 + time.tick % 10;
    }

    // Each Knight with a Banner this machine owns: the class's object, its component, the entity, and this machine's
    // singleton, written back once the knights are gone through
    [View, WithOwnership]
    static void Mark(Knight knight, in Banner banner, Entity self, ref Hud hud)
    {
        hud.knights++;
        knight.renderer.material.color = Color.HSVToRGB(banner.hue, 1, 1);
    }

    // Each Crate's object that has no Banner
    [View, Without<Banner>]
    static void Bare(Crate crate) { }

    // As the server confirmed them ([Verified], the frame's confirmed packet): each entity with a Banner as it is
    // predicted and as it was confirmed (one whose spawn isn't confirmed yet is passed by), and a confirmed singleton
    [View]
    static void Settling(in Banner banner, [Verified] in Banner confirmed, [Verified] in PurrNet.Cheetah.Builtins.Time time)
    {
        Camera.main.fieldOfView = 60 + (banner.hue - confirmed.hue) * time.tick;
    }

    // Every entity the confirmed world has a Banner on: its components all [Verified], it goes through the confirmed rows
    [View]
    static void Settled([Verified] Banner banner, Entity self) { }
}
