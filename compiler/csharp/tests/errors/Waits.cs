// A wait inside a loop over a query's rows, in static methods: the rows are written here, and so is the list of
// entities a loop that waits goes over. (An identity's loop over `FindAll<T>()` keeps that list itself:
// ../identity-found-waits.)

using PurrNet.Cheetah;

public struct Crate : IComponent
{
    public int weight;
}

public struct Loader : IComponent
{
    public int lifted;
}

public struct CrateRow : IRow
{
    public Entity entity;
    public Crate crate;
}

public static class Waits
{
    [On<Events.EarlySpawned>]
    static async PurrTask Lift(Events.EarlySpawned spawned, Loader loader, Query<CrateRow> crates)
    {
        foreach (var row in crates) // expect: PCS0508
        {
            loader.lifted += row.crate.weight;
            await Wait.Ticks(1);
        }
    }
}
