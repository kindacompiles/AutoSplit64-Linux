"""Pop-out window showing the live split-detection event log.

This is the *event* companion to the Output dialog. Output polls the current
value of each tracked global a few times a second; this shows the discrete,
timestamped events emitted by the detection pipeline at the exact moment they
happen (count increments with the readings behind them, fade-status
transitions, splits fired/suppressed, count resets with their reason, and the
power-meter death correction). That event stream is what diagnoses a false
split: it catches a sub-frame flicker double-count that polling would miss.
"""

import time

from PyQt6 import QtCore, QtGui, QtWidgets

from ..constants import ICON_PATH

from as64core import resource_utils, config, debug_log, paths


# Per-event-type colours, chosen to read in both light and dark palettes.
_EVENT_COLOURS = {
    "SPLIT": "#2e7d32",            # green  - a split actually fired
    "split_blocked": "#8d6e63",    # brown  - a split was suppressed
    "fadeout_inc": "#1565c0",      # blue   - fadeout count went up
    "fadein_inc": "#6a1b9a",       # purple - fadein count went up
    "fade_reset": "#616161",       # grey   - counts cleared
    "death_correction": "#ef6c00",  # orange - death undo applied
    "power_check": "#9e9e9e",      # light grey - diagnostic
    "star_set": "#00838f",         # teal   - star count changed
    "split_index_set": "#455a64",  # slate  - route position moved
    "fade_status": "#9e9e9e",      # light grey - status transition
}


class DebugLogDialog(QtWidgets.QDialog):
    def __init__(self, parent=None):
        super().__init__(parent, QtCore.Qt.WindowType.WindowSystemMenuHint |
                         QtCore.Qt.WindowType.WindowCloseButtonHint |
                         QtCore.Qt.WindowType.WindowMaximizeButtonHint)
        self.setWindowTitle("Split Debug Log")
        self.setWindowIcon(QtGui.QIcon(resource_utils.base_path(ICON_PATH)))

        self._reader = None
        self._last_seq = 0
        self._autoscroll = True
        self._update_rate = config.get("debug", "debug_update_rate")

        self._build_ui()
        self.resize(560, 460)

    # ------------------------------------------------------------------ UI --
    def _build_ui(self):
        layout = QtWidgets.QVBoxLayout(self)

        # Controls row
        controls = QtWidgets.QHBoxLayout()

        self.enable_cb = QtWidgets.QCheckBox("Enable logging")
        self.enable_cb.setChecked(bool(config.get("debug", "split_logging")))
        self.enable_cb.toggled.connect(self._on_enable_toggled)
        self.enable_cb.setToolTip(
            "Record detection events. Costs nothing when off. Persists, so you "
            "can leave it on and capture a full run.")

        self.file_cb = QtWidgets.QCheckBox("Log to file")
        self.file_cb.setChecked(bool(config.get("debug", "split_log_to_file")))
        self.file_cb.toggled.connect(self._on_file_toggled)
        self.file_cb.setToolTip(
            "Also append every event to a file you can share:\n" +
            str(paths.data_dir() / "split_debug.log"))

        self.autoscroll_cb = QtWidgets.QCheckBox("Auto-scroll")
        self.autoscroll_cb.setChecked(True)
        self.autoscroll_cb.toggled.connect(self._on_autoscroll_toggled)

        controls.addWidget(self.enable_cb)
        controls.addWidget(self.file_cb)
        controls.addWidget(self.autoscroll_cb)
        controls.addStretch(1)

        clear_btn = QtWidgets.QPushButton("Clear")
        clear_btn.clicked.connect(self._on_clear)
        copy_btn = QtWidgets.QPushButton("Copy")
        copy_btn.clicked.connect(self._on_copy)
        save_btn = QtWidgets.QPushButton("Save…")
        save_btn.clicked.connect(self._on_save)
        controls.addWidget(clear_btn)
        controls.addWidget(copy_btn)
        controls.addWidget(save_btn)

        layout.addLayout(controls)

        # Log view
        self.view = QtWidgets.QPlainTextEdit()
        self.view.setReadOnly(True)
        self.view.setMaximumBlockCount(5000)
        self.view.setLineWrapMode(QtWidgets.QPlainTextEdit.LineWrapMode.NoWrap)
        self.view.setFont(QtGui.QFont("monospace", 9))
        layout.addWidget(self.view, 1)

        # Status line
        self.status_lb = QtWidgets.QLabel("")
        self.status_lb.setStyleSheet("color: grey;")
        layout.addWidget(self.status_lb)

        self._refresh_file_path_label()

    # ------------------------------------------------------------- control --
    def _apply_enabled_state(self):
        """Push the current checkbox states into the debug_log backend."""
        enabled = self.enable_cb.isChecked()
        to_file = None
        if enabled and self.file_cb.isChecked():
            to_file = paths.data_dir() / "split_debug.log"
        debug_log.enable(enabled, to_file=to_file)
        self.file_cb.setEnabled(enabled)
        self._refresh_file_path_label()

    def _on_enable_toggled(self, checked):
        config.set_key("debug", "split_logging", bool(checked))
        config.save_config()
        self._apply_enabled_state()

    def _on_file_toggled(self, checked):
        config.set_key("debug", "split_log_to_file", bool(checked))
        config.save_config()
        self._apply_enabled_state()

    def _on_autoscroll_toggled(self, checked):
        self._autoscroll = checked

    def _on_clear(self):
        debug_log.clear()
        self.view.clear()

    def _on_copy(self):
        QtWidgets.QApplication.clipboard().setText(self.view.toPlainText())

    def _on_save(self):
        path, _ = QtWidgets.QFileDialog.getSaveFileName(
            self, "Save Debug Log", str(paths.data_dir() / "split_debug.log"),
            "Log Files (*.log *.txt);;All Files (*)")
        if not path:
            return
        try:
            with open(path, "w") as f:
                f.write(self.view.toPlainText())
        except OSError as e:
            QtWidgets.QMessageBox.warning(self, "Save Debug Log", str(e))

    def _refresh_file_path_label(self):
        if debug_log.is_enabled() and debug_log.file_path():
            self.status_lb.setText("Writing to " + debug_log.file_path())
        elif debug_log.is_enabled():
            self.status_lb.setText("Logging (memory only)")
        else:
            self.status_lb.setText("Logging off")

    # --------------------------------------------------------------- feed --
    def _append_events(self, events):
        if not events:
            return

        sb = self.view.verticalScrollBar()
        cursor = self.view.textCursor()
        cursor.movePosition(QtGui.QTextCursor.MoveOperation.End)

        for e in events:
            colour = _EVENT_COLOURS.get(e["event"], "#000000")
            line = debug_log.format_line(e)
            fmt = QtGui.QTextCharFormat()
            fmt.setForeground(QtGui.QColor(colour))
            if e["event"] in ("SPLIT", "death_correction"):
                fmt.setFontWeight(QtGui.QFont.Weight.Bold)
            cursor.insertText(line + "\n", fmt)

        if self._autoscroll:
            sb.setValue(sb.maximum())

    # -------------------------------------------------------- lifecycle --
    def show(self):
        # Reflect whatever the backend state currently is (it may have been
        # enabled from config at startup).
        self.enable_cb.setChecked(debug_log.is_enabled())
        self._apply_enabled_state()
        self._refresh_file_path_label()

        self._reader = _LogReader(parent=self)
        self._reader.batch.connect(self._append_events)
        self._reader.start()

        super().show()
        self.raise_()
        self.activateWindow()

    def _stop_reader(self):
        if self._reader is not None:
            self._reader.running = False
            self._reader.wait(1000)
            self._reader = None

    def hide(self):
        self._stop_reader()
        super().hide()

    def closeEvent(self, e):
        self._stop_reader()
        super().closeEvent(e)


class _LogReader(QtCore.QThread):
    """Polls the debug_log ring buffer and emits new events in batches."""

    batch = QtCore.pyqtSignal(list)

    def __init__(self, parent=None):
        super().__init__(parent)
        self.running = True
        self._last_seq = 0
        try:
            self._rate = max(1, int(config.get("debug", "debug_update_rate")))
        except (TypeError, ValueError):
            self._rate = 10

    def run(self):
        while self.running:
            events, latest = debug_log.events_since(self._last_seq)
            self._last_seq = latest
            if events:
                self.batch.emit(events)
            time.sleep(1.0 / self._rate)
