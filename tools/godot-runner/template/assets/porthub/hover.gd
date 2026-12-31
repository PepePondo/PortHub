extends Node
## Tells games what the pointer is over, on Godot 4.2. There Window::_update_mouse_over waits for the system to say that the mouse has come into
## the window, and Godot's Android side never says so: no "mouse entered", no highlighted buttons, and games that wait for it can't be pressed.
## Plain buttons work without. From 4.3 on Godot no longer waits, and 4.1 finds out in another way, so mobile.gd only adds this on 4.2.
##
## This follows Viewport::_update_mouse_over and gui_find_control of 4.2.2. Left out: what lies inside a SubViewportContainer.

const VP_MOUSE_ENTER := 1010  # Viewport's own, not named for scripts

var _roots := {}  # Controls without a Control above them -> layer
var _order := []
var _over: Control
var _entered := []  # over and what's around it, outermost first. Untyped: some may be gone


func _ready() -> void:
	process_mode = Node.PROCESS_MODE_ALWAYS
	var root := get_tree().root
	root.notification(VP_MOUSE_ENTER)  # collision shapes and moves over a Control need no more than this
	get_tree().node_added.connect(_added)
	_find(root)
	root.window_input.connect(_input_came)


func _find(node: Node) -> void:
	_added(node)
	for child in node.get_children(true):
		_find(child)


func _added(node: Node) -> void:
	if node is Viewport and node != get_tree().root:
		node.notification(VP_MOUSE_ENTER)
	elif node is Control and _is_root(node):
		_roots[node] = true
		_order.clear()


func _is_root(control: Control) -> bool:
	var item: CanvasItem = control
	while item and not item.top_level:
		item = item.get_parent() as CanvasItem
		if item is Control:
			return false
	return true


## Before the game gets the event itself, as in Godot.
func _input_came(event: InputEvent) -> void:
	if event is InputEventMouse:
		var root := get_tree().root
		_set_over(_at(root.get_final_transform().affine_inverse() * event.position))


## What went away or was hidden is left at once.
func _process(_delta: float) -> void:
	if not _entered.is_empty() and not (is_instance_valid(_over) and _over.is_inside_tree() and _over.is_visible_in_tree()):
		_set_over(null)


func _layer(node: Node) -> int:
	while node and not node is CanvasLayer:
		node = node.get_parent()
	return node.layer if node else 0


func _at(point: Vector2) -> Control:
	var root := get_tree().root
	if _order.is_empty():
		for control in _roots.keys():
			if is_instance_valid(control) and control.is_inside_tree() and control.get_viewport() == root:
				_order.append([_layer(control), control])
			else:
				_roots.erase(control)
		_order.sort_custom(func(a, b): return a[0] > b[0] if a[0] != b[0] else a[1].is_greater_than(b[1]))
	for entry in _order:
		if is_instance_valid(entry[1]) and entry[1].is_inside_tree() and entry[1].is_visible_in_tree():
			var found := _in(entry[1], point)
			if found:
				return found
	return null


func _in(item: CanvasItem, point: Vector2) -> Control:
	if not item.visible:
		return null
	var control := item as Control
	var inside := false
	if control:
		var place := control.get_global_transform_with_canvas()
		if place.determinant() == 0.0:
			return null
		var here := place.affine_inverse() * point
		inside = control._has_point(here) if control.has_method("_has_point") else Rect2(Vector2.ZERO, control.size).has_point(here)
	if not control or inside or not control.clip_contents:
		for i in range(item.get_child_count() - 1, -1, -1):
			var child := item.get_child(i) as CanvasItem
			if child and not child.top_level:
				var found := _in(child, point)
				if found:
					return found
	return control if inside and control.mouse_filter != Control.MOUSE_FILTER_IGNORE else null


func _set_over(over: Control) -> void:
	if over == _over and (over or _entered.is_empty()):
		return
	var around := []
	var item: CanvasItem = over
	while item:
		if item is Control and item.mouse_filter != Control.MOUSE_FILTER_IGNORE:
			around.push_front(item)
			if item.mouse_filter == Control.MOUSE_FILTER_STOP:
				break
		item = null if item.top_level else item.get_parent() as CanvasItem
	var left := _over
	var before := _entered
	_over = over
	_entered = around
	if is_instance_valid(left):
		left.notification(Control.NOTIFICATION_MOUSE_EXIT_SELF)
	for i in range(before.size() - 1, -1, -1):
		if is_instance_valid(before[i]) and not before[i] in around:
			before[i].notification(Control.NOTIFICATION_MOUSE_EXIT)
	for control in around:
		if is_instance_valid(control) and not control in before:
			control.notification(Control.NOTIFICATION_MOUSE_ENTER)
	if is_instance_valid(over):
		over.notification(Control.NOTIFICATION_MOUSE_ENTER_SELF)
