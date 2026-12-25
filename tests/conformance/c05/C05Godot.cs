// C05_determinism_math — Godot 4 .NET (C#) frontend equivalent.
// Uses Godot.Vector3 and Godot.Mathf so normalize/lerp/clamp/trig lower 1-to-1 to Purr's Math.*.
// C05GodotRandomProbe.cs has the scene's other class, which rolls.

using Godot;
using PurrNet.Cheetah;
using static PurrNet.Cheetah.Match;

[assembly: Settings(title = "c05", tickRate = 60)]

public struct Main : IScene { }

public partial class C05Orbiter : SimulatedIdentity
{
    public Vector3 velocity = new Vector3(0.5f, 1.25f, -0.5f);
    public float phase = 0.25f;
    public float energy = 1.0f;
    public int rng = 12345;
    public int ticks = 0;

    [Simulate]
    void Tick()
    {
        float dt = Match.DeltaTime;
        ticks += 1;
        rng = rng * 1103515245 + 12345;
        int rollBits = (rng >> 8) & 65535;
        float roll = (float)rollBits / 65536.0f;

        phase = phase + dt * (1.5f + roll * 0.5f);
        float sx = Mathf.Sin(phase);
        float cx = Mathf.Cos(phase * 0.75f);
        float steer = Mathf.Atan2(sx, cx + 1.5f);
        Vector3 forceDir = new Vector3(sx, cx * 0.5f, Mathf.Sin(steer + roll)).Normalized();

        Vector3 pos = Position;
        float dist = pos.Length();
        Vector3 radial = (pos + new Vector3(0.0f, 0.125f, 0.0f)).Normalized();
        float align = forceDir.Dot(radial);
        float damping = Mathf.Max(0.75f, Mathf.Min(0.98f, 0.95f - Mathf.Abs(align) * 0.1f));
        float boost = Mathf.Sqrt(dist + 1.0f) * 0.25f;

        Vector3 targetVel = (forceDir * (2.0f + boost)) - (radial * (dist * 0.5f));
        float blend = Mathf.Max(0.0f, Mathf.Min(1.0f, dt * 4.0f + roll * 0.0625f));
        velocity = (velocity * damping).Lerp(targetVel, blend);
        Position = pos + velocity * dt;
        energy = Mathf.Max(0.0f, Mathf.Min(100.0f, energy * 0.99f + velocity.Length() * dt));
    }

    [On<Events.EarlySpawned>, With<Main>]
    static void Setup(Events.EarlySpawned spawned)
    {
        Spawn(new C05Orbiter(), new PurrNet.Cheetah.Builtins.Transform { localPosition = new Vector3(1.5f, 0.25f, -0.75f) });
        Spawn(new C05RandomProbe(), new PurrNet.Cheetah.Builtins.Transform());
    }
}
