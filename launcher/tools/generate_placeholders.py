"""Generate tiny, license-free binary placeholder assets used by the example package."""
from __future__ import annotations

import base64
from pathlib import Path

PNG = "iVBORw0KGgoAAAANSUhEUgAAAAEAAAABCAQAAAC1HAwCAAAAC0lEQVR42mNk+A8AAQUBAScY42YAAAAASUVORK5CYII="
ROOT = Path(__file__).resolve().parent.parent
(ROOT / "examples" / "example_mod" / "thumb.png").write_bytes(base64.b64decode(PNG))

