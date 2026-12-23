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


## With a script to run, Godot leaves the first scene to it.
func _initialize() -> void:
	change_scene_to_file(ProjectSettings.get_setting("application/run/main_scene"))
