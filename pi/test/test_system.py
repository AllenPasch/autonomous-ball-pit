"""Real ROS launch, Collision Monitor and three unprivileged pseudo-terminals."""

import binascii
import ctypes
import math
import os
import runpy
import struct
import tempfile
import time
import tty
import unittest
from pathlib import Path

import launch
import launch_testing
import rclpy
import yaml
from ament_index_python.packages import get_package_share_directory
from geometry_msgs.msg import TwistStamped
from launch.launch_description_sources import PythonLaunchDescriptionSource
from launch_ros.actions import Node, SetParameter, SetRemap
from rclpy.qos import qos_profile_sensor_data
from rosgraph_msgs.msg import Clock
from sensor_msgs.msg import Range

CHECKS = [(2.0, 2.500), (1.0, 1.775), (0.5, 0.875), (0.1, 0.175)]


def record(role, connection, seq, body):
    line = f"1 {role} {connection} {seq} {body}".encode()
    return line + f"*{binascii.crc_hqx(line, 65535):04X}\n".encode()


def readframe(fd):
    try:
        return os.read(fd, 4096)
    except BlockingIOError:
        return b""


FEEDS = [kind + "_" + side for kind in ("raw", "filtered") for side in ("left", "right")]


class Vehicle:
    def __init__(self):
        self.devices = {}
        self.fds = {}
        self.buffers = {}
        for role in ("relay", "sonar", "motor"):
            m, s = os.openpty()
            tty.setraw(s)
            os.set_blocking(m, False)
            self.fds[role] = m, s
            self.devices[role] = os.ttyname(s)
            self.buffers[role] = b""
        self.link = self.ticket = None
        self.out = self.count = 0
        self.last = self.poll = self.input = self.tick = self.report = 0.0
        self.status = []
        self.grant = None
        self.sent = []
        self.walls = [math.inf, math.inf]
        self.fault = self.drop = False
        self.one_shot = False
        self.polls = [0, 0]
        self.profile_bits = 0x100
        self.wrong_role = False
        self.held = False
        self.command = (100, 0)
        self.wheel = ctypes.CDLL("/tmp/paired.so")
        self.wheel.wheel_reset()
        self.motor = (0xABCD, 0, 0)
        self.moving = False
        self.gap = None
        self.crossed = {}
        self.stamps = set()
        self.targets = []
        self.turn_wall = None
        self.angle = 0.0
        self.closest = math.inf
        self.report_enabled = True
        self.rear = False
        self.checked_yaw = []
        self.clock_at = 0.0
        self.offset = 0.0
        self.flip = os.environ.get("SWAP") == "1"

    def send(self, body):
        self.out += 1
        os.write(self.fds["relay"][0], record("relay", self.link, self.out, body))

    def usb(self, role):
        fd = self.fds[role][0]
        self.buffers[role] += readframe(fd)
        while b"\n" in self.buffers[role]:
            line, self.buffers[role] = self.buffers[role].split(b"\n", 1)
            data, checksum = line.split(b"*")
            assert int(checksum, 16) == binascii.crc_hqx(data, 65535)
            version, device, conn, seq, op, *args = data.decode().split()
            assert version == "1" and role == device
            if self.wrong_role:
                # A reader on the relay path (and vice versa) cannot pass hello.
                os.write(fd, record("sonar" if role == "relay" else "relay", conn, seq, "ready"))
                continue
            if op == "hello":
                if role == "relay":
                    self.link = conn
                    self.out = self.count = 0
                    self.ticket = None
                    self.send("ready 42 100")
                else:
                    os.write(fd, record(role, conn, seq, "ready"))
            elif op == "read":
                i = int(args[0])
                gap = self.walls[i] if self.gap is None else self.gap
                self.polls[i] += 1
                if self.one_shot:
                    self.walls[i] = math.inf
                offset = 0 if self.rear and i == 1 else self.profile["nose"] - self.profile["sensors"][i]["x"]
                if self.turn_wall is not None:
                    pose = self.profile["sensors"][i]
                    dx = (
                        self.profile["nose"]
                        + self.turn_wall
                        - pose["x"] * math.cos(self.angle)
                        + pose["y"] * math.sin(self.angle)
                    )
                    gap = dx / math.cos(max(0.0, abs(self.angle) - math.radians(7.5))) - offset
                pulse = round((gap + offset) / 0.0001715) if gap + offset <= 4 else None
                result = f"DISTANCE {i} {pulse}" if pulse else f"NO_ECHO {i} 38000"
                if i == 0 and self.fault:
                    result = "FAULT 0"
                if not (i == 0 and self.drop):
                    os.write(fd, record(role, conn, seq, result))
            elif op in ("granted", "denied"):
                self.grant = op
            elif op == "state":
                self.status = args
                self.ticket = args[1] if int(args[1], 16) else None

    def pump(self):
        now = time.monotonic()
        # ROS time follows a monotonic test clock. Host wall-clock corrections
        # are not part of a stationary-wall run. Exercise jumps separately.
        if now - self.clock_at >= 0.004:
            msg = Clock()
            ns = int((now + self.offset) * 1e9)
            msg.clock.sec, msg.clock.nanosec = divmod(ns, 10**9)
            self.clock_pub.publish(msg)
            self.clock_at = now
        for role in ("sonar", "relay"):
            self.usb(role)
        if self.link and now - self.poll >= 0.100:
            self.send("poll")
            self.poll = now
        if self.ticket and now - self.input >= 0.050:
            self.count += 1
            speed, steer = self.command if self.held else (0, 0)
            self.send(f"{'d' if self.held else 'r'} {self.ticket} {self.count} {speed} {steer}")
            self.input = now
        fd = self.fds["motor"][0]
        self.buffers["motor"] += readframe(fd)
        while len(self.buffers["motor"]) >= 8:
            frame, self.buffers["motor"] = self.buffers["motor"][:8], self.buffers["motor"][8:]
            h, z, x, check = struct.unpack("<HhhH", frame)
            assert (h ^ z ^ x ^ check) & 65535 == 0
            assert h == 0xABCD or ((h == 0xABCE or 0xAC00 <= h <= 0xACD4) and not x and not z)
            self.motor = h, z, x
            self.sent.append(self.motor)
        h, z, x = self.motor
        if self.tick == 0:
            self.tick = now
        while now - self.tick >= 0.005:
            if self.gap is not None:
                speed = self.wheel.wheel_output(0) * math.pi * 0.254 / 960
                self.gap -= speed * 0.005
                for mark, _ in CHECKS:
                    if self.gap <= mark and mark not in self.crossed:
                        self.crossed[mark] = round(3.6 * speed, 3)
            if self.turn_wall is not None:
                diff = self.wheel.wheel_output(1) - self.wheel.wheel_output(0)
                self.angle += diff * math.pi * 0.254 / 960 * 0.005 / self.profile["track"]
                nose = self.profile["nose"]
                advance = nose * (math.cos(self.angle) - 1) + self.profile["half_width"] * abs(
                    math.sin(self.angle)
                )
                self.closest = min(self.closest, self.turn_wall - advance)
            self.wheel.wheel_step(z, x, h)
            self.tick += 0.005
        if self.report_enabled and now - self.report >= 0.010:
            l, r = (self.wheel.wheel_output(i) / 16 for i in (0, 1))
            self.moving = not self.wheel.wheel_done()
            flag = (
                self.profile_bits | self.wheel.wheel_slowing_flag() | (0 if self.moving or z or x else 0x4000)
            )
            left, right = (math.floor(l), math.ceil(r)) if self.flip else (math.ceil(l), math.floor(r))
            values = [0xABCD, z, x, -right, left, 4020, 260, flag]
            checksum = 0
            for v in values:
                checksum ^= v & 65535
            os.write(fd, struct.pack("<9H", *[v & 65535 for v in values], checksum))
            self.report = now
        rclpy.spin_once(self.node, timeout_sec=0.0005)

    def wait(self, seconds, predicate=None):
        end = time.monotonic() + seconds
        while time.monotonic() < end:
            self.pump()
            if predicate and predicate():
                return
        if predicate:
            raise AssertionError((self.status, self.sent[-4:], self.targets[-4:], self.gap))

    def rearm(self):
        self.held = False
        self.wait(0.20)
        self.wait(7, lambda: self.status and self.status[2] == "1")
        self.sent.clear()
        self.targets.clear()


def generate_test_description():
    root = Path(get_package_share_directory("ball_pit_assist"))
    sim = Vehicle()
    source = Path(os.environ.get("VEHICLE", str(root / "config/vehicle.yaml")))
    v = yaml.safe_load(source.read_text())
    sim.profile = v
    if os.getenv("SCENE") == "age":
        parameters = runpy.run_path(str(root / "launch/assist.launch.py"))["configuration"](v)
        parameters["use_sim_time"] = True
        with tempfile.NamedTemporaryFile("w", suffix=".yaml", delete=False) as t:
            yaml.safe_dump({"monitor": {"ros__parameters": parameters}}, t)
        sim.temp = t.name
        return launch.LaunchDescription(
            [
                Node(
                    package="nav2_collision_monitor",
                    executable="collision_monitor",
                    name="monitor",
                    parameters=[t.name],
                ),
                Node(
                    package="nav2_lifecycle_manager",
                    executable="lifecycle_manager",
                    name="manager",
                    parameters=[{"node_names": ["monitor"], "autostart": True}],
                ),
                launch_testing.actions.ReadyToTest(),
            ]
        ), {"sim": sim}
    sim.rear = os.getenv("SCENE") == "rear"
    if sim.rear:
        v["sensors"][1].update(x=v["rear"], y=0.0, yaw=math.pi)
    if os.getenv("SCENE") == "closing":
        v["closing_mps"] = 0.2
    v["devices"] = sim.devices
    v["samples"] = str(root / "config" / v["samples"])
    with tempfile.NamedTemporaryFile("w", suffix=".yaml", delete=False) as t:
        yaml.safe_dump(v, t)
    sim.temp = t.name
    desc = PythonLaunchDescriptionSource(str(root / "launch/assist.launch.py"))
    return launch.LaunchDescription(
        [
            SetParameter(name="use_sim_time", value=True),
            *(
                [SetRemap(src="assist:/manual/" + feed, dst="/captured/" + feed) for feed in FEEDS]
                if os.getenv("SCENE") == "feeds"
                else []
            ),
            launch.actions.IncludeLaunchDescription(desc, launch_arguments={"vehicle": t.name}.items()),
            launch_testing.actions.ReadyToTest(),
        ]
    ), {"sim": sim}


class System(unittest.TestCase):
    def age(self, sim):
        node = sim.node
        publishers = [
            node.create_publisher(Range, "/manual/" + kind + "_" + name, qos_profile_sensor_data)
            for kind in ("raw", "filtered")
            for name in ("left", "right")
        ]
        request = node.create_publisher(TwistStamped, "/manual/request", 10)
        freeze = Clock()
        freeze.clock.sec = 10
        end = time.monotonic() + 7
        while not all(pub.get_subscription_count() for pub in [*publishers, request, sim.clock_pub]):
            self.assertLess(time.monotonic(), end)
            sim.clock_pub.publish(freeze)
            rclpy.spin_once(node, timeout_sec=0.01)
        for _ in range(10):
            sim.clock_pub.publish(freeze)
            rclpy.spin_once(node, timeout_sec=0.03)
        for i, pub in enumerate(publishers):
            for age in (450000000, 450001000):
                for j, p in enumerate(publishers):
                    r = Range()
                    r.header.frame_id = "base_link"
                    r.header.stamp.sec = 9 if j == i else 10
                    r.header.stamp.nanosec = 1000000000 - age if j == i else 0
                    r.field_of_view = math.radians(15.0)
                    r.min_range = 0.02
                    r.max_range = 4.0
                    r.range = math.inf
                    p.publish(r)
                time.sleep(0.025)
                msg = TwistStamped()
                msg.header.frame_id = "base_link"
                msg.header.stamp.sec = 10
                msg.header.stamp.nanosec = age + i
                msg.twist.linear.x = 2.5 / 3.6
                request.publish(msg)
                end = time.monotonic() + 1
                while not sim.targets or sim.targets[-1][0] != (10, age + i):
                    self.assertLess(time.monotonic(), end, sim.targets[-2:])
                    rclpy.spin_once(node, timeout_sec=0.01)
                self.assertAlmostEqual(sim.targets[-1][1], 2.5 if age == 450000000 else 0.0)
        print("PASS 450 ms inclusive, 450.001 ms expired on each of four ROS feeds", flush=True)

    def startup(self, sim):
        sim.report_enabled = False
        sim.wrong_role = True
        sim.wait(1)
        self.assertFalse(sim.sent)
        sim.report_enabled = True
        for profile in (0, 0x200):
            sim.profile_bits = profile
            sim.wait(0.35)
            self.assertFalse(sim.sent)
        sim.profile_bits = 0x100
        sim.wait(0.45)
        self.assertTrue(sim.sent and all(c == (0xABCD, 0, 0) for c in sim.sent))
        self.assertFalse(sim.link)
        sim.wrong_role = False
        sim.rearm()
        sim.held = True
        sim.wait(0.4)
        self.assertEqual(sim.motor, (0xABCD, 0, 1000))
        print("PASS silent startup, legacy and mismatched feedback, swapped USB roles, fresh handshake")

    def feeds(self, sim):
        # Break each individual ROS delivery path after the Pi has read it.
        frozen = None
        received = dict.fromkeys(FEEDS, 0)
        for feed in FEEDS:
            pub = sim.node.create_publisher(Range, "/manual/" + feed, qos_profile_sensor_data)

            def relay(msg, key=feed, output=pub):
                received[key] += 1
                if key != frozen:
                    output.publish(msg)

            sim.node.create_subscription(Range, "/captured/" + feed, relay, qos_profile_sensor_data)
        sim.wait(4, lambda: min(received.values()) >= 4)
        for feed in FEEDS:
            sim.rearm()
            sim.held = True
            sim.wait(0.35)
            self.assertEqual(sim.motor, (0xABCD, 0, 1000))
            before = received[feed]
            frozen = feed
            sim.wait(0.65)
            self.assertGreater(received[feed], before + 3)
            self.assertEqual(sim.motor, (0xABCD, 0, 0))
            frozen = None
            sim.wait(0.4)
            self.assertEqual(sim.motor, (0xABCD, 0, 0))
            self.assertTrue(all(h == 0xABCD for h, _, _ in sim.sent))
        print("PASS four separate stale ROS feeds, live raw polling, no hard stop or held restart")

    def hazards(self, sim):
        sim.rearm()
        sim.command = (-100, 0)
        sim.held = True
        sim.wait(0.5)
        self.assertEqual(sim.motor, (0xABCD, 0, -500))
        sim.send("upload")
        sim.wait(0.2, lambda: sim.grant is not None)
        self.assertEqual(sim.grant, "denied")
        self.assertEqual(sim.motor, (0xABCD, 0, -500))
        sim.walls[0] = -0.05  # ten cm ahead of the sensor, inside the step
        sim.wait(0.2, lambda: sim.motor[0] == 0xABCE)
        sim.walls[0] = math.inf
        sim.wait(0.65)
        self.assertEqual(sim.motor, (0xABCD, 0, 0))
        sim.command = (100, 0)
        for outage in (False, True):
            sim.rearm()
            sim.held = True
            sim.wait(0.35)
            self.assertEqual(sim.motor, (0xABCD, 0, 1000))
            for _ in range(2600):
                sim.wheel.wheel_step(0, 1000, 0xABCD)
            sim.wait(0.1)
            sim.sent.clear()
            if outage:
                sim.report_enabled = False
                sim.wait(0.32)
            else:
                sim.send("stop")
                sim.wait(0.09)
            self.assertEqual(sim.motor, (0xABCD, 0, 0))
            self.assertTrue(all(h == 0xABCD for h, _, _ in sim.sent))
            self.assertGreater(sim.wheel.wheel_output(0), 0)
            sim.walls[1] = 0.35
            sim.wait(0.20, lambda: sim.motor[0] == 0xABCE)
            sim.walls[1] = math.inf
            sim.wait(0.25)
            self.assertEqual(sim.motor, (0xABCE, 0, 0))
            sim.report_enabled = True
        sim.rearm()
        sim.held = True
        sim.wait(0.3)
        sim.send("hard-stop")
        sim.wait(0.2, lambda: sim.motor[0] == 0xABCE)
        self.assertNotEqual(sim.status[4], "Possible_contact")
        print(
            "PASS Reverse overlap, upload denied in motion, hazard after Stop or feedback expiry, explicit stop"
        )

    def echoes(self, sim):
        values = {name: [] for name in FEEDS}
        for name in FEEDS:

            def observe(m, key=name):
                self.assertEqual(m.header.frame_id, key.split("_")[1])
                values[key].append((m.range, m.header.stamp.sec, m.header.stamp.nanosec))

            sim.node.create_subscription(Range, "/manual/" + name, observe, qos_profile_sensor_data)
        sim.one_shot = True
        sim.wait(4, lambda: all(len(v) >= 3 for v in values.values()))
        for sides in ((0,), (1,), (0, 1)):
            for gap, target in CHECKS:
                sim.rearm()
                sim.wait(0.18)
                for v in values.values():
                    v.clear()
                for i in sides:
                    sim.walls[i] = gap
                # Require the finite samples on ROS *before* pressing, not just
                # their bytes waiting on the simulated USB endpoint.
                raw_feeds = ["raw_" + ("left", "right")[i] for i in sides]
                sim.wait(
                    0.25,
                    lambda keys=raw_feeds: all(
                        any(math.isfinite(x[0]) for x in values[name]) for name in keys
                    ),
                )
                sim.wait(0.010)
                sim.input = 0
                sim.held = True
                sim.wait(0.10, lambda target=target: abs(sim.motor[2] - 400 * target) < 1.001)
                sim.wait(0.24)
                for i in sides:
                    name = ("left", "right")[i]
                    raw = next(x for x in values["raw_" + name] if math.isfinite(x[0]))
                    self.assertAlmostEqual(raw[0], gap + 0.15, places=3)
                    self.assertIn(raw, values["filtered_" + name])
                    self.assertTrue(math.isinf(values["filtered_" + name][-1][0]))
                self.assertEqual(sim.motor, (0xABCD, 0, 1000))
                self.assertTrue(all(h == 0xABCD for h, _, _ in sim.sent))
        print("PASS one echo then two misses at all four gaps, either or both sensors, original stamps")
        for i in (0, 1):
            for slots in (1, 3):
                sim.rearm()
                sim.held = True
                sim.wait(0.35)
                self.assertEqual(sim.motor, (0xABCD, 0, 1000))
                # Enter at steady speed without waiting 13 s to accelerate.
                for _ in range(2600):
                    sim.wheel.wheel_step(0, 1000, 0xABCD)
                start = sim.polls[1 - i]
                sim.wait(
                    0.35, lambda i=i, slots=slots, start=start: sim.polls[1 - i] >= start + (slots + 1) // 2
                )
                sim.walls[i] = 0.50 - 0.15
                sim.wait(0.15, lambda: sim.motor[0] == 0xABCE)
                name = ("left", "right")[i]
                self.assertTrue(math.isinf(values["filtered_" + name][-1][0]))
                sim.wait(0.25)
                self.assertEqual(sim.motor, (0xABCE, 0, 0))
                self.assertEqual(sim.status[4], "Possible_contact")
        print("PASS 50 cm from one sonar face at the first and third slots, both sides, clear median")

    def test_drive(self, sim):
        rclpy.init()
        sim.node = rclpy.create_node("observer")
        sim.clock_pub = sim.node.create_publisher(Clock, "/clock", 1)

        def key(m):
            return (m.header.stamp.sec, m.header.stamp.nanosec)

        def checked(m):
            sim.targets.append((key(m), m.twist.linear.x * 3.6))
            sim.checked_yaw.append(math.degrees(m.twist.angular.z))

        sim.node.create_subscription(TwistStamped, "/manual/checked", checked, 100)
        sim.node.create_subscription(TwistStamped, "/manual/request", lambda m: sim.stamps.add(key(m)), 100)
        try:
            scenario = os.getenv("SCENE")
            if scenario in ("age", "echoes", "feeds", "startup", "hazards"):
                getattr(self, scenario)(sim)
                return
            sim.rearm()
            if os.getenv("SCENE") == "clock":
                sim.held = True
                sim.wait(0.4)
                self.assertEqual(sim.motor, (0xABCD, 0, 1000))
                sim.offset -= 0.9
                sim.wait(0.35)
                self.assertEqual(sim.motor, (0xABCD, 0, 0))
                sim.wait(1.7)
                self.assertEqual(sim.motor, (0xABCD, 0, 0))
                self.assertTrue(all(h == 0xABCD for h, z, x in sim.sent))
                sim.rearm()
                sim.held = True
                sim.wait(0.3)
                self.assertEqual(sim.motor, (0xABCD, 0, 1000))
                print(
                    "PASS clock jump cancels, remains at normal neutral and recovers after release",
                    flush=True,
                )
                return
            if sim.rear:
                for gap, expected in [
                    (2.11, -0.5),
                    (1, -0.5),
                    (0.50, -0.5),
                    (0.28, -0.495),
                    (0.20, -0.355),
                    (0.10, -0.175),
                    (0.05, -0.085),
                    (0.02, -0.035),
                ]:
                    sim.command = (-100, 0)
                    sim.walls = [math.inf, gap]
                    sim.wait(0.35)
                    sim.rearm()
                    sim.held = True
                    sim.wait(0.24)
                    print("Rear", gap, sim.targets[-1], sim.motor, flush=True)
                    self.assertAlmostEqual(sim.targets[-1][1], expected, places=3)
                    self.assertEqual(sim.motor[0], 0xABCD)
                    self.assertLessEqual(abs(sim.motor[2] - expected * 1000), 1.01)
                    sim.rearm()
                return
            if os.getenv("SCENE") == "closing":
                sim.walls = [0.10, 0.10]
                sim.wait(0.4)
                sim.held = True
                sim.wait(0.25)
                self.assertTrue(any(abs(x - 0.175) < 0.0005 for _, x in sim.targets))
                self.assertTrue(all(c == (0xABCD, 0, 0) for c in sim.sent))
                self.assertEqual(sim.status[2], "0")
                self.assertEqual(sim.status[4], "Obstacle")
                print("PASS Rejected moving-obstacle profile at 10 cm with unchanged Nav2 reply", flush=True)
                return
            if os.getenv("SCENE") == "turn":
                for sign in (-1, 1):
                    for start in (0.20, 0.18):
                        sim.rearm()
                        sim.command = (0, -sign * 100)
                        sim.turn_wall = start
                        sim.angle = 0.0
                        sim.closest = start
                        sim.wait(0.35)
                        sim.held = True
                        sim.wait(0.5, lambda: sim.motor[1] != 0)
                        sim.wait(58, lambda sign=sign: sim.motor[1] == 0 or sign * sim.angle >= math.pi / 2)
                        if sim.motor[1] == 0:
                            sim.wait(0.15)
                            print("pivot zero", sim.status, sim.checked_yaw[-5:], sim.sent[-1], flush=True)
                        if start == 0.18:
                            sim.wait(3, lambda: sim.wheel.wheel_done())
                            self.assertTrue(0 < sign * sim.angle < math.pi / 2)
                        else:
                            self.assertGreaterEqual(sign * sim.angle, math.pi / 2)
                        self.assertTrue(all(h == 0xABCD for h, z, x in sim.sent))
                        self.assertGreater(sim.closest, 0)
                        print("Paired pivot", start, math.degrees(sim.angle), sim.closest, flush=True)
                        sim.turn_wall = None
                        sim.held = False
                        sim.wait(0.5)
                return
            for sides in ((0, 1), (0,), (1,)):
                for gap, target in CHECKS:
                    sim.walls = [gap if i in sides else math.inf for i in (0, 1)]
                    sim.wait(0.35)
                    sim.rearm()
                    sim.held = True
                    sim.wait(0.25)
                    commands = [x for _, _, x in sim.sent if x]
                    replies = [v for stamp, v in sim.targets if stamp in sim.stamps]
                    print("fixed", sides, gap, replies[-1:], commands[-1:], flush=True)
                    self.assertTrue(replies and abs(replies[-1] - target) < 0.0005, (sim.status, replies))
                    self.assertTrue(commands and abs(commands[-1] - 400 * target) < 1.001, sim.status)
                    self.assertTrue(all(h == 0xABCD for h, z, x in sim.sent))
                    sim.rearm()
            sim.walls = [math.inf] * 2
            sim.wait(0.4)
            for direction in [(0, 100), (0, -100), (-100, 0)]:
                sim.rearm()
                sim.command = direction
                sim.held = True
                sim.wait(0.35)
                self.assertEqual(sim.motor, (0xABCD, direction[1] * 10, direction[0] * 5))
                sim.fault = True
                sim.wait(0.2)
                self.assertEqual(sim.motor, (0xABCD, 0, 0))
                sim.fault = False
                sim.wait(0.4)
                self.assertEqual(sim.motor, (0xABCD, 0, 0))
            sim.command = (100, 0)
            sim.rearm()
            sim.held = True
            sim.wait(0.2)
            sim.drop = True
            sim.wait(0.3)
            self.assertEqual(sim.motor, (0xABCD, 0, 0))
            sim.drop = False
            sim.wait(0.3)
            self.assertEqual(sim.motor, (0xABCD, 0, 0))
            sim.rearm()
            sim.held = True
            sim.wait(0.3)
            sim.report_enabled = False
            sim.wait(0.31)
            self.assertEqual(sim.motor, (0xABCD, 0, 0))
            before = len(sim.sent)
            sim.wait(0.08)
            self.assertGreater(len(sim.sent), before)
            sim.report_enabled = True
            sim.wait(0.4)
            self.assertEqual(sim.motor, (0xABCD, 0, 0))
            print("PASS Fault, lost USB reply, supervised pivots, Reverse and cancelled hold", flush=True)
            for pct in (100, 40):
                sim.rearm()
                sim.send("max " + str(pct))
                sim.held = True
                sim.wait(14 if pct == 100 else 7)
                self.assertEqual(sim.motor, (0xABCD, 0, 10 * pct), sim.status)
                sim.gap = 3.5
                sim.crossed = {}
                sim.sent.clear()
                sim.wait(24, lambda: sim.gap <= 0.10 or sim.motor[2] == 0)
                self.assertGreater(sim.motor[2], 0)
                self.assertGreater(sim.wheel.wheel_output(0), 0)
                sim.wait(3, lambda: sim.motor[2] == 0 or sim.gap <= 0)
                first = sim.gap
                sim.wait(4, lambda: sim.wheel.wheel_done() or sim.gap <= 0)
                print(
                    "Moving approach",
                    pct,
                    "normal zero",
                    round(first, 4),
                    "remaining",
                    round(sim.gap, 4),
                    "wheel targets km/h",
                    sim.crossed,
                    "reason",
                    sim.status[4],
                    flush=True,
                )
                self.assertTrue(0 < sim.gap < first < 0.10)
                self.assertTrue(all(h == 0xABCD for h, z, x in sim.sent))
                sim.gap = None
                sim.held = False
                sim.wait(0.4)
            sim.send("max 100")
            for distance in (0.8, 0.5):
                sim.rearm()
                sim.held = True
                sim.wait(13)
                sim.sent.clear()
                sim.gap = distance
                sim.wait(0.20, lambda: sim.motor[0] != 0xABCD)
                self.assertEqual(sim.motor, (0xABCE, 0, 0))
                sim.wait(3, lambda: sim.wheel.wheel_done() or sim.gap <= 0)
                if distance == 0.8:
                    self.assertGreater(sim.gap, 0)
                else:
                    self.assertLessEqual(sim.gap, 0)
                print("Sudden hazard", distance, "remaining", sim.gap, flush=True)
                sim.gap = None
                sim.held = False
                sim.wait(0.5)
        finally:
            Path(sim.temp).unlink(missing_ok=True)
            for pair in sim.fds.values():
                for fd in pair:
                    os.close(fd)
            sim.node.destroy_node()
            rclpy.shutdown()


@launch_testing.post_shutdown_test()
class Shutdown(unittest.TestCase):
    def test_exit(self, proc_info):
        launch_testing.asserts.assertExitCodes(proc_info)
