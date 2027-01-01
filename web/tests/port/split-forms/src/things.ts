import { GameObjects, Scene } from 'phaser'

// Phaser's classes one by one, no semicolons, and a brace on a line of its own
export class Crab extends GameObjects.Sprite
{
  #steps = 0
  static all = 0

  constructor(scene: Scene, x: number, y: number, private speed: number, readonly kind = 'crab')
  {
    super(scene, x, y, kind, 2)
    Crab.all++
    this.setName(kind)
    if (speed > 3) this.setTint(0xff0000)
    else this.clearTint()
    this.play({ key: `${kind}-walk`, repeat: -1 })
    this.#steps = 1
    this.setDepth(this.#steps)
    scene.add.existing(this)
  }

  update()
  {
    this.#steps++
    this.x++, this.y--
    this.scaleX *= 1.01
    this.rotation -= 0.1
    if (this.active) this.setPosition(this.x + this.speed)
    else this.setScale(1, 2).setRotation().setVisible(false)
    for (let i = 0; i < 2; i++) this.y = this.step(i)
    const { x, y } = this
    if (x > y) this.play('crab-run')
    this.look(this)
  }

  step(by: number): number
  {
    this.x += by
    return this.y + by
  }

  look(at: Crab) { this.flipX = at.x < this.x }
}

export class Sign extends GameObjects.Text {
  count = 0
  constructor(scene: Scene, x: number, y: number, label: string, size?: number) {
    super(scene, x, y, label, { fontSize: size, color: '#fff' })
    scene.add.existing(this)
  }
  override update() {
    this.count += 1
    if (this.count % 60 === 0) this.text = `${this.count / 60}`
    this.setText(this.text + '!')
  }
}

export class Cart extends GameObjects.Container {
  private wheel: GameObjects.Image
  constructor(scene: Scene) {
    const at = 20
    super(scene, at, at)
    this.wheel = scene.add.image(0, 8, 'wheel')
    this.add(this.wheel)
    this.add([scene.add.image(0, 0, 'cart'), scene.add.rectangle(0, 4, at, 2, 0x222222)])
    this.setSize(at, at)
  }
  update() {
    this.x += 1
    this.wheel.rotation += 0.1
  }
}

export class Tile<T> extends GameObjects.Image {
  held: T | null = null
  update() { this.x += 1 }
}

export class Early extends GameObjects.Image {
  constructor(scene: Scene, x?: number, y?: number) {
    console.log('made')
    super(scene, x, y, 'early')
    scene.add.existing(this)
    for (const part of ['a', 'b']) scene.add.image(0, 0, part)
  }
  update() {
    this.setAngle(this.angle + 1)
    if (this.angle > 90) this.setRotation(Math.sin(this.rotation))
    if (this.isPast()) this.x = 0
    this.angle > 0 ? this.y-- : this.y++
  }

  isPast(): boolean {
    return this.x > this.scene.scale.width
  }
}
