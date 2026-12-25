// C05_determinism_math — Web (TypeScript / @purrnet/cheetah) frontend equivalent.
// Fixed tick rate (60 Hz), fixed seed (12345), 120 ticks.
// Lowers via @purrnet/vite's Frontend to the exact same C05Orbiter + C05RandomProbe
// components, EarlySpawned handler (C05Orbiter_Setup), and systems (C05Orbiter_Tick,
// C05RandomProbe_Tick) as reference.purr and C05.cs.

import { Events, on, simulate, Simulated, Match, Vec3, type i32 } from "@purrnet/cheetah";

export class C05Orbiter extends Simulated {
    velocity = new Vec3(0.5, 1.25, -0.5);
    phase = 0.25;
    energy = 1.0;
    rng: i32 = 12345;
    ticks: i32 = 0;

    @on(Events.Started)
    static Setup() {
        C05Orbiter.spawn({ position: new Vec3(1.5, 0.25, -0.75) });
        C05RandomProbe.spawn();
    }

    @simulate
    Tick() {
        const dt = Match.deltaTime;
        this.ticks += 1;
        this.rng = this.rng * 1103515245 + 12345;
        const rollBits: i32 = (this.rng >> 8) & 65535;
        const roll = rollBits / 65536;

        this.phase = this.phase + dt * (1.5 + roll * 0.5);
        const sx = Math.sin(this.phase);
        const cx = Math.cos(this.phase * 0.75);
        const steer = Math.atan2(sx, cx + 1.5);
        const forceDir = new Vec3(sx, cx * 0.5, Math.sin(steer + roll)).normalized();

        const pos = this.position;
        const dist = pos.length();
        const radial = pos.add(new Vec3(0.0, 0.125, 0.0)).normalized();
        const align = forceDir.dot(radial);
        const damping = Math.max(0.75, Math.min(0.98, 0.95 - Math.abs(align) * 0.1));
        const boost = Math.sqrt(dist + 1.0) * 0.25;

        const targetVel = forceDir.scale(2.0 + boost).sub(radial.scale(dist * 0.5));
        const blend = Math.max(0.0, Math.min(1.0, dt * 4.0 + roll * 0.0625));
        this.velocity = this.velocity.scale(damping).lerp(targetVel, blend);
        this.position = pos.add(this.velocity.scale(dt));
        this.energy = Math.max(0.0, Math.min(100.0, this.energy * 0.99 + this.velocity.length() * dt));
    }
}

export class C05RandomProbe extends Simulated {
    sum = 0.0;
    lastRoll = 0.0;
    rolls: i32 = 0;

    @simulate
    Tick() {
        const r = Math.random();
        this.lastRoll = r;
        this.sum = this.sum + r * Math.sqrt(this.rolls + 1);
        this.rolls += 1;
    }
}
