// The game of ../identity-data-note written by hand with structs in static methods: its twin, whose schedule must
// be this one's. What a data class of the game's is there is a struct here, as a person writes it: a wave is copied
// where it is read, a slot's number is changed where it is, and what changes a slot's text or calls its method takes
// the slot out of its list and puts it back. Each system has the name the identity's method lowers to, so the two
// schedules are compared as they are.

using System.Collections.Generic;
using PurrNet.Cheetah;
using static PurrNet.Cheetah.Match;

[assembly: Settings(title = "Data", tickRate = 30, maxPlayers = 2)]

public struct Main : IScene { }

public struct Wave
{
    public int count;
    [Default(1f)] public float rate;
    [Default("wave")] public string title;
}

public struct Slot
{
    public int count;
    [Default("")] public string item;

    public void Take(int amount) => count -= amount;
}

public struct WaveSpawner : IComponent
{
    public List<Wave> waves;
    public Wave current;
    public int index;
    public int sent;
    public float wait;
}

public struct Inventory : IComponent
{
    public List<Slot> slots;
    public int selected;
    public int used;
}

public struct Shop : IComponent
{
    public Entity customer;
    public int sold;
}

public static class Data
{
    [Simulate]
    static void Inventory_Update(ref Inventory inventory)
    {
        if (inventory.slots.Count == 0) return;
        var slot = inventory.slots[inventory.selected];
        slot.count--;
        if (slot.count <= 0) slot.item = "";
        inventory.slots[inventory.selected] = slot;
        for (int i = 0; i < inventory.slots.Count; i++)
        {
            var each = inventory.slots[i];
            each.Take(1);
            inventory.slots[i] = each;
        }
        foreach (var each in inventory.slots) inventory.used += each.count;
        inventory.selected = (inventory.selected + 1) % inventory.slots.Count;
    }

    [Simulate]
    static void Shop_Sell(ref Shop shop, ref World world)
    {
        if (!world.Has<Inventory>(shop.customer)) return;
        world.Edit(shop.customer, (ref Inventory customer) =>
        {
            var first = customer.slots[0];
            Fill(ref first, "potion");
            customer.slots[0] = first;
        });
        shop.sold++;
    }

    static void Fill(ref Slot slot, string item)
    {
        slot.item = item;
        slot.count++;
    }

    [On<Events.EarlySpawned>, With<Main>]
    static void Setup(Events.EarlySpawned spawned)
    {
        Spawn(new WaveSpawner { waves = new List<Wave> { new Wave { count = 2 }, new Wave { count = 4, rate = 2f } } });
        var inventory = Spawn(new Inventory { slots = new List<Slot> { new Slot { count = 1, item = "key" }, new Slot { count = 3 } } });
        Spawn(new Shop { customer = inventory });
    }

    [Simulate]
    static void WaveSpawner_Update(ref WaveSpawner waveSpawner)
    {
        if (waveSpawner.index >= waveSpawner.waves.Count) return;
        Wave wave = waveSpawner.waves[waveSpawner.index];
        waveSpawner.sent += wave.count;
        waveSpawner.wait = wave.count / wave.rate;
        waveSpawner.current = wave;
        waveSpawner.index++;
    }
}
