## What a build on a thread of its own has the editor's thread do. A check as a script or a scene is saved is worked out
## beside the editor (plugin.gd), which goes on meanwhile; but Godot's nodes are made, read and freed on its own thread,
## where the scripts they carry are compiled again as they're saved.
@tool
extends RefCounted

static var _lock := Mutex.new()
static var _asked: Array[Dictionary] = []   # {job, done: posted once its `answer` is there}


## What `job` gives, called on the editor's thread: at once where this is it (Play's build, an export's, a script's own)
static func run(job: Callable) -> Variant:
	if OS.get_thread_caller_id() == OS.get_main_thread_id():
		return job.call()
	var its := {"job": job, "answer": null, "done": Semaphore.new()}
	_lock.lock()
	_asked.append(its)
	_lock.unlock()
	(its.done as Semaphore).wait()
	return its.answer


## The editor's thread, each frame: does what was asked since the last
static func serve() -> void:
	_lock.lock()
	var jobs := _asked
	_asked = []
	_lock.unlock()
	for its in jobs:
		its.answer = (its.job as Callable).call()
		(its.done as Semaphore).post()


## The editor's thread waits for `thread` to end, doing what it asks: what the thread gives. A scene loaded there may wait
## for the rendering server too, which this thread runs (Godot's own load_threaded_get does the same)
static func finish(thread: Thread) -> Variant:
	while thread.is_alive():
		serve()
		RenderingServer.force_sync()
		OS.delay_msec(1)
	return thread.wait_to_finish()
