import Phaser from 'phaser';

export class Runner {
    hp = 3;
    private speed = 0;
    declare sprite: Phaser.GameObjects.Sprite;
    declare bar: Phaser.GameObjects.Rectangle;
    declare label: Phaser.GameObjects.Text;
    declare scene: Phaser.Scene;
    declare dust: Phaser.GameObjects.Particles.ParticleEmitter;

    update(time: number, delta: number) {
        this.speed += delta / 1000;
        this.sprite.setFlipX(this.speed < 0).setTint(0xff0000);
        this.sprite.anims.play('run', true);
        this.sprite.x += this.speed;
        this.bar.setScale(this.hp / 3, 1);
        if (this.sprite.flipX) this.sprite.anims.timeScale = 2;
        this.label.setText(`${this.hp}`);
        if (this.speed > 2) {
            this.speed = 0;
            this.dust.explode(5);
            this.scene.cameras.main.shake(100);
            this.scene.sound.play('stop');
        }
        // A tween moves it, which may be the game's
        this.scene.tweens.add({ targets: this.sprite, alpha: 0 });
    }
}

export class Main extends Phaser.Scene {
    private readonly runner = new Runner();

    update(time: number, delta: number) {
        this.runner.update(time, delta);
    }
}
