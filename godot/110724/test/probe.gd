extends Node3D
# Artificial contention. Each task ends on its own timer, independently of physics.
var ids: Array[int] = []
var begun := Semaphore.new()
var count := 0
var previous: int
var worst_us := 0
var worst_tick := -1
var bodies: Array[RigidBody3D] = []
var output: FileAccess

func hold(ms: int) -> void:
    begun.post()
    OS.delay_msec(ms)

func _ready() -> void:
    var args := OS.get_cmdline_user_args()
    var blocked := int(args[0]) if args.size() else 2
    var duration := int(args[1]) if args.size() else 150
    var total := int(args[2]) if args.size() else 1
    var workers := int(ProjectSettings.get_setting("threading/worker_pool/max_threads"))
    assert(blocked >= 0 and blocked <= workers)
    bodies.append($Body0)
    for i in range(1, total):
        var body: RigidBody3D = $Body0.duplicate()
        body.position = Vector3((i % 8) * 1.25 - 5, 3 + (i % 5) * 0.1, (floori(i / 8.0) + 1) * 1.25)
        add_child(body)
        bodies.append(body)
    if args.size() > 3 and args[3] != "-":
        output = FileAccess.open(args[3], FileAccess.WRITE)
        assert(output != null)
    print("CONFIG ",ProjectSettings.get_setting("physics/3d/physics_engine")," ticks=",Engine.physics_ticks_per_second," workers=",workers," occupied=",blocked," ms=",duration," bodies=",total)
    for i in range(blocked):
        ids.append(WorkerThreadPool.add_task(hold.bind(duration), true))
    for i in range(blocked):
        begun.wait()
    previous = Time.get_ticks_usec()

func _physics_process(_delta: float) -> void:
    var now := Time.get_ticks_usec()
    var gap := now - previous
    if gap > worst_us:
        worst_us = gap
        worst_tick = count
    previous = now
    if output != null:
        var packet := PackedFloat32Array()
        for b in bodies:
            var tr := b.transform
            for v: Vector3 in [tr.origin, tr.basis.x, tr.basis.y, tr.basis.z, b.linear_velocity, b.angular_velocity]:
                packet.append(v.x)
                packet.append(v.y)
                packet.append(v.z)
            packet.append(1.0 if b.sleeping else 0.0)
        output.store_buffer(packet.to_byte_array())
    count += 1

func _exit_tree() -> void:
    if output != null:
        output.close()
    print("RESULT ticks=",count," worst_tick=",worst_tick," worst_us=",worst_us," final_y=",$Body0.position.y)
    for id in ids:
        WorkerThreadPool.wait_for_task_completion(id)
