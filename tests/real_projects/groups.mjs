// Which kind each refusal is of, by rules, so that every run sorts them alike. The first that fits decides, in this order:
//
//   bug         a crash, a hang, purrc's error about Purr the front end wrote, C# that doesn't compile where the project's did, or
//               what the front end's own port tool wrote (OWN)
//   outside     its script is by its name what docs/pages/porting.md and views.md leave to this machine: UI, sound, cameras,
//               particles, files (SCRIPTS)
//   language    plain code of the language, which a developer rightly expects to work, whatever the line is about (rules.mjs)
//   outside     the line, or what the message names, is what is this machine's (OUTSIDE)
//   knock-on    said only because of an earlier refusal, of the marks this harness or the port tool put on (rules.mjs), or of
//               trying one script alone, with the other scripts it uses left plain (placeOf)
//   engine      a call, a member or a type of the engine that a match could have (rules.mjs)
//   design      our own rule that the match and what one machine has are apart (rules.mjs)
//   not sorted  what no rule took: read it, and write the rule
//
// Language and engine are what a front end could take: the page ranks them by what is refused, with an example of each.
//
// Read by hand beside their code, 243 refusals picked at random (Unity 55, the others 47 each): 12 were sorted wrong (Unity 4,
// GDScript 3, TypeScript 3, Unreal 2, Godot C# 0). Ten of those have a rule since. What no message tells: that a GameObject kept
// in a field is no other script's, or that a line with the camera's name in it is about a place.

import { DESIGN, ENGINE, KNOCK_ON, LANGUAGE, LANGUAGE_USED, WRONG } from "./rules.mjs";

export const GROUPS = {
    language: { short: "plain code of the language" },
    engine: { short: "of the engine that a match could have" },
    design: { short: "where the match and this machine have to be split" },
    outside: { short: "that aren't the match's (UI, sound, files, network)" },
    "knock-on": { short: "only because of an earlier one or of the marks" },
    bug: { short: "of a front end's own" },
    "not sorted": { short: "not sorted" },
};

// Each engine's names for what isn't the match's. Whole words, but for those with a * of their own
const OUTSIDE = {
    UI: /\b(UI|UI[A-Z]\w*|ui[A-Z]\w*|\w*UI|[a-z]\w*Text|_?rectTransform|GUI\w*|HUD\w*|\w*(Label|Button|Canvas|CanvasLayer|CanvasGroup|Panel|Slider|Toggle|TextMesh|TextMeshPro\w*|TMP_\w+|RectTransform|ProgressBar|ColorRect|TextureRect|TextureProgress\w*|RichText\w*|Dropdown|InputField|UserWidget|Widget\w*|Tooltip|EventSystem|Cursor|Crosshair|Scoreboard)|\w*(label|button|canvas|panel|hud|tooltip|widget|crosshair)|\w*([lL]ife|[hH]ealth)[bB]ar\w*|Text|Image|RawImage|Control|AHUD|GEngine|AddOnScreenDebugMessage|SetInputMode\w*|\w*KeyMapping\w*|FInputMode\w*|EMouseCursor\w*|bShowMouseCursor|mouse_mode|MouseMode\w*|[Tt]r(?=\())\b/,
    sound: /\b(\w*(Audio|Sound|Music|Sfx|SFX|BGM|Bgm)\w*|\w*(audio|sound|music|sfx)\w*|PlayOneShot|FMOD\w*|AkAudio\w*)\b/,
    camera: /\b(\w*[cC]amera\w*|cam|SpringArm\w*|CineMachine\w*|Cinemachine\w*)\b/,
    particles: /\b(\w*(Particle|Particles|ParticleSystem|Niagara|Emitter|Trail|TrailRenderer|LineRenderer|Decal|Vfx|VFX|FX(?![a-z]))\w*|\w*(particle|particles|emitter|emitting|trail|_fx|vfx)\w*)\b/,
    looks: /\b(\w*(Material|Renderer|Shader|Texture|Tween|Sprite|MeshInstance|SpotLight|PointLight|OmniLight|DirectionalLight|SkyLight)\w*|_?light(Comp\w*|Source)?|\w*Light([A-Z0-9]\w*)?|\w*[pP]ost[pP]ro\w*|ChromaticAberration|Bloom|Vignette|materials?|modulate|self_modulate|tint|setTint|clearTint|setFrame|SetHiddenInGame|SetActorHiddenInGame|SetVisibility|setDepth|setOrigin|setAlpha|setFlip[XY]?|flip[XY]|lineStyle|beginPath|lineTo|(stroke|fill)[A-Z]\w*|flip_[hv]|Flip[HV])\b/,
    animation: /\b(\w*([aA]nimationController|Animator|AnimationPlayer|AnimationTree|AnimInstance|AnimMontage|Montage|AnimatedSprite)\w*|\w*(Anim|Animation|animator|anim|animation|animations|animated_sprite\w*)|_?anim[A-Z]\w*|\w*[pP]layable[A-Z]\w*|anims|SetTrigger|SetBool|SetFloat|CrossFade)\b/,
    files: /\b(File|Directory|StreamReader|StreamWriter|PlayerPrefs|FileAccess|DirAccess|ConfigFile|ResourceSaver|USaveGame\w*|\w*SaveGame\w*|FFileHelper|localStorage|sessionStorage|JsonUtility|BinaryFormatter|user:\/\/)\b/,
    network: /\b(UnityWebRequest|HTTPRequest|HttpClient|multiplayer|rpc\w*|Rpc\w*|NetMulticast|Replicated|ReplicatedUsing|DOREPLIFETIME\w*|GetLifetimeReplicatedProps|HasAuthority|GetLocalRole|SetReplicates\w*|bReplicates|ForceNetUpdate|MultiplayerPeer|WebSocket|socket|Photon\w*|NetworkBehaviour|OnRep_\w+|FHttp\w*|\w*Analytics\w*|OnlineSession\w*|OnlineSubsystem\w*)\b/,
    loading: /\b(Addressable\w*|AsyncOperation\w*|AssetReference\w*|SceneInstance|OperationHandle|LoadSceneAsync|FSoftObjectPath)\b/,
    "the editor": /\b(Undo|EditorUtility|AssetDatabase|Handles|Gizmos)\b/,
    "the window or the device": /\b(document|_?window|HTML\w*|(?:Mouse|Keyboard|Wheel|Touch|Pointer)Event|DisplayServer|IConsole\w+|Screen|Resolution|get_viewport|GetViewport|ViewportClient|GameViewport|Application|URL|OpenURL|navigator|UGameUserSettings|FPlatform\w+|vibrate\w*|Vibrate\w*|get_connected_joypads|GetJoystickNames|GameUserSettings)\b/,
};

// A script that is one of these by its own name, a word of it, or by its folder's: `CameraFollow`, `ui_popup`, `SaveData`, `UI/Card`
const SCRIPTS = { UI: /^(ui|hud|gui|menu|popup|button|label|crosshairs?)$/, camera: /^camera$/, sound: /^(audio|sound|sounds|music)$/, files: /^save$/, particles: /^(vfx|fx|particles?)$/ };

// What a front end says of code it can't read or that its port tool wrote, which the project's own compiler took
const OWN = [
    { code: /^(PUE0001|PGD0037)$/, says: /^expected /i, why: "can't read valid code" },
    { code: /^$/, says: /^unknown name '/, why: "purrc refuses what it wrote" },
    { code: /^PGD0134$/, says: /./, why: "Godot refuses what the port tool made" },
    { code: /^PGD0099$/, says: /^`Simulated\.view` can't capture/, why: "refuses what the port tool wrote" },
    { only: "unity", code: /^PCS0544$/, says: /./, why: "refuses what the port tool wrote" },
    // The port tool marks `Start` and names it `OnSpawned` only once nothing else is refused, so each is refused till then
    { only: "unity", code: /^PCS0540$|^PCS0584$/, says: /./, why: "asks for what the port tool left undone" },
    { code: /^PGD0102$/, says: /./, line: /^(?!.*class_name)/, why: "refuses a name it made itself" },
];

const STAGES = { purr: "purrc refuses what it wrote", "front end": "its own compile fails", csharp: "C# of the project no longer compiles" };

// The rule of a list that fits, as { what, example, member }: `$1` is the first name its message gave, and the next, or what its line gave, is its member
function ruled(rules, { code, message, text, within }) {
    const line = within ? `${text}\nin ${within}` : text;
    for (const [codes, says, what, example, there] of rules) {
        const found = codes.test(code) && says.exec(message), more = found && (there ? there.exec(line) : []);
        if (!more) continue;
        const names = [...found.slice(1), ...more.slice(1)].filter(Boolean), name = what.includes("$1") ? names.shift() ?? "" : "", [member] = names;
        return { what: what.replace("$1", name), example: typeof example === "string" ? example : example?.[name] ?? name, ...(member && { member }) };
    }
    return null;
}

/** What a refusal falls under: { group, what, example, member, wrong }, `wrong` where its message is known to be of no use */
export function groupOf(problem, frontend) {
    const wrong = ruled(WRONG, problem)?.what ?? (frontend === "godot-csharp" && /\bUnity('s)?\b/.test(problem.message) ? "speaks of Unity in Godot" : undefined);
    return { ...sorted(problem, frontend), ...(wrong && { wrong }) };
}

function sorted(problem, frontend) {
    if (["crash", "hang", "front end", "purr", "csharp"].includes(problem.stage) && !ruled(KNOCK_ON, problem)) return { group: "bug", what: STAGES[problem.stage] ?? problem.stage };
    const fits = ({ code, says, line, only }) => (!only || only === frontend) && code.test(problem.code) && says.test(problem.message) && (!line || line.test(problem.text));
    const own = OWN.find(fits);
    if (own) return { group: "bug", what: own.why };
    const folders = (problem.file ?? "").split("/"), script = folders.pop().split(".")[0].split(/[^A-Za-z]+|(?<=[a-z])(?=[A-Z])|(?<=[A-Z])(?=[A-Z][a-z])/).concat(folders).map((word) => word.toLowerCase());
    for (const [what, words] of Object.entries(SCRIPTS)) if (script.some((word) => words.test(word))) return { group: "outside", what };
    const language = ruled(LANGUAGE, problem);
    if (language) return { group: "language", ...language };
    if (problem.code === "PUE0020") return { group: "outside", what: "network" };
    // What it is about, and no more: not the state a method changes too, and of TypeScript's own words the one name it lacks
    const said = problem.message.split("\n")[0].replace(/\bchanges simulation state \(.*?, \S+ line \d+\)/, ""), lacks = /^TypeScript says: Property '(\w+)' does not exist/.exec(said)?.[1];
    const named = [...said.matchAll(/`([^`]+)`|(?:\buses|can't (?:hold|call|keep)) ([\w:]+)/g)].map((one) => one[1] ?? one[2]).join(" "), words = lacks ?? `${bare(problem.text)}  ${bare(named)}`;
    for (const [what, names] of Object.entries(OUTSIDE)) if (names.test(words)) return { group: "outside", what };
    // Godot's and Unity's sprite only shows. Phaser's is where its body is too
    if (/^(godot|unity)/.test(frontend) && /\b\w*sprite\w*\b/.test(words)) return { group: "outside", what: "looks" };
    for (const [group, rules] of [["knock-on", KNOCK_ON], ["language", LANGUAGE_USED], ["engine", ENGINE], ["design", DESIGN]]) {
        const found = ruled(rules, problem);
        if (!found) continue;
        // Each script is tried alone too, and what the others hold is plain then: a refusal of that is no rule of ours to meet
        if (problem.leans || group === "design" && (problem.elsewhere || problem.alone && /'s objects \(`|, which isn't simulated/.test(said))) return { group: "knock-on", what: "another script, left plain as this one was tried alone" };
        return { group, ...found };
    }
    return { group: "not sorted", what: `${problem.code} ${short(said)}` };
}

/**
 * Of a refusal in the build of one script alone, where the project's other gameplay scripts are left plain: that it is so,
 * whether it is said in one of those (`elsewhere`), and whether what the script uses is one's (`leans`: `Score.best`, or a `List<Score>`)
 */
export function placeOf({ file, message }, script, gameplay) {
    const stem = (path) => path.replace(/\.\w+$/, ""), others = gameplay.map(stem).filter((path) => path !== stem(script));
    const used = / uses .*?\(`(\w+)\.|^`\w+` \(`(?:List<)?(\w+)(?:>|\[\])`\) holds/.exec(message.replace(/\bchanges simulation state \(.*?, \S+ line \d+\)/, ""))?.slice(1).find(Boolean);
    return { alone: true, elsewhere: others.includes(stem(file ?? "")), leans: others.some((path) => path.split("/").at(-1) === used) };
}

const short = (words) => (words.length > 90 ? `${words.slice(0, 89)}…` : words);

// A line without its texts and comments, whose words are of no API
const bare = (line) => line.replace(/("|')(?:\\.|(?!\1).)*\1/g, '""').replace(/(\/\/|\s#\s).*$/, "");

// Words of the messages' own that a line may have too
const PLAIN = new Set("the this and for with here into from out its value values type types field fields match simulated class function method number list machine page set use new call code read state view name null event command local put plain input spawn time static struct change changes write a an is as in it of to on constructor".split(" "));

/** What is refused, whatever the names in it: the code, and the message with every name taken out. */
export function shapeOf(problem) {
    const own = new Set(problem.text.match(/[A-Za-z_]\w+/g) ?? []);
    const said = problem.message.split("\n")[0].replace(/`[^`]*`|(?<!\w)'[^']*'(?!\w)|"[^"]*"/g, "_").replace(/\([^()]*\.\w+:\d+\)/g, "")
        .replace(/[A-Za-z_][\w:.<>]*\w/g, (word) => (/::|_|[a-z][A-Z]|\w\.\w/.test(word) || own.has(word) && !PLAIN.has(word.toLowerCase()) ? "_" : word)).replace(/^[A-Z]\w+ has no /, "_ has no ").replace(/\b(field|method) \w\b/, "$1 _").replace(/\d+/g, "n");
    return `${problem.code || problem.stage} ${said.length > 110 ? `${said.slice(0, 109)}…` : said}`;
}

/** The engine's or the language's own name a refusal is about, where its message names one the line has too. */
export function nameOf(problem) {
    const names = [...problem.message.split("\n")[0].matchAll(/`([A-Za-z_@$][\w.:<>]*)(?:\(.*?\))?`|'([A-Za-z_]\w*)'|\b([A-Z]\w*::\w+|[A-Z]\w*[a-z]+[A-Z]\w*)\b/g)].map((one) => one[1] ?? one[2] ?? one[3]);
    const name = names.find((one) => problem.text.includes(one.split(/[.:<]/).at(-1)));
    return name ? `${problem.code} ${name}` : null;
}
