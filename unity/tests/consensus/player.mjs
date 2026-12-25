import { arguments_, named } from "../batch.mjs";
import { playerBuild } from "./player-build.mjs";

named("Consensus player registration");
const usage = "node unity/tests/consensus/player.mjs --editor <Unity> --purr <purr> --purrnet <package> --work <folder> [--site <website> [--ci] [--retry]]";
const options = arguments_(["--editor", "--purr", "--purrnet", "--work", "--limit", "--site"], ["--clean", "--retry", "--ci"], { limit: 900 }, usage);
if ((options.retry || options.ci) && !options.site) throw new Error(usage);
const artifact = await playerBuild(options, usage);
artifact?.dispose();
