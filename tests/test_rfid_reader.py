"""Synthetic unit checks: never access a real card or desktop."""
import importlib.util
from pathlib import Path
import subprocess
import unittest
from unittest.mock import patch

spec = importlib.util.spec_from_file_location('rfid_reader', Path(__file__).resolve().parents[1] / 'tools/rfid_reader.py')
assert spec is not None and spec.loader is not None
rfid = importlib.util.module_from_spec(spec)
spec.loader.exec_module(rfid)


class RfidReaderTests(unittest.TestCase):
    def test_existing_fac_card_format(self):
        self.assertEqual(rfid.format_card(bytes([1, 0, 2])), '00100002')
        self.assertEqual(rfid.format_card(bytes([255, 255, 255])), '25565535')
        with self.assertRaises(ValueError):
            rfid.format_card(b'\x01\x02')

    def test_held_card_is_not_repeated(self):
        guard = rfid.RepeatFilter()
        self.assertTrue(guard.accept('00100002', 0))
        for now in [0.2, 0.8, 1.4, 2.0, 2.5]:
            self.assertFalse(guard.accept('00100002', now))
        self.assertTrue(guard.accept('00100002', 4))
        self.assertTrue(guard.accept('00100003', 4.1))

    def test_type_uses_stdin_no_enter(self):
        writer = rfid.TextWriter.__new__(rfid.TextWriter)
        writer.tool = '/usr/bin/ydotool'
        writer.arguments = ['type', '--file', '-']
        writer.environment = {'YDOTOOL_SOCKET': '/test/socket'}
        with patch.object(rfid.subprocess, 'run', return_value=subprocess.CompletedProcess([], 0)) as run:
            writer.type_card('00100002')
        self.assertEqual(run.call_args.args[0], ['/usr/bin/ydotool', 'type', '--file', '-'])
        self.assertEqual(run.call_args.kwargs['input'], '00100002')

    def test_input_failure_does_not_log_identifier(self):
        writer = rfid.TextWriter.__new__(rfid.TextWriter)
        writer.tool, writer.arguments, writer.environment = 'ydotool', [], {}
        with patch.object(rfid.subprocess, 'run', return_value=subprocess.CompletedProcess([], 1, stderr='00100002')):
            with self.assertRaises(RuntimeError) as caught:
                writer.type_card('00100002')
        self.assertNotIn('00100002', str(caught.exception))

    def test_native_reads_use_exact_payload_and_bounded_timeout(self):
        class Library:
            count = 3

            def SpnxReaderReceiveW26T(self, handle, buffer, length, timeout):
                assert length == 3 and timeout == 200
                buffer[:] = [1, 0, 2]
                return self.count

        reader = rfid.SphinxReader.__new__(rfid.SphinxReader)
        reader.handle, reader.lib = object(), Library()
        self.assertEqual(reader.read(), bytes([1, 0, 2]))
        reader.lib.count = 0
        self.assertIsNone(reader.read())
        reader.lib.count = -1
        with self.assertRaises(RuntimeError):
            reader.read()
        reader.lib.count = 2
        with self.assertRaises(RuntimeError):
            reader.read()


if __name__ == '__main__':
    unittest.main()
