// C05_determinism_math — Unity (C#) frontend equivalent.
// Uses Unity.Mathematics.math so normalize/lerp/clamp lower 1-to-1 to Purr's Math.*
// (note: UnityEngine.Vector3.normalized lowers to `v / Math.Length(v)` whereas Purr's
// Math.Normalize uses `purr_rsqrt_f(dot) * v`, which can differ by 1 ULP).
// C05RandomProbe.cs has the scene's other class, which rolls (one SimulatedIdentity a file, PCS0526).

using PurrNet.Cheetah;
using Unity.Mathematics;
using UnityEngine;
using static PurrNet.Cheetah.Match;

[assembly: Settings(title = "c05", tickRate = 60)]

public struct Main : IScene { }

public class C05Orbiter : SimulatedIdentity
{
    public float3 velocity = new float3(0.5f, 1.25f, -0.5f);
    public float phase = 0.25f;
    public float energy = 1.0f;
    public int rng = 12345;
    public int ticks = 0;

    [Simulate]
    void Tick()
    {
        float dt = Match.deltaTime;
        ticks += 1;
        rng = rng * 1103515245 + 12345;
        int rollBits = (rng >> 8) & 65535;
        float roll = (float)rollBits / 65536.0f;

        phase = phase + dt * (1.5f + roll * 0.5f);
        float sx = math.sin(phase);
        float cx = math.cos(phase * 0.75f);
        float steer = math.atan2(sx, cx + 1.5f);
        float3 forceDir = math.normalize(new float3(sx, cx * 0.5f, math.sin(steer + roll)));

        float3 pos = transform.localPosition;
        float dist = math.length(pos);
        float3 radial = math.normalize(pos + new float3(0.0f, 0.125f, 0.0f));
        float align = math.dot(forceDir, radial);
        float damping = math.max(0.75f, math.min(0.98f, 0.95f - math.abs(align) * 0.1f));
        float boost = math.sqrt(dist + 1.0f) * 0.25f;

        float3 targetVel = (forceDir * (2.0f + boost)) - (radial * (dist * 0.5f));
        float blend = math.max(0.0f, math.min(1.0f, dt * 4.0f + roll * 0.0625f));
        velocity = math.lerp(velocity * damping, targetVel, blend);
        transform.localPosition = pos + velocity * dt;
        energy = math.max(0.0f, math.min(100.0f, energy * 0.99f + math.length(velocity) * dt));
    }

    [On<Events.EarlySpawned>, With<Main>]
    static void Setup(Events.EarlySpawned spawned)
    {
        Spawn(new C05Orbiter(), new PurrNet.Cheetah.Builtins.Transform { localPosition = new float3(1.5f, 0.25f, -0.75f) });
        Spawn(new C05RandomProbe(), new PurrNet.Cheetah.Builtins.Transform());
    }
}
