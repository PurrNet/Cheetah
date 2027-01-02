export class Keys {
    private held = new Set<string>();

    constructor() {
        addEventListener("keydown", (e) => this.held.add(e.code));
        addEventListener("keyup", (e) => this.held.delete(e.code));
    }

    get forward() {
        return this.held.has("KeyW") || this.held.has("ArrowUp");
    }

    get back() {
        return this.held.has("KeyS") || this.held.has("ArrowDown");
    }

    get left() {
        return this.held.has("KeyA") || this.held.has("ArrowLeft");
    }

    get right() {
        return this.held.has("KeyD") || this.held.has("ArrowRight");
    }
}
