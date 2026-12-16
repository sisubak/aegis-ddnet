#!/usr/bin/env python3
"""Package a CMake server build with the deployment templates committed at HEAD."""

from pathlib import Path
import argparse
import subprocess
import tarfile
import tempfile
import zipfile

ASSETS = ("aegis-server-linux-x86_64", "aegis-server-macos-arm64", "aegis-server-windows-x64")
# The bundled x64 libraries copied by FindCurl.cmake and FindSQLite3.cmake.
WINDOWS_DLLS = ("libcurl.dll", "zlib1.dll", "sqlite3.dll")
DEPLOY_FILES = (
	".env.example",
	".gitignore",
	"Dockerfile",
	"README.md",
	"docker-compose.yml",
	"gate.cfg",
	"gen-secret.bat",
	"gen-secret.sh",
	"run-game.bat",
	"run-game.sh",
	"run-gate.bat",
	"run-gate.sh",
	"server.cfg",
	"storage.cfg",
)


def verify(path, required):
	if path.suffix == ".zip":
		with zipfile.ZipFile(path) as archive:
			corrupt = archive.testzip()
			if corrupt:
				raise ValueError(f"Corrupt ZIP member: {corrupt}")
			sizes = {item.filename: item.file_size for item in archive.infolist()}
	else:
		with tarfile.open(path, "r:gz") as archive:
			sizes = {item.name: item.size for item in archive if item.isfile()}
			if "DDNet-Server" in sizes and not archive.getmember("DDNet-Server").mode & 0o111:
				raise ValueError("DDNet-Server is not executable")

	for name in required:
		if not sizes.get(name):
			raise ValueError(f"Missing or empty archive member: {name}")


def package(build, asset):
	windows = asset == "aegis-server-windows-x64"
	extension = "zip" if windows else "tar.gz"
	executable = "DDNet-Server.exe" if windows else "DDNet-Server"
	runtime = [build / executable]
	if windows:
		runtime.extend(build / name for name in WINDOWS_DLLS)
	for path in runtime:
		if path.is_symlink() or not path.is_file() or not path.stat().st_size:
			raise ValueError(f"Expected a non-empty regular file: {path}")

	# Read templates from Git, never a deployment's modified configs or runtime state.
	files = ["README.md", "PORTING.md", "license.txt", "storage.cfg"]
	files.extend(f"deploy/{name}" for name in DEPLOY_FILES)
	checklist = "docs/release-checklist.md"
	if subprocess.check_output(["git", "ls-tree", "--name-only", "HEAD", "--", checklist]):
		files.append(checklist)

	output = Path(f"{asset}.{extension}")
	with tempfile.TemporaryDirectory(dir=".") as tmp:
		archive = Path(tmp) / output
		add_files = [f"--add-file={path.as_posix()}" for path in runtime]
		subprocess.run(["git", "archive", f"--format={extension}", f"--output={archive.as_posix()}", *add_files, "HEAD", "--", "data", *files], check=True)
		verify(archive, [*files, "data/maps/dm1.map", "data/autoexec_server.cfg", *(path.name for path in runtime)])
		archive.replace(output)
	print(f"Verified {output}")


def main():
	parser = argparse.ArgumentParser(description=__doc__)
	parser.add_argument("build", type=Path, help="CMake build directory containing the server binary")
	parser.add_argument("asset", choices=ASSETS, help="Release asset name without the extension")
	args = parser.parse_args()
	try:
		package(args.build, args.asset)
	except (OSError, ValueError, subprocess.CalledProcessError, tarfile.TarError, zipfile.BadZipFile) as exc:
		parser.error(str(exc))


if __name__ == "__main__":
	main()
