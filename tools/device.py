#!/usr/bin/env python3
"""Verify, smoke-test and install an R36S bundle on the handheld."""

import argparse
import fcntl
import hashlib
import json
import os
from pathlib import Path
import re
import shlex
import shutil
import struct
import subprocess
import sys
import tempfile
from xml.etree import ElementTree as ET
from xml.sax.saxutils import escape

NAME = re.compile(r"r36s-[a-z0-9]+(?:-[a-z0-9]+)*")
PAYLOAD = re.compile(r"[a-zA-Z0-9][a-zA-Z0-9._-]*")


def digest(path):
    with path.open("rb") as stream:
        return hashlib.file_digest(stream, "sha256").hexdigest()


def bmp_size(path):
    with path.open("rb") as image:
        header = image.read(26)
    if len(header) < 26 or header[:2] != b"BM":
        raise ValueError(f"invalid BMP: {path}")
    size, offset, dib, width, height = struct.unpack("<I4xIIii", header[2:])
    if dib < 40 or not 14 + dib <= offset < size <= path.stat().st_size:
        raise ValueError(f"incomplete BMP: {path}")
    return width, abs(height)


def smoke(executable, program, capture, *, host=False, frames=30, state=None, audio=False,
          arguments=()):
    executable = executable.resolve()
    capture = capture.resolve()
    capture.parent.mkdir(parents=True, exist_ok=True)
    prefix = program["name"].upper().replace("-", "_")
    mode = program["mode"]
    env = os.environ.copy()
    for key in list(env):
        if key.startswith(prefix + "_") or key in (
            "R36S_FRAMES", "R36S_SCREENSHOT", "R36S_AUDIO", "R36S_AUTOPLAY",
            "R36S_FIXED_DELTA_MS", "R36S_DEBUG_STATE", "SDL_VIDEODRIVER",
            "SDL_VIDEO_EGL_DRIVER", "SDL_AUDIODRIVER",
        ):
            del env[key]
    with tempfile.TemporaryDirectory(prefix="r36s-smoke-") as directory:
        work = Path(directory)
        env["R36S_SAVE_DIR"] = directory
        if mode == "audio":
            output = work / "audio.wav"
            env.update(R36S_AUDIO_PROBE_SECONDS="0.5", R36S_AUDIO_PROBE_WAV=str(output))
            if host:
                env["SDL_AUDIODRIVER"] = "dummy"
        else:
            output = work / "frame.bmp"
            driver = "offscreen" if mode == "gles" else "dummy"
            if host:
                env.update(SDL_VIDEODRIVER=driver, SDL_VIDEO_EGL_DRIVER="libEGL.so.1")
                if audio:
                    env["SDL_AUDIODRIVER"] = "dummy"
            env.update(R36S_FRAMES=str(frames), R36S_SCREENSHOT=str(output),
                       R36S_FIXED_DELTA_MS="16", R36S_AUTOPLAY="0" if state else "1",
                       R36S_AUDIO="1" if audio else "0")
            if state:
                env["R36S_DEBUG_STATE"] = state
        print(f"== smoke {program['name']} ({mode})", flush=True)
        # A launcher's directory may be the user's live Ports tree.
        subprocess.run([executable, *arguments], env=env, cwd=work, timeout=45, check=True)
        if mode == "audio":
            if output.stat().st_size <= 44 or output.read_bytes()[:4] != b"RIFF":
                raise ValueError(f"invalid WAV: {output}")
        elif bmp_size(output) != (640, 480):
            raise ValueError(f"expected 640x480 BMP, got {bmp_size(output)}")
        shutil.copyfile(output, capture)
    print(capture, flush=True)


def verify(bundle):
    manifest = bundle / "manifest.json"
    program = json.loads(manifest.read_bytes())
    name = program["name"]
    if not NAME.fullmatch(name) or program["mode"] not in {"gles", "software", "audio"}:
        raise ValueError("invalid program metadata")
    if program["format"] != 1 or not program["title"]:
        raise ValueError("unsupported bundle manifest")
    if not isinstance(program.get("ports", False), bool):
        raise ValueError("invalid Ports eligibility")
    files = program["files"]
    if not {name, "run.sh"} <= files.keys():
        raise ValueError("bundle lacks executable or launcher")
    payload = bundle / "payload"
    if {path.name for path in payload.iterdir()} != files.keys():
        raise ValueError("payload and manifest contain different files")
    for filename, checksum in files.items():
        path = payload / filename
        if (not PAYLOAD.fullmatch(filename) or path.is_symlink() or not path.is_file()
                or digest(path) != checksum):
            raise ValueError(f"invalid payload file: {filename}")
    return program


def atomic_write(path, content, mode, *, expected=None):
    handle = tempfile.NamedTemporaryFile(dir=path.parent, prefix=".r36s-", delete=False)
    temporary = Path(handle.name)
    try:
        with handle:
            current_mode = os.fstat(handle.fileno()).st_mode & 0o777
            if current_mode != mode and not (mode == 0o755 and current_mode == 0o777):
                os.fchmod(handle.fileno(), mode)
            handle.write(content)
            handle.flush()
            os.fsync(handle.fileno())
        if expected is not None and path.read_bytes() != expected:
            raise RuntimeError(f"{path} changed while preparing the update")
        if expected is None and path.exists():
            raise RuntimeError(f"{path} appeared while preparing the update")
        os.replace(temporary, path)
    finally:
        temporary.unlink(missing_ok=True)


def register(gamelist, program, backup):
    original = gamelist.read_bytes()
    root = ET.fromstring(original)
    if root.tag != "gameList":
        raise ValueError(f"invalid gamelist root: {gamelist}")
    entry_path = f"./{program['name']}.sh"
    if any(game.findtext("path", "").strip() == entry_path for game in root.findall("game")):
        return
    close = original.rfind(b"</gameList>")
    if close < 0 and not len(root):
        match = re.search(rb"<gameList\s*/>", original)
        if match:
            original_open = original[:match.start()] + b"<gameList>\n</gameList>" + original[match.end():]
            close = original_open.index(b"</gameList>", match.start())
        else:
            raise ValueError(f"cannot locate gamelist closing tag: {gamelist}")
    else:
        original_open = original
    if close < 0:
        raise ValueError(f"cannot locate gamelist closing tag: {gamelist}")
    entry = (f"\t<game>\n\t\t<path>{entry_path}</path>\n"
             f"\t\t<name>{escape(program['title'])}</name>\n\t</game>\n").encode()
    updated = original_open[:close] + entry + original_open[close:]
    parsed = ET.fromstring(updated)
    if sum(game.findtext("path") == entry_path for game in parsed.findall("game")) != 1:
        raise ValueError(f"gamelist entry verification failed: {gamelist}")
    shutil.copy2(gamelist, backup / gamelist.name)
    atomic_write(gamelist, updated, gamelist.stat().st_mode & 0o777, expected=original)


def install(bundle, program, ports, register_menu, capture):
    name = program["name"]
    if program.get("ports") is not True:
        raise ValueError(f"{name} has no Ports release. Use device.py smoke or payload/run.sh in a development directory.")
    payload = bundle / "payload"
    # Verify the uploaded copy on the device before touching Ports.
    # A full-game self-test can sweep every campaign site, so allow a few minutes.
    subprocess.run([payload / "run.sh", "--self-test"], cwd=payload, check=True, timeout=180)
    smoke(payload / "run.sh", program, capture.with_name("staged-" + capture.name))

    ports = ports.resolve()
    port = ports / name
    launcher = ports / f"{name}.sh"
    release_id = digest(bundle / "manifest.json")
    with (ports / ".r36s-install.lock").open("a") as lock:
        fcntl.flock(lock, fcntl.LOCK_EX)
        releases = port / ".releases"
        releases.mkdir(parents=True, exist_ok=True)
        release = releases / release_id
        if not release.exists():
            with tempfile.TemporaryDirectory(prefix=".staging-", dir=releases) as directory:
                candidate = Path(directory) / "payload"
                candidate.mkdir()
                for filename, checksum in program["files"].items():
                    shutil.copyfile(payload / filename, candidate / filename)
                    if digest(candidate / filename) != checksum:
                        raise ValueError(f"copy verification failed: {filename}")
                for filename in (name, "run.sh"):
                    path = candidate / filename
                    if not os.access(path, os.X_OK):
                        path.chmod(0o755)
                    if not os.access(path, os.X_OK):
                        raise RuntimeError(f"cannot execute from {releases}")
                candidate.rename(release)
        elif any(digest(release / filename) != checksum
                 for filename, checksum in program["files"].items()):
            raise ValueError(f"installed release differs from bundle: {release}")
        script = ("#!/bin/sh\nset -eu\n"
                  f"default_save_dir={shlex.quote(str(port))}\n"
                  'export R36S_SAVE_DIR="${R36S_SAVE_DIR:-$default_save_dir}"\n'
                  f'exec {shlex.quote(str(release / "run.sh"))} "$@"\n').encode()
        previous = launcher.read_bytes() if launcher.exists() else None
        previous_mode = launcher.stat().st_mode & 0o777 if previous is not None else 0o755
        backups = port / ".backups"
        backups.mkdir(exist_ok=True)
        backup = Path(tempfile.mkdtemp(prefix="install-", dir=backups))
        if previous is not None:
            atomic_write(backup / launcher.name, previous, previous_mode)
        atomic_write(launcher, script, 0o755, expected=previous)
        try:
            smoke(launcher, program, capture)
            if register_menu:
                register(ports / "gamelist.xml", program, backup)
        except (Exception, KeyboardInterrupt):
            if launcher.read_bytes() == script:
                if previous is None:
                    launcher.unlink()
                else:
                    atomic_write(launcher, previous, previous_mode, expected=script)
            raise
    print(f"installed {launcher}\nbackup {backup}")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    commands = parser.add_subparsers(dest="action", required=True)
    commands.add_parser("verify", help="verify payload hashes")
    probe = commands.add_parser("smoke", help="run a self-test and hardware check")
    probe.add_argument("--capture", type=Path)
    probe.add_argument("--frames", type=int, default=30)
    probe.add_argument("--state", help="game-specific debug scene (see the game's README)")
    probe.add_argument("--audio", action="store_true")
    deploy = commands.add_parser("install", help="test and activate a Ports release")
    deploy.add_argument("--capture", type=Path)
    deploy.add_argument("--ports-root", type=Path, default=Path("/roms/ports"))
    deploy.add_argument("--no-gamelist", action="store_true")
    args = parser.parse_args()
    bundle = Path(__file__).resolve().parent
    try:
        program = verify(bundle)
        name = program["name"]
        if args.action == "verify":
            print(f"verified {name}")
            return
        suffix = ".wav" if program["mode"] == "audio" else ".bmp"
        capture = args.capture or Path.cwd() / f"{name}{suffix}"
        if args.action == "install":
            install(bundle, program, args.ports_root, not args.no_gamelist, capture)
        else:
            if not 1 <= args.frames <= 1200:
                raise ValueError("--frames must be in [1, 1200]")
            launcher = bundle / "payload/run.sh"
            subprocess.run([launcher, "--self-test"], check=True, timeout=180)
            smoke(launcher, program, capture, frames=args.frames, state=args.state, audio=args.audio)
    except (OSError, ValueError, KeyError, RuntimeError, ET.ParseError, subprocess.SubprocessError) as error:
        print(f"error: {error}", file=sys.stderr)
        sys.exit(1)


if __name__ == "__main__":
    main()
