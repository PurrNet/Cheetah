import { Thing } from './thing'

export class Door extends Thing {
  open = 0

  constructor() {
    super('door')
  }

  update(dt: number) {
    this.open = Math.min(1, this.open + dt)
  }
}

export class Gate extends Door {
  rust = 0

  update(dt: number) {
    super.update(dt)
    this.rust += dt / 60
  }
}
