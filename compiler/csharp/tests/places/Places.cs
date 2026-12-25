// The game of ../identity-places written by hand in static methods: its twin, whose schedule must be this one's. Each
// system reads and changes what a careful person would for the same work: an entity's own Transform where it is, what
// is above it or another entity's through the World, a change of another entity's in an Edit. Where the identity's
// method says one thing many ways (every member that reads a rotation), this one says it once. Each system has the
// name the identity's method lowers to, so the two schedules are compared as they are.

using PurrNet.Cheetah;
using PurrNet.Cheetah.Builtins;
using Unity.Mathematics;
using static PurrNet.Cheetah.Match;

[assembly: Settings(title = "Places", tickRate = 30, maxPlayers = 2)]

public struct Main : IScene { }

public struct Mark : IComponent
{
    public Entity next;
    public float3 seen;
}

public struct Mover : IComponent
{
    public Entity target;
    public float3 at;
    public float3 aim;
    public quaternion facing;
    [Default(90f)] public float turn;
}

public struct Pusher : IComponent
{
    public Entity target;
    public Entity other;
    public float3 at;
    public float3 aim;
    public quaternion facing;
    [Default(90f)] public float turn;
}

public struct Reader : IComponent
{
    public Entity target;
    public float3 at;
    public float far;
    public bool near;
}

public struct Seeker : IComponent
{
    public Entity target;
    public float3 at;
    public float3 aim;
    public quaternion facing;
    public float4x4 matrix;
    [Default(4f)] public float reach;
}

public static class Places
{
    // ---- What Unity means by a rotation in the world: an entity's own after what is above it ----

    // The rotation of what a matrix places: where its z axis points, with its y axis up
    static quaternion RotationOf(float4x4 matrix) => quaternion.LookRotation(matrix.c2.xyz, matrix.c1.xyz);

    // An entity's rotation in the world, from what is above it and its own
    static quaternion InWorld(float4x4 above, quaternion rotation) => math.mul(RotationOf(above), rotation);

    // The rotation an entity keeps to have `rotation` in the world
    static quaternion Kept(float4x4 above, quaternion rotation) => math.mul(math.inverse(RotationOf(above)), rotation);

    [On<Events.EarlySpawned>, With<Main>]
    static void Setup(Events.EarlySpawned spawned)
    {
        var mark = Spawn(new Mark(), new Transform());
        Spawn(new Seeker { target = mark }, new Transform());
        Spawn(new Mover { target = mark }, new Transform());
        Spawn(new Pusher { target = mark }, new Transform());
        Spawn(new Reader { target = mark }, new Transform());
    }

    [Simulate]
    static void Mark_Watch(in Transform transform, ref Mark mark) => mark.seen = transform.localPosition;

    // ---- Mover: changes of its own Transform ----

    [Simulate]
    static void Mover_Sets(ref Transform transform, in Mover mover, World world, Entity entity)
    {
        transform.localRotation = Kept(world.ParentToWorld(entity), mover.facing);
        // A turn after the rotation in the world is the same turn after the entity's own
        transform.localRotation = math.mul(transform.localRotation, quaternion.Euler(math.radians(new float3(0, mover.turn, 0))));
    }

    [Simulate]
    static void Mover_Moves(ref Transform transform, in Mover mover, World world, Entity entity)
    {
        transform.position += math.rotate(InWorld(world.ParentToWorld(entity), transform.localRotation), mover.aim);
        transform.position += math.rotate(InWorld(world.ParentToWorld(mover.target), world.Get<Transform>(mover.target).localRotation), mover.aim); // expect: PCS0938
    }

    [Simulate]
    static void Mover_Turns(ref Transform transform, in Mover mover, World world, Entity entity)
    {
        // About the world's axes: the turn as what is above the entity sees it, before its own rotation
        var above = RotationOf(world.ParentToWorld(entity));
        var turn = quaternion.Euler(math.radians(mover.aim));
        transform.localRotation = math.mul(math.mul(math.inverse(above), math.mul(turn, above)), transform.localRotation);
    }

    [Simulate]
    static void Mover_Looks(ref Transform transform, in Mover mover, World world, Entity entity)
    {
        transform.localRotation = Kept(world.ParentToWorld(entity), quaternion.LookRotation(mover.at - transform.position, new float3(0, 1, 0)));
        var to = world.LocalToWorld(mover.target).c3.xyz - transform.position; // expect: PCS0938
        transform.localRotation = Kept(world.ParentToWorld(entity), quaternion.LookRotation(to, mover.aim));
    }

    [Simulate]
    static void Mover_Orbits(ref Transform transform, in Mover mover, in Time time, World world, Entity entity)
    {
        var turn = quaternion.AxisAngle(new float3(0, 1, 0), math.radians(mover.turn * time.dt));
        transform.position = mover.at + math.rotate(turn, transform.position - mover.at);
        transform.localRotation = Kept(world.ParentToWorld(entity), math.mul(turn, InWorld(world.ParentToWorld(entity), transform.localRotation)));
        // ...and about another entity's place, which is a read of that entity's Transform (the identity's second
        // RotateAround): what keeps the method on one thread, where the reads above its own entity don't
        var about = world.LocalToWorld(mover.target).c3.xyz; // expect: PCS0938
        var around = quaternion.AxisAngle(math.normalize(mover.aim), math.radians(mover.turn));
        transform.position = about + math.rotate(around, transform.position - about);
        transform.localRotation = Kept(world.ParentToWorld(entity), math.mul(around, InWorld(world.ParentToWorld(entity), transform.localRotation)));
    }

    [Simulate]
    static void Mover_Places(ref Transform transform, in Mover mover, World world, Entity entity)
    {
        transform.position = mover.at;
        transform.localRotation = Kept(world.ParentToWorld(entity), mover.facing);
    }

    [Simulate, With<Mover>]
    static void Mover_Advance(ref Transform transform, in Time time, World world, Entity entity) =>
        transform.position += math.forward(InWorld(world.ParentToWorld(entity), transform.localRotation)) * time.dt;

    [Simulate, With<Mover>]
    static void Mover_AdvanceAlone(ref Transform transform, in Time time) =>
        transform.localPosition += math.mul(transform.localRotation, new float3(0, 0, 1)) * time.dt;

    // ---- Pusher: changes of another entity's Transform ----

    [Simulate]
    static void Pusher_Sets(in Pusher pusher, ref World world)
    {
        var at = pusher.at;
        var facing = Kept(world.ParentToWorld(pusher.target), pusher.facing); // expect: PCS0938
        world.Edit(pusher.target, (ref Transform target) =>
        {
            target.position = at;
            target.localRotation = facing;
            target.localRotation = math.mul(target.localRotation, facing);
        });
    }

    [Simulate]
    static void Pusher_Moves(in Transform transform, in Pusher pusher, ref World world, Entity entity)
    {
        var move = math.rotate(InWorld(world.ParentToWorld(entity), transform.localRotation), pusher.aim);
        var along = math.rotate(InWorld(world.ParentToWorld(pusher.other), world.Get<Transform>(pusher.other).localRotation), pusher.aim); // expect: PCS0938
        world.Edit(pusher.target, (ref Transform target) => { target.position += move + along; }); // expect: PCS0938
    }

    [Simulate]
    static void Pusher_Turns(in Transform transform, in Pusher pusher, ref World world)
    {
        var seen = transform.position;
        var other = world.LocalToWorld(pusher.other).c3.xyz; // expect: PCS0938
        var turn = quaternion.Euler(math.radians(new float3(0, pusher.turn, 0)));
        world.Edit(pusher.target, (ref Transform target) => // expect: PCS0938
        {
            target.localRotation = math.mul(target.localRotation, turn);
            target.localRotation = quaternion.LookRotation(seen - target.position, new float3(0, 1, 0));
            target.localRotation = quaternion.LookRotation(other - target.position, new float3(0, 1, 0));
        });
    }

    [Simulate]
    static void Pusher_Orbits(in Transform transform, in Pusher pusher, ref World world)
    {
        var about = transform.position;
        var turn = quaternion.AxisAngle(new float3(0, 1, 0), math.radians(pusher.turn));
        world.Edit(pusher.target, (ref Transform target) => // expect: PCS0938
        {
            target.position = about + math.rotate(turn, target.position - about);
            target.localRotation = math.mul(turn, target.localRotation);
        });
    }

    [Simulate]
    static void Pusher_Places(in Pusher pusher, ref World world)
    {
        var at = pusher.at;
        var facing = pusher.facing;
        world.Edit(pusher.target, (ref Transform target) => // expect: PCS0938
        {
            target.position = at;
            target.localRotation = facing;
            target.localPosition = at;
        });
    }

    // ---- Reader: one read a statement ----

    [Simulate]
    static void Reader_Twice(ref Reader reader, World world)
    {
        var matrix = world.LocalToWorld(reader.target); // expect: PCS0938
        var place = matrix.c3.xyz;
        reader.far = place.x + place.y;
        reader.at = place + math.transform(matrix, reader.at);
        var way = InWorld(world.ParentToWorld(reader.target), world.Get<Transform>(reader.target).localRotation);
        if (place.y > 0 && place.x > 0) reader.at = math.forward(way) + math.up(way);
        if (reader.near) reader.at = math.right(way) + math.up(way);
    }

    [Simulate]
    static void Reader_Carried(ref Transform transform, ref Reader reader, World world)
    {
        var was = world.LocalToWorld(reader.target).c3.xyz; // expect: PCS0938
        transform.localPosition += new float3(0, 1, 0);
        reader.at = was + world.LocalToWorld(reader.target).c3.xyz;
    }

    [Simulate]
    static void Reader_Returned(ref Reader reader, World world)
    {
        var forward = math.forward(InWorld(world.ParentToWorld(reader.target), world.Get<Transform>(reader.target).localRotation)); // expect: PCS0938
        reader.at = forward * reader.far + forward;
    }

    [Simulate]
    static void Reader_Maybe(ref Reader reader, World world)
    {
        if (reader.near)
        {
            var way = InWorld(world.ParentToWorld(reader.target), world.Get<Transform>(reader.target).localRotation); // expect: PCS0938
            reader.at = math.forward(way) + math.up(way);
        }
        else
        {
            reader.at = new float3(0, 0, 0);
        }
    }

    [Simulate]
    static void Reader_Between(ref Reader reader, World world)
    {
        var before = math.forward(InWorld(world.ParentToWorld(reader.target), world.Get<Transform>(reader.target).localRotation)); // expect: PCS0938
        reader.far += 1;
        reader.at = before + reader.at + math.forward(InWorld(world.ParentToWorld(reader.target), world.Get<Transform>(reader.target).localRotation));
    }

    [Simulate]
    static void Reader_Among(ref Reader reader, World world)
    {
        var forward = math.forward(InWorld(world.ParentToWorld(reader.target), world.Get<Transform>(reader.target).localRotation)); // expect: PCS0938
        reader.at = forward + reader.at * reader.far + forward;
    }

    // ---- Seeker: reads ----

    [Simulate]
    static void Seeker_Own(in Transform transform, ref Seeker seeker, World world, Entity entity)
    {
        seeker.at = transform.position;
        var way = InWorld(world.ParentToWorld(entity), transform.localRotation);
        seeker.facing = way;
        seeker.aim = math.forward(way) + math.up(way) + math.right(way);
        // An entity with no parent's scale; under one, what its matrix in the world gives along its axes
        seeker.at += transform.localScale;
    }

    [Simulate]
    static void Seeker_OwnSpaces(in Transform transform, ref Seeker seeker, World world, Entity entity)
    {
        var matrix = math.mul(world.ParentToWorld(entity), float4x4.TRS(transform.localPosition, transform.localRotation, transform.localScale));
        seeker.matrix = matrix;
        seeker.at = math.transform(matrix, seeker.aim);
        seeker.aim = math.rotate(math.inverse(matrix), seeker.at);
    }

    [Simulate]
    static void Seeker_OwnBoth(in Transform transform, ref Seeker seeker, World world, Entity entity)
    {
        seeker.at = transform.position;
        seeker.facing = InWorld(world.ParentToWorld(entity), transform.localRotation);
    }

    [Simulate]
    static void Seeker_OwnNamed(in Transform transform, ref Seeker seeker, World world, Entity entity) =>
        seeker.aim = math.forward(InWorld(world.ParentToWorld(entity), transform.localRotation)) * seeker.reach;

    // Through a function, which is handed the Transform whole and what is above the entity (the identity's `Ahead`)
    [Simulate]
    static void Seeker_OwnThrough(in Transform transform, ref Seeker seeker, World world, Entity entity) =>
        seeker.at = Ahead(transform, world.ParentToWorld(entity), seeker.reach);

    static float3 Ahead(in Transform transform, float4x4 above, float far) =>
        transform.position + math.forward(InWorld(above, transform.localRotation)) * far;

    [Simulate]
    static void Seeker_Other(ref Seeker seeker, World world)
    {
        seeker.at = world.LocalToWorld(seeker.target).c3.xyz; // expect: PCS0938
        var way = InWorld(world.ParentToWorld(seeker.target), world.Get<Transform>(seeker.target).localRotation);
        seeker.facing = way;
        seeker.aim = math.forward(way) + math.up(way) + math.right(way);
    }

    [Simulate]
    static void Seeker_OtherSpaces(ref Seeker seeker, World world)
    {
        var matrix = world.LocalToWorld(seeker.target); // expect: PCS0938
        seeker.matrix = matrix;
        seeker.at = math.transform(matrix, seeker.aim);
        seeker.aim = math.rotate(InWorld(world.ParentToWorld(seeker.target), world.Get<Transform>(seeker.target).localRotation), seeker.aim);
    }

    [Simulate]
    static void Seeker_OtherBoth(ref Seeker seeker, World world)
    {
        var own = world.Get<Transform>(seeker.target); // expect: PCS0938
        seeker.facing = own.localRotation;
        seeker.at = world.LocalToWorld(seeker.target).c3.xyz + own.localPosition;
        seeker.aim = math.mul(InWorld(world.ParentToWorld(seeker.target), world.Get<Transform>(seeker.target).localRotation), new float3(0, 0, 1));
    }

    [Simulate]
    static void Seeker_OtherChain(ref Seeker seeker, World world)
    {
        seeker.at = world.LocalToWorld(world.Get<Mark>(seeker.target).next).c3.xyz; // expect: PCS0938
        seeker.aim = math.forward(InWorld(world.ParentToWorld(seeker.target), world.Get<Transform>(seeker.target).localRotation));
    }

    [Simulate]
    static void Seeker_Near(in Transform transform, ref Seeker seeker, World world)
    {
        if (!world.Has<Mark>(seeker.target)) return;
        if (math.distance(transform.position, world.LocalToWorld(seeker.target).c3.xyz) < seeker.reach) seeker.aim = new float3(0, 0, 0);
    }

    [Simulate]
    static void Seeker_Before(ref Seeker seeker, World world) => seeker.at = world.GetPrevious<Transform>(seeker.target).localPosition; // expect: PCS0938
}
