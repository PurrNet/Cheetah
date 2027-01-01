import Phaser from "phaser";
import { Ghost } from "./ghost";

// Its base is in another file, its constructor is on one line, and one line says where it is and how it looks
export class Giant extends Ghost {
  constructor(scene: Phaser.Scene, x: number, y: number) { super(scene, x, y); this.setScale(3).setTint(0x66ccff); }
}

export class King extends Giant {
  private rank = 1;

  constructor(scene: Phaser.Scene) {
    super(scene, 10, 20);
    this.setAlpha(0.9).setPosition(30, 40).setFlipX(true);
    // (Its rank is another when its sprite is made)
    this.setDepth(this.rank);
    this.rank = 4;
  }
}
