#!/usr/bin/env python3
"""Optional Sphinx Reader EH -> focused text field, managed by Flamentine.

Uses the installed vendor W26 decoder, not guessed hidraw framing. Card IDs
are never logged, copied to the clipboard or included in command arguments.
"""
import argparse
import ctypes
import fcntl
import os
from pathlib import Path
import shutil
import signal
import stat
import subprocess
import sys
import time

LIBRARY = Path('/usr/share/sphinx/gui/spnxreader/libspnxreader_amd64.so')


class StopRequested(Exception):
    pass


def format_card(payload):
    if len(payload) != 3:
        raise ValueError('Ожидался трёхбайтовый номер Wiegand-26.')
    # Existing local workflow: FAC (3 decimal digits) + CARD (5 decimal digits).
    return f'{payload[0]:03d}{int.from_bytes(payload[1:], "big"):05d}'


class RepeatFilter:
    def __init__(self):
        self.last = None
        self.seen_at = float('-inf')

    def accept(self, card, now):
        accepted = card != self.last or now - self.seen_at >= 1.2
        self.last, self.seen_at = card, now
        return accepted


class SphinxReader:
    def __init__(self):
        if not LIBRARY.is_file():
            raise RuntimeError('Не найдена библиотека Sphinx Reader EH. Нужен пакет spnxclient.')
        self.lib = ctypes.CDLL(str(LIBRARY))
        self.handle = ctypes.c_void_p()
        self.lib.SpnxReaderOpen.argtypes = [ctypes.POINTER(ctypes.c_void_p)]
        self.lib.SpnxReaderOpen.restype = ctypes.c_int
        self.lib.SpnxReaderClose.argtypes = [ctypes.POINTER(ctypes.c_void_p)]
        self.lib.SpnxReaderClose.restype = None
        self.lib.SpnxReaderReceiveW26T.argtypes = [ctypes.c_void_p, ctypes.c_void_p, ctypes.c_int, ctypes.c_int]
        self.lib.SpnxReaderReceiveW26T.restype = ctypes.c_int
        if not self.lib.SpnxReaderOpen(ctypes.byref(self.handle)) or not self.handle.value:
            raise RuntimeError('Не удалось открыть Sphinx Reader EH: проверьте подключение и права доступа.')

    def read(self):
        buffer = (ctypes.c_ubyte * 3)()
        count = self.lib.SpnxReaderReceiveW26T(self.handle, buffer, 3, 200)
        if count < 0:
            raise RuntimeError('Соединение со считывателем потеряно. Выключите и снова включите RFID после подключения.')
        if count == 0:
            return None
        if count != 3:
            raise RuntimeError('Считыватель вернул неподдерживаемый формат карты.')
        return bytes(buffer)

    def close(self):
        if self.handle.value:
            self.lib.SpnxReaderClose(ctypes.byref(self.handle))


class TextWriter:
    def __init__(self):
        self.environment = os.environ.copy()
        if os.environ.get('XDG_SESSION_TYPE') == 'wayland' or os.environ.get('WAYLAND_DISPLAY'):
            self.tool = shutil.which('ydotool')
            if not self.tool:
                raise RuntimeError('Для ввода в Wayland нужен ydotool.')
            runtime = Path(os.environ.get('XDG_RUNTIME_DIR', f'/run/user/{os.getuid()}'))
            candidates = [os.environ.get('YDOTOOL_SOCKET'), str(runtime / '.ydotool_socket'), '/run/ydotoold/socket', '/tmp/.ydotool_socket']
            selected = None
            for name in candidates:
                if not name:
                    continue
                path = Path(name)
                try:
                    if stat.S_ISSOCK(path.stat().st_mode) and os.access(path, os.W_OK):
                        selected = str(path)
                        break
                except OSError:
                    continue
            if not selected:
                raise RuntimeError('Нет доступного сокета ydotoold. Запустите настроенную службу ydotoold.')
            self.environment['YDOTOOL_SOCKET'] = selected
            self.arguments = ['type', '--file', '-']
        else:
            self.tool = shutil.which('xdotool')
            if not self.tool or not os.environ.get('DISPLAY'):
                raise RuntimeError('Для ввода в X11 нужны активная X-сессия и xdotool.')
            self.arguments = ['type', '--clearmodifiers', '--delay', '12', '--file', '-']

    def type_card(self, card):
        # stdin keeps identifiers out of process lists. No newline, Enter or Tab.
        assert self.tool is not None
        try:
            result = subprocess.run([self.tool, *self.arguments], input=card, text=True,
                                    env=self.environment, capture_output=True, timeout=4)
        except subprocess.TimeoutExpired as error:
            raise RuntimeError('Истекло время ввода номера карты; ввод остановлен.') from error
        if result.returncode:
            raise RuntimeError('Не удалось ввести номер карты. Проверьте службу эмуляции клавиатуры.')


def reader_nodes():
    nodes = set()
    for node in Path('/sys/class/hidraw').glob('hidraw*'):
        try:
            lines = (node / 'device/uevent').read_text().splitlines()
            if any(line.startswith('HID_ID=') and line.upper().endswith(':0000FFFF:00000001') for line in lines):
                nodes.add('/dev/' + node.name)
        except OSError:
            continue
    return nodes


def check_reader_not_busy():
    nodes = reader_nodes()
    for process in Path('/proc').iterdir():
        if not process.name.isdigit() or int(process.name) == os.getpid():
            continue
        try:
            # Wine's HID enumeration service opens every hidraw device even when
            # no reader app is running; that alone does not mean exclusive use.
            if (process / 'comm').read_text().strip() == 'winedevice.exe':
                continue
            for fd in (process / 'fd').iterdir():
                try:
                    if os.readlink(fd) in nodes:
                        raise RuntimeError('Считыватель уже открыт другой программой. Закройте её или выключите старую службу RFID.')
                except OSError:
                    continue
        except (PermissionError, FileNotFoundError):
            continue


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--check', action='store_true', help='Check availability without reading cards or typing')
    args = parser.parse_args()
    runtime = Path(os.environ.get('XDG_RUNTIME_DIR', f'/run/user/{os.getuid()}'))
    running = True

    def stop(_signal, _frame):
        nonlocal running
        running = False
        # subprocess.run kills/waits for its input child on exceptions, avoiding
        # orphaned keystrokes when the checkbox is switched off mid-insertion.
        raise StopRequested()

    signal.signal(signal.SIGTERM, stop)
    signal.signal(signal.SIGINT, stop)
    reader = None
    try:
        with (runtime / 'flamentine-rfid.lock').open('a') as lock:
            try:
                fcntl.flock(lock, fcntl.LOCK_EX | fcntl.LOCK_NB)
            except BlockingIOError as error:
                raise RuntimeError('Ввод RFID уже запущен.') from error
            writer = TextWriter()
            check_reader_not_busy()
            reader = SphinxReader()
            if args.check:
                print('Считыватель Sphinx и средство ввода доступны.')
                return 0
            repeat_filter = RepeatFilter()
            while running:
                payload = reader.read()
                if payload is not None and running:
                    card = format_card(payload)
                    if repeat_filter.accept(card, time.monotonic()):
                        writer.type_card(card)
            return 0
    except StopRequested:
        return 0
    except (OSError, RuntimeError) as error:
        print(str(error), file=sys.stderr)
        return 1
    finally:
        if reader is not None:
            reader.close()


if __name__ == '__main__':
    sys.exit(main())
