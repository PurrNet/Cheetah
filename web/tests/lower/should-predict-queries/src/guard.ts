// What a @shouldPredict method works out for itself: what the physics and the ground say, and a list of its own, sorted.
import {
    defineEntity, Events, Geometry, Navigation, noPlayer, on, Physics3D, shouldPredict, simulate, Simulated, Vec3, type i32, type PlayerID,
} from "@purrnet/cheetah";

export class Hero extends Simulated {
    hp: i32 = 10;
    @simulate hurt() { this.hp -= 1; }

    @on(Events.PlayerJoined) static join(e: Events.PlayerJoined) {
        HeroEntity.spawn().giveOwnership(e.player);
        GuardEntity.spawn({ guard: { target: e.player } });
    }
}
export const HeroEntity = defineEntity({ hero: Hero, body: new Physics3D.Body({ type: "dynamic" }), ball: new Physics3D.SphereCollider({ radius: 1 }) });

export class Guard extends Simulated {
    target: PlayerID = noPlayer;
    post = new Vec3(5, 0, 5);

    @on(Events.Spawned) lay() { Navigation.setGround(this, new Navigation.NavMesh()); }

    // The first thing in the way is the player's
    @shouldPredict sees(player: PlayerID): boolean {
        for (const hero of Hero.findAll()) {
            if (hero.owner !== player) continue;
            const hit = Physics3D.raycast(this.position, hero.position, { ignore: this });
            if (hit?.entity === hero) return true;
        }
        return false;
    }

    @shouldPredict touches(player: PlayerID): boolean {
        return Physics3D.overlap(new Physics3D.SphereCollider({ radius: 4 }), this.position).some(other => other instanceof Hero && other.owner === player);
    }

    @shouldPredict nearest(player: PlayerID): boolean {
        const heroes: Hero[] = [];
        for (const hero of Hero.findAll()) heroes.push(hero);
        heroes.sort((a, b) => a.position.distance(this.position) - b.position.distance(this.position));
        return heroes[0]?.owner === player;
    }

    @shouldPredict inside(player: PlayerID): boolean {
        const mesh = new Geometry.Mesh();
        mesh.vertices = [this.position, this.post];
        mesh.vertices.push(new Vec3(0, 0, 0));
        return this.target === player && mesh.vertices.length > 2;
    }

    @shouldPredict walks(player: PlayerID): boolean {
        return this.target === player && Navigation.findPath(this.position, this.post).status === Navigation.PathStatus.Complete;
    }
}
export const GuardEntity = defineEntity({ guard: Guard, body: new Physics3D.Body({ type: "kinematic" }), ball: new Physics3D.SphereCollider({ radius: 1 }) });
