using Godot;
using PurrNet.Cheetah;

// A target that slides back and forth. After three hits the shooter scores and the target returns three seconds later.
public partial class Target : SimulatedAnimatableBody3D
{
    [Export] public float Sway = 2f;
    [Export] public float Pace = 1f;
    public int Hp = 3;
    public bool Down;
    public Vector3 Home;
    public float Clock;
    public int Falls;

    [Local] float flash;
    [Local] public int ViewCount;
    [Local] public int HitLocalCount;

    [On<Events.EarlySpawned>]
    void Setup()
    {
        Home = Position;
    }

    [Simulate]
    void Step()
    {
        if (Down) return;
        Clock += Match.DeltaTime;
        Position = Home + Vector3.Right * Mathf.Sin(Clock * Pace) * Sway;
    }

    [On<Damaged>]
    async PurrTask Hurt(Damaged d)
    {
        if (Down) return;
        Hp -= d.Amount;
        if (Hp > 0) return;
        d.From.Send(new Scored { Points = 1 });
        int fallNumber = Falls;
        Down = true;
        Position = Home + Vector3.Down * 5f;
        await Wait.Seconds(3f);
        if (Falls == fallNumber)
            Rise();
    }

    void Rise()
    {
        Down = false;
        Hp = 3;
        Clock = 0f;
        Position = Home;
    }

    [On<Restarted>]
    void Reset()
    {
        Falls += 1;
        Rise();
    }

    [On<Damaged>, Local]
    void OnHit(Damaged d)
    {
        flash = 0.2f;
        HitLocalCount += 1;
    }

    [View]
    void RenderVisuals()
    {
        ViewCount += 1;
        flash = Mathf.Max(flash - (float)GetProcessDeltaTime(), 0f);
        var mesh = GetNodeOrNull<MeshInstance3D>("Ball");
        if (mesh != null)
        {
            var material = mesh.GetSurfaceOverrideMaterial(0) as StandardMaterial3D;
            if (material == null)
            {
                material = new StandardMaterial3D();
                mesh.SetSurfaceOverrideMaterial(0, material);
            }
            material.AlbedoColor = Hp >= 3
                ? new Color(0.95f, 0.95f, 0.95f)
                : (Hp == 2 ? new Color(1f, 0.7f, 0.3f) : new Color(1f, 0.3f, 0.2f));
            if (flash > 0f)
                material.AlbedoColor = new Color(1f, 1f, 0.4f);
        }
    }

    public int GetViewCount() => ViewCount;
    public int GetHitLocalCount() => HitLocalCount;
}
