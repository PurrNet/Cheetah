using Godot;
using PurrNet.Cheetah;
using static PurrNet.Cheetah.Match;

public partial class C11Resting : SimulatedIdentity
{
    public int Kind;

    [On<Events.EarlySpawned>, With<Main>]
    static void Setup(Events.EarlySpawned e)
    {
        for (int i = 0; i < 500; i++)
        {
            Spawn(new C11Mover { Phase = i * 0.05f, Speed = 1.5f },
                new PurrNet.Cheetah.Builtins.Transform { localPosition = new Vector3(i * 0.1f, 0.0f, 0.0f) });
            Spawn(new C11Resting { Kind = i },
                new PurrNet.Cheetah.Builtins.Transform { localPosition = new Vector3(i * 0.1f, 2.0f, 10.0f) });
        }
    }
}
