"""One source of transforms, guarded geometry and expected live parameters."""

import copy
import hashlib
import math
import tempfile
from pathlib import Path

import yaml
from ament_index_python.packages import get_package_share_directory
from launch import LaunchDescription
from launch.actions import DeclareLaunchArgument, OpaqueFunction, RegisterEventHandler
from launch.event_handlers import OnShutdown
from launch.substitutions import LaunchConfiguration
from launch_ros.actions import Node


def band(points, low, high, turn_min=0.0, turn_max=0.0):
    return {
        "points": points,
        "linear_min": low,
        "linear_max": high,
        "theta_min": turn_min,
        "theta_max": turn_max,
    }


def configuration(v):
    SENSORS = [s["name"] for s in v["sensors"]]
    NOSE, REAR_X, HALF_WIDTH = v["nose"], v["rear"], v["half_width"]
    SONAR_X = max(s["x"] for s in v["sensors"])
    PIVOT_STOP = math.ceil(math.hypot(NOSE, HALF_WIDTH) * 100) / 100
    PIVOT_NOSE = PIVOT_STOP + 0.05

    def rectangle(x0, x1):
        return str([[x1, HALF_WIDTH], [x1, -HALF_WIDTH], [x0, -HALF_WIDTH], [x0, HALF_WIDTH]])

    raw = ["raw_" + side for side in SENSORS]
    sources = raw + ["filtered_" + side for side in SENSORS]
    params = {
        "enabled": True,
        "base_frame_id": "base_link",
        "base_shift_correction": False,
        "enable_stamped_cmd_vel": True,
        "source_timeout": v["source_timeout"],
        "stop_pub_timeout": 8.0,
        "cmd_vel_in_topic": "/manual/request",
        "cmd_vel_out_topic": "/manual/checked",
        "observation_sources": sources,
        "state_topic": "/manual/state",
        "polygons": ["InnerStop", "Finish", "Body"],
    }
    for name in sources:
        params[name] = {
            "type": "range",
            "topic": "/manual/" + name,
            "enabled": True,
            "obstacles_angle": math.radians(v["arc_step_degrees"]),
            "source_timeout": v["source_timeout"],
        }

    # Body sees both the newest echo and the median on each side.
    footprint = rectangle(REAR_X, NOSE)
    body = {
        "straight": band(footprint, -1.0, 1.0),
        "pivot": band(rectangle(REAR_X, PIVOT_NOSE), 0.0, 0.0, -1.0, 1.0),
    }
    params["Body"] = dict(
        type="velocity_polygon",
        action_type="approach",
        holonomic=False,
        min_points=1,
        enabled=True,
        visualize=False,
        sources_names=sources.copy(),
        time_before_collision=v["prediction"],
        simulation_time_step=v["prediction_step"],
        velocity_polygons=list(body),
        **body,
    )

    # All polygons see the driver's input speed, even when Body reduces it.
    # Leave the longer, motion-dependent forward zones to the independent check.
    near = rectangle(SONAR_X, NOSE + 0.06)
    # Only the front beams are fitted. A full rotation is not an immediate stop area.
    pivot_front = rectangle(REAR_X, PIVOT_STOP)
    bands = {
        "stationary": band(near, 0.0, 0.0),
        "forward": band(near, 0.0, 1.0),
        "reverse": band(footprint, -1.0, 0.0),  # Only overlap. Body handles positive rear gaps.
        "pivot": band(pivot_front, 0.0, 0.0, -1.0, 1.0),
        "fallback": band(pivot_front, -1.0, 1.0, -1.0, 1.0),
    }
    params["InnerStop"] = dict(
        type="velocity_polygon",
        action_type="stop",
        min_points=1,
        enabled=True,
        visualize=False,
        holonomic=False,
        sources_names=raw.copy(),
        velocity_polygons=list(bands),
        trigger_consecutive_points=1,
        release_consecutive_points=1,
        **bands,
    )
    # Finish before the turn target rounds down to zero inside the wheel board.
    finish = {
        "forward": band(rectangle(SONAR_X, NOSE + 0.095), 0.0, 1.0),
        "pivot": band(rectangle(SONAR_X, PIVOT_NOSE + 0.005), 0.0, 0.0, -1.0, 1.0),
        "fallback": band(footprint, -1.0, 1.0, -1.0, 1.0),
    }
    params["Finish"] = dict(
        type="velocity_polygon",
        action_type="limit",
        min_points=1,
        enabled=True,
        visualize=False,
        linear_limit=0.0,
        angular_limit=0.0,
        sources_names=raw,
        holonomic=False,
        velocity_polygons=list(finish),
        **finish,
    )
    return params


def nodes(context):
    file = Path(LaunchConfiguration("vehicle").perform(context))
    v = yaml.safe_load(file.read_text())
    if [s["id"] for s in v["sensors"]] != [0, 1] or set(v["devices"]) != {"relay", "sonar", "motor"}:
        raise ValueError("invalid device roles")
    samples = file.parent / v["samples"]
    checksum = Path(get_package_share_directory("ball_pit_assist")) / "config/stops.sha256"
    if hashlib.sha256(samples.read_bytes()).hexdigest() != checksum.read_text().split()[0]:
        raise ValueError("incorrect wheel stopping samples")
    for s in v["sensors"]:
        if not s["name"].isidentifier() or not all(math.isfinite(s[k]) for k in ("x", "y", "yaw")):
            raise ValueError("invalid sonar pose")
    if not all(math.isfinite(v[k]) for k in ("track", "nose", "rear", "half_width")):
        raise ValueError("invalid physical dimensions")
    if (
        v["source_timeout"],
        v["prediction"],
        v["prediction_step"],
        v["beam_degrees"],
        v["arc_step_degrees"],
        v["tyre"],
    ) != (0.45, 2.0, 0.02, 15.0, 1.0, 0.254):
        raise ValueError("incompatible sensor or approach profile")
    monitor = configuration(v)
    params = {
        k: v[k] for k in ("track", "nose", "rear", "half_width", "response_s", "closing_mps", "margin_m")
    }
    params.update(v["devices"])
    params["samples"] = str(file.parent / v["samples"])
    params["expected"] = copy.deepcopy(monitor)
    params["frames"] = [s["name"] for s in v["sensors"]]
    params["poses"] = [float(s[k]) for s in v["sensors"] for k in ("x", "y", "yaw")]
    # Preserve polygon strings verbatim through the ROS YAML parser.
    with tempfile.NamedTemporaryFile("w", suffix=".yaml", delete=False) as f:
        yaml.safe_dump({"monitor": {"ros__parameters": monitor}, "assist": {"ros__parameters": params}}, f)

    def clean(context):
        Path(f.name).unlink(missing_ok=True)

    tf = [
        Node(
            package="tf2_ros",
            executable="static_transform_publisher",
            name="pose_" + s["name"],
            arguments=[
                "--frame-id",
                "base_link",
                "--child-frame-id",
                s["name"],
                "--x",
                str(s["x"]),
                "--y",
                str(s["y"]),
                "--yaw",
                str(s["yaw"]),
            ],
        )
        for s in v["sensors"]
    ]
    return tf + [
        Node(
            package="nav2_collision_monitor",
            executable="collision_monitor",
            name="monitor",
            parameters=[f.name],
        ),
        Node(
            package="nav2_lifecycle_manager",
            executable="lifecycle_manager",
            name="manager",
            parameters=[{"node_names": ["monitor"], "autostart": True}],
        ),
        Node(package="ball_pit_assist", executable="control_node", name="assist", parameters=[f.name]),
        RegisterEventHandler(OnShutdown(on_shutdown=[OpaqueFunction(function=clean)])),
    ]


def generate_launch_description():
    profile = Path(get_package_share_directory("ball_pit_assist")) / "config/vehicle.yaml"
    return LaunchDescription(
        [DeclareLaunchArgument("vehicle", default_value=str(profile)), OpaqueFunction(function=nodes)]
    )
