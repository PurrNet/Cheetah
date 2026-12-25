using Godot;
using PurrNet.Cheetah;

// A player. Its owner moves with WASD or the arrows and fires with Space or the left mouse button.
// After three hits the shooter scores and the player returns to its corner.
public partial class Player : SimulatedRigidBody3D
{
    [Export] public float Speed = 6f;
    [Export] public PackedScene BulletScene;
    public int Hp = 3;
    public int Score;
    public int Number;
    public Vector3 Home;
    public int Reload;

    [Local] float flash;
    [Local] public int ViewCount;
    [Local] public int HitLocalCount;
    [Local] public int RestartLocalCount;

    [On<Events.EarlySpawned>]
    void Setup()
    {
        Hp = 3;
    }

    [Simulate, With<Owner>]
    void Step()
    {
        var move = Input.GetVector("move_left", "move_right", "move_forward", "move_back");
        var direction = new Vector3(move.X, 0f, move.Y);
        LinearVelocity = direction * Speed;
        if (direction.LengthSquared() > 0f)
            Quaternion = Basis.LookingAt(direction).GetRotationQuaternion();
        if (Reload > 0)
            Reload -= 1;
        if (Reload == 0 && Input.IsActionPressed("fire"))
        {
            var bullet = BulletScene.Instantiate<Bullet>();
            bullet.Position = Position - Basis.Z * 0.9f;
            bullet.Quaternion = Quaternion;
            bullet.Shooter = this;
            AddSibling(bullet);
            Reload = 8;
        }
    }

    [On<Damaged>]
    void Hurt(Damaged d)
    {
        Hp -= d.Amount;
        if (Hp > 0) return;
        d.From.Send(new Scored { Points = 1 });
        Hp = 3;
        Position = Home;
    }

    [On<Scored>]
    void AddScore(Scored s)
    {
        Score += s.Points;
    }

    [On<Restarted>]
    void Reset()
    {
        Hp = 3;
        Score = 0;
        Position = Home;
    }

    [On<Damaged>, Local]
    void OnHit(Damaged d)
    {
        flash = 0.25f;
        HitLocalCount += 1;
    }

    [On<Restarted>, Local]
    void OnRestarted(Restarted r)
    {
        RestartLocalCount += 1;
    }

    [View]
    void RenderVisuals()
    {
        ViewCount += 1;
        flash = Mathf.Max(flash - (float)GetProcessDeltaTime(), 0f);
        var mesh = GetNodeOrNull<MeshInstance3D>("Body");
        if (mesh != null)
        {
            var material = mesh.GetSurfaceOverrideMaterial(0) as StandardMaterial3D;
            if (material == null)
            {
                material = new StandardMaterial3D();
                mesh.SetSurfaceOverrideMaterial(0, material);
            }
            var color = DemoColors.Of(Number);
            material.AlbedoColor = Hp > 1 ? color : color.Lerp(Colors.White, 0.6f);
            if (flash > 0f)
                material.AlbedoColor = new Color(1f, 0.15f, 0.1f);
        }
        var label = GetNodeOrNull<Label3D>("Label");
        if (label != null)
            label.Text = $"{(IsOwner ? "you  " : "")}{DemoColors.NameOf(Number)}  {Score}";
    }

    public bool GetIsOwner() => IsOwner;
    public bool GetAlive() => Alive;
    public int GetViewCount() => ViewCount;
    public int GetHitLocalCount() => HitLocalCount;
    public int GetRestartLocalCount() => RestartLocalCount;
}
