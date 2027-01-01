// A game with more types of objects than a match can have components (compiler/src/ast.h, MAX_OBJECT_TYPES): each class and each
// type of list is one where classes are objects, so a large game has them.
//
//   node compiler/tests/many_objects.mjs <purrc>
import { spawnSync } from "node:child_process";
import { mkdtempSync, rmSync, writeFileSync } from "node:fs";
import { tmpdir } from "node:os";
import { join } from "node:path";

const COUNT = 700, all = Array.from({ length: COUNT }, (_, i) => i); // (Two types each)
const folder = mkdtempSync(join(tmpdir(), "purr-many-"));
writeFileSync(join(folder, "game.purr"), `${all.map((i) => `struct Row${i} { int hp; List<int> items; }`).join("\n")}
singleton Bag
{
${all.map((i) => `    Row${i} row${i};\n    List<Row${i}> rows${i};`).join("\n")}
}
${all.map((i) => `int Hit${i}(mut Bag bag) { mut var row = bag.rows${i}[0]; row.hp += ${i}; return bag.row${i}.hp; }`).join("\n")}
[Tick]
system Fill(mut Bag bag)
{
${all.map((i) => `    bag.row${i} = Row${i} { hp = 1 };\n    bag.rows${i}.Add(bag.row${i});\n    Hit${i}(bag);`).join("\n")}
}
scene Main { }
// plain values:
`);
const made = spawnSync(process.argv[2], [join(folder, "game.purr"), "-o", folder, "--name", "game"], { encoding: "utf8", windowsHide: true });
rmSync(folder, { recursive: true, force: true });
if (made.status !== 0) console.log(`purrc ended with ${made.status ?? made.signal}:\n${(made.stdout + made.stderr).slice(-2000)}`);
process.exit(made.status === 0 ? 0 : 1);
