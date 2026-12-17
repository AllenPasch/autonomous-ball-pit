"""PlatformIO custom uploader. Contact the relay only on the upload action."""

import base64
import os
import re
import subprocess
import sys
import urllib.request
from pathlib import Path


def upload(source, target, env):
    address = env.subst("$UPLOAD_PORT")
    password = os.environ["BALLPIT_OTA_PASSWORD"]
    auth = base64.b64encode(f"ballpit:{password}".encode()).decode()
    request = urllib.request.Request(
        f"http://{address}/permission?method=ota", headers={"Authorization": f"Basic {auth}"}, method="POST"
    )

    # Do not proxy hotspot credentials or follow a captive-portal redirect.
    class LocalOnly(urllib.request.HTTPRedirectHandler):
        def redirect_request(self, *args, **kwargs):
            return None

    with urllib.request.build_opener(urllib.request.ProxyHandler({}), LocalOnly()).open(
        request, timeout=12
    ) as res:
        token = res.read(33).decode()
        if res.status != 200 or not re.fullmatch("[0-9a-f]{32}", token):
            raise RuntimeError("No matching update grant")
    tool = Path(env.PioPlatform().get_package_dir("framework-arduinoespressif32")) / "tools/espota.py"
    return subprocess.call([sys.executable, str(tool), "-i", address, "-a", token, "-f", str(source[0])])


Import("env")  # noqa: F821
env.Replace(UPLOADCMD=upload)  # noqa: F821
