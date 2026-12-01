extends Node

signal snapshot(data: Dictionary)
signal failed(message: String)
var process: Dictionary = {}
var waiting := false
var connected_to_battle := false
var incoming := PackedByteArray()
var orders: Array[String] = []
var sent_orders: Array[String] = []
var started := 0

func start(program: String, scenario: int, house := "atreides") -> void:
    var arguments := PackedStringArray()
    if scenario != 1: arguments.append_array(["--scenario", str(scenario)])
    if house != "atreides": arguments.append_array(["--house", house])
    process = OS.execute_with_pipe(program, arguments, false)
    if process.is_empty():
        failed.emit("Could not start the Doon Lunacy battle engine")
        return
    started = Time.get_ticks_msec()
    waiting = true

func save_checkpoint() -> void:
    if connected_to_battle: process.stdio.store_string("save_checkpoint\n")

func order(command: String) -> void:
    orders.append(command)

func has_pending_order(prefix: String) -> bool:
    for queue in [orders, sent_orders]:
        for command in queue:
            if command == prefix or command.begins_with(prefix + " "):
                return true
    return false

func step(dt: float, heading: float, throttle: int, trigger: bool, preview: Array = []) -> void:
    if waiting or process.is_empty(): return
    var tick := "tick %.5f %.5f %d %d" % [dt,heading,throttle,int(trigger)]
    if not preview.is_empty():
        tick += " %d %d %d %d" % preview
    sent_orders.assign(orders)
    orders.append(tick)
    process.stdio.store_string("\n".join(orders)+"\n")
    orders.clear()
    waiting = true

func _process(_dt: float) -> void:
    if process.is_empty(): return
    var errors: FileAccess = process.stderr
    var error_count := errors.get_length()
    if error_count>0: printerr(errors.get_buffer(error_count).get_string_from_utf8().strip_edges())
    var stream: FileAccess = process.stdio
    var count := stream.get_length()
    if count>0:
        incoming.append_array(stream.get_buffer(count))
        var end := incoming.find(10)
        while end>=0:
            var line := incoming.slice(0,end).get_string_from_utf8()
            incoming = incoming.slice(end+1)
            if line.begins_with("{"):
                var data = JSON.parse_string(line)
                if data is Dictionary:
                    connected_to_battle = true
                    if not data.has("checkpoint_saved"):
                        waiting = false
                        sent_orders.clear()
                    snapshot.emit(data)
            end = incoming.find(10)
    if not OS.is_process_running(process.pid) or (not connected_to_battle and Time.get_ticks_msec()-started>15000):
        close()
        failed.emit("Battle engine stopped. Check the Doon Lunacy data directory.")

func close() -> void:
    if not process.is_empty():
        if OS.is_process_running(process.pid):
            process.stdio.store_string("quit\n")
        process.clear()
    connected_to_battle = false
    waiting = false
    orders.clear()
    sent_orders.clear()

func _exit_tree() -> void:
    close()
