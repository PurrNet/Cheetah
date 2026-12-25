import {
    Audience,
    Events,
    Geometry,
    Navigation,
    PathStatus,
    Simulated,
    Vec2,
    Vec3,
    Visibility,
    on,
    type i32,
} from "@purrnet/cheetah";

export class SecretVault extends Simulated {
    code: i32 = 42;
    navBuilt = false;
    navTriangles: i32 = 0;
    navCorners: i32 = 0;
    rayBlocked = false;
    nearestFound = false;

    @on(Events.PlayerJoined)
    static onJoin(e: Events.PlayerJoined) {
        const vault = SecretVault.spawn({ position: Vec3.zero, owner: e.player });
        const aud = Audience.only(e.player);
        aud.add(e.player);
        const grp = Visibility.createGroup(aud);
        Visibility.set(grp, aud);
        Visibility.setGroup(vault, grp);
        Visibility.setComponent(vault, SecretVault, aud);
        Visibility.setComponent(vault, SecretVault, grp);
        Visibility.resetComponent(vault, SecretVault);
        Visibility.destroyGroup(grp);
    }

    @on(Events.EarlySpawned)
    buildNav() {
        const mesh = new Geometry.Mesh();
        mesh.addGrid(Vec3.zero, new Vec2(12, 12), 4, 4);
        const nav = Navigation.NavMesh.fromMesh(mesh);
        this.navBuilt = nav.built;
        this.navTriangles = nav.triangleCount();
        const near = nav.nearest(new Vec3(-4, 0, -4));
        this.nearestFound = near.found && near.triangle >= 0;
        const ray = nav.raycast(new Vec3(-4, 0, -4), new Vec3(4, 0, 4));
        this.rayBlocked = ray.hit;
        const path = nav.findPath(new Vec3(-4, 0, -4), new Vec3(4, 0, 4));
        if (path.status === PathStatus.Complete) {
            this.navCorners = path.corners.length;
        }
    }
}
