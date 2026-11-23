from __future__ import annotations

from contextlib import contextmanager
from pathlib import Path
from typing import Iterator

from filelock import FileLock


@contextmanager
def data_lock(path: Path, timeout: float = 30.0) -> Iterator[None]:
    lock = FileLock(str(path) + ".lock", timeout=timeout)
    with lock:
        yield

