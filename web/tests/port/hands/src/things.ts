/** One class for each way a page comes by the time: main.ts has the calls. */
export class Pixi {
  age = 0;

  update(dt: number): void {
    this.age += dt;
  }
}

export class PixiFrames {
  age = 0;

  update(dt: number): void {
    this.age += dt;
  }
}

export class Babylon {
  age = 0;

  update(dt: number): void {
    this.age += dt;
  }
}

export class Loop {
  age = 0;

  update(dt: number): void {
    this.age += dt;
  }
}

export class Counted {
  age = 0;

  update(dt: number): void {
    this.age += dt;
  }
}

export class Halved {
  age = 0;

  update(dt: number): void {
    this.age += dt;
  }
}

export class Scaled {
  age = 0;

  update(dt: number): void {
    this.age += dt;
  }
}

export class Events {
  age = 0;

  update(dt: number): void {
    this.age += dt;
  }
}

export class Fixed {
  age = 0;

  update(dt: number): void {
    this.age += dt;
  }
}

export class Kept {
  age = 0;

  update(dt: number): void {
    this.age += dt;
  }
}

export class Mixed {
  age = 0;

  update(dt: number): void {
    this.age += dt;
  }
}

export class Started {
  age = 0;

  update(dt: number): void {
    this.age += dt;
  }
}

export class Arrow {
  age = 0;

  update = (dt: number): void => {
    this.age += dt;
  };
}
