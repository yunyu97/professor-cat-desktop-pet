"""Builds Professor Cat into dist/:  python build.py [Life] [Study]   (see src/petkit/petbuild.py for what it needs)"""
import glob
import sys
sys.path.insert(0, "src/petkit")
from petbuild import build  # noqa: E402

for edition in sys.argv[1:] or ["Life", "Study"]:
    build(f"ProfessorCat{edition}", "src/cat.c", ["-DSTUDY"] if edition == "Study" else [], f"packaging/windows/{edition}.rc",
          glob.glob("cat_sprites_life/*.png") + ["src/petkit/player.js", "src/petkit/youtube.html"])
