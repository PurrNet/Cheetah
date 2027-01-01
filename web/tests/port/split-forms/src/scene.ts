import { Scene } from 'phaser'
import { Cart, Crab, Early, Sign, Tile } from './things'

export class Beach extends Scene {
  crab!: Crab
  sign!: Sign
  cart!: Cart
  tile!: Tile<number>
  early!: Early

  create() {
    this.crab = new Crab(this, 1, 2, 3)
    this.sign = new Sign(this, 1, 2, 'hi')
    this.cart = new Cart(this)
    this.tile = new Tile(this, 1, 2, 'tile')
    this.early = new Early(this)
  }

  update() {
    for (const one of [this.crab, this.sign, this.cart, this.tile, this.early]) one.update()
  }
}
