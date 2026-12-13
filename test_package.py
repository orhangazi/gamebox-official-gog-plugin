"""Offline smoke checks. Supply the path to a trusted, locally built plugin.exe."""
import json
import os
from pathlib import Path
import subprocess
import sys
import tempfile

exe = Path(sys.argv[1]).resolve()
with tempfile.TemporaryDirectory() as tmp:
    root = Path(tmp)
    profile = root / "profile"
    env = dict(os.environ, GAMEBOX_PLUGIN_DATA=str(profile))

    def rpc(method, **params):
        req = {"jsonrpc": "2.0", "id": 9, "method": method, "params": params}
        p = subprocess.run([exe], env=env, text=True, input=json.dumps(req)+"\n",
                           capture_output=True, timeout=10)
        response = json.loads(p.stdout)
        assert response["id"] == 9 and response["jsonrpc"] == "2.0"
        assert (p.returncode == 0) == ("result" in response)
        return response

    info = rpc("initialize")["result"]
    assert info["apiVersion"] == 1 and not info["account"]
    assert info["loginUrl"].startswith("https://auth.gog.com/auth?")
    assert "error" in rpc("install", gameId="123", account="unknown", installPath=str(root))
    assert "error" in rpc("launch", gameId="../", installPath=str(root))
    assert "error" in rpc("authenticate", code="")
    game = root / "Games" / "Test Game"
    game.mkdir(parents=True)
    (game / "goggame-123.info").touch()
    (game / "goggame-invalid.info").touch()
    for directory in (game, game.parent):
        found = rpc("getInstalledGames", folders=[str(directory)])["result"]["installed"]
        assert list(found) == ["123"] and Path(found["123"]["path"]) == game
    manifest = profile / "heroic_gogdl/manifests/123"
    manifest.parent.mkdir(parents=True)
    manifest.touch()
    rpc("uninstall", gameId="123")
    assert game.exists() and not manifest.exists()
    rpc("logout")
    print("GOG package OK")
