import { Thing } from './thing'

export class Lamp extends Thing {
  lit = false

  update(_dt: number, time: number) {
    this.lit = Math.floor(time) % 2 === 0
  }
}
