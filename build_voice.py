# Makes the second download of the mod: the voice engine and the approved voice model, ready to install beside the mod.
# usage: python build_voice.py <folder with audio.cpp 0.9.9, vulkan> <audio8-tts-realistic-0.6b-q8_0.gguf> <output.zip>
import hashlib, pathlib, subprocess, sys, zipfile

APPROVED = "e8a2402b50341b12316f94e78afd8b69d38010c5d3ba3878d64ca8f9ea90a930"
VERSION = "0.9.9"
INSIDE = "F4SE/Plugins/FullAICompanions/framework/engine/"

if len(sys.argv) != 4:
    raise SystemExit("usage: python build_voice.py <engine folder> <model.gguf> <output.zip>")
engine, model, out = map(pathlib.Path, sys.argv[1:])
here = pathlib.Path(__file__).resolve().parent
if out.exists():
    raise SystemExit(f"already exists: {out}")
with open(model, "rb") as f:
    if hashlib.file_digest(f, "sha256").hexdigest() != APPROVED:
        raise SystemExit("this is not the approved voice model: see README.md")
said = subprocess.run([engine / "audiocpp_server.exe", "--version"], capture_output=True, text=True).stdout.split("\n")[0].strip()
if said != f"audio.cpp {VERSION}":
    raise SystemExit(f"the notices are for audio.cpp {VERSION}, and this one says: {said!r}")
files = [engine / "audiocpp_server.exe", engine / "LICENSE", *sorted(engine.glob("*.dll")), *sorted((engine / "model_specs").glob("*.json"))]
for f in files:
    if not f.exists():
        raise SystemExit(f"missing: {f}")
with zipfile.ZipFile(out, "w", zipfile.ZIP_DEFLATED) as z:
    for f in files:
        z.write(f, INSIDE + f.relative_to(engine).as_posix())
    z.write(here / "voice" / "THIRD-PARTY-NOTICES.txt", INSIDE + "THIRD-PARTY-NOTICES.txt")
    z.write(model, INSIDE + "voice.gguf", zipfile.ZIP_STORED)  # already as small as it gets
print("done:", out, f"{out.stat().st_size / 1e9:.2f} GB")
