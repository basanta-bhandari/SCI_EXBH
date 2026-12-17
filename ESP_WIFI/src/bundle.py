"""Build the portable launcher and embed it in the firmware."""
from pathlib import Path
import zipfile

import serial

root = Path(__file__).resolve().parents[1]
src = root / "src"
files = {
    "__main__.py": src / "server.py",
    "index.html": src / "index.html",
    "serial/LICENSE.txt": root / "licenses/pyserial.txt",
}
package = Path(serial.__file__).parent
files.update({p.relative_to(package.parent).as_posix(): p for p in package.rglob("*.py")})
launcher = root / "Ripple.pyz"

# Keep a running launcher's inode intact. Skip timestamp-only differences.
def current():
    try:
        with zipfile.ZipFile(launcher) as archive:
            return set(archive.namelist()) == files.keys() and all(
                archive.read(name) == path.read_bytes() for name, path in files.items()
            )
    except (FileNotFoundError, zipfile.BadZipFile):
        return False

if not current():
    temp = launcher.with_suffix(".pyz.tmp")
    with zipfile.ZipFile(temp, "w") as archive:
        for name, path in sorted(files.items()):
            archive.writestr(zipfile.ZipInfo(name), path.read_bytes(), zipfile.ZIP_DEFLATED)
    temp.replace(launcher)

with (src / "assets.h").open("w", encoding="utf-8") as header:
    html = files["index.html"].read_text(encoding="utf-8")
    print(f'const char dashboard[] PROGMEM=R"PAGE({html})PAGE";', file=header)
    portal = (src / "portal.html").read_text(encoding="utf-8")
    print(f'const char portalPage[] PROGMEM=R"PAGE({portal})PAGE";', file=header)
    data = ",".join(map(str, launcher.read_bytes()))
    print("const uint8_t launcher[] PROGMEM={" + data + "};", file=header)
