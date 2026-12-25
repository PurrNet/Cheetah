import { Events, Geometry, PurrMeshCollider, Simulated, Vec3, on, type i32 } from "@purrnet/cheetah";

export class Terrain extends Simulated {
    triangles: i32 = 0;
    center: Vec3 = Vec3.zero;

    @on(Events.Started)
    static start(): void {
        Terrain.spawn({});
    }

    @on(Events.EarlySpawned)
    build(): void {
        const mesh = new Geometry.Mesh();
        mesh.addBox(Vec3.zero, new Vec3(4, 1, 4));
        mesh.weld(0.001);
        mesh.recalculateNormals();
        this.triangles = mesh.triangleCount();
        const bounds = mesh.getBounds();
        this.center = bounds.center();
        PurrMeshCollider.set(this, mesh);
    }
}
