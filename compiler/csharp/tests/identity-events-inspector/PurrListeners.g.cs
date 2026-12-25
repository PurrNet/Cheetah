// The listeners the Inspector wires to the UnityEvents of this folder's simulated scripts, which the simulation calls
// in the match. dev.purrnet.cheetah writes this file from the scenes and the prefabs, and the build checks it
// against them: commit it with them, and don't edit it.
//
// Health.onClicked -> Manager.GameOver void
// Health.onDeath -> Manager.GameOver void
// Health.onDeath -> Manager.Gone void
// Health.onDeath -> Manager.Restart void
// Health.onDeath -> Manager.Shout string
// Health.onDeath -> Manager.Tick void
// Health.onDeath -> Manager.Watch object Health
// Health.onHit -> Manager.Flag bool
// Health.onHit -> Manager.Scale float
// Health.onHit -> Manager.Score dynamic
// Health.onHit -> Manager.Score int
// Health.onHit -> Spare.Note void
