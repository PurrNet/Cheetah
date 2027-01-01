import type { Light, Mesh, MeshStandardMaterial, Object3D } from "three";
import { creak, scoreOf } from "./page";

export class Door {
    isOpen = false;
    hp = 3;
    private shake = 0;
    declare body: Object3D;
    declare handle: Mesh;
    declare lamp: Light;
    declare label: HTMLElement;
    declare parts: Mesh[];
    declare hint?: HTMLElement;
    holder?: { name: string };

    update(dt: number) {
        // Where the door is may be where the match has it
        this.body.rotation.y = this.isOpen ? 1.5 : 0;

        // One line, and some
        this.lamp.intensity = this.isOpen ? 1 : 0;

        this.shake = Math.max(0, this.shake - dt);
        (this.handle.material as MeshStandardMaterial).emissive.set(0xff0000);
        this.handle.rotation.z = this.shake * 3; // a part of the door
        this.label.textContent = `${this.hp} of 3
  lives`;
        this.label.style.width = `${this.hp * 10}px`; /* wide */

        if (this.hp === 0) this.body.visible = false;
        if (this.isOpen) {
            this.label.hidden = true;
        } else {
            this.label.hidden = false;
            this.hp = Math.min(this.hp, 3);
        }

        // What an if asks of the page is asked there, and so is what may be missing
        if (this.hint) this.hint.textContent = "Open";
        if (this.holder) this.label.title = this.holder.name;

        for (const part of this.parts) part.castShadow = this.isOpen;
        this.parts.forEach(part => {
            part.receiveShadow = this.isOpen;
        });
        for (let i = 0; i < 3; i++) this.shake += 0.1;
    }

    hit(by: number) {
        this.hp -= by;
        void creak.play();
        this.flash();
        if (this.hp > 0) return;
        const score = document.getElementById("score")!;
        score.textContent = `${scoreOf(this.hp)}`;
        console.log("broken");
    }

    /** What only draws is in the View of each line that calls it. */
    private flash() {
        this.lamp.color.set(0xffffff);
        this.blink();
    }

    private blink() {
        this.lamp.visible = !this.lamp.visible;
    }
}

export function build(door: Door) {
    door.body.add(door.handle);
}
