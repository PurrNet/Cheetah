import { Clock } from 'three'
import { Gate } from './door'
import { Lamp } from './lamp'
import type { Thing } from './thing'

const clock = new Clock(), things: Thing[] = [new Gate(), new Lamp('lamp')]

function frame() {
  const dt = clock.getDelta()
  for (const thing of things) thing.update(dt, clock.elapsedTime)
  requestAnimationFrame(frame)
}
frame()
