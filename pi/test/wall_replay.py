"""One Nav2 monitor and the independent raw-hit rule in an isolated Lyrical container.

Run with Python in the Nav2 1.5.3 image. Pass the test wall_wheels.so path for
continuous driving and sudden-obstacle trials. No device or motor interface.
The polygon dimensions distinguish test cases. They are unverified on the vehicle.
"""
import ctypes
import math
from pathlib import Path
import signal
from statistics import median
import subprocess
import sys
import tempfile
import time
import xml.etree.ElementTree as ET

import rclpy
from rclpy.qos import qos_profile_sensor_data
from geometry_msgs.msg import TransformStamped, TwistStamped
from lifecycle_msgs.msg import Transition
from lifecycle_msgs.srv import ChangeState
from nav2_msgs.msg import CollisionMonitorState
from sensor_msgs.msg import Range
from tf2_ros import StaticTransformBroadcaster
import yaml


ROS = Path("/opt/ros/lyrical")
SENSORS = {"left": 0.35, "right": -0.35}
NOSE = 1.95
REAR_X = -.20
SONAR_X = 1.80
BEAM = math.radians(15)
HALF_WIDTH = .60
MAX_YAW = math.radians(3.8)
# Ideal replay pairs one Pi command with each wheel tick. The two clocks are independent on hardware.
STEP_MS = 5
# Round the front corner's maximum forward reach out to the next cm.
PIVOT_STOP = math.ceil(math.hypot(NOSE, HALF_WIDTH) * 100) / 100
PIVOT_NOSE = PIVOT_STOP + .05
CASES = [(2.0, 2.500), (1.0, 1.775), (0.50, 0.875), (0.10, 0.175)]
VERSION = ET.parse(ROS / "share/nav2_collision_monitor/package.xml").findtext("version")
if not __debug__:
    raise RuntimeError("The wall replay needs Python assertions enabled")
assert VERSION == "1.5.3"


# Synthetic geometry for selection tests. No loaded stopping distance is implied.
def rectangle(x0, x1, half_width=HALF_WIDTH):
    return str([[x1, half_width], [x1, -half_width], [x0, -half_width], [x0, half_width]])


def band(points, low, high, turn_min=0., turn_max=0.):
    return dict(points=points, linear_min=low, linear_max=high,
                theta_min=turn_min, theta_max=turn_max)


# Lower boundaries in the replay's km/h, reach in metres past the step.
# Multiplying 0.1 m/s by 3.6 would put an exact 0.36 km/h in the smaller band.
FORWARD_BANDS = ((2.16, .82), (1.44, .50), (.72, .25), (.36, .12), (0., .06))


def raw_hit(gap, candidate, previous, feedback):
    speed = max(candidate, previous, feedback)
    return gap <= next(reach for low, reach in FORWARD_BANDS if speed >= low)


def forward_stop(events):
    # Only for a single Forward approach through rest. Nav2 also emits STOP on input loss.
    return any(s.action_type == s.STOP and s.polygon_name == "InnerStop" for s in events)


def pivot_hit(gap):
    # Both front beams lie inside the guarded width this close to the nose.
    return SONAR_X + (gap + NOSE - SONAR_X) * math.cos(BEAM / 2) <= PIVOT_STOP


def configuration():
    raw = ["raw_" + side for side in SENSORS]
    sources = raw + ["filtered_" + side for side in SENSORS]
    params = dict(enabled=True, base_frame_id="base_link", base_shift_correction=False,
                  enable_stamped_cmd_vel=True, source_timeout=.45, stop_pub_timeout=8.,
                  cmd_vel_in_topic="/wall/in", cmd_vel_out_topic="/wall/out",
                  observation_sources=sources, state_topic="/wall/state",
                  polygons=["InnerStop", "Finish", "Body"])
    for name in sources:
        params[name] = dict(type="range", topic="/wall/" + name, enabled=True,
                            obstacles_angle=math.radians(1), source_timeout=.45)

    # Body sees both the newest echo and the median on each side.
    footprint = rectangle(REAR_X, NOSE)
    body = dict(straight=band(footprint, -1., 1.),
                pivot=band(rectangle(REAR_X, PIVOT_NOSE), 0., 0., -1., 1.))
    params["Body"] = dict(type="velocity_polygon", action_type="approach", holonomic=False,
                          min_points=1, enabled=True, visualize=False, sources_names=sources.copy(),
                          time_before_collision=2., simulation_time_step=.02,
                          velocity_polygons=list(body), **body)

    # All polygons see the driver's input speed, even when Body reduces it.
    # Leave the longer, motion-dependent forward zones to the independent check.
    near = rectangle(SONAR_X, NOSE + .06)
    # Only the front beams are fitted. A full rotation is not an immediate stop area.
    pivot_front = rectangle(REAR_X, PIVOT_STOP)
    bands = dict(stationary=band(near, 0., 0.),
                 forward=band(near, 0., 1.),
                 reverse=band(footprint, -1., 0.),  # Only overlap. Body handles positive rear gaps.
                 pivot=band(pivot_front, 0., 0., -1., 1.),
                 fallback=band(pivot_front, -1., 1., -1., 1.))
    params["InnerStop"] = dict(type="velocity_polygon", action_type="stop", min_points=1,
                               enabled=True, visualize=False, holonomic=False,
                               sources_names=raw.copy(), velocity_polygons=list(bands),
                               trigger_consecutive_points=1, release_consecutive_points=1, **bands)
    # Finish before the turn target rounds down to zero inside the wheel board.
    finish = dict(forward=band(rectangle(SONAR_X, NOSE + .095), 0., 1.),
                  pivot=band(rectangle(SONAR_X, PIVOT_NOSE + .005), 0., 0., -1., 1.),
                  fallback=band(footprint, -1., 1., -1., 1.))
    params["Finish"] = dict(type="velocity_polygon", action_type="limit", min_points=1,
                            enabled=True, visualize=False, linear_limit=0., angular_limit=0.,
                            sources_names=raw, holonomic=False, velocity_polygons=list(finish), **finish)
    return params


def replay(node, rear_probe):
    rear_sensor = "right" if rear_probe else None
    frames = []
    for name, y in SENSORS.items():
        t = TransformStamped()
        t.header.frame_id = "base_link"
        t.header.stamp = node.get_clock().now().to_msg()
        t.child_frame_id = name
        t.transform.translation.x, t.transform.translation.y = SONAR_X, y
        t.transform.rotation.w = 1.0
        if name == rear_sensor:
            t.transform.translation.x, t.transform.translation.y = REAR_X, 0.
            t.transform.rotation.z, t.transform.rotation.w = 1., 0.  # Face backwards.
        frames.append(t)
    broadcaster = StaticTransformBroadcaster(node)
    broadcaster.sendTransform(frames)
    replies, states = [], []
    node.create_subscription(TwistStamped, "/wall/out", replies.append, 10)
    command = node.create_publisher(TwistStamped, "/wall/in", 10)
    node.create_subscription(CollisionMonitorState, "/wall/state", states.append, 10)
    sensors = {
        source: node.create_publisher(Range, "/wall/" + source, qos_profile_sensor_data)
        for source in configuration()["observation_sources"]
    }
    client = node.create_client(ChangeState, "/monitor/change_state")
    assert client.wait_for_service(timeout_sec=8)
    for transition in (Transition.TRANSITION_CONFIGURE, Transition.TRANSITION_ACTIVATE):
        request = ChangeState.Request()
        request.transition.id = transition
        future = client.call_async(request)
        rclpy.spin_until_future_complete(node, future, timeout_sec=6)
        assert future.done() and future.result().success, transition

    def tick(left, right, speed=2.5, raw=None, yaw=0.):
        """Gaps from the step or rear edge. Use km/h for straight requests and rad/s for pivots."""
        medians = (left, right)
        for name, gap, latest in zip(SENSORS, medians, raw or medians):
            reading = Range()
            reading.header.frame_id = name
            reading.header.stamp = node.get_clock().now().to_msg()
            reading.radiation_type = Range.ULTRASOUND
            reading.field_of_view = BEAM
            reading.min_range, reading.max_range = .02, 4.
            offset = 0. if name == rear_sensor else NOSE - SONAR_X
            reading.range = gap + offset
            sensors["filtered_" + name].publish(reading)
            reading.range = latest + offset
            sensors["raw_" + name].publish(reading)
        # Deliver all four inputs before sending the stamped request.
        time.sleep(.005)
        msg = TwistStamped()
        msg.header.stamp = node.get_clock().now().to_msg()
        msg.header.frame_id = "base_link"
        msg.twist.linear.x = speed / 3.6
        msg.twist.angular.z = yaw
        replies.clear()
        command.publish(msg)
        deadline = time.monotonic() + .10
        while time.monotonic() < deadline:
            rclpy.spin_once(node, timeout_sec=.005)
            if replies and replies[-1].header.stamp == msg.header.stamp:
                reply = replies[-1].twist
                assert (reply.linear.x if yaw else reply.angular.z) == 0.
                return round(reply.angular.z if yaw else reply.linear.x * 3.6, 6)
        return None

    time.sleep(.35)
    for _ in range(10):
        warm = tick(3.50, 3.50)
        if warm == 2.50:
            break
    assert warm == 2.50, warm
    states.clear()
    if rear_probe:
        # Rear-only wall. At 28 cm the edge of the arc just enters the two-second horizon.
        for gap, expected in [(3., -.5), (2.12, -.5), (2.11, -.5), (2., -.5), (1., -.5),
                              (.50, -.5), (.28, -.495), (.20, -.355), (.10, -.175),
                              (.05, -.085), (.02, -.035)]:
            speeds = [tick(math.inf, gap, -.5) for _ in range(3)]
            print("Reverse", gap, "m", speeds[-1], "km/h")
            assert speeds[-2:] == [expected] * 2, (gap, speeds, states)
        assert any(s.polygon_name == "Body" and s.action_type == s.APPROACH for s in states)
        assert not any(s.action_type in (s.STOP, s.LIMIT) for s in states), states
        for yaw in (-MAX_YAW, MAX_YAW):
            for gap in (1.86, .50):
                turn = [tick(math.inf, gap, 0., yaw=yaw) for _ in range(3)]
                assert turn[-2:] == [round(yaw, 6)] * 2, (gap, turn, states)
        assert not any(s.action_type == s.STOP for s in states), states
        print("PASS  Rear approach, no projecting rear stop on Reverse or either pivot")
        return

    errors = []
    for side in ["both", "left", "right"]:
        actual = []
        for d, wanted in CASES:
            pair = (d if side != "right" else math.inf, d if side != "left" else math.inf)
            got = [tick(*pair) for _ in range(3)]
            actual.append(got[-1])
            if any(value is None or not math.isclose(value, wanted, abs_tol=.0005)
                   for value in got[-2:]):
                errors.append((side, d, wanted, got))
        print(side, actual, flush=True)
    assert not errors, errors[:4]
    assert any(state.action_type == state.APPROACH for state in states), "No approach"
    for speed in [1.0, 0.25]:
        targets = []
        for d, _ in CASES:
            samples = [tick(d, d, speed) for _ in range(3)]
            assert samples[-1] is not None and samples[-2] == samples[-1]
            targets.append(samples[-1])
        assert 0 < targets[-1] < targets[0] == speed and targets == sorted(targets, reverse=True)
        print("Requested", speed, "km/h", targets, flush=True)
    assert not any(state.action_type == state.STOP for state in states), "Unexpected STOP"

    def check(pair, expected, *, speed=2.5, raw=None, yaw=0., action=None):
        # Clear the previous scene so an action published only on transition is observable.
        assert [tick(3.50, 3.50) for _ in range(3)][-2:] == [2.50, 2.50]
        states.clear()
        replies = [tick(*pair, speed, raw, yaw) for _ in range(3)]
        assert replies[-2:] == [expected] * 2, (pair, speed, raw, yaw, replies)
        if action:
            assert any((s.action_type, s.polygon_name) == action for s in states), action
        if not action or action[0] != CollisionMonitorState.STOP:
            assert not any(s.action_type == s.STOP for s in states), states

    clear = (3.50, 3.50)
    stop = (CollisionMonitorState.STOP, "InnerStop")
    for pair in [(.05, math.inf), (math.inf, .05)]:
        check(pair, 0., action=stop)
        assert forward_stop(states)
    check((.09, .09), 0., action=(CollisionMonitorState.LIMIT, "Finish"))
    # A raw-only echo slows Body immediately. A retained median still limits it.
    for pair in [(.50, math.inf), (math.inf, .50)]:
        check(clear, .875, raw=pair, action=(CollisionMonitorState.APPROACH, "Body"))
        check(pair, .875, raw=clear, action=(CollisionMonitorState.APPROACH, "Body"))
    check(clear, 1.425, raw=(.80, math.inf))
    check(clear, 0., raw=(.05, math.inf), action=stop)
    check(clear, 0., raw=(.09, math.inf), action=(CollisionMonitorState.LIMIT, "Finish"))

    # Same 50 cm gap, different motion. Neither a reduced command nor a release
    # can erase the danger to a vehicle still travelling at full speed.
    assert not raw_hit(.50, .875, .875, 1.17)
    assert raw_hit(.50, .875, 2.5, 0.)
    assert raw_hit(.50, .875, .875, 2.5)
    assert raw_hit(.50, 0., 0., 2.5)
    for boundary, reach in [(0., .06), (.36, .12), (.72, .25), (1.44, .50), (2.16, .82)]:
        assert raw_hit(reach, boundary, 0., 0.)
        assert not raw_hit(reach + .001, boundary, 0., 0.)
        if boundary:
            assert not raw_hit(reach, math.nextafter(boundary, 0.), 0., 0.)
    fault = CollisionMonitorState(action_type=CollisionMonitorState.STOP, polygon_name="invalid source")
    assert not forward_stop([fault])
    print("PASS  Approach, normal limit, sudden stops and independent velocity bands")

    check(clear, 0., speed=0., raw=(.50, math.inf))
    check(clear, 0., speed=0., raw=(.05, math.inf), action=stop)
    check(clear, -.5, speed=-.5, raw=(.05, math.inf))
    check(clear, 0., speed=-.5, raw=(-.05, math.inf), action=stop)
    # A front wall should allow a slow turn before a normal zero, in either direction.
    assert not pivot_hit(.11)
    for sign in (-1, 1):
        turn = sign * MAX_YAW
        for gap, degrees in [(.50, 3.8), (.20, 2.698), (.18, 1.672), (.16, .494)]:
            expected = round(math.radians(sign * degrees), 6)
            action = (CollisionMonitorState.APPROACH, "Body") if degrees < 3.8 else None
            check((gap, gap), expected, speed=0., yaw=turn, action=action)
        for gap in (.154, .15, .11):
            check((gap, gap), 0., speed=0., yaw=turn, action=(CollisionMonitorState.LIMIT, "Finish"))
        for hit in [(.10, math.inf), (math.inf, .10)]:
            check(clear, 0., speed=0., raw=hit, yaw=turn, action=stop)
            # A zero request selects the stationary zone, even while the wheels turn.
            check(clear, 0., speed=0., raw=hit)
            assert pivot_hit(min(hit))
    print("PASS  Zero command, reverse, both pivot approaches and single raw hits")

    if len(sys.argv) == 1:
        print("Monitor checks only. Continuous replay requires the test wheel library.")
        return
    wheel = ctypes.CDLL(str(Path(sys.argv[1]).resolve()))
    wheel.replay_speed.restype = ctypes.c_double
    wheel.replay_step.restype = wheel.replay_reset.restype = None

    wheel.replay_pivot.argtypes = [ctypes.c_int]
    wheel.replay_pivot.restype = ctypes.c_double

    def turn_wall(start, sign):
        """One held pivot facing a fixed wall. Ideal axle, tracking and returns."""
        check(clear, 2.5)
        wheel.replay_reset(0)
        states.clear()
        angle, closest, slowest = 0., start, MAX_YAW
        samples = [[start] * 3 for _ in SENSORS]
        finished = False
        for ms in range(0, 60000, STEP_MS):
            if ms % 40 == 0:
                i = (ms // 40) % 2
                y = list(SENSORS.values())[i]
                # Wall at world x=NOSE+start. Use the closest ray in the rotated beam.
                dx = NOSE + start - SONAR_X * math.cos(angle) + y * math.sin(angle)
                distance = dx / math.cos(max(0., abs(angle) - BEAM / 2))
                gap = distance - (NOSE - SONAR_X) if distance <= 4. else math.inf
                samples[i] = samples[i][1:] + [gap]
                latest = tuple(a[-1] for a in samples)
                assert not pivot_hit(min(latest)), (start, ms, latest)
            yaw = 0. if finished else sign * MAX_YAW
            reply = tick(*map(median, samples), 0., latest, yaw=yaw)
            assert reply is not None and 0 <= sign * reply <= MAX_YAW + .000001
            demand = -int(reply / MAX_YAW * 1000)
            finished |= reply == 0.
            if not finished:
                slowest = min(slowest, abs(reply))
            angle += wheel.replay_pivot(demand) * STEP_MS / 1000
            nose = NOSE * math.cos(angle) + HALF_WIDTH * abs(math.sin(angle))
            closest = min(closest, NOSE + start - nose)
            if sign * angle >= math.pi / 2 or (finished and wheel.replay_settled()):
                break
        else:
            raise AssertionError("Pivot stalled without a normal finish")
        assert closest > 0 and slowest < MAX_YAW
        assert not any(s.action_type == s.STOP for s in states)
        if start == .20:
            assert not finished and sign * angle >= math.pi / 2
        else:
            assert finished and wheel.replay_settled() and sign * angle > 0.
            assert any(s.action_type == s.LIMIT and s.polygon_name == "Finish" for s in states)
        print("PASS  Pivot from", start, "m to", round(math.degrees(angle), 2),
              "degrees, minimum corner gap", round(closest, 4), "m")

    for sign in (-1, 1):
        turn_wall(.20, sign)
        turn_wall(.18, sign)

    def drive(request, sudden=None):
        """Ideal wheel tracking. No transport delays, odometry errors or chassis model."""
        check(clear, 2.5)
        states.clear()
        gap = 3.50 if sudden is None else sudden
        samples = [[3.50] * 3 for _ in SENSORS]
        previous = request
        wheel.replay_reset(int(request * 400))
        hard = False
        first_zero = None
        crossed = {}
        for ms in range(0, 30000, STEP_MS):
            speed = wheel.replay_speed()
            if ms % 40 == 0:
                i = (ms // 40) % 2
                samples[i] = samples[i][1:] + [gap]
                # Check the nearest raw arc before ROS, even with clear medians.
                latest = tuple(a[-1] for a in samples)
                offset = NOSE - SONAR_X
                nearest = (min(latest) + offset) * math.cos(BEAM / 2) - offset
                hard |= raw_hit(nearest, 0., previous, speed * 3.6)
                if sudden is not None and ms == 0:
                    assert hard, "First echo must veto the previous full-speed motion"
            first_event = len(states)
            reply = tick(*map(median, samples), request if first_zero is None else 0., latest)
            assert reply is not None and 0 <= reply <= request, (ms, gap, reply)
            hard |= raw_hit(nearest, reply, previous, speed * 3.6)
            hard |= forward_stop(states[first_event:])
            if sudden is not None and ms == 0:
                assert reply > 0., "Exercise a positive Nav2 command overridden by a raw hit"
            if sudden is None:
                assert not hard and reply <= previous, (ms, gap, speed, previous, reply)
            previous = 0. if hard else reply
            demand = int(previous * 400 + 1e-8)  # UART conversion only
            if first_zero is None and not demand:
                first_zero = gap
            if first_zero is not None:
                assert demand == 0
            for mark, _ in CASES:
                if gap <= mark and mark not in crossed:
                    crossed[mark] = round(speed * 3.6, 3)
            gap -= speed * STEP_MS / 1000
            wheel.replay_step(demand, int(hard))
            if gap <= 0. or wheel.replay_settled():
                if sudden is None:
                    assert gap > 0. and wheel.replay_settled(), (gap, speed)
                    assert 0. < first_zero < .10 and crossed[.10] > 0., (first_zero, crossed)
                    assert any(s.action_type == s.LIMIT and s.polygon_name == "Finish"
                               for s in states)
                    assert not any(s.action_type == s.STOP for s in states)
                    print("PASS  Held Forward", request, "wheel targets", crossed,
                          "normal zero at", round(first_zero, 4), "rest at", round(gap, 4), "m")
                else:
                    print("PASS  Immediate veto at", sudden, "m.",
                          "Contact in model" if gap <= 0 else f"Stopped with {gap:.4f} m left")
                return
        raise AssertionError("Wall replay did not end")

    drive(2.5)
    drive(1.)
    drive(2.5, sudden=.80)
    drive(2.5, sudden=.50)


def main(rear_probe):
    print("Nav2", VERSION, "one monitor", flush=True)
    rclpy.init()
    node = rclpy.create_node("wall_probe")
    with tempfile.TemporaryDirectory() as work:
        params = Path(work) / "monitor.yaml"
        params.write_text(yaml.safe_dump({"monitor": {"ros__parameters": configuration()}}))
        monitor = subprocess.Popen(
            [ROS / "lib/nav2_collision_monitor/collision_monitor", "--ros-args",
             "-r", "__node:=monitor", "--params-file", str(params), "--log-level", "error"],
            stdout=sys.stderr)
        try:
            replay(node, rear_probe)
        finally:
            if monitor.poll() is None:
                monitor.send_signal(signal.SIGINT)
            monitor.wait(timeout=5)
            node.destroy_node()
            rclpy.shutdown()


if __name__ == "__main__":
    main(rear_probe=True)
    main(rear_probe=False)
