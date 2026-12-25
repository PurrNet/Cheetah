using Godot;
using PurrNet.Cheetah;
using static PurrNet.Cheetah.Match;

public partial class Spawner : SimulatedIdentity
{
    [Export] public PackedScene DroneScene;
    public int Spawned;

    [On<Events.EarlySpawned>, With<Main>]
    static void Init(Events.EarlySpawned e)
    {
        Spawn(new Spawner());
    }

    [Simulate]
    public void Tick()
    {
        if (Spawned == 0)
        {
            var drone = DroneScene.Instantiate<Drone>();
            float angle = 0.5f;
            drone.Position = new Vector3(Mathf.Cos(angle), 0f, Mathf.Sin(angle));
            drone.Heat = 2.0f;
            AddChild(drone);
            var child = DroneScene.Instantiate<Drone>();
            drone.AddChild(child);
            Spawned = 1;
        }
    }
}
