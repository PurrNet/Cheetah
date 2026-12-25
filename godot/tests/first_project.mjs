// The project of the addon's first game (docs/getting-started.md): its scripts read out of the page, its scenes made as its
// steps say.
import { cpSync, mkdirSync, readFileSync, rmSync, writeFileSync } from "node:fs";
import { dirname, join } from "node:path";
import { fileURLToPath } from "node:url";

const here = dirname(fileURLToPath(import.meta.url));

export function firstGame(project, addon, fail) {
    const page = readFileSync(join(here, "../addons/purr/docs/getting-started.md"), "utf8").replaceAll("\r\n", "\n");

    // A script of the page: the block after "Save it as `<name>`"
    function script(name) {
        const at = page.indexOf(`Save it as \`${name}\``);
        const from = at < 0 ? -1 : page.indexOf("```gdscript\n", at);
    if (from < 0) fail(`getting-started.md has no script to save as ${name}`);
    return page.slice(from + 12, page.indexOf("```", from + 12));
    }

    rmSync(project, { recursive: true, force: true });
    mkdirSync(join(project, "addons"), { recursive: true });
    cpSync(addon, join(project, "addons", "purr"), { recursive: true });
    for (const name of ["mover.gd", "spawner.gd", "menu.gd"]) writeFileSync(join(project, name), script(name));
    writeFileSync(join(project, "player.tscn"), `[gd_scene load_steps=3 format=3]

[ext_resource type="Script" path="res://mover.gd" id="1"]
[sub_resource type="BoxMesh" id="m"]

[node name="Player" type="Node3D"]
script = ExtResource("1")

[node name="MeshInstance3D" type="MeshInstance3D" parent="."]
mesh = SubResource("m")
`);
    writeFileSync(join(project, "main.tscn"), `[gd_scene load_steps=4 format=3]

[ext_resource type="Script" path="res://spawner.gd" id="1"]
[ext_resource type="PackedScene" path="res://player.tscn" id="2"]
[ext_resource type="Script" path="res://menu.gd" id="3"]

[node name="Main" type="Node3D"]

[node name="Camera3D" type="Camera3D" parent="."]
transform = Transform3D(1, 0, 0, 0, 0.707107, 0.707107, 0, -0.707107, 0.707107, 0, 8, 8)

[node name="DirectionalLight3D" type="DirectionalLight3D" parent="."]

[node name="Spawner" type="Node3D" parent="."]
script = ExtResource("1")
player_scene = ExtResource("2")

[node name="Menu" type="CanvasLayer" parent="."]
script = ExtResource("3")
`);
    writeFileSync(join(project, "project.godot"), `config_version=5

[application]

config/name="First game"
run/main_scene="res://main.tscn"

[autoload]

Purr="*res://addons/purr/runtime/purr_runner.gd"

[editor_plugins]

enabled=PackedStringArray("res://addons/purr/plugin.cfg")
`);
    // Godot 4.7.2's import faults on an extension it finds meanwhile
    mkdirSync(join(project, ".godot"));
    writeFileSync(join(project, ".godot", "extension_list.cfg"), "res://addons/purr/purr.gdextension\n");
}

/** The Web preset as Godot makes it, exporting to `../web`: its template named, as this one isn't in Godot's own folder. */
export function webPreset(project, templates) {
    writeFileSync(join(project, "export_presets.cfg"), `[preset.0]

name="Web"
platform="Web"
runnable=true
export_filter="all_resources"
include_filter=""
exclude_filter=""
export_path="../web/index.html"

[preset.0.options]

custom_template/debug="${join(templates, "web_nothreads_release.zip").replaceAll("\\", "/")}"
custom_template/release="${join(templates, "web_nothreads_release.zip").replaceAll("\\", "/")}"
variant/extensions_support=false
variant/thread_support=false
vram_texture_compression/for_desktop=true
vram_texture_compression/for_mobile=false
html/export_icon=true
html/canvas_resize_policy=2
html/focus_canvas_on_start=true
`);
}
