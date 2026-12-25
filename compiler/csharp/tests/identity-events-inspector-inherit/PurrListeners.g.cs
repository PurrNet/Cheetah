// The listeners the Inspector wires to the UnityEvents of this folder's simulated scripts, which the simulation calls
// in the match. dev.purrnet.cheetah writes this file from the scenes and the prefabs, and the build checks it
// against them: commit it with them, and don't edit it.
//
// Dial.onSpin -> Panel.Count int
// Gauge.onFull -> Panel.Flash void
