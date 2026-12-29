# Joins the plugin, the package and a built AI Companion Framework into one mod folder.
# usage: python build.py <output folder>
import os, pathlib, shutil, sys

if len(sys.argv) != 2:
    raise SystemExit("usage: python build.py <output folder>")
here = pathlib.Path(__file__).resolve().parent
framework = pathlib.Path(os.environ.get("FRAMEWORK_DIR") or here.parent / "ai-companion-framework").resolve()
out = pathlib.Path(sys.argv[1]).resolve()
plugin = here / "build" / "FullAICompanions.dll"
inside = [framework / "build" / "account" / "AICompanionFramework.exe", framework / "package" / "AICompanionFramework.ini", framework / "docs" / "PROTOCOL.md", framework / "LICENSE"]
own = [here / "THIRD-PARTY-NOTICES.txt", here / "LICENSE", here / "EXCEPTIONS.md"]
for f in [plugin, *inside, *own]:
    if not f.exists():
        raise SystemExit(f"missing: {f}")
if out.exists() and any(out.iterdir()):
    raise SystemExit("the output folder is not empty")
shutil.copytree(here / "package", out, dirs_exist_ok=True)
plugins = out / "F4SE" / "Plugins"
shutil.copy(plugin, plugins)
for f in own:
    shutil.copy(f, plugins / "FullAICompanions")
(plugins / "FullAICompanions" / "framework").mkdir()
for f in inside:
    shutil.copy(f, plugins / "FullAICompanions" / "framework")
print("done:", out)
