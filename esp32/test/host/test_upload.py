"""The PlatformIO client may only start espota after one authenticated grant."""

import base64
import io
import os
import runpy
from pathlib import Path
from unittest.mock import Mock, patch

env = Mock()
env.subst.return_value = "192.168.4.1"
env.PioPlatform().get_package_dir.return_value = "arduino"
runpy.run_path(
    str(Path(__file__).parents[2] / "tools/assisted_upload.py"),
    init_globals={"Import": lambda name: None, "env": env},
)
action = env.Replace.call_args.kwargs["UPLOADCMD"]
with (
    patch.dict(os.environ, BALLPIT_OTA_PASSWORD="example"),
    patch("urllib.request.build_opener") as opener,
    patch("subprocess.call") as run,
):
    run.return_value = 0
    for status, body in [(409, b"no"), (200, b"bad token"), (200, b"a" * 32)]:
        response = io.BytesIO(body)
        response.status = status
        opener.return_value.open.return_value = response
        try:
            action(["firmware.bin"], None, env)
        except RuntimeError:
            assert not run.called and len(body) != 32
        request = opener.return_value.open.call_args.args[0]
        assert request.get_method() == "POST" and request.data is None
        assert request.get_header("Authorization") == "Basic " + base64.b64encode(b"ballpit:example").decode()
    run.assert_called_once()
    argv = run.call_args.args[0]
    assert argv[-2:] == ["-f", "firmware.bin"] and argv[argv.index("-a") + 1] == "a" * 32
    assert "example" not in argv
    print("PASS PlatformIO permission before upload and grant-only credential")
