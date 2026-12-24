extends SceneTree
## Runs before the game's own scripts. Some of them use Steam while they're being made, so the stand-in for it has to be there first.
## Godot makes the autoloads in the order they were added, and PortHub's come last: adding the game's again puts them behind.


func _init() -> void:
	# Godot only makes this folder on a PC. Godot Mod Loader, which some games include, crashes without it.
	DirAccess.make_dir_recursive_absolute("user://logs")
	var names := []
	for property in ProjectSettings.get_property_list():
		if property.name.begins_with("autoload/") and property.name != "autoload/Steam":
			names.append(property.name)
	for autoload in names:
		var path = ProjectSettings.get_setting(autoload)
		ProjectSettings.set_setting(autoload, null)
		ProjectSettings.set_setting(autoload, path)


## With a script to run, Godot leaves the first scene to it. It has to be there before the first frame, as it is without a script: some games'
## autoloads wait for that frame and then use the scene. change_scene_to_file would only add it afterwards.
func _initialize() -> void:
	var scene := load(ProjectSettings.get_setting("application/run/main_scene")) as PackedScene
	var first := scene.instantiate() if scene else null
	if first == null:
		OS.alert("The game's first scene couldn't be loaded.")
		return
	root.add_child(first)
	current_scene = first
