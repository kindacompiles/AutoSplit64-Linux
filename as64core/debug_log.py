"""Lightweight, thread-safe event log for the split-detection pipeline.

The detection code runs on the :class:`~as64core.base.Base` worker thread and
emits discrete, timestamped events (a fade count incremented, a split fired, a
count reset, a death correction applied, ...). The GUI drains those events from
another thread for display, and they can optionally be mirrored to a file so a
whole run can be captured and shared.

Design goals:

* **Free when disabled.** :func:`log` early-returns on a single module-global
  read, so leaving instrumentation calls in the hot path (``analyze_fade_status``
  runs every captured frame) costs effectively nothing while logging is off.
  Callers still gate any *expensive* diagnostic computation (e.g. pixel ratios)
  behind :func:`is_enabled` so that work only happens when someone is watching.
* **Lossless up to a bound.** Events go into a bounded ring buffer with a
  monotonic sequence number; a consumer polling slower than events arrive gets
  every event in order up to ``maxlen`` behind, then drops the oldest.
* **No Qt dependency.** This lives in ``as64core`` and knows nothing about the
  GUI; the window just polls :func:`events_since`.
"""

import threading
import time
from collections import deque

# Ring buffer size. At ~30 fps the detector emits at most a handful of events
# per second (most frames produce none), so this holds many minutes of history.
_MAX_EVENTS = 5000

_lock = threading.Lock()
_buffer = deque(maxlen=_MAX_EVENTS)
_seq = 0
_enabled = False
_start_time = None

_file = None
_file_path = None


def is_enabled() -> bool:
    """True while event logging is active. Cheap; safe to call per frame."""
    return _enabled


def file_path():
    """Path of the current file sink, or ``None`` if not logging to a file."""
    return _file_path


def enable(enabled: bool, to_file=None) -> None:
    """Turn logging on or off.

    :param enabled: master switch.
    :param to_file: if a path (str/``Path``) and ``enabled`` is True, mirror
        every event to that file (appended). ``None``/``False`` disables the
        file sink but leaves in-memory logging intact.
    """
    global _enabled, _start_time, _file, _file_path

    with _lock:
        _enabled = bool(enabled)

        if _enabled and _start_time is None:
            _start_time = time.time()

        # (Re)open or close the file sink.
        if _file is not None:
            try:
                _file.close()
            except Exception:
                pass
            _file = None
            _file_path = None

        if _enabled and to_file:
            try:
                _file = open(str(to_file), "a", buffering=1)  # line-buffered
                _file_path = str(to_file)
                _file.write(
                    "\n==== split debug log opened {} ====\n".format(
                        time.strftime("%Y-%m-%d %H:%M:%S")
                    )
                )
            except Exception:
                _file = None
                _file_path = None


def log(event: str, **fields) -> None:
    """Record one event. No-op (single global read) when logging is disabled.

    :param event: short event type, e.g. ``"fadeout_inc"`` or ``"split"``.
    :param fields: arbitrary JSON-ish detail values stored with the event.
    """
    if not _enabled:
        return

    global _seq

    now = time.time()
    with _lock:
        _seq += 1
        rel = now - _start_time if _start_time is not None else 0.0
        entry = {"seq": _seq, "t": now, "rel": rel, "event": event, "fields": fields}
        _buffer.append(entry)

        if _file is not None:
            try:
                _file.write(_format_line(entry) + "\n")
            except Exception:
                pass


def events_since(last_seq: int):
    """Return ``(events, latest_seq)`` for every buffered event newer than
    ``last_seq``. Pass the returned ``latest_seq`` back on the next call to get
    only what's new since.
    """
    with _lock:
        new = [e for e in _buffer if e["seq"] > last_seq]
        latest = _seq
    return new, latest


def clear() -> None:
    """Drop all buffered events (does not touch the file sink)."""
    with _lock:
        _buffer.clear()


def format_line(entry) -> str:
    """Human-readable one-line rendering of an event (used by the GUI/file)."""
    return _format_line(entry)


def _format_line(entry) -> str:
    fields = entry["fields"]
    if fields:
        detail = "  " + "  ".join(f"{k}={_fmt(v)}" for k, v in fields.items())
    else:
        detail = ""
    return "[{:8.3f}] {:<18}{}".format(entry["rel"], entry["event"], detail)


def _fmt(v):
    if isinstance(v, float):
        return f"{v:.3f}"
    return str(v)
