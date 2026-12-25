## purrnet.dev, asked from Godot: the list of Godot packages, and a version of one downloaded and put in place
## (PurrNetCatalog.install_zip). Lives in the tree, as Godot's HTTPRequest does.
@tool
class_name PurrNetClient
extends Node

## Where downloads go before they're put in place
const DOWNLOADS := "user://purrnet-packages"
const TIMEOUT := 60.0


## Who the kept key signs in as: {user: {username, is_admin, ...}, error: String}; user is empty when signed out
func fetch_me() -> Dictionary:
	if PurrNetAuth.api_key() == "":
		return {"user": {}, "error": ""}
	var got := await _ask(PurrNetCatalog.api() + "/me")
	if got.error != "":
		return {"user": {}, "error": got.error, "refused": got.get("code", 0) == 401}
	var user = JSON.parse_string(got.text)
	if typeof(user) != TYPE_DICTIONARY or str(user.get("username", "")) == "":
		return {"user": {}, "error": "purrnet.dev didn't say who is signed in. Try again."}
	return {"user": user, "error": ""}


## {packages: Array[Dictionary], error: String}
func fetch_catalog() -> Dictionary:
	var got := await _ask(PurrNetCatalog.api() + "/packages?engine=godot")
	if got.error != "":
		return {"packages": [], "error": "Couldn't list the packages. " + got.error}
	return PurrNetCatalog.parse(got.text)


## Makes a free PurrNet project called `name` for the signed-in account, as Unity's "Link free project" does:
## {project: {id, name, publicKey, ...}, error: String}
func create_project(name: String) -> Dictionary:
	var got := await _ask(PurrNetCatalog.api() + "/projects", "", JSON.stringify({"name": name}))
	if got.error != "":
		return {"project": {}, "error": "Couldn't create the project. " + got.error}
	var answer = JSON.parse_string(got.text)
	var project = answer.get("project") if typeof(answer) == TYPE_DICTIONARY else null
	# purrnet.dev says null for a key it has none of, and str(null) is "<null>": the types are checked
	if typeof(project) != TYPE_DICTIONARY or typeof(project.get("id")) != TYPE_STRING or project.id == "" \
			or typeof(project.get("publicKey")) != TYPE_STRING or project.publicKey == "":
		return {"project": {}, "error": "purrnet.dev created the project but didn't send its key. Link it again."}
	return {"project": project, "error": ""}


## The signed-in account's projects, its own and those it's a member of: {projects: Array[Dictionary], error: String}
func fetch_projects() -> Dictionary:
	var got := await _ask(PurrNetCatalog.api() + "/projects?shared=1")
	if got.error != "":
		return {"projects": [], "error": "Couldn't list your projects. " + got.error}
	var answer = JSON.parse_string(got.text)
	var projects: Array[Dictionary] = []
	if typeof(answer) == TYPE_DICTIONARY and typeof(answer.get("projects")) == TYPE_ARRAY:
		for project in answer.projects:
			if typeof(project) == TYPE_DICTIONARY and typeof(project.get("publicKey")) == TYPE_STRING and project.publicKey != "":
				projects.append(project)
	return {"projects": projects, "error": "" if projects.size() > 0 else "This account has no PurrNet project yet. Press Link Free Project to make one."}


## Downloads a version of a package and puts it in addons/<addon>. "" or why it failed, said whole.
func install(package: Dictionary, version: Dictionary, addons := PurrNetCatalog.ADDONS) -> String:
	var name := str(package.get("display_name", package.addon))
	var what := "%s v%s" % [name, version.get("version", "?")]
	var asked := await _ask("%s/packages/%s/download?versionId=%s" % [PurrNetCatalog.api(),
		str(package.get("id", "")).uri_encode(), str(version.get("id", "")).uri_encode()])
	if asked.error != "":
		return "Couldn't install %s. %s" % [what, asked.error]
	var answer = JSON.parse_string(asked.text)
	if typeof(answer) != TYPE_DICTIONARY or str(answer.get("url", "")) == "":
		return "Couldn't install %s. purrnet.dev gave no download link. Press Refresh and try again." % what
	DirAccess.make_dir_recursive_absolute(DOWNLOADS)
	var file := DOWNLOADS.path_join("%s-%s.zip" % [package.addon, str(version.get("version", "")).validate_filename()])
	var got := await _ask(str(answer.url), file)
	if got.error != "":
		DirAccess.remove_absolute(file)
		return "Couldn't download %s. %s" % [what, got.error]
	var why := PurrNetCatalog.install_zip(file, package.addon, addons)
	DirAccess.remove_absolute(file)
	return "Couldn't install %s. %s" % [what, why] if why != "" else ""


# {text, error}: the body (or, with `to_file`, the body written there), or a sentence saying why not. With `post`, a
# POST of that JSON
func _ask(url: String, to_file := "", post := "") -> Dictionary:
	var request := HTTPRequest.new()
	request.timeout = TIMEOUT
	request.max_redirects = 8
	if to_file != "":
		request.download_file = to_file
	add_child(request)
	var headers := PackedStringArray(["User-Agent: PurrNet-Godot", "Accept: application/json"])
	# The key goes to purrnet.dev's API alone: a download link is another host's
	var key := PurrNetAuth.api_key()
	var signed_in := key != ""
	var keyed := signed_in and url.begins_with(PurrNetCatalog.api() + "/")
	if keyed:
		headers.append("Authorization: Bearer " + key)
		request.max_redirects = 0   # HTTPRequest sends the key on to whichever host it's redirected to
	if post != "":
		headers.append("Content-Type: application/json")
	var sent := request.request(url, headers, HTTPClient.METHOD_POST, post) if post != "" else request.request(url, headers)
	if sent != OK:
		request.queue_free()
		return {"text": "", "error": "Can't reach %s. Check the address and your connection." % url.get_slice("?", 0)}
	var r: Array = await request.request_completed
	request.queue_free()
	var result: int = r[0]
	var code: int = r[1]
	var body: PackedByteArray = r[3]
	if keyed and result == HTTPRequest.RESULT_REDIRECT_LIMIT_REACHED:
		return {"text": "", "error": "purrnet.dev answered with another address (HTTP %d), and your sign-in key is sent to purrnet.dev alone. Try again later. If it stays, update the PurrNet addon." % code}
	if result != HTTPRequest.RESULT_SUCCESS:
		return {"text": "", "error": _result(result)}
	var text := body.get_string_from_utf8() if to_file == "" else ""
	if code >= 200 and code < 300:
		return {"text": text, "error": ""}
	var said := ""
	var error = JSON.parse_string(text) if text != "" else null
	if typeof(error) == TYPE_DICTIONARY:
		said = str(error.get("error", error.get("message", "")))
	var why := ""
	match code:
		400:
			why = "purrnet.dev refused the request: %s (400)." % [said if said != "" else "bad request"]
		401:
			why = ("Your sign-in expired: %s (401). Press Sign Out, then Sign In." if signed_in
				else "Press Sign In at the top of this window first: %s (401).") % [said if said != "" else "sign-in needed"]
		403:
			why = "Your account needs a membership for this package: %s (403). See purrnet.dev/packages." % [said if said != "" else "no access"]
		404:
			why = "purrnet.dev doesn't have it (404%s). Press Refresh to update the list." % (", " + said if said != "" else "")
		429:
			why = "Too many requests to purrnet.dev (429). Wait a minute and try again."
		_:
			why = "purrnet.dev answered with HTTP %d%s. Try again in a moment." % [code, " (" + said + ")" if said != "" else ""]
	return {"text": "", "error": why, "code": code}


static func _result(result: int) -> String:
	match result:
		HTTPRequest.RESULT_CANT_CONNECT, HTTPRequest.RESULT_CANT_RESOLVE:
			return "Can't reach purrnet.dev. Check your connection."
		HTTPRequest.RESULT_TLS_HANDSHAKE_ERROR:
			return "The secure connection to purrnet.dev failed. Check this machine's date, time and proxy."
		HTTPRequest.RESULT_TIMEOUT:
			return "purrnet.dev didn't answer within %d seconds. Try again." % int(TIMEOUT)
		HTTPRequest.RESULT_DOWNLOAD_FILE_CANT_OPEN, HTTPRequest.RESULT_DOWNLOAD_FILE_WRITE_ERROR:
			return "Couldn't write the download to %s. Check the free disk space." % ProjectSettings.globalize_path(DOWNLOADS)
		HTTPRequest.RESULT_REDIRECT_LIMIT_REACHED:
			return "The download redirected too many times. Try again."
	return "The connection failed (HTTPRequest result %d). Try again." % result
