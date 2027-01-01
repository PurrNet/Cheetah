export class Keys {
  left = false;
  right = false;

  constructor() {
    window.addEventListener("keydown", e => this.set(e.code, true));
    window.addEventListener("keyup", e => this.set(e.code, false));
  }

  private set(code: string, down: boolean): void {
    if (code === "ArrowLeft") this.left = down;
    if (code === "ArrowRight") this.right = down;
  }
}

export class Pad {
  x = 0;

  read(): void {
    this.x = navigator.getGamepads()[0]?.axes[0] ?? 0;
  }
}

// What the page's listeners write
export const held: Record<string, boolean> = {};
export const mouse = { x: 0, y: 0 };
window.onkeydown = e => { held[e.code] = true; };
window.onkeyup = e => { held[e.code] = false; };
window.addEventListener("mousemove", onMove);
function onMove(e: MouseEvent): void {
  mouse.x = e.clientX;
  mouse.y = e.clientY;
}
