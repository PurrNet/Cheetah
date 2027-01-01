import type { Mesh, Object3D, Scene } from "three"
import { nextAsked } from "./page"

// None of these only draw, or the match reads what they draw
export class Lamp {
    isOn = false
    private count = 0
    declare mesh: Mesh
    declare glow: Mesh
    declare scene: Scene
    declare label: HTMLElement
    declare target: Object3D

    update(dt: number) {
        this.mesh.visible = this.isOn
        if (this.mesh.visible) this.count += dt

        this.label.textContent = `${nextAsked()}`
        this.label.title = `${this.count++}`

        this.scene.remove(this.target)
        this.target = this.glow
        this.mesh.position.y += dt

        const wide = document.getElementById("wide")!
        wide.hidden = this.isOn
        this.count = Math.min(this.count, wide.clientWidth)

        this.dim()
        this.glow.renderOrder = 2
    }

    private dim() {
        this.glow.visible = false
        this.count = 0
    }
}
