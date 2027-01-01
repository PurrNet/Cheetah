import { isLiving, Rock } from "./rock.js";

const rock = new Rock();
requestAnimationFrame(now => rock.update(now / 1000));
document.title = `${isLiving(rock)}`;
