extends Node3D

const CAMPAIGN_HOUSES := ["atreides", "ordos", "harkonnen"]
const MODEL_NAMES := ["trike", "windtrap", "harvester", "refinery"]
const MESH_VIEW_LIMIT := 36.0
const LOD_MAP_DETAIL_VIEW := 24.0
const LOD_COCKPIT_DETAIL_DISTANCE := 18.0
const SHADOW_VIEW_LIMIT := 35.0
const SHADOW_DISTANCE := 34.0
const DETAIL_PART_TOKENS := [
    "lug nuts", "tread", "cap", "grille slat", "cooling fins",
    "step bracket", "cupola hatch", "headlamp", "gun sight",
    "intake louver", "fan blades", "fan hub", "service vent", "ridge cap",
    "road wheels", "hopper side ribs", "marker light", "collector teeth", "cab slit", "roof vents",
    "tank bands", "separator caps", "gantry brace", "stack rim", "loading hose",
]
var models: Dictionary = {}
var cockpit_meshes: Dictionary = {}
var silhouette_material := StandardMaterial3D.new()
var projectile_material := StandardMaterial3D.new()
const SAND = preload("res://sand.gdshader")
const SPICE := Vector3(12, 0, -7)
const DOCK := Vector3(-5.8, 0, 2.4)
const FIELD_HALF := 24.0
const TILE := 2.0
const DEFAULT_MOUSE_TURN := .0025
const DEFAULT_COCKPIT_FOV := 76.0
const COCKPIT_KEYS := [KEY_W, KEY_UP, KEY_S, KEY_DOWN, KEY_D, KEY_RIGHT, KEY_A, KEY_LEFT, KEY_SPACE, KEY_Q, KEY_E, KEY_C]

var camera := Camera3D.new()
var actors: Dictionary = {}
var selected := -1
var group_selection: Array[int] = []
var group_rings: Dictionary[int, MeshInstance3D] = {}
var selection_start: Variant = null
var selection_double_click := false
var selection_additive := false
var selection_by_type := false
var selection_box := ReferenceRect.new()
var auto_select_pending := true
var shortcuts: Dictionary[int, Array] = {}
var pilot := -1
var heading := 0.0
var look_offset := Vector2.ZERO
var delivered := 0
var cargo := 0.0
var fire_pressed := false
var blocked_control_keys: Array[Key] = []
var blocked_mouse_trigger := false
var blocked_free_look := false
var sim_time := 0.0
var following := -1
var map_views: Dictionary[int, Dictionary] = {}
var focus_point := Vector3.ZERO
var map_bounds := Rect2(-FIELD_HALF, -FIELD_HALF, FIELD_HALF * 2, FIELD_HALF * 2)
var view_size := 33.0
var terrain := MeshInstance3D.new()
var title := Label.new()
var status := Label.new()
var economy := Label.new()
var hint := Label.new()
var crosshair := Label.new()
var instruments := Label.new()
var selection_label := Label.new()
var mode_button := Button.new()
var builder_shortcuts := VBoxContainer.new()
var yard_shortcut := Button.new()
var factory_shortcut := Button.new()
var build_panel := PanelContainer.new()
var radar := preload("res://radar.gd").new()
var build_title := Label.new()
var build_scroll := ScrollContainer.new()
var build_menu := VBoxContainer.new()
var production_status := Label.new()
var cancel_training_button := Button.new()
var cancel_build_button := Button.new()
var menu_plans: Array = []
var panel_builder := -1
var cancel_pressed_builder := -1
var placing := -1
var placement_pending := false
var footprint := MeshInstance3D.new()
var map_pointer := Vector2.ZERO
var build_preview: Array = []
const PREVIEW_UNKNOWN := Color(.45, .86, 1, .48)
const PREVIEW_VALID := Color(.30, .92, .43, .48)
const PREVIEW_BLOCKED := Color(.97, .31, .24, .48)
var credits := 0
var house := ""
var scenario := 1
var mission := 1
var region_menu := VBoxContainer.new()
var paused := false
var pause_button := Button.new()
var options_button := Button.new()
var options_panel := VBoxContainer.new()
var sensitivity_slider := HSlider.new()
var invert_look_button := CheckButton.new()
var cockpit_fov_slider := HSlider.new()
var settings_path := "user://controls.cfg"
var settings := ConfigFile.new()
var mouse_turn := DEFAULT_MOUSE_TURN
var campaign_button := Button.new()
var checkpoint_controls := HBoxContainer.new()
var save_button := Button.new()
var load_button := Button.new()
var checkpoint: Array = []
var supports_checkpoint := false
var house_menu := HBoxContainer.new()
var mission_result := "Ongoing"
var ring := MeshInstance3D.new()
var blockers: Array[Rect2] = []
const BattleTerrain = preload("res://battle_terrain.gd")
var battle_tiles: BattleTerrain
var sheets: Dictionary = {}
var bridge: Node
var native_web_control := false
var live := false
var world_3d := false
var live_clock := 0.0
var live_origin := Vector3.ZERO

func _ready() -> void:
    settings.load(settings_path)
    load_models()
    build_environment()
    get_window().files_dropped.connect(apply_field_palette)
    build_hud()
    var observer_folder := ""
    var program := ""
    var launch_house := "atreides"
    for argument in OS.get_cmdline_user_args():
        if argument.begins_with("--observe-sdl="):
            observer_folder = argument.trim_prefix("--observe-sdl=")
        elif argument.begins_with("--battle-engine="):
            program = argument.trim_prefix("--battle-engine=")
        elif argument.begins_with("--house="):
            launch_house = argument.trim_prefix("--house=").to_lower()
    if house.is_empty(): house = launch_house
    var web_observer := false
    if OS.has_feature("web"):
        var window = JavaScriptBridge.get_interface("window")
        if window != null:
            native_web_control = String(window.location.search) == "?control-native-sdl=1"
            web_observer = native_web_control or String(window.location.search) == "?observe-native-sdl=1"
    if web_observer:
        request_host_art(JavaScriptBridge.get_interface("window").parent)
        live = true
        world_3d = true
        bridge = preload("res://web_sdl_observer.gd").new()
        bridge.name = "WebSDLObserver"
        set_native_web_input(false)
        add_child(bridge)
    elif not observer_folder.is_empty():
        if not program.is_empty() or not observer_folder.is_absolute_path() or not DirAccess.dir_exists_absolute(observer_folder):
            push_error("Use one existing absolute SDL observation directory without --battle-engine")
            get_tree().quit(2)
            return
        live = true
        world_3d = true
        # Disconnected command endpoint. The observer has no simulation pipe.
        bridge = preload("res://battle_link.gd").new()
        add_child(bridge)
        set_physics_process(false)
        set_process_input(false)
        set_process_unhandled_input(false)
        for layer in get_children():
            if layer is CanvasLayer: layer.hide()
        var observer := preload("res://sdl_observer.gd").new()
        observer.name = "SDLObserver"
        observer.folder = observer_folder
        add_child(observer)
    elif program.is_empty():
        build_field()
    else:
        live = true
        status.text = "Loading %s battlefield…" % house.capitalize()
        bridge = preload("res://battle_link.gd").new()
        add_child(bridge)
        bridge.snapshot.connect(apply_snapshot)
        bridge.failed.connect(show_error)
        if house not in CAMPAIGN_HOUSES:
            show_error("Choose --house=atreides, ordos or harkonnen")
            return
        bridge.start(program, scenario, house)
    if FileAccess.file_exists("user://DUNE.PAK"):
        apply_field_palette(PackedStringArray(["user://DUNE.PAK"]))
    get_viewport().size_changed.connect(update_camera)
    update_camera()
    update_hud()

func load_models() -> void:
    var templates := Node3D.new()
    templates.visible = false
    add_child(templates)
    for asset in MODEL_NAMES:
        var path := "res://models/%s.glb" % asset
        var model: Node3D
        if FileAccess.file_exists(path):
            var document := GLTFDocument.new()
            var state := GLTFState.new()
            var error := document.append_from_buffer(FileAccess.get_file_as_bytes(path), path.get_base_dir(), state)
            if error == OK:
                model = document.generate_scene(state) as Node3D
        elif ResourceLoader.exists(path):
            model = (load(path) as PackedScene).instantiate()
        if model == null:
            push_error("Unable to read model %s" % path)
            model = Node3D.new()
        add_field_parts(model, asset)
        templates.add_child(model)
        models[asset] = model

func sprite_texture(asset: String) -> Texture2D:
    var path := "res://sprites/%s.png" % asset
    if FileAccess.file_exists(path):
        var image := Image.new()
        if image.load_png_from_buffer(FileAccess.get_file_as_bytes(path)) == OK:
            return ImageTexture.create_from_image(image)
    return load(path) as Texture2D

func material(color: Color) -> StandardMaterial3D:
    var mat := StandardMaterial3D.new()
    mat.albedo_color = color
    mat.roughness = .93
    return mat

func build_environment() -> void:
    silhouette_material.vertex_color_use_as_albedo = true
    projectile_material.vertex_color_use_as_albedo = true
    projectile_material.shading_mode = BaseMaterial3D.SHADING_MODE_UNSHADED
    var sky_material := ProceduralSkyMaterial.new()
    sky_material.sky_top_color = Color("#487caa")
    sky_material.sky_horizon_color = Color("#ebce9e")
    sky_material.ground_horizon_color = sky_material.sky_horizon_color
    sky_material.sun_angle_max = 5
    var sky := Sky.new()
    sky.sky_material = sky_material
    var env := Environment.new()
    env.background_mode = Environment.BG_SKY
    env.sky = sky
    env.ambient_light_source = Environment.AMBIENT_SOURCE_COLOR
    env.ambient_light_color = Color("#f2d9bc")
    env.ambient_light_energy = .39
    env.fog_enabled = true
    env.fog_light_color = Color("#d5b491")
    env.fog_density = .0035
    var world := WorldEnvironment.new()
    world.environment = env
    add_child(world)
    var sun := DirectionalLight3D.new()
    sun.rotation_degrees = Vector3(-43, -49, 0)
    sun.light_color = Color("#fff0d1")
    sun.light_energy = .82
    sun.shadow_enabled = true
    sun.shadow_opacity = .72
    sun.directional_shadow_max_distance = 85
    add_child(sun)
    var plane := PlaneMesh.new()
    plane.size = Vector2(600,600)
    terrain.mesh = plane
    var sand := ShaderMaterial.new()
    sand.shader = SAND
    terrain.material_override = sand
    add_child(terrain)
    add_child(camera)
    camera.current = true
    camera.near = .045
    camera.far = 460
    var torus := TorusMesh.new()
    torus.inner_radius = 1.07
    torus.outer_radius = 1.14
    torus.rings = 48
    torus.ring_segments = 6
    ring.mesh = torus
    ring.scale.y = .18
    var glow := material(Color("#88dce3"))
    glow.shading_mode = BaseMaterial3D.SHADING_MODE_UNSHADED
    ring.material_override = glow
    add_child(ring)
    var slab := BoxMesh.new()
    slab.size = Vector3(1, .04, 1)
    var preview_material := material(PREVIEW_UNKNOWN)
    preview_material.transparency = BaseMaterial3D.TRANSPARENCY_ALPHA
    footprint.material_override = preview_material
    footprint.mesh = slab
    footprint.visible = false
    add_child(footprint)

func build_hud() -> void:
    var layer := CanvasLayer.new()
    add_child(layer)
    var column := VBoxContainer.new()
    column.position = Vector2(20,16)
    layer.add_child(column)
    for label in [title,status,economy,hint,crosshair,instruments,selection_label]:
        label.mouse_filter = Control.MOUSE_FILTER_IGNORE
        label.add_theme_color_override("font_outline_color",Color("#221a13"))
        label.add_theme_constant_override("outline_size",5)
    title.add_theme_font_size_override("font_size",22)
    status.add_theme_font_size_override("font_size",16)
    hint.add_theme_font_size_override("font_size",15)
    column.add_child(title)
    column.add_child(economy)
    economy.hide()
    column.add_child(status)
    column.add_child(selection_label)
    column.add_child(instruments)
    var pause_controls := HBoxContainer.new()
    column.add_child(pause_controls)
    pause_controls.add_child(pause_button)
    pause_button.focus_mode = Control.FOCUS_NONE
    pause_button.size_flags_horizontal = Control.SIZE_SHRINK_BEGIN
    pause_button.pressed.connect(toggle_pause)
    build_options(pause_controls, column)
    column.add_child(checkpoint_controls)
    for button in [save_button, load_button]:
        button.focus_mode = Control.FOCUS_NONE
        checkpoint_controls.add_child(button)
    save_button.text = "Save mission start"
    save_button.pressed.connect(func(): bridge.save_checkpoint())
    load_button.pressed.connect(func(): open_scenario(int(checkpoint[1]), str(checkpoint[0])))
    column.add_child(campaign_button)
    campaign_button.text = "New campaign…   N"
    campaign_button.toggle_mode = true
    campaign_button.focus_mode = Control.FOCUS_NONE
    campaign_button.size_flags_horizontal = Control.SIZE_SHRINK_BEGIN
    campaign_button.toggled.connect(house_menu.set_visible)
    campaign_button.pressed.connect(update_hud)
    column.add_child(house_menu)
    house_menu.hide()
    for index in CAMPAIGN_HOUSES.size():
        var faction: String = CAMPAIGN_HOUSES[index]
        var start := Button.new()
        start.text = "%d   Start as %s" % [index + 1, faction.capitalize()]
        start.focus_mode = Control.FOCUS_NONE
        start.pressed.connect(open_scenario.bind(1, faction))
        house_menu.add_child(start)
    column.add_child(region_menu)
    region_menu.hide()
    layer.add_child(selection_box)
    selection_box.mouse_filter = Control.MOUSE_FILTER_IGNORE
    selection_box.editor_only = false
    selection_box.border_color = Color("#8ff8b7")
    selection_box.hide()
    layer.add_child(hint)
    hint.set_anchors_and_offsets_preset(Control.PRESET_BOTTOM_WIDE)
    hint.offset_left = 20
    hint.offset_top = -40
    layer.add_child(mode_button)
    mode_button.set_anchors_and_offsets_preset(Control.PRESET_TOP_RIGHT)
    mode_button.offset_left = -164
    mode_button.offset_right = -20
    mode_button.offset_top = 16
    mode_button.offset_bottom = 54
    mode_button.focus_mode = Control.FOCUS_NONE
    mode_button.pressed.connect(on_mode_pressed)
    build_construction_panel(layer)
    layer.add_child(builder_shortcuts)
    builder_shortcuts.set_anchors_and_offsets_preset(Control.PRESET_TOP_RIGHT)
    builder_shortcuts.offset_left = -218
    builder_shortcuts.offset_right = -20
    builder_shortcuts.offset_top = 16
    for button in [yard_shortcut, factory_shortcut]:
        button.focus_mode = Control.FOCUS_NONE
        builder_shortcuts.add_child(button)
    yard_shortcut.pressed.connect(select_builder_shortcut.bind(KEY_G))
    factory_shortcut.text = "Select factory"
    factory_shortcut.pressed.connect(select_builder_shortcut.bind(KEY_B))
    layer.add_child(radar)
    radar.set_anchors_and_offsets_preset(Control.PRESET_BOTTOM_LEFT)
    radar.offset_left = 20
    radar.offset_right = 172
    radar.offset_top = -162
    radar.offset_bottom = -50
    radar.texture_filter = CanvasItem.TEXTURE_FILTER_NEAREST
    radar.mouse_force_pass_scroll_events = false
    radar.tooltip_text = "Left-click or drag to move the camera\nRight-click to give an order"
    radar.actors = actors
    radar.center_requested.connect(center_from_radar)
    radar.order_requested.connect(order_from_radar)
    layer.add_child(crosshair)
    crosshair.text = "+"
    crosshair.horizontal_alignment = HORIZONTAL_ALIGNMENT_CENTER
    crosshair.vertical_alignment = VERTICAL_ALIGNMENT_CENTER
    crosshair.set_anchors_and_offsets_preset(Control.PRESET_CENTER)
    crosshair.offset_left = -10
    crosshair.offset_right = 10
    crosshair.offset_top = -14
    crosshair.offset_bottom = 14

func build_options(buttons: HBoxContainer, column: VBoxContainer) -> void:
    buttons.add_child(options_button)
    options_button.focus_mode = Control.FOCUS_NONE
    options_button.pressed.connect(toggle_options)
    column.add_child(options_panel)
    options_panel.hide()

    var sensitivity := Label.new()
    options_panel.add_child(sensitivity)
    options_panel.add_child(sensitivity_slider)
    sensitivity_slider.focus_mode = Control.FOCUS_NONE
    sensitivity_slider.custom_minimum_size.x = 196
    sensitivity_slider.size_flags_horizontal = Control.SIZE_SHRINK_BEGIN
    sensitivity_slider.min_value = .5
    sensitivity_slider.max_value = 2.0
    sensitivity_slider.step = .1
    sensitivity_slider.value = float(settings.get_value("cockpit", "sensitivity", 1.0))
    mouse_turn = DEFAULT_MOUSE_TURN * sensitivity_slider.value
    sensitivity.text = "Cockpit mouse sensitivity  %d%%" % roundi(sensitivity_slider.value * 100.0)
    sensitivity_slider.value_changed.connect(func(value: float):
        mouse_turn = DEFAULT_MOUSE_TURN * value
        sensitivity.text = "Cockpit mouse sensitivity  %d%%" % roundi(value * 100.0)
        save_cockpit_option("sensitivity", value))

    options_panel.add_child(invert_look_button)
    invert_look_button.text = "Invert vertical free look"
    invert_look_button.focus_mode = Control.FOCUS_NONE
    invert_look_button.size_flags_horizontal = Control.SIZE_SHRINK_BEGIN
    invert_look_button.button_pressed = bool(settings.get_value("cockpit", "invert_vertical", false))
    invert_look_button.toggled.connect(func(enabled: bool):
        save_cockpit_option("invert_vertical", enabled))

    var fov_label := Label.new()
    options_panel.add_child(fov_label)
    options_panel.add_child(cockpit_fov_slider)
    cockpit_fov_slider.focus_mode = Control.FOCUS_NONE
    cockpit_fov_slider.custom_minimum_size.x = 196
    cockpit_fov_slider.size_flags_horizontal = Control.SIZE_SHRINK_BEGIN
    cockpit_fov_slider.min_value = 55
    cockpit_fov_slider.max_value = 100
    cockpit_fov_slider.step = 1
    cockpit_fov_slider.value = float(settings.get_value("cockpit", "fov", DEFAULT_COCKPIT_FOV))
    fov_label.text = "Cockpit field of view  %d°" % roundi(cockpit_fov_slider.value)
    cockpit_fov_slider.value_changed.connect(func(value: float):
        fov_label.text = "Cockpit field of view  %d°" % roundi(value)
        if pilot >= 0: update_camera()
        save_cockpit_option("fov", value))

    if DisplayServer.get_name() != "headless":
        var fullscreen := CheckButton.new()
        options_panel.add_child(fullscreen)
        fullscreen.text = "Fullscreen"
        fullscreen.focus_mode = Control.FOCUS_NONE
        fullscreen.size_flags_horizontal = Control.SIZE_SHRINK_BEGIN
        fullscreen.button_pressed = get_window().mode in [Window.MODE_FULLSCREEN, Window.MODE_EXCLUSIVE_FULLSCREEN]
        fullscreen.toggled.connect(func(enabled: bool):
            get_window().mode = Window.MODE_FULLSCREEN if enabled else Window.MODE_WINDOWED)

func save_cockpit_option(key: String, value: Variant) -> void:
    settings.set_value("cockpit", key, value)
    if settings.save(settings_path) != OK:
        push_warning("Could not save cockpit option " + key)

func toggle_options() -> void:
    if options_panel.visible:
        options_panel.hide()
    else:
        if not paused: toggle_pause()
        options_panel.show()
    update_hud()


func build_construction_panel(layer: CanvasLayer) -> void:
    layer.add_child(build_panel)
    build_panel.set_anchors_and_offsets_preset(Control.PRESET_TOP_RIGHT)
    build_panel.grow_horizontal = Control.GROW_DIRECTION_BEGIN
    build_panel.offset_right = -20
    build_panel.offset_top = 16
    build_panel.custom_minimum_size.x = 220
    build_panel.mouse_force_pass_scroll_events = false

    var margin := MarginContainer.new()
    for side in ["left", "right", "top", "bottom"]:
        margin.add_theme_constant_override("margin_" + side, 10)
    build_panel.add_child(margin)
    var content := VBoxContainer.new()
    margin.add_child(content)
    content.add_child(build_title)
    content.add_child(build_scroll)
    build_scroll.horizontal_scroll_mode = ScrollContainer.SCROLL_MODE_DISABLED
    build_scroll.mouse_force_pass_scroll_events = false
    build_scroll.add_child(build_menu)
    build_menu.size_flags_horizontal = Control.SIZE_EXPAND_FILL
    content.add_child(production_status)
    production_status.hide()
    content.add_child(cancel_training_button)
    cancel_training_button.text = "Cancel training"
    cancel_training_button.focus_mode = Control.FOCUS_NONE
    cancel_training_button.button_down.connect(func(): cancel_pressed_builder = panel_builder)
    cancel_training_button.pressed.connect(cancel_training)
    content.add_child(cancel_build_button)
    cancel_build_button.text = "Cancel placement   Esc"
    cancel_build_button.focus_mode = Control.FOCUS_NONE
    cancel_build_button.pressed.connect(end_placement)
    build_panel.hide()
    get_viewport().size_changed.connect(update_hud)


func spawn(id: int, kind: String, position_3d: Vector3, size: float, owned := true) -> Dictionary:
    var body := Node3D.new()
    add_child(body)
    body.position = position_3d
    var visual: Node3D
    match kind:
        "Trike", "Raider", "Raider Trike": visual = models["trike"].duplicate()
        "Windtrap": visual = models["windtrap"].duplicate()
        "Harvester": visual = models["harvester"].duplicate()
        "Refinery": visual = models["refinery"].duplicate()
        _:
            var marker := MeshInstance3D.new()
            var box := BoxMesh.new()
            box.size = Vector3(1,.46,.72)
            marker.mesh = box
            marker.position.y = .23 * size
            marker.material_override = material(Color("#88776b") if owned else Color("#984a34"))
            visual = marker
    body.add_child(visual)
    paint_field_model(visual, kind, owned)
    visual.scale = Vector3.ONE*size
    var mesh_parts: Array[MeshInstance3D] = []
    var detail_parts: Array[MeshInstance3D] = []
    collect_mesh_parts(visual, mesh_parts, detail_parts)
    var actor := {"id":id,"kind":kind,"body":body,"visual":visual,"size":size,"owned":owned,
        "mesh_parts":mesh_parts,"detail_parts":detail_parts,"lod_tier":-1,
        "route":[],"waypoint":0,"order":null,"stopped":false,"health":3,"max_health":3,"heading":0.0,"gun_ready_at":0.0,
        "building_size":Vector2.ZERO,"commandable":false,"hostile":false,"plans":[],"queued":"","production_percent":-1,"exit_blocked":false,
        "prev_position":position_3d,"prev_heading":0.0,"wheel_phase":0.0,"drum_phase":0.0,"steer_angle":0.0,"recoil":0.0,"gun_barrel_rest_x":0.0}
    bind_rig(actor, visual)
    actor.commandable = pilotable(actor)
    actors[id] = actor
    return actor

func bind_rig(actor: Dictionary, visual: Node3D) -> void:
    var players := visual.find_children("*", "AnimationPlayer", true, false)
    var anim_player: AnimationPlayer = players[0] as AnimationPlayer if not players.is_empty() else null
    if anim_player != null:
        for anim_name in anim_player.get_animation_list():
            var anim := anim_player.get_animation(anim_name)
            if anim != null and anim_name in ["idle", "drive"]:
                anim.loop_mode = Animation.LOOP_LINEAR
    var rig := {}
    for joint in ["front_fork", "steering_wheel_axle", "port_rear_wheel_axle", "starboard_rear_wheel_axle",
                  "gun_turret", "gun_barrel", "port_fan_rotor", "starboard_fan_rotor",
                  "collector_drum_axle", "loading_crane", "loading_hose_pivot"]:
        var node := visual.find_child(joint, true, false) as Node3D
        if node != null:
            rig[joint] = node
    var road_wheels: Array[Node3D] = []
    for idx in range(5):
        var wheel := visual.find_child("road_wheel_axle_%d" % idx, true, false) as Node3D
        if wheel != null:
            road_wheels.append(wheel)
    if not road_wheels.is_empty():
        rig["road_wheels"] = road_wheels
    if rig.has("gun_barrel"):
        actor.gun_barrel_rest_x = (rig.gun_barrel as Node3D).position.x
    actor["anim_player"] = anim_player
    actor["rig"] = rig

func is_detail_part(part_name: String) -> bool:
    var lower := part_name.to_lower().replace("_", " ")
    for token in DETAIL_PART_TOKENS:
        if lower.contains(token):
            return true
    return false

func collect_mesh_parts(node: Node, mesh_parts: Array[MeshInstance3D], detail_parts: Array[MeshInstance3D]) -> void:
    if node is MeshInstance3D:
        mesh_parts.append(node)
        if is_detail_part(node.name):
            detail_parts.append(node)
    for child in node.get_children():
        collect_mesh_parts(child, mesh_parts, detail_parts)

func build_field() -> void:
    spawn(1,"Refinery",Vector3(-10,0,0),5.5)
    spawn(2,"Windtrap",Vector3(-1,0,-8),4.8)
    spawn(3,"Windtrap",Vector3(-8,0,-9),3.8)
    for id in [1,2,3]:
        var a: Dictionary = actors[id]
        var p: Vector3 = a.body.position
        var half: float = a.size*.5
        a.building_size = Vector2(a.size, a.size)
        blockers.append(Rect2(p.x-half,p.z-half,half*2,half*2))
    var scout := spawn(10,"Trike",Vector3(1,0,4),2.0)
    scout.route = [Vector3(7,0,5),Vector3(7,0,-2),Vector3(1,0,4)]
    var escort := spawn(11,"Trike",Vector3(-4,0,6),2.0)
    escort.route = [Vector3(4,0,10),Vector3(-4,0,6)]
    var hauler := spawn(12,"Harvester",DOCK+Vector3(2,0,0),2.8)
    hauler.route = [SPICE,DOCK]
    spawn(20,"Raider Trike",Vector3(13,0,7),2.0,false).route = [
        Vector3(15,0,6),Vector3(12,0,11),Vector3(9,0,6)]
    for kind in ["Trike", "Harvester", "Refinery", "Windtrap"]:
        var texture := sprite_texture(kind.to_lower())
        sheets[kind] = [texture, texture.get_width()/texture.get_height(), null]
    sheets["Raider Trike"] = sheets["Trike"]
    for id in actors:
        attach_sprite(actors[id],actors[id].kind)
    selected = 10
    var rng := RandomNumberGenerator.new()
    rng.seed = 2048
    var rock := SphereMesh.new()
    rock.radial_segments = 7
    rock.rings = 3
    var stone := material(Color("#986e4d"))
    for i in range(70):
        var angle := rng.randf_range(0,TAU)
        var distance := rng.randf_range(27,75)
        var mesa := MeshInstance3D.new()
        mesa.mesh = rock
        mesa.material_override = stone
        mesa.position = Vector3(cos(angle)*distance,-.65,sin(angle)*distance)
        mesa.scale = Vector3(rng.randf_range(2,8),rng.randf_range(2,7),rng.randf_range(3,10))
        mesa.rotation.y = angle
        add_child(mesa)

func pilotable(a: Dictionary) -> bool:
    if not a.owned: return false
    if live: return a.get("pilotable", false)
    return a.kind in ["Trike", "Raider", "Raider Trike", "Harvester"]

func on_mode_pressed() -> void:
    if native_web_control:
        toggle_pilot()
        return
    if live and mission_result != "Ongoing":
        open_scenario(scenario)
    else:
        toggle_pilot()

func open_scenario(number: int, campaign_house := "") -> void:
    if native_web_control: return
    var next = load(scene_file_path).instantiate()
    next.world_3d = world_3d
    next.scenario = number
    next.house = house if campaign_house.is_empty() else campaign_house
    if get_tree().change_scene_to_node(next) != OK:
        next.free()
        show_error("Could not open the mission")

func show_regions(regions: Array) -> void:
    if regions.is_empty() or region_menu.get_child_count() > 0: return
    for index in regions.size():
        var region: Array = regions[index]
        var button := Button.new()
        var shortcut := "%d   " % (index + 1) if index < 9 else ""
        button.text = shortcut + "Advance to region %d" % int(region[0])
        button.focus_mode = Control.FOCUS_NONE
        button.pressed.connect(open_scenario.bind(int(region[1])))
        region_menu.add_child(button)

func toggle_pilot() -> void:
    if native_web_control:
        if not bridge.connected_to_battle or bridge.has_pending_order("pilot") or bridge.has_pending_order("leave"): return
        if pilot >= 0:
            bridge.order("leave")
        elif not paused and actors.has(selected) and pilotable(actors[selected]):
            bridge.order("pilot %d" % selected)
        return
    if pilot < 0 and live and (bridge == null or not bridge.connected_to_battle or mission_result != "Ongoing"): return
    if pilot >= 0:
        if live and bridge.connected_to_battle: bridge.order("leave")
        focus_point = actors[pilot].body.position if actors.has(pilot) else focus_point
        pilot = -1
    elif actors.has(selected) and pilotable(actors[selected]):
        pilot = selected
        selection_start = null
        selection_box.hide()
        following = -1
        heading = actors[pilot].heading
        if live: bridge.order("pilot %d" % pilot)
    else:
        return
    reset_pilot_input()
    update_camera()
    update_hud()

func reset_pilot_input() -> void:
    fire_pressed = false
    look_offset = Vector2.ZERO
    blocked_control_keys.clear()
    for key in COCKPIT_KEYS:
        if Input.is_physical_key_pressed(key): blocked_control_keys.append(key)
    blocked_mouse_trigger = Input.is_mouse_button_pressed(MOUSE_BUTTON_LEFT)
    blocked_free_look = Input.is_mouse_button_pressed(MOUSE_BUTTON_RIGHT)
    if DisplayServer.get_name() != "headless" and (not native_web_control or bridge.connected_to_battle):
        Input.mouse_mode = Input.MOUSE_MODE_CAPTURED if pilot >= 0 and not paused else Input.MOUSE_MODE_VISIBLE

func _notification(what: int) -> void:
    if what == NOTIFICATION_APPLICATION_FOCUS_OUT:
        selection_start = null
        selection_box.hide()
        if pilot >= 0 and not paused:
            toggle_pause()

func toggle_pause() -> void:
    if native_web_control:
        if bridge.connected_to_battle and not bridge.has_pending_order("pause"):
            bridge.order("pause %d" % int(not paused))
        return
    if mission_result != "Ongoing" or (live and not bridge.connected_to_battle): return
    paused = not paused
    selection_start = null
    selection_box.hide()
    if not paused: options_panel.hide()
    live_clock = 0
    if pilot >= 0:
        reset_pilot_input()
    update_hud()
    update_camera()

func handle_campaign_key(event: InputEventKey) -> bool:
    if native_web_control: return false
    if not event.pressed or event.echo or event.get_modifiers_mask() != 0:
        return false
    if event.keycode == KEY_N and campaign_button.visible:
        campaign_button.button_pressed = not campaign_button.button_pressed
    elif house_menu.visible and event.keycode == KEY_ESCAPE:
        campaign_button.button_pressed = false
    elif house_menu.visible and event.keycode >= KEY_1 and event.keycode < KEY_1 + CAMPAIGN_HOUSES.size():
        open_scenario(1, CAMPAIGN_HOUSES[event.keycode - KEY_1])
        return true
    elif region_menu.visible and event.keycode >= KEY_1 and event.keycode <= KEY_9:
        var index := int(event.keycode - KEY_1)
        if index >= region_menu.get_child_count(): return false
        var choice: Button = region_menu.get_child(index)
        choice.pressed.emit()
        return true
    else:
        return false
    update_hud()
    return true

func _input(event: InputEvent) -> void:
    if event is InputEventMouse:
        map_pointer = event.position
    if event is InputEventKey and not event.pressed:
        blocked_control_keys.erase(event.physical_keycode)
    if event is InputEventMouseButton and not event.pressed and event.button_index == MOUSE_BUTTON_RIGHT:
        blocked_free_look = false
        look_offset = Vector2.ZERO
    if event is InputEventMouseButton and not event.pressed and event.button_index == MOUSE_BUTTON_LEFT:
        blocked_mouse_trigger = false
        if selection_start != null:
            finish_map_selection(event.position)
            get_viewport().set_input_as_handled()
    elif event is InputEventMouseMotion and selection_start != null:
        var area := Rect2(selection_start, event.position - selection_start).abs()
        selection_box.position = area.position
        selection_box.size = area.size
        selection_box.visible = area.size.length() >= 8.0

func _unhandled_input(event: InputEvent) -> void:
    var viewport := get_viewport()
    if native_web_control and event is InputEventKey and event.pressed and not event.echo and event.keycode == KEY_F8:
        bridge.return_to_sdl()
        viewport.set_input_as_handled()
        return
    if event is InputEventKey and event.pressed and not event.echo and event.get_modifiers_mask() == 0:
        if not native_web_control and event.keycode == KEY_F10 and pilot < 0 and not options_panel.visible and not house_menu.visible:
            world_3d = not world_3d
            update_camera()
            viewport.set_input_as_handled()
            return
        if (event.keycode == KEY_O and options_button.visible) or (event.keycode == KEY_ESCAPE and options_panel.visible):
            toggle_options()
            viewport.set_input_as_handled()
            return
    if event is InputEventKey and handle_campaign_key(event):
        viewport.set_input_as_handled()
        return
    if live and mission_result != "Ongoing" and not house_menu.visible and event is InputEventKey:
        if event.keycode == KEY_R and event.pressed and not event.echo and event.get_modifiers_mask() == 0:
            get_viewport().set_input_as_handled()
            on_mode_pressed()
            return
    if event is InputEventKey and event.pressed and not event.echo and (event.keycode in [KEY_PAUSE, KEY_F6] or
            (event.keycode == KEY_SPACE and pilot < 0 and not event.is_command_or_control_pressed() and not event.alt_pressed)):
        toggle_pause()
        get_viewport().set_input_as_handled()
        return
    if pilot < 0 and navigate_map(event):
        get_viewport().set_input_as_handled()
        return
    if placing < 0 and event is InputEventKey and event.pressed and not event.echo:
        if pilot >= 0 and event.keycode in [KEY_P, KEY_ESCAPE] and not options_panel.visible and not house_menu.visible:
            toggle_pilot()
            viewport.set_input_as_handled()
            return
        if not paused and pilot < 0 and event.keycode == KEY_P:
            toggle_pilot()
            viewport.set_input_as_handled()
            return
    if paused: return
    if placing >= 0:
        if event is InputEventKey and event.pressed and event.keycode == KEY_ESCAPE:
            if not placement_pending: end_placement()
        elif event is InputEventMouseButton and event.pressed and event.button_index in [MOUSE_BUTTON_LEFT, MOUSE_BUTTON_RIGHT]:
            if not placement_pending:
                if event.button_index == MOUSE_BUTTON_RIGHT:
                    end_placement()
                else:
                    var tile = placement_tile(event.position)
                    if tile != null:
                        placement_pending = true
                        bridge.order("build %d %d %d %d" % [selected,tile.x,tile.y,placing])
                        update_hud()
        else:
            return
        get_viewport().set_input_as_handled()
        return
    if event is InputEventKey and event.pressed and not event.echo:
        if event.keycode == KEY_X and pilot < 0:
            var units := order_selection()
            for id in units:
                if not live:
                    actors[id].order = null
                    actors[id].stopped = true
                elif bridge.connected_to_battle and mission_result == "Ongoing":
                    bridge.order("stop %d" % id)
            if not units.is_empty():
                get_viewport().set_input_as_handled()
    if pilot >= 0:
        if event is InputEventMouseButton and event.pressed and event.button_index == MOUSE_BUTTON_LEFT:
            fire_pressed = fire_pressed or not blocked_mouse_trigger
        elif event is InputEventKey and event.pressed and not event.echo and event.keycode == KEY_SPACE:
            fire_pressed = fire_pressed or not blocked_control_keys.has(KEY_SPACE)
        if event is InputEventMouseMotion:
            if event.button_mask & MOUSE_BUTTON_MASK_RIGHT:
                if blocked_free_look: return
                look_offset.x = wrapf(look_offset.x + event.relative.x * mouse_turn, -PI, PI)
                var pitch: float = event.relative.y * mouse_turn
                if not invert_look_button.button_pressed:
                    pitch = -pitch
                look_offset.y = clampf(look_offset.y + pitch, -PI / 3, PI / 3)
            else:
                look_offset = Vector2.ZERO
                heading = wrapf(heading+event.relative.x * mouse_turn,-PI,PI)
        return
    if event is InputEventMouseButton and event.pressed and event.button_index == MOUSE_BUTTON_RIGHT:
        order_at(event.position, event.ctrl_pressed)
        update_camera()

func select_from_keyboard(event: InputEventKey) -> bool:
    if event.keycode == KEY_ESCAPE:
        group_selection.clear()
        selected = -1
        following = -1
        auto_select_pending = false
        update_hud()
        update_camera()
    elif event.keycode == KEY_F and not (event.ctrl_pressed or event.alt_pressed or event.meta_pressed) and actors.has(selected) and actors[selected].commandable:
        following = -1 if following == selected else selected
        update_camera()
        update_hud()
    elif event.keycode == KEY_HOME:
        var units := shortcut_selection()
        if units.is_empty(): return false
        center_on_selection(units)
        update_camera()
    elif event.keycode >= KEY_0 and event.keycode <= KEY_9:
        use_shortcut(event.keycode - KEY_0, event.ctrl_pressed)
    elif event.keycode in [KEY_TAB, KEY_G, KEY_B, KEY_V]:
        var options := actors.keys().filter(selectable)
        if event.keycode != KEY_TAB and (event.ctrl_pressed or event.alt_pressed or event.meta_pressed): return false
        if event.keycode in [KEY_G, KEY_B]:
            options = options.filter(func(id): return matches_builder_shortcut(actors[id], event.keycode))
        elif event.keycode == KEY_V:
            options = options.filter(func(id): return pilotable(actors[id]))
        if not options.is_empty():
            group_selection.clear()
            following = -1
            var step := -1 if event.shift_pressed else 1
            var current := options.find(selected)
            if current < 0:
                selected = options.back() if event.shift_pressed else options.front()
            else:
                selected = options[posmod(current + step, options.size())]
            focus_point = actors[selected].body.position
            update_hud()
            update_camera()
    else:
        return false
    return true

func shortcut_selection() -> Array[int]:
    if selectable(selected):
        return [selected]
    return group_selection

func use_shortcut(digit: int, assign_selection: bool) -> void:
    var current := shortcut_selection()
    if assign_selection:
        if not current.is_empty():
            shortcuts[digit] = current.duplicate()
            update_selection_label()
        return
    if not shortcuts.has(digit): return
    var target: Array[int] = shortcuts[digit]
    if same_selection(current, target):
        center_on_selection(target)
    else:
        auto_select_pending = false
        select_units(target)
    update_camera()
    update_hud()

func center_on_selection(units: Array[int]) -> void:
    var center := Vector3.ZERO
    for id in units:
        center += actors[id].body.position
    focus_point = center / units.size()

func same_selection(current: Array[int], target: Array[int]) -> bool:
    return current.size() == target.size() and current.all(func(id): return id in target)

func matches_builder_shortcut(actor: Dictionary, key: Key) -> bool:
    if key == KEY_G:
        return actor.kind == ("Const Yard" if live else "Refinery")
    return actor.get("produces_units", false)

func builder_shortcut_target(key: Key) -> int:
    var busy_factory := -1
    for id in actors:
        var actor: Dictionary = actors[id]
        if not selectable(id) or not matches_builder_shortcut(actor, key): continue
        if key == KEY_G or actor.queued.is_empty(): return id
        if busy_factory < 0: busy_factory = id
    return busy_factory

func select_builder_shortcut(key: Key) -> void:
    if not builder_shortcuts.visible: return
    var target := builder_shortcut_target(key)
    if target < 0: return
    selected = target
    following = -1
    auto_select_pending = false
    update_hud()
    update_camera()

func finish_map_selection(point: Vector2) -> void:
    var area := Rect2(selection_start, point - selection_start).abs()
    selection_start = null
    selection_box.hide()
    auto_select_pending = false
    var units: Array[int] = []
    if selection_additive:
        units.assign(order_selection())
    if area.size.length() < 8.0:
        var hit := actor_at(point)
        if selection_by_type and hit >= 0 and actors[hit].commandable:
            add_units_in_area(units, get_viewport().get_visible_rect(), actors[hit].kind)
            select_units(units)
        elif not selection_additive:
            group_selection.clear()
            if hit != selected: following = -1
            selected = hit
            if hit >= 0 and selection_double_click and actors[hit].commandable:
                following = hit
        elif hit >= 0 and actors[hit].commandable:
            if hit in units: units.erase(hit)
            else: units.append(hit)
            select_units(units)
    else:
        add_units_in_area(units, area)
        select_units(units)
    update_hud()
    update_camera()

func add_units_in_area(units: Array[int], area: Rect2, kind := "") -> void:
    for id in actors:
        var unit: Dictionary = actors[id]
        if not unit.owned or not unit.commandable or id in units: continue
        if not kind.is_empty() and unit.kind != kind: continue
        var center: Vector3 = unit.body.position + Vector3.UP * unit.get("flight_height", 0.0)
        if not camera.is_position_behind(center) and area.has_point(camera.unproject_position(center)):
            units.append(id)

func select_units(units: Array[int]) -> void:
    following = -1
    group_selection.clear()
    selected = units.front() if units.size() == 1 else -1
    if units.size() > 1:
        group_selection.assign(units)

func navigate_map(event: InputEvent) -> bool:
    if placing < 0 and event is InputEventMouseButton and event.pressed and event.button_index == MOUSE_BUTTON_LEFT:
        selection_start = event.position
        selection_double_click = event.double_click
        selection_additive = event.shift_pressed
        selection_by_type = event.ctrl_pressed
    elif placing < 0 and event is InputEventKey and event.pressed and not event.echo and select_from_keyboard(event):
        return true
    elif event is InputEventKey and event.pressed and not event.echo and event.keycode >= KEY_F1 and event.keycode <= KEY_F4:
        if event.alt_pressed or event.meta_pressed or event.shift_pressed:
            return false
        if event.ctrl_pressed:
            map_views[event.keycode] = {"center": focus_point, "zoom": view_size}
        elif map_views.has(event.keycode):
            var view := map_views[event.keycode]
            release_follow()
            focus_point = view.center
            view_size = view.zoom
        else:
            return false
    elif event is InputEventKey and event.pressed and event.keycode in [KEY_PAGEUP, KEY_PAGEDOWN]:
        if event.ctrl_pressed or event.alt_pressed or event.meta_pressed or event.shift_pressed:
            return false
        zoom_map(-3 if event.keycode == KEY_PAGEUP else 3)
    elif event is InputEventMouseMotion and event.button_mask & MOUSE_BUTTON_MASK_MIDDLE:
        var previous = ground_at(event.position - event.relative)
        var current = ground_at(event.position)
        if previous != null and current != null:
            release_follow()
            focus_point += previous - current
    elif event is InputEventMouseButton and event.pressed and event.button_index in [MOUSE_BUTTON_WHEEL_UP, MOUSE_BUTTON_WHEEL_DOWN]:
        var anchor = ground_at(event.position)
        zoom_map(3 if event.button_index == MOUSE_BUTTON_WHEEL_DOWN else -3)
        var after = ground_at(event.position)
        if following < 0 and anchor != null and after != null:
            focus_point += anchor - after
    else:
        return false
    update_camera()
    return true

func zoom_map(step: float) -> void:
    view_size = clampf(view_size + step, 12, 75)
    update_camera()

func radar_ground(fraction: Vector2) -> Vector3:
    var ground := map_bounds.position + fraction * map_bounds.size
    return Vector3(ground.x, 0, ground.y)

func center_from_radar(fraction: Vector2) -> void:
    release_follow()
    focus_point = radar_ground(fraction)
    update_camera()

func order_from_radar(fraction: Vector2, attack_ground: bool, target: int) -> void:
    issue_map_order(radar_ground(fraction), attack_ground, target)

func order_at(screen: Vector2, attack_ground: bool) -> void:
    var target := actor_at(screen, true) if live and not attack_ground else -1
    issue_map_order(surface_at(screen), attack_ground, target)

func order_selection() -> Array[int]:
    if not group_selection.is_empty():
        return group_selection
    if actors.has(selected) and actors[selected].commandable:
        return [selected]
    return []

func issue_map_order(point: Variant, attack_ground: bool, target: int) -> void:
    if paused or pilot >= 0 or placing >= 0: return
    var units := order_selection()
    if units.is_empty(): return
    if live:
        if not bridge.connected_to_battle or mission_result != "Ongoing": return
        if target >= 0:
            for id in units:
                bridge.order("attack %d %d" % [id, target])
            return
        if point == null: return
        var world: Vector3 = (point + live_origin) * (16.0 / TILE)
        if attack_ground:
            for id in units:
                bridge.order("attack_ground %d %d %d" % [id, roundi(world.x), roundi(world.z)])
        elif units.size() > 1:
            var ids := PackedStringArray()
            for id in units: ids.append(str(id))
            bridge.order("move_group %d %d %s" % [roundi(world.x), roundi(world.z), " ".join(ids)])
        else:
            bridge.order("move %d %d %d" % [units.front(), roundi(world.x), roundi(world.z)])
    elif point != null:
        for id in units:
            var offset: Vector3 = actors[id].body.position - actors[units.front()].body.position if units.size() > 1 else Vector3.ZERO
            actors[id].stopped = false
            actors[id].order = Vector3(clampf(point.x + offset.x, -FIELD_HALF, FIELD_HALF), 0,
                clampf(point.z + offset.z, -FIELD_HALF, FIELD_HALF))

func selectable(id: int) -> bool:
    if not actors.has(id): return false
    var actor: Dictionary = actors[id]
    return actor.owned and (actor.commandable or actor.building_size != Vector2.ZERO)

func actor_at(screen: Vector2, hostile := false) -> int:
    var nearest := INF
    var hit := -1
    var ground = surface_at(screen)
    for id in actors:
        var a: Dictionary = actors[id]
        if not (a.hostile if hostile else selectable(id)): continue
        var center: Vector3 = a.body.position + Vector3.UP*a.size*.22
        if camera.is_position_behind(center): continue
        var projected := camera.unproject_position(center)
        var radius := 36.0
        if hostile:
            var edge: Vector3 = center + camera.global_basis.x * a.size * .5
            radius = maxf(5.0, projected.distance_to(camera.unproject_position(edge)))
        var gap := projected.distance_to(screen)
        if a.building_size != Vector2.ZERO and ground != null:
            var base := Vector2(a.body.position.x, a.body.position.z)
            var bounds := Rect2(base - a.building_size * .5, a.building_size)
            if bounds.has_point(Vector2(ground.x, ground.z)):
                radius = INF
        if gap <= radius and gap < nearest:
            hit = id
            nearest = gap
    return hit

func surface_at(screen: Vector2):
    if battle_tiles != null:
        var origin := camera.project_ray_origin(screen)
        var direction := camera.project_ray_normal(screen)
        if camera.projection == Camera3D.PROJECTION_ORTHOGONAL:
            # Use the same logical viewport as unproject_position, even when
            # the window is letterboxed and canvas_items scaling is active.
            var rect := get_viewport().get_visible_rect()
            var ndc := (screen - rect.position) / rect.size * 2.0 - Vector2.ONE
            var half_view := camera.get_camera_projection().get_viewport_half_extents()
            var view := camera.get_camera_transform()
            origin = view * Vector3(ndc.x * half_view.x, -ndc.y * half_view.y, 0)
            direction = -view.basis.z
        var hit = battle_tiles.pick(origin, direction)
        if hit != null: return hit
    return ground_at(screen)

# Keep pan and zoom on a constant plane to avoid height-dependent drift.
func ground_at(screen: Vector2):
    return Plane(Vector3.UP,0).intersects_ray(camera.project_ray_origin(screen), camera.project_ray_normal(screen))

func tile_at(screen: Vector2):
    var point = surface_at(screen)
    if point == null: return null
    var map_pos: Vector3 = (point + live_origin) / TILE
    return Vector2i(floori(map_pos.x), floori(map_pos.z))

func placement_tile(screen: Vector2):
    for control in [build_panel, radar]:
        if control.is_visible_in_tree() and control.get_global_rect().has_point(screen):
            return null
    var tile = tile_at(screen)
    if tile == null: return null
    var ground: Vector2 = (Vector2(tile) + Vector2(.5, .5)) * TILE - Vector2(live_origin.x, live_origin.z)
    return tile if map_bounds.has_point(ground) else null

func begin_placement(index: int) -> void:
    build_preview.clear()
    placing = index
    update_hud()
    update_camera()

func end_placement() -> void:
    build_preview.clear()
    placement_pending = false
    placing = -1
    footprint.hide()
    update_hud()

func release_follow() -> void:
    if following >= 0:
        following = -1
        update_hud()

func control_held(key: Key) -> bool:
    return Input.is_physical_key_pressed(key) and not blocked_control_keys.has(key)

func held(positive: Key, alternate: Key, negative: Key, alternate_negative: Key) -> int:
    return int(control_held(positive) or control_held(alternate)) - int(
        control_held(negative) or control_held(alternate_negative))

func _physics_process(dt: float) -> void:
    var thrust := held(KEY_W,KEY_UP,KEY_S,KEY_DOWN)
    var steer := held(KEY_D,KEY_RIGHT,KEY_A,KEY_LEFT)
    if pilot < 0 and (steer or thrust):
        release_follow()
        var right := camera.global_basis.x
        var forward := Vector3.UP.cross(right)
        focus_point += (steer * right + thrust * forward).normalized() * dt * view_size * .48
        if paused: update_camera()
    if paused: return
    sim_time += dt
    var trigger := fire_pressed or control_held(KEY_SPACE) or (
        not blocked_mouse_trigger and Input.is_mouse_button_pressed(MOUSE_BUTTON_LEFT))
    if pilot >= 0: heading = wrapf(heading+steer*dt*1.9,-PI,PI)
    if live:
        live_clock += dt
        if mission_result == "Ongoing" and live_clock >= .04 and bridge != null and bridge.connected_to_battle and not bridge.waiting:
            var preview: Array = []
            if placing >= 0 and not placement_pending:
                var tile = placement_tile(map_pointer)
                if tile != null: preview = [selected, placing, tile.x, tile.y]
            bridge.step(minf(live_clock,.1),heading,thrust,trigger and pilot>=0,preview)
            fire_pressed = false
            live_clock = 0
    else:
        for id in actors.keys():
            if not actors.has(id): continue
            var a: Dictionary = actors[id]
            var speed := 2.8 if a.kind=="Harvester" else 5.4
            if id == pilot:
                a.heading = heading
                a.body.rotation.y = -heading
                move_actor(a,Vector3(cos(heading),0,sin(heading))*thrust*speed*dt)
                if trigger and a.kind!="Harvester" and sim_time >= a.gun_ready_at: fire(a)
            elif not a.stopped and not a.route.is_empty():
                follow_route(a,speed*.53*dt)
        fire_pressed = false
    update_camera()

func move_actor(a: Dictionary, step: Vector3) -> void:
    # Slide along a building face when turning against the wall.
    for axis in [Vector3(step.x,0,0),Vector3(0,0,step.z)]:
        var p: Vector3 = a.body.position+axis
        if absf(p.x)>FIELD_HALF or absf(p.z)>FIELD_HALF: continue
        var blocked := false
        for rect in blockers:
            if rect.grow(a.size*.23).has_point(Vector2(p.x,p.z)):
                blocked = true
                break
        if not blocked: a.body.position = p

func follow_route(a: Dictionary, distance: float) -> void:
    var goal: Vector3 = a.order if a.order != null else a.route[a.waypoint]
    var direction: Vector3 = goal-a.body.position
    if direction.length()<.12:
        if a.order != null: a.order = null
        else: a.waypoint = (a.waypoint+1)%a.route.size()
        return
    a.heading = atan2(direction.z,direction.x)
    a.body.rotation.y = -a.heading
    move_actor(a,direction.limit_length(distance))

func _process(dt: float) -> void:
    animate_actors(dt)
    if not paused and not live and actors.has(12):
        var p: Vector3 = actors[12].body.position
        if p.distance_to(SPICE)<2.0:
            cargo = minf(100,cargo+dt*110)
            if cargo<100 and pilot!=12: actors[12].waypoint = 0
        if p.distance_to(DOCK)<2.0 and cargo>=99.9:
            delivered += 1
            cargo = 0
        update_hud()

func animate_actors(dt: float) -> void:
    for id in actors:
        var a: Dictionary = actors[id]
        var anim_player: AnimationPlayer = a.get("anim_player")
        if paused:
            if anim_player != null and anim_player.is_playing():
                anim_player.pause()
            continue
        if a.kind in ["Windtrap", "Refinery"]:
            if anim_player != null and anim_player.has_animation("idle"):
                if anim_player.current_animation != "idle" or not anim_player.is_playing():
                    anim_player.play("idle")
            continue
        var rig: Dictionary = a.get("rig", {})
        if rig.is_empty():
            continue
        stamp_field_tracks(a)
        var delta_pos: Vector3 = a.body.position - a.prev_position
        var forward := Vector3(cos(a.heading), 0, sin(a.heading))
        var forward_dist := delta_pos.dot(forward)
        var angular_vel := wrapf(a.heading - a.prev_heading, -PI, PI) / maxf(dt, 0.001)
        a.prev_position = a.body.position
        a.prev_heading = a.heading
        if a.kind in ["Trike", "Raider", "Raider Trike"]:
            a.wheel_phase = wrapf(a.wheel_phase + forward_dist * 3.8, -TAU, TAU)
            for wheel_key in ["port_rear_wheel_axle", "starboard_rear_wheel_axle", "steering_wheel_axle"]:
                if rig.has(wheel_key):
                    (rig[wheel_key] as Node3D).rotation.z = -a.wheel_phase
            if rig.has("front_fork"):
                var target_steer := clampf(-angular_vel * 0.22, -0.45, 0.45)
                a.steer_angle = lerpf(a.steer_angle, target_steer, minf(1.0, dt * 10.0))
                (rig.front_fork as Node3D).rotation.y = a.steer_angle
            if rig.has("gun_turret"):
                var target_turret := clampf(-look_offset.x, -0.6, 0.6) if id == pilot else 0.0
                var turret := rig.gun_turret as Node3D
                turret.rotation.y = lerpf(turret.rotation.y, target_turret, minf(1.0, dt * 10.0))
            if rig.has("gun_barrel"):
                a.recoil = maxf(0.0, a.recoil - dt * 4.5)
                (rig.gun_barrel as Node3D).position.x = a.gun_barrel_rest_x - a.recoil * 0.06
        elif a.kind == "Harvester":
            a.wheel_phase = wrapf(a.wheel_phase + forward_dist * 2.6, -TAU, TAU)
            if rig.has("road_wheels"):
                for wheel in rig.road_wheels:
                    (wheel as Node3D).rotation.z = -a.wheel_phase
            if rig.has("collector_drum_axle"):
                a.drum_phase = wrapf(a.drum_phase + (absf(forward_dist) * 4.2 + dt * 1.4), -TAU, TAU)
                (rig.collector_drum_axle as Node3D).rotation.z = -a.drum_phase

func fire(a: Dictionary) -> void:
    a.gun_ready_at = sim_time + .32
    a.recoil = 1.0
    var origin: Vector3 = a.body.position+Vector3.UP*.53
    var dir := Vector3(cos(a.heading),0,sin(a.heading))
    var reach := 18.0
    var hit := -1
    for rect in blockers:
        var b := AABB(Vector3(rect.position.x,0,rect.position.y),Vector3(rect.size.x,3,rect.size.y))
        var intercept = b.intersects_ray(origin,dir)
        if intercept != null: reach = minf(reach,origin.distance_to(intercept))
    for id in actors:
        var enemy: Dictionary = actors[id]
        if enemy.owned: continue
        var rel: Vector3 = enemy.body.position+Vector3.UP*.5-origin
        var along := dir.dot(rel)
        if along>0 and along<reach and (rel-dir*along).length()<.9:
            reach = along
            hit = id
    if hit>=0:
        actors[hit].health -= 1
        if actors[hit].health<=0:
            actors[hit].body.queue_free()
            actors.erase(hit)
    var tracer := MeshInstance3D.new()
    var mesh := BoxMesh.new()
    mesh.size = Vector3(reach,.025,.025)
    tracer.mesh = mesh
    tracer.material_override = material(Color("#ffe8a3"))
    add_child(tracer)
    tracer.position = origin+dir*(reach/2)
    tracer.rotation.y = -a.heading
    get_tree().create_timer(.075).timeout.connect(tracer.queue_free)

func health_percent(actor: Dictionary) -> int:
    return clampi(roundi(100.0 * actor.health / actor.max_health), 0, 100)

func update_selection_label() -> void:
    selection_label.visible = pilot < 0 and (selectable(selected) or not group_selection.is_empty())
    if not selection_label.visible: return
    var parts := PackedStringArray()
    if not group_selection.is_empty():
        parts.append("%d units selected" % group_selection.size())
    else:
        var actor: Dictionary = actors[selected]
        parts.append(str(actor.kind))
        if actor.max_health > 0:
            parts.append("Health %d%%" % health_percent(actor))
        if actor.has("cargo_capacity"):
            parts.append("Cargo %d / %d" % [actor.cargo, actor.cargo_capacity])
        elif not live and actor.id == 12:
            parts.append("Cargo %d%%" % roundi(cargo))
    var current := shortcut_selection()
    var digits := PackedStringArray()
    for digit in range(10):
        if shortcuts.has(digit) and same_selection(current, shortcuts[digit]):
            digits.append(str(digit))
    if not digits.is_empty():
        parts.append("Shortcut " + ", ".join(digits))
    selection_label.text = "     ".join(parts)

func radar_view_ground() -> PackedVector2Array:
    var view := camera.get_camera_projection().get_viewport_half_extents()
    var transform3 := camera.get_camera_transform()
    var ground_plane := Plane(Vector3.UP, 0)
    var polygon := PackedVector2Array()
    for corner in [Vector2(-1, 1), Vector2(1, 1), Vector2(1, -1), Vector2(-1, -1)]:
        var origin := transform3 * Vector3(corner.x * view.x, corner.y * view.y, 0)
        var ground = ground_plane.intersects_ray(origin, -transform3.basis.z)
        if ground == null: return PackedVector2Array()
        polygon.append(Vector2(ground.x, ground.z))
    return polygon

func update_camera() -> void:
    instruments.visible = pilot >= 0 and actors.has(pilot)
    if instruments.visible:
        var a: Dictionary = actors[pilot]
        # Map north is -Z; the driving angle starts at east (+X).
        var bearing := posmod(roundi(rad_to_deg(heading) + 90), 360)
        var cardinal: String = ["N","NE","E","SE","S","SW","W","NW"][roundi(bearing / 45.0) % 8]
        instruments.text = "%s   %03d° %s" % [a.kind, bearing, cardinal]
        if not live and a.kind != "Harvester":
            instruments.text += "     Gun ready" if sim_time >= a.gun_ready_at else "     Reloading"
        elif a.has("weapon_ready"):
            instruments.text += "     Gun ready" if a.weapon_ready else "     Reloading"
        if a.has("cargo_capacity"):
            instruments.text += "     Cargo %d / %d" % [a.cargo, a.cargo_capacity]
        if a.max_health > 0:
            instruments.text += "     Hull %d%%" % health_percent(a)
        camera.projection = Camera3D.PROJECTION_PERSPECTIVE
        camera.fov = cockpit_fov_slider.value
        var eye: Vector3 = a.body.position + Vector3.UP * (a.size * .41 + a.get("flight_height", 0.0))
        camera.position = eye
        var view_offset := look_offset
        if not paused:
            var side := int(control_held(KEY_E)) - int(control_held(KEY_Q))
            if control_held(KEY_C):
                view_offset = Vector2(PI, 0)
            elif side != 0:
                view_offset = Vector2(side * PI / 2, 0)
        var armed: bool = a.has("weapon_ready") if live else a.kind != "Harvester"
        crosshair.visible = armed and not paused and view_offset.is_zero_approx()
        var yaw := heading + view_offset.x
        camera.look_at(eye + Vector3(cos(yaw), tan(view_offset.y - .028), sin(yaw)))
    else:
        crosshair.hide()
        if following >= 0:
            focus_point = actors[following].body.position
        focus_point.x = clampf(focus_point.x, map_bounds.position.x, map_bounds.end.x)
        focus_point.z = clampf(focus_point.z, map_bounds.position.y, map_bounds.end.y)
        camera.projection = Camera3D.PROJECTION_ORTHOGONAL
        camera.size = view_size
        var overhead := smoothstep(29,46,view_size)
        var angle := Vector3(0,40,14) if indexed_art != null else Vector3(11,32,21)
        camera.position = focus_point+angle.lerp(Vector3(0,42,.5),overhead)
        camera.look_at(focus_point)
    for id in actors:
        update_representation(actors[id])
    ring.visible = pilot<0 and actors.has(selected)
    radar.visible = pilot < 0 and (not live or battle_tiles != null)
    if radar.visible:
        radar.world_bounds = map_bounds
        radar.center = Vector2(focus_point.x, focus_point.z)
        radar.view_ground = radar_view_ground()
        radar.selected = selected
        radar.group_selected = group_selection
        radar.queue_redraw()
    if ring.visible:
        ring.position = actors[selected].body.position+Vector3.UP*.035
        ring.scale.x = actors[selected].size*.58
        ring.scale.z = ring.scale.x
    for id in group_rings.keys():
        if id not in group_selection:
            group_rings[id].hide()
            group_rings[id].queue_free()
            group_rings.erase(id)
    for id in group_selection:
        if not group_rings.has(id):
            var marker := ring.duplicate() as MeshInstance3D
            marker.show()
            add_child(marker)
            group_rings[id] = marker
        var marker := group_rings[id]
        marker.position = actors[id].body.position + Vector3.UP * .035
        marker.scale.x = actors[id].size * .58
        marker.scale.z = marker.scale.x
    if placing >= 0:
        var tile = placement_tile(map_pointer)
        footprint.visible = not paused and tile != null
        if tile != null:
            var color := PREVIEW_UNKNOWN
            if build_preview.size() == 5 and build_preview[0] == selected and build_preview[1] == placing and \
                    build_preview[2] == tile.x and build_preview[3] == tile.y:
                color = PREVIEW_VALID if bool(build_preview[4]) else PREVIEW_BLOCKED
            footprint.material_override.albedo_color = color
            var plan: Dictionary = menu_plans[placing]
            footprint.scale = Vector3(plan.width * TILE, 1, plan.height * TILE)
            footprint.position = Vector3((tile.x + plan.width * .5) * TILE, .12, (tile.y + plan.height * .5) * TILE) - live_origin

func set_native_web_input(enabled: bool) -> void:
    set_physics_process(enabled)
    set_process_input(enabled)
    set_process_unhandled_input(enabled)
    selection_start = null
    selection_box.hide()
    following = -1
    if not enabled:
        placing = -1
        placement_pending = false
        footprint.hide()
        if DisplayServer.get_name() != "headless":
            Input.mouse_mode = Input.MOUSE_MODE_VISIBLE
    else:
        reset_pilot_input()
    for layer in get_children():
        if layer is CanvasLayer:
            layer.visible = enabled

func native_view_payload() -> String:
    var world: Vector3 = (focus_point + live_origin) / TILE
    var limit := Vector2i(map_bounds.size / TILE) - Vector2i.ONE
    var x := clampi(roundi(world.x), 0, maxi(0, limit.x))
    var y := clampi(roundi(world.z), 0, maxi(0, limit.y))
    var ids: Array[int] = []
    if selected >= 0 and selectable(selected):
        ids.append(selected)
    for id in group_selection:
        if ids.size() >= 64: break
        if selectable(id) and id not in ids:
            ids.append(id)
    var words := PackedStringArray([str(x), str(y), str(ids.size())])
    for id in ids:
        words.append(str(id))
    return " ".join(words)

func update_hud() -> void:
    update_selection_label()
    title.text = "%s  •  Mission %d" % [house.capitalize(), mission] if live else "Arrakis  •  Spice field"
    if live and mission == 0:
        title.text = "%s  •  Skirmish" % house.capitalize()
    pause_button.visible = mission_result == "Ongoing" and (not live or bridge.connected_to_battle)
    options_button.visible = pause_button.visible
    if not options_button.visible: options_panel.hide()
    options_button.text = "Close options" if options_panel.visible else "Options   O"
    checkpoint_controls.visible = paused and not options_panel.visible and supports_checkpoint and live and bridge.connected_to_battle
    load_button.visible = not checkpoint.is_empty()
    if load_button.visible:
        load_button.text = "Load %s mission %d" % [str(checkpoint[0]).capitalize(), int(checkpoint[2])]
    campaign_button.visible = live and bridge.connected_to_battle and not options_panel.visible and (paused or mission_result != "Ongoing")
    if not campaign_button.visible:
        campaign_button.button_pressed = false
    region_menu.visible = region_menu.get_child_count() > 0 and not house_menu.visible
    pause_button.text = "Resume   F6" if paused else "Pause   F6"
    var orders_enabled: bool = not live or (bridge.connected_to_battle and mission_result == "Ongoing")
    mode_button.disabled = not orders_enabled or (pilot < 0 and
        (paused or not actors.has(selected) or not pilotable(actors[selected])))
    mode_button.text = "Possess   P"
    if pilot >= 0:
        mode_button.text = "Return to map   P"
    if not live:
        status.text = "Spice delivered   %d / 3     •     Harvester   %d%%" % [delivered,roundi(cargo)]
        if delivered>=3: status.text = "Quota met   •   %d loads delivered" % delivered
    hint.text = "W/S or ↑/↓  Drive     Mouse or A/D  Steer     Q/E  Sides     C  Rear     RMB  Look     Space  Fire     P / Esc  Return" if pilot>=0 else "Click / Tab  Select     P  Possess     Right click  Move     X  Stop     WASD  Pan     Wheel / PgUp / PgDn  Zoom"
    if live and pilot < 0:
        hint.text = "Click / Tab  Select     Right click  Move / attack     Ctrl+right click  Attack ground     X  Stop     P  Possess unit"
    if pilot < 0 and placing < 0:
        if not group_selection.is_empty():
            hint.text = "Right click  Order group     X  Stop     Esc  Clear selection"
        elif selected < 0:
            hint.text = "Click / drag  Select     V  Find vehicle     WASD  Pan     Wheel / PgUp / PgDn  Zoom"
        elif following >= 0:
            hint.text = "Following %s     F / WASD  Release camera     Wheel / PgUp / PgDn  Zoom     Right click  Order" % actors[following].kind
        elif actors.has(selected) and not actors[selected].commandable:
            hint.text = "Click / Tab  Select     Ctrl+digit  Assign shortcut     Home  Center     WASD  Pan     Wheel / PgUp / PgDn  Zoom"
        elif live and actors[selected].has("cargo_capacity"):
            hint.text = "Right click spice to collect or your refinery to unload     X  Stop     P  Drive     F  Follow"
        else:
            hint.text += "     F / Double-click  Follow"
    update_build_menu(orders_enabled)
    var show_shortcuts := orders_enabled and selected < 0 and group_selection.is_empty() and pilot < 0 and placing < 0 and \
        not options_panel.visible and not house_menu.visible
    yard_shortcut.text = "Select construction yard" if live else "Select refinery"
    yard_shortcut.visible = show_shortcuts and builder_shortcut_target(KEY_G) >= 0
    factory_shortcut.visible = show_shortcuts and builder_shortcut_target(KEY_B) >= 0
    builder_shortcuts.visible = yard_shortcut.visible or factory_shortcut.visible
    if builder_shortcuts.visible: mode_button.hide()
    if placement_pending:
        hint.text = "Checking placement… " + str(menu_plans[placing].name)
    elif placing >= 0:
        hint.text = "Place %s on open rock near your base     Left click  Build     Esc / right click  Cancel" % menu_plans[placing].name
    if mission_result != "Ongoing":
        mode_button.text = "Replay mission" if mission_result == "Victory" else "Retry mission"
        mode_button.disabled = false
        hint.text = "R  %s     WASD  Pan     Wheel / PgUp / PgDn  Zoom" % mode_button.text
    if live and pilot>=0 and not actors[pilot].has("weapon_ready"):
        hint.text = "W/S  Move     Mouse or A/D  Steer     Q/E  Sides     C  Rear     P / Esc  Return"
    if live and pilot >= 0 and actors[pilot].get("flight_height", 0.0) > 0:
        hint.text = hint.text.replace("Drive", "Fly").replace("Move", "Fly")
    if live and pilot >= 0 and actors[pilot].has("cargo_capacity"):
        hint.text = "W/S  Drive     Stop on spice to load or beside your refinery to unload     P / Esc  Return"
    if not live and pilot>=0 and actors[pilot].kind=="Harvester":
        hint.text = "W/S  Drive     Mouse or A/D  Steer     Load at the spice field and unload at the refinery     P  Return"

    if paused:
        hint.text = "Paused     F6  Resume     P / Esc  Return to map" if pilot >= 0 else "Paused     WASD / middle drag  Pan     Wheel / PgUp / PgDn  Zoom     Space / F6  Resume"

    if house_menu.visible:
        hint.text = "1  Atreides     2  Ordos     3  Harkonnen     N / Esc  Close"
    if native_web_control:
        options_button.hide()
        campaign_button.hide()
        region_menu.hide()
        load_button.hide()
        pause_button.disabled = bridge.has_pending_order("pause")
        save_button.disabled = bridge.has_pending_order("save_checkpoint")
        mode_button.disabled = mode_button.disabled or bridge.has_pending_order("pilot") or bridge.has_pending_order("leave")
        hint.text += "     F8  Return to SDL"

func plan_catalog_changed(plans: Array) -> bool:
    if plans.size() != menu_plans.size():
        return true
    for i in plans.size():
        var previous: Dictionary = menu_plans[i]
        var plan: Dictionary = plans[i]
        if previous.name != plan.name or previous.cost != plan.cost or \
                previous.get("width") != plan.get("width") or previous.get("height") != plan.get("height") or \
                previous.has("available") != plan.has("available"):
            return true
    return false

func update_build_menu(orders_enabled: bool) -> void:
    var plans: Array = actors[selected].plans if actors.has(selected) and orders_enabled else []
    var builder_id := selected if not plans.is_empty() else -1
    if builder_id != panel_builder or (plans != menu_plans and plan_catalog_changed(plans)):
        panel_builder = builder_id
        cancel_pressed_builder = -1
        placing = -1
        placement_pending = false
        footprint.hide()
        for button in build_menu.get_children():
            build_menu.remove_child(button)
            button.queue_free()
        for i in plans.size():
            var button := Button.new()
            button.focus_mode = Control.FOCUS_NONE
            var plan: Dictionary = plans[i]
            if plan.has("available"):
                button.text = "Produce %s (%d cr)" % [plan.name, plan.cost]
                button.pressed.connect(request_production.bind(i, builder_id))
            else:
                button.text = "Build %s (%d cr)" % [plan.name, plan.cost]
                button.pressed.connect(func():
                    if selected == builder_id: begin_placement(i))
            build_menu.add_child(button)
    menu_plans = plans
    var pending := pending_production_status() if not plans.is_empty() else ""
    for i in menu_plans.size():
        var plan: Dictionary = menu_plans[i]
        build_menu.get_child(i).disabled = paused or not pending.is_empty() or not bool(plan.get("available", credits >= plan.cost))
    build_panel.visible = not menu_plans.is_empty() and not options_panel.visible and not house_menu.visible
    build_scroll.visible = placing < 0
    build_menu.visible = build_panel.visible and placing < 0
    cancel_build_button.visible = placing >= 0
    cancel_build_button.disabled = paused or placement_pending
    var builder: Dictionary = actors.get(selected, {})
    var training: bool = build_panel.visible and placing < 0 and not builder.queued.is_empty()
    production_status.visible = training or (build_panel.visible and not pending.is_empty())
    cancel_training_button.visible = training and builder.get("can_cancel_training", false)
    cancel_training_button.disabled = paused or not pending.is_empty()
    if build_panel.visible:
        if placing >= 0:
            build_title.text = "Place %s" % menu_plans[placing].name
        else:
            build_title.text = "%s · %s" % [builder.kind,
                "Production" if menu_plans[0].has("available") else "Construction"]
            if not pending.is_empty():
                production_status.text = pending
            elif training:
                production_status.text = ("Clear the exit for %s" if builder.exit_blocked else "Producing %s") % builder.queued
                if not builder.exit_blocked and builder.production_percent >= 0:
                    production_status.text += " · %d%%" % builder.production_percent
            var status_height := production_status.get_combined_minimum_size().y + 4 if production_status.visible else 0.0
            if cancel_training_button.visible:
                status_height += cancel_training_button.get_combined_minimum_size().y + 4
            build_scroll.custom_minimum_size.y = minf(build_menu.get_combined_minimum_size().y,
                maxf(32, get_viewport().get_visible_rect().size.y - 112 - status_height))
        build_panel.reset_size()
    mode_button.visible = menu_plans.is_empty()

func pending_production_status() -> String:
    if bridge == null: return ""
    if bridge.has_pending_order("produce %d" % selected): return "Waiting to start training…"
    if bridge.has_pending_order("cancel_training %d" % selected): return "Waiting to cancel training…"
    return ""

func cancel_training() -> void:
    if selected != cancel_pressed_builder or paused or not cancel_training_button.is_visible_in_tree() or \
            not pending_production_status().is_empty(): return
    bridge.order("cancel_training %d" % selected)
    update_hud()

func request_production(index: int, builder_id: int) -> void:
    if selected != builder_id or paused or not build_menu.is_visible_in_tree() or \
            not pending_production_status().is_empty(): return
    bridge.order("produce %d %d" % [selected, index])
    update_hud()

func show_error(message: String) -> void:
    paused = false
    if pilot >= 0: toggle_pilot()
    end_placement()
    status.text = message
    mode_button.disabled = true

func apply_native_metadata(data: Dictionary) -> void:
    # Native observers receive metadata independently of campaign outcome.
    if data.has("native_house"):
        var active_house := int(data.native_house)
        if active_house >= 0 and active_house < CAMPAIGN_HOUSES.size():
            house = CAMPAIGN_HOUSES[active_house]
            scenario = int(data.get("scenario", 0))
            mission = int(data.get("mission", 0))

func apply_snapshot(data: Dictionary, observer := false) -> void:
    apply_native_metadata(data)
    if data.has("checkpoint"):
        supports_checkpoint = true
        checkpoint = data.checkpoint
        if data.has("checkpoint_saved"):
            status.text = "Mission start saved" if data.checkpoint_saved else "Could not save mission start"
            update_hud()
            return
    for key in data.get("sheets",{}):
        var variants: Array = data.sheets[key]
        var row: Array = variants[0]
        var smooth: Texture2D = unpack_texture(variants[1]) if variants.size()>1 and variants[1]!=null else null
        sheets[key] = [unpack_texture(row), maxi(1, int(row[0]) / maxi(1, int(row[2]))), smooth]
        if variants.size() > 2 and variants[2] is Dictionary:
            var geometry: Dictionary = variants[2]
            var mesh := unpack_cockpit_mesh(str(geometry.triangles).hex_decode(),
                str(geometry.get("uvs", "")).hex_decode())
            if mesh != null:
                var skin: Texture2D = unpack_texture(geometry.skin, true) if geometry.has("skin") else null
                cockpit_meshes[key] = {
                    "mesh": mesh,
                    "scale": Vector3(geometry.scale[0], geometry.scale[1], geometry.scale[2]),
                    "skin": skin,
                    "material": null,
                }
    if data.has("map"):
        live_origin = Vector3(data.start[0],0,data.start[1])*TILE
        terrain.material_override.set_shader_parameter("has_spice",false)
        build_battle_terrain(data)
        status.text = "Live battle   •   Doon Lunacy"
    if data.has("order_feedback"):
        var feedback: String = data.order_feedback
        if placement_pending and feedback in ["build accepted", "build declined"]:
            placement_pending = false
            if feedback == "build accepted":
                placing = -1
                footprint.hide()
        status.text = "Cannot build there. Check rock, space and credits." if feedback == "build declined" else feedback.capitalize()
    if data.has("result"):
        credits = int(data.credits)
        economy.text = "Credits  %d     Spice  %d / %d" % [credits, int(data.spice), int(data.quota)]
        economy.show()
        mission = int(data.get("mission", 1))
        mission_result = str(data.result)
        if mission_result != "Ongoing":
            paused = false
            if pilot >= 0: toggle_pilot()
            status.text = mission_result
            show_regions(data.get("regions", []))
    var changed_tiles: Array = data.get("tiles", [])
    for tile in changed_tiles:
        refresh_tile(int(tile[0]), int(tile[1]), int(tile[2]), int(tile[3]))
    if not changed_tiles.is_empty():
        battle_tiles.flush()
        radar.refresh_terrain()
    if not data.has("objects"): return
    build_preview = data.get("build_preview", [])
    var present := {}
    for row in data.objects:
        var id := int(row[0])
        present[id] = true
        var pos := Vector3(float(row[2])/16,0,float(row[3])/16)*TILE-live_origin
        var a: Dictionary
        if not actors.has(id):
            a = spawn(id,str(row[1]),pos,maxf(.15,float(row[5])/16)*TILE,bool(row[6]))
            a["indexed_sheet_key"] = str(row[7])
            attach_sprite(a,str(row[7]))
            attach_cockpit_mesh(a, str(row[7]))
            if indexed_art != null: indexed_art.apply_actor(a, house, live)
        else:
            a = actors[id]
            var sheet_key := str(row[7])
            var sheet_changed: bool = sheet_key != a.get("indexed_sheet_key", "")
            var ownership_changed: bool = a.owned != bool(row[6])
            a["indexed_sheet_key"] = sheet_key
            if ownership_changed:
                paint_field_model(a.visual, a.kind, bool(row[6]))
                a.owned = bool(row[6])
            if sheet_changed and indexed_art != null and sheets.has(sheet_key):
                if a.has("sprite"):
                    a.sheet = sheets[sheet_key]
                    a.sprite.texture = a.sheet[0]
                    a.sprite.hframes = a.sheet[1]
                else:
                    attach_sprite(a, sheet_key)
            if indexed_art != null and (sheet_changed or ownership_changed):
                indexed_art.apply_actor(a, house, live)
        if row.size() > 10:
            if row[10].has("pilotable"):
                a.pilotable = bool(row[10].pilotable)
                if pilot == id and not a.pilotable:
                    toggle_pilot()
            if row[10].has("weapon_ready"):
                var was_ready := bool(a.get("weapon_ready", false))
                a.weapon_ready = bool(row[10].weapon_ready)
                if was_ready and not a.weapon_ready:
                    a.recoil = 1.0
            else:
                a.erase("weapon_ready")
            if row[10].has("cargo_capacity"):
                a.cargo = int(row[10].cargo)
                a.cargo_capacity = int(row[10].cargo_capacity)
            a.health = row[10].get("health", 0)
            a.max_health = row[10].get("max_health", 0)
            a.commandable = a.owned and bool(row[10].unit)
            a.hostile = bool(row[10].hostile)
            a.flight_height = float(row[10].get("flight_height", 0.0)) * TILE
            a.plans = row[10].get("plans", row[10].get("products", []))
            if row[10].get("structure", not row[10].unit and (a.hostile or not a.plans.is_empty())):
                a.building_size = Vector2(row[5], row[8]) * (TILE / 16.0)
            else:
                a.building_size = Vector2.ZERO
            a.produces_units = not row[10].get("products", []).is_empty()
            a.queued = row[10].get("queued", "")
            a.production_percent = int(row[10].get("production_percent", -1))
            a.can_cancel_training = bool(row[10].get("can_cancel_training", false))
            a.exit_blocked = bool(row[10].get("exit_blocked", false))
        if id == following and not a.commandable: following = -1
        a["frame"] = int(row[9])
        a.body.position = pos
        a.heading = float(row[10].get("heading", -float(row[4])*PI/4)) if row.size() > 10 else -float(row[4])*PI/4
        a.body.rotation.y = -a.heading
        if a.has("cockpit_mesh"):
            a.visual.position.y = a.get("flight_height", 0.0)
    for id in actors.keys():
        if present.has(id): continue
        actors[id].body.hide()
        actors[id].body.queue_free()
        actors.erase(id)
        if id==pilot:
            pilot = -1
            reset_pilot_input()
        if id==following: following = -1
        if id == selected:
            selected = -1
            auto_select_pending = true
    if native_web_control and data.has("native_paused"):
        var next_paused := bool(data.native_paused)
        var next_pilot := int(data.get("native_pilot", -1))
        supports_checkpoint = bool(data.get("native_checkpoint", false))
        if not actors.has(next_pilot):
            next_pilot = -1
        if next_pilot != pilot or next_paused != paused or observer:
            var changed := next_pilot != pilot or next_paused != paused
            pilot = next_pilot
            paused = next_paused
            heading = float(data.get("native_heading", heading))
            if changed and bridge.connected_to_battle:
                reset_pilot_input()
            if changed:
                selection_start = null
                selection_box.hide()
                following = -1
    if observer:
        # The local client is a mirror, not an independent selection controller.
        # Visibility is authoritative in the native list of actor rows.
        selected = -1
        auto_select_pending = false
        group_selection.clear()
        for row in data.objects:
            var id := int(row[0])
            if row.size() > 10 and bool(row[10].get("observer_selected", false)) and id not in group_selection:
                group_selection.append(id)
        if group_selection.size() == 1:
            selected = group_selection.pop_back()
        focus_point = Vector3(data.center[0], 0, data.center[1]) * TILE - live_origin
    else:
        group_selection.assign(group_selection.filter(func(id): return actors.has(id) and actors[id].commandable))
        if group_selection.size() == 1:
            selected = group_selection.pop_back()
        for digit in shortcuts.keys():
            var saved: Array[int] = shortcuts[digit]
            saved.assign(saved.filter(selectable))
            if saved.is_empty():
                shortcuts.erase(digit)
        if selected < 0 and auto_select_pending and not native_web_control:
            for id in actors:
                if actors[id].commandable:
                    selected = id
                    auto_select_pending = false
                    focus_point = actors[id].body.position
                    break
    update_hud()
    update_camera()

func build_battle_terrain(data: Dictionary) -> void:
    var rows: Array = data.map
    var size := Vector2i(str(rows[0]).length(), rows.size())
    map_bounds = Rect2(-live_origin.x, -live_origin.z, size.x * TILE, size.y * TILE)
    radar.reset_terrain(size)
    if battle_tiles != null:
        battle_tiles.hide()
        battle_tiles.queue_free()
    battle_tiles = BattleTerrain.new()
    battle_tiles.position = -live_origin
    add_child(battle_tiles)
    battle_tiles.initialize(size, TILE, unpack_texture(data.atlas))
    for y in size.y:
        var line := str(rows[y])
        for x in size.x:
            refresh_tile(x, y, line.unicode_at(x)-48, int(data.texture_map[y][x]))
    battle_tiles.flush()
    radar.refresh_terrain()

func refresh_tile(x: int, y: int, code: int, tile_index: int) -> void:
    radar.set_tile(x, y, code)
    battle_tiles.set_cell(Vector2i(x, y), code, tile_index)

func unpack_texture(row: Array, mipmaps := false) -> ImageTexture:
    var image := Image.create_from_data(int(row[0]),int(row[1]),false,Image.FORMAT_RGBA8,str(row[3]).hex_decode())
    if mipmaps: image.generate_mipmaps()
    return ImageTexture.create_from_image(image)

func attach_sprite(a: Dictionary, key: String) -> void:
    if not sheets.has(key): return
    var sheet: Array = sheets[key]
    var sprite := Sprite3D.new()
    sprite.texture = sheet[0]
    sprite.hframes = sheet[1]
    sprite.pixel_size = TILE/16.0
    sprite.cast_shadow = GeometryInstance3D.SHADOW_CASTING_SETTING_OFF
    sprite.shaded = false
    sprite.double_sided = true
    sprite.texture_filter = BaseMaterial3D.TEXTURE_FILTER_NEAREST
    sprite.alpha_cut = SpriteBase3D.ALPHA_CUT_DISCARD
    a.body.add_child(sprite)
    a["sprite"] = sprite
    a["sheet"] = sheet
    if live and a.kind in ["Trike","Raider","Raider Trike","Harvester","Refinery","Windtrap"]:
        var source: Texture2D = sheet[0]
        if not source.has_meta("field_paint"):
            source.set_meta("field_paint", sprite_paint(source.get_image()))
        a["field_paint"] = source.get_meta("field_paint")
        paint_field_model(a.visual, a.kind, a.owned, a.field_paint)

func unpack_cockpit_mesh(bytes: PackedByteArray, uv_bytes: PackedByteArray) -> ArrayMesh:
    # Three normalized XYZ vertices plus RGB make one 12-byte triangle.
    # The engine centers X and Z and measures Y upward from the base.
    if bytes.is_empty() or bytes.size() % 12 != 0: return null
    var vertices := PackedVector3Array()
    var normals := PackedVector3Array()
    var colors := PackedColorArray()
    var uv := PackedVector2Array()
    var textured := uv_bytes.size() == bytes.size()
    vertices.resize(bytes.size() / 4)
    if textured: uv.resize(vertices.size())
    normals.resize(vertices.size())
    colors.resize(vertices.size())
    for offset in range(0, bytes.size(), 12):
        var index := offset / 4
        for point in 3:
            # Godot's front-face winding is clockwise.
            var corner := (3 - point) % 3
            var source := offset + corner * 3
            vertices[index + point] = Vector3(bytes[source] / 255.0 - .5,
                bytes[source + 1] / 255.0, bytes[source + 2] / 255.0 - .5)
            if textured:
                var texel := offset + corner * 4
                uv[index + point] = Vector2(uv_bytes.decode_u16(texel), uv_bytes.decode_u16(texel + 2)) / 65535.0
        var normal := (vertices[index + 2] - vertices[index]).cross(
            vertices[index + 1] - vertices[index]).normalized()
        var color := Color8(bytes[offset + 9], bytes[offset + 10], bytes[offset + 11])
        for point in 3:
            normals[index + point] = normal
            colors[index + point] = color
    var arrays := []
    arrays.resize(Mesh.ARRAY_MAX)
    arrays[Mesh.ARRAY_VERTEX] = vertices
    arrays[Mesh.ARRAY_NORMAL] = normals
    arrays[Mesh.ARRAY_COLOR] = colors
    if textured: arrays[Mesh.ARRAY_TEX_UV] = uv
    var mesh := ArrayMesh.new()
    mesh.add_surface_from_arrays(Mesh.PRIMITIVE_TRIANGLES, arrays)
    return mesh

func attach_cockpit_mesh(a: Dictionary, key: String) -> void:
    if not cockpit_meshes.has(key): return
    var shape: Dictionary = cockpit_meshes[key]
    var projectile: bool = a.kind == "Projectile"
    var visual: MeshInstance3D = a.visual
    visual.mesh = shape.mesh
    visual.scale = shape.scale * (TILE if projectile else a.size)
    if shape.material == null:
        var base := projectile_material if projectile else silhouette_material
        if shape.skin != null:
            var skin_material := base.duplicate() as StandardMaterial3D
            skin_material.albedo_texture = shape.skin
            skin_material.vertex_color_use_as_albedo = false
            skin_material.texture_filter = BaseMaterial3D.TEXTURE_FILTER_NEAREST_WITH_MIPMAPS
            skin_material.texture_repeat = false
            shape.material = skin_material
        else:
            shape.material = base
    visual.material_override = shape.material
    if projectile:
        visual.cast_shadow = GeometryInstance3D.SHADOW_CASTING_SETTING_OFF
    a.cockpit_mesh = true

func has_volumetric_model(a: Dictionary) -> bool:
    return a.get("indexed_art",false) or a.kind in ["Trike", "Raider", "Raider Trike", "Windtrap", "Harvester", "Refinery"] or \
        (a.get("cockpit_mesh", false) and a.kind != "Projectile")

func actor_lod_tier(a: Dictionary) -> int:
    var has_model := has_volumetric_model(a)
    var use_mesh: bool = pilot >= 0 or not a.has("sprite") or \
        (has_model and (world_3d or view_size < MESH_VIEW_LIMIT)) or \
        (world_3d and a.get("cockpit_mesh", false))
    if not use_mesh:
        return 2
    if pilot >= 0:
        return 0 if camera.position.distance_to(a.body.position) < LOD_COCKPIT_DETAIL_DISTANCE else 1
    return 0 if view_size < LOD_MAP_DETAIL_VIEW else 1

func update_representation(a: Dictionary) -> void:
    if indexed_art != null and a.has("indexed_team"): indexed_art.orient(a)
    var visible_actor: bool = pilot != a.id
    var lod := actor_lod_tier(a)
    a.lod_tier = lod
    var use_mesh := lod < 2
    a.visual.visible = visible_actor and use_mesh
    if a.visual.visible:
        var show_detail := lod == 0
        for part in a.get("detail_parts", []):
            part.visible = show_detail
        if a.kind != "Projectile":
            var cast := GeometryInstance3D.SHADOW_CASTING_SETTING_ON if (
                (pilot >= 0 and camera.position.distance_to(a.body.position) < SHADOW_DISTANCE) or
                (pilot < 0 and view_size < SHADOW_VIEW_LIMIT)
            ) else GeometryInstance3D.SHADOW_CASTING_SETTING_OFF
            for part in a.get("mesh_parts", []):
                part.cast_shadow = cast
    if not a.has("sprite"): return
    var sprite: Sprite3D = a.sprite
    sprite.visible = visible_actor and not use_mesh
    if not sprite.visible: return

    var base_pixel_size: float = TILE / 16.0 if live else a.size * 1.6 / 64.0
    if a.has("indexed_width"):
        base_pixel_size = a.size / float(a.indexed_width)
    var magnification := get_viewport().get_visible_rect().size.y / view_size * base_pixel_size
    var doubled: bool = a.sheet[2] != null and magnification >= 1.5
    sprite.texture = a.sheet[2] if doubled else a.sheet[0]
    sprite.pixel_size = base_pixel_size * (.5 if doubled else 1.0)
    sprite.position.y = .07
    # The SHP frame already contains its heading in map coordinates.
    sprite.global_rotation = Vector3(-PI/2,0,0)
    var map_frame := int(a.get("frame",0)) if live else posmod(roundi(-a.heading/(PI/4)),8)
    sprite.frame = clampi(map_frame,0,sprite.hframes-1)
    if a.has("indexed_width") and a.building_size == Vector2.ZERO:
        sprite.global_rotation = Vector3(-PI/2, a.visual.rotation.y - a.heading,0)

# Presentation-only. DUNE.PAK stays on the player's device.
# Read only the file already chosen by the player in the same-origin SDL host.
var private_art_callback

func request_host_art(host) -> void:
    if host == null: return
    var picker = host.document.getElementById("paks")
    if picker == null or picker.files == null: return
    for i in range(int(picker.files.length)):
        var file = picker.files.item(i)
        if String(file.name).to_upper() != "DUNE.PAK" or file.size > 33554432: continue
        private_art_callback = JavaScriptBridge.create_callback(host_art_ready)
        file.arrayBuffer().then(private_art_callback)
        return

func host_art_ready(args: Array) -> void:
    if args.is_empty() or not is_inside_tree(): return
    var bytes = JavaScriptBridge.create_object("Uint8Array", args[0])
    var source := preload("res://indexed_art.gd").new()
    if source.decode_pak(JavaScriptBridge.js_buffer_to_packed_byte_array(bytes)):
        indexed_art = source
        field_palette = source.colors
        field_finishes.clear()
        source.install(self)
        update_camera()

var indexed_art: RefCounted
var field_palette := PackedColorArray()
var field_finishes := {}
var field_grit: ImageTexture

func finish_grit() -> ImageTexture:
    if field_grit == null:
        var pixels := Image.create(64, 64, true, Image.FORMAT_RGB8)
        var grain := RandomNumberGenerator.new()
        grain.seed = 1037
        for y in range(64):
            for x in range(64):
                var value := grain.randf_range(.84, 1.0)
                pixels.set_pixel(x, y, Color(value, value, value) if grain.randf() > .045 else Color(.68, .57, .45))
        pixels.generate_mipmaps()
        field_grit = ImageTexture.create_from_image(pixels)
    return field_grit
var trail_pool: Array[MeshInstance3D] = []
var trail_head := 0

func read_field_palette(path: String) -> bool:
    var file := FileAccess.open(path, FileAccess.READ)
    if file == null or file.get_length() < 768 or file.get_length() > 33554432:
        return false
    var data := file.get_buffer(file.get_length())
    var start := 0
    if data.size() != 768:
        var cursor := 0
        var limit := mini(data.size(), 65536)
        while cursor + 4 <= limit:
            var offset := data.decode_u32(cursor)
            if offset == 0 or offset > data.size(): return false
            limit = mini(limit, offset)
            cursor += 4
            var end := data.find(0, cursor)
            if end < cursor or end >= limit or end - cursor > 32: return false
            if data.slice(cursor, end).get_string_from_ascii().to_upper() == "IBM.PAL":
                if end + 5 > limit: return false
                var after := data.decode_u32(end + 1)
                if after == 0: after = data.size()
                if after > data.size() or after - offset != 768: return false
                start = offset
                break
            cursor = end + 1
        if start == 0: return false
    var colors := PackedColorArray()
    for i in range(start, start + 768, 3):
        if maxi(data[i], maxi(data[i+1], data[i+2])) > 63: return false
        colors.append(Color(data[i]/63.0, data[i+1]/63.0, data[i+2]/63.0))
    field_palette = colors
    return true

func field_ink(index: int, fallback: String) -> Color:
    return field_palette[index] if field_palette.size() == 256 else Color(fallback)

func apply_field_palette(paths: PackedStringArray) -> void:
    for path in paths:
        if path.get_file().to_upper() not in ["DUNE.PAK", "IBM.PAL"]: continue
        if path.get_file().to_upper() == "DUNE.PAK":
            var source := preload("res://indexed_art.gd").new()
            if source.read_pak(path):
                indexed_art = source
                field_palette = source.colors
                field_finishes.clear()
                source.install(self)
                update_camera()
                return
        if not read_field_palette(path): continue
        field_finishes.clear()
        for a in actors.values():
            paint_field_model(a.visual, a.kind, a.owned, a.get("field_paint", {}))
        var sand_mat := terrain.material_override as ShaderMaterial
        if sand_mat != null and sand_mat.shader == SAND:
            sand_mat.set_shader_parameter("sand", field_palette[34])
            sand_mat.set_shader_parameter("dark_sand", field_palette[40])
        return

func paint_field_model(root: Node3D, kind: String, owned: bool, inks: Dictionary = {}) -> void:
    if kind not in ["Trike","Raider","Raider Trike","Harvester","Refinery","Windtrap"]: return
    var stripe := field_ink(169, "#345bca")
    if house == "ordos": stripe = field_ink(177, "#389448")
    if house == "harkonnen": stripe = field_ink(144, "#c32622")
    if not owned: stripe = field_ink(144, "#c32622") if house != "harkonnen" else field_ink(169, "#345bca")
    stripe = inks.get("stripe", stripe)
    for part in root.find_children("*", "MeshInstance3D", true, false):
        var label := str(part.name).to_lower().replace("_"," ")
        var tone: Color = inks.get("plate", field_ink(22, "#938671"))
        var metal := false
        if label.contains("wheel") or label.contains("tire") or label.contains("tread") or label.contains("track"):
            tone = field_ink(133, "#26222b")
        elif label.contains("glass") or label.contains("slit") or label.contains("window") or label.contains("intake"):
            tone = field_ink(162, "#182741")
        elif label.contains("lamp") or label.contains("light"):
            tone = field_ink(108, "#ffc349")
        elif label.contains("fins") or label.contains("stacks") or label.contains("fan") or label.contains("barrel") or label.contains("grille") or label.contains("pipe") or label.contains("vent") or label.contains("drum") or label.contains("brace"):
            tone = inks.get("steel", field_ink(131, "#504f59"))
            metal = true
        elif label.contains("foundation") or label.contains("base") or label.contains("slab") or label.contains("pad"):
            tone = field_ink(140, "#745844")
        elif label.contains("housing") or label.contains("guards") or label.contains("columns") or label.contains("roof") or label.contains("tank") or label.contains("hull") or label.contains("body") or label.contains("cab") or label.contains("band") or label.contains("turret") or label.contains("panel") or label.contains("hopper") or label.contains("fender"):
            tone = stripe
        var key := tone.to_html() + str(metal)
        if not field_finishes.has(key):
            var finish := material(tone)
            finish.albedo_texture = finish_grit()
            finish.uv1_triplanar = true
            finish.uv1_scale = Vector3.ONE * 1.8
            finish.metallic = .48 if metal else .08
            finish.roughness = .46 if metal else .82
            field_finishes[key] = finish
        part.material_override = field_finishes[key]

func stamp_field_tracks(a: Dictionary) -> void:
    if live or a.kind not in ["Trike","Raider Trike","Harvester"]: return
    var now: Vector3 = a.body.position
    var last: Vector3 = a.get("last_print", now)
    if not a.has("last_print"): a.last_print = now
    var distance := last.distance_to(now)
    if distance < .36: return
    a.last_print = now
    if distance > 1.5: return
    var lateral := Vector3.UP.cross(now - last).normalized()
    for side in [-1, 1]:
        if trail_pool.size() < 192:
            var mark := MeshInstance3D.new()
            var strip := PlaneMesh.new()
            strip.size = Vector2.ONE
            mark.mesh = strip
            mark.cast_shadow = GeometryInstance3D.SHADOW_CASTING_SETTING_OFF
            mark.material_override = material(field_ink(40, "#a97740"))
            add_child(mark)
            trail_pool.append(mark)
        var print_mesh := trail_pool[trail_head]
        trail_head = (trail_head + 1) % 192
        print_mesh.position = (last + now)*.5 + lateral*float(side)*a.size*.27 + Vector3.UP*.014
        print_mesh.rotation.y = atan2(now.x-last.x, now.z-last.z)
        print_mesh.scale = Vector3(.17 if a.kind == "Harvester" else .075, 1, distance*.88)

# Select actual indexed-art colours, never average across a transparent border.
# One bounded sample per live texture, shared by all instances using that sheet.
func sprite_paint(image: Image) -> Dictionary:
    var inks := {}
    if image == null or image.is_empty(): return inks
    var votes := {}
    var top := {}
    var stride := maxi(1, ceili(sqrt(float(image.get_width() * image.get_height()) / 16384.0)))
    for y in range(0, image.get_height(), stride):
        for x in range(0, image.get_width(), stride):
            var pixel := image.get_pixel(x, y)
            if pixel.a < .95 or pixel.v < .12: continue
            var channel := ""
            if pixel.s < .30:
                channel = "steel" if pixel.v < .48 else "plate"
            elif pixel.s > .55 and pixel.v > .32 and (pixel.h < .035 or pixel.h > .94 or (pixel.h > .23 and pixel.h < .73)):
                channel = "stripe"
            else:
                continue
            var count := int(votes.get(pixel, 0)) + 1
            votes[pixel] = count
            if count > int(top.get(channel, 2)):
                top[channel] = count
                inks[channel] = pixel
    return inks

# Model-space trim. Build once per GLB template and share meshes on duplication.
func field_part(parent: Node3D, label: String, centre: Vector3, dimensions: Vector3) -> void:
    var piece := MeshInstance3D.new()
    var block := BoxMesh.new()
    block.size = dimensions
    piece.mesh = block
    piece.position = centre
    piece.name = label
    parent.add_child(piece, true)

func add_field_parts(model: Node3D, asset: String) -> void:
    match asset:
        "harvester":
            field_part(model, "cab glass", Vector3(.24,.659,-.23), Vector3(.222,.088,.226))
            field_part(model, "sunshield", Vector3(.219,.715,-.23), Vector3(.214,.028,.26))
            field_part(model, "hopper intake", Vector3(-.217,.596,.036), Vector3(.512,.027,.56))
            for side in [-1, 1]:
                field_part(model, "steel pipe rail", Vector3(-.21,.618,.036+side*.294), Vector3(.57,.055,.041))
                field_part(model, "track shoulder", Vector3(-.034,.245,side*.468), Vector3(1.05,.128,.081))
            for i in range(5):
                field_part(model, "grille slat deck", Vector3(-.419+i*.10,.627,.036), Vector3(.036,.039,.53))
            field_part(model, "forward grille", Vector3(.596,.289,0), Vector3(.05,.102,.63))
            field_part(model, "warning lamp", Vector3(.16,.741,-.23), Vector3(.043,.036,.051))
        "trike":
            for side in [-1, 1]:
                field_part(model, "exhaust pipe", Vector3(-.31,.326,side*.242), Vector3(.305,.061,.043))
                field_part(model, "marker light", Vector3(-.451,.326,side*.242), Vector3(.033,.064,.052))
        "windtrap":
            for side in [-1, 1]:
                field_part(model, "intake bank", Vector3(-.094,.478,side*.228), Vector3(.32,.047,.115))
                for i in range(4):
                    field_part(model, "grille slat rail", Vector3(-.214+i*.08,.51,side*.228), Vector3(.021,.024,.129))
        "refinery":
            field_part(model, "control glass", Vector3(.076,.538,0), Vector3(.184,.074,.184))
            field_part(model, "control roof", Vector3(.076,.59,0), Vector3(.218,.035,.213))
            for side in [-1, 1]:
                field_part(model, "stack marker light", Vector3(.076,.622,side*.082), Vector3(.025,.033,.025))
