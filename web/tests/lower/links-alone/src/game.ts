// Links in a game where nobody walks: findPath goes over them. And their settings in structs, a map and by a name
import { defineEntity, Events, Geometry, Navigation, on, PathStatus, PurrNavMeshLink, Simulated, simulate, Vec2, Vec3, type i32, type PurrNavMeshLinkOptions } from "@purrnet/cheetah";
type Way = { link: PurrNavMeshLinkOptions; open: boolean };
export class Floor extends Simulated {
    way: Way = { link: { endPoint: Vec3.up }, open: true };
    ways: Way[] = [];
    by = new Map<i32, PurrNavMeshLinkOptions>();
    ok = false; busy = false;
    @on(Events.PlayerJoined) static joined() { Floor.spawn({}); LinkEntity.spawn({}); }
    @on(Events.Spawned) lay() {
        const mesh = new Geometry.Mesh();
        mesh.addGrid(Vec3.zero, new Vec2(4, 4), 2, 2);
        Navigation.setGround(this, Navigation.NavMesh.fromMesh(mesh), 0.5, 0.3);
    }
    @simulate look() {
        this.ok = Navigation.findPath(Vec3.zero, Vec3.one).status === PathStatus.Complete;
        this.way = { link: { endPoint: Vec3.right }, open: false };
        this.ways.push({ link: { ...this.way.link, width: 2 }, open: true });
        this.by.set(3, { endPoint: Vec3.up });
        const one = this.by.get(3);
        if (one) Navigation.setLinks(this, [one, this.way.link]);
        const all = this.ways.filter(w => w.open).map(w => w.link);
        Navigation.setLinks(this, all);
        Navigation.setLinks(this, this.ok ? [{ endPoint: Vec3.up }] : []);
        const pick = this.ok ? { endPoint: Vec3.up } : { endPoint: Vec3.right, width: 1 };
        Navigation.setLinks(this, [pick]);
    }
    @simulate two(link: PurrNavMeshLink) { this.busy = link.occupied; }
}
export const LinkEntity = defineEntity({ floor: Floor, link: new PurrNavMeshLink({ endPoint: Vec3.right }) });
