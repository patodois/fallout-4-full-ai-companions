# Joins the plugin, the package, a built AI Companion Framework and the voice into one mod.
# usage: python build.py <output> [<engine folder> <model.gguf>]
#   output: an empty or new folder, or a .zip, as it goes to Nexus Mods
#   engine folder: audio.cpp 0.9.9 for Windows, vulkan. model: audio8-tts-realistic-0.6b-q8_0.gguf. Without them, it is the version with no voice. A player installs only one of the two.
import hashlib, os, pathlib, shutil, subprocess, sys, zipfile

APPROVED = "e8a2402b50341b12316f94e78afd8b69d38010c5d3ba3878d64ca8f9ea90a930"
VERSION = "0.9.9"

if len(sys.argv) not in (2, 4):
    raise SystemExit("usage: python build.py <output folder or .zip> [<engine folder> <model.gguf>]")
here = pathlib.Path(__file__).resolve().parent
framework = pathlib.Path(os.environ.get("FRAMEWORK_DIR") or here.parent / "ai-companion-framework").resolve()
out = pathlib.Path(sys.argv[1]).resolve()

files = {f: f.relative_to(here / "package").as_posix() for f in sorted((here / "package").rglob("*")) if f.is_file()}
MOD = "F4SE/Plugins/FullAICompanions/"
files[here / "build" / "FullAICompanions.dll"] = "F4SE/Plugins/FullAICompanions.dll"
for n in ("THIRD-PARTY-NOTICES.txt", "LICENSE", "EXCEPTIONS.md"):
    files[here / n] = MOD + n
for f in (framework / "build" / "account" / "AICompanionFramework.exe", framework / "package" / "AICompanionFramework.ini", framework / "docs" / "PROTOCOL.md", framework / "LICENSE"):
    files[f] = MOD + "framework/" + f.name
if len(sys.argv) == 4:
    engine, model = map(pathlib.Path, sys.argv[2:])
    with open(model, "rb") as f:
        if hashlib.file_digest(f, "sha256").hexdigest() != APPROVED:
            raise SystemExit("this is not the approved voice model: see README.md")
    said = subprocess.run([engine / "audiocpp_server.exe", "--version"], capture_output=True, text=True).stdout.split("\n")[0].strip()
    if said != f"audio.cpp {VERSION}":
        raise SystemExit(f"the notices are for audio.cpp {VERSION}, and this one says: {said!r}")
    for f in (engine / "audiocpp_server.exe", engine / "LICENSE", *sorted(engine.glob("*.dll")), *sorted((engine / "model_specs").glob("*.json"))):
        files[f] = MOD + "framework/engine/" + f.relative_to(engine).as_posix()
    files[here / "voice" / "THIRD-PARTY-NOTICES.txt"] = MOD + "framework/engine/THIRD-PARTY-NOTICES.txt"
    files[model] = MOD + "framework/engine/voice.gguf"

for f in files:
    if not f.exists():
        raise SystemExit(f"missing: {f}")
if out.suffix.lower() == ".zip":
    if out.exists():
        raise SystemExit(f"already exists: {out}")
    with zipfile.ZipFile(out, "w", zipfile.ZIP_DEFLATED) as z:
        for f, n in files.items():
            z.write(f, n, zipfile.ZIP_STORED if f.suffix == ".gguf" else None)  # the model is already as small as it gets
else:
    if out.exists() and any(out.iterdir()):
        raise SystemExit("the output folder is not empty")
    for f, n in files.items():
        (out / n).parent.mkdir(parents=True, exist_ok=True)
        shutil.copy(f, out / n)
print("done:", out, "with the voice" if len(sys.argv) == 4 else "without the voice")
