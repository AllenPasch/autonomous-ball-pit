"""Independent wheel target integration. Wheel stalls do not change the Pi clock."""

import ctypes
import math

wheel = ctypes.CDLL("/tmp/paired.so")
assert wheel.wheel_id() == 1
scale = math.pi * 0.254 / 960
drive, emergency = 0xABCD, 0xABCE


def run(turn, mode, header, delay=0, push=2600):
    wheel.wheel_reset()
    for _ in range(push):
        wheel.wheel_step(turn, 0 if turn else 1000, drive)
    left, right = [wheel.wheel_output(i) for i in range(2)]
    distance, angle, peak, elapsed, at_pause = 0.0, 0.0, 0.0, 0, False
    assert left == -right if turn else left == right
    while True:
        dt = 10 if mode == "sustained" or (mode == "onset" and elapsed == delay) else 5
        distance += abs(left + right) * 0.5 * scale * dt / 1000
        angle += abs(right - left) * scale * dt / 1000
        peak = max(peak, 1.95 * (math.cos(angle) - 1) + 0.60 * math.sin(angle))
        if elapsed >= delay:
            wheel.wheel_step(0, 0, header)
        elapsed += dt
        left, right = [wheel.wheel_output(i) for i in range(2)]
        if elapsed >= 1670 and turn and not wheel.wheel_done():
            at_pause = True
        if wheel.wheel_done():
            break
        assert elapsed < 7000
    return distance, angle, peak, elapsed, at_pause


for mode in ("nominal", "onset", "sustained"):
    normal, intermediate, hard = [run(0, mode, h) for h in (drive, 0xAC60, emergency)]
    print(
        mode,
        "straight B90, intermediate and emergency (m)",
        *[round(r[0], 5) for r in (normal, intermediate, hard)],
    )
    assert normal[0] > intermediate[0] > hard[0] > 0
    if mode == "nominal":
        assert 0.885 < normal[0] < 0.91 and 0.665 < hard[0] < 0.69
        assert run(0, mode, 0xAC00) == normal
        assert math.isclose(run(0, mode, emergency, 160)[0] - hard[0], 0.160 * 832 * scale)
    for sign in (-1, 1):
        for push in (250, 1000):
            _, angle, peak, ms, late = run(1000 * sign, mode, drive, push=push)
            print(
                mode,
                "pivot",
                sign,
                push,
                "ticks, sweep (degrees)",
                round(math.degrees(angle), 4),
                "max front advance (m)",
                round(peak, 5),
                "settled (ms)",
                ms,
                "still moving at 1670 ms",
                late,
            )
            if mode == "nominal":
                assert not late and peak < 0.05
