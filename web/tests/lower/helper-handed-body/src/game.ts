// A helper that is handed the object's own body, this.move(body), sets what it sets on that body, as in TypeScript: the
// tick's and the helper's are one.
import { defineEntity, Events, on, Physics2D, simulate, Simulated, Vec2, type f32, type i32 } from "@purrnet/cheetah";

export class Runner extends Simulated {
    speed: f32 = 50;
    ran: i32 = 0;
    was: f32 = 0;
    gusts: f32[] = [1, 2];

    @on(Events.Spawned) start(body: Physics2D.Body) {
        this.stop(body);
    }

    @simulate update(body: Physics2D.Body) {
        this.move(body, 1);
        this.was = body.velocity.x; // What move set
        if (this.was < 0) this.stop(body);
        for (let i = 0; i < 2; i++) this.slower(body);
        this.gusts.forEach(gust => this.blow(body, gust));
    }

    private move(body: Physics2D.Body, by: i32) {
        body.velocity = new Vec2(this.speed * by, body.velocity.y);
        this.lighter(body);
        this.ran += this.isFast(body) ? 2 : 1;
    }

    // Handed on by a helper that was handed it
    private lighter(body: Physics2D.Body) {
        body.gravityScale = 0;
        body.paused = this.ran > 100;
    }

    private slower(it: Physics2D.Body): f32 {
        it.velocity = it.velocity.scale(0.5);
        it.spin -= 1;
        return it.velocity.x;
    }

    private blow(body: Physics2D.Body, by: f32) {
        body.velocity = body.velocity.add(new Vec2(by, 0));
    }

    // Only reads it
    private isFast(body: Physics2D.Body): boolean {
        return body.velocity.x > 10;
    }

    stop(body: Physics2D.Body) {
        body.velocity = Vec2.zero;
    }
}

// What it's handed is the body of the class it runs for, in an override too
export class Sprinter extends Runner {
    override stop(body: Physics2D.Body) {
        super.stop(body);
        body.spin = 3;
    }

    @on(Events.Started) static begin() {
        RunnerEntity.spawn();
        SprinterEntity.spawn();
    }
}

export const RunnerEntity = defineEntity({
    runner: Runner,
    body: new Physics2D.Body({ gravityScale: 1 }),
    box: new Physics2D.BoxCollider({ size: new Vec2(16, 16) }),
});

export const SprinterEntity = defineEntity({
    sprinter: Sprinter,
    body: new Physics2D.Body({ gravityScale: 1 }),
    box: new Physics2D.BoxCollider({ size: new Vec2(16, 16) }),
});
