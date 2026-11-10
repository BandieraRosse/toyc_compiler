#!/usr/bin/env python3
"""Linux tests: language semantics, player protocol and real interactive Bash.

Uses a fake player, so these tests neither require nor claim audible output.
"""
import errno
import os
from pathlib import Path
import pty
import select
import signal
import subprocess
import sys
import tempfile
import time
import unittest

BINARY = None


class CscriptTest(unittest.TestCase):
    def setUp(self):
        self.temp = tempfile.TemporaryDirectory(prefix="cscript-")
        self.root = Path(self.temp.name)
        self.log = self.root / "played.log"
        self.player = self.root / "fake player"
        self.player.write_text(
            '#!/bin/sh\n'
            'printf "%s\\n" "$1" >> "$CSCRIPT_TEST_LOG"\n'
            'if [ "$CSCRIPT_TEST_SLOW" = 1 ]; then\n'
            '  echo $$ > "$CSCRIPT_TEST_PID"\n'
            '  sleep 30 &\n'
            '  echo $! >> "$CSCRIPT_TEST_PID"\n'
            '  wait\n'
            'fi\n'
            'exit "${CSCRIPT_TEST_EXIT:-0}"\n', encoding="utf-8")
        self.player.chmod(0o700)
        self.env = dict(os.environ, CSCRIPT_PLAYER=str(self.player),
                        CSCRIPT_TEST_LOG=str(self.log), TERM="dumb", HOME=str(self.root))
        (self.root / ".bashrc").write_text("PS1='Cscript $ '\n", encoding="utf-8")
        self.child = None
        self.master = None
        self.output = b""

    def tearDown(self):
        if self.child:
            try:
                os.kill(self.child, signal.SIGTERM)
            except ProcessLookupError:
                pass
            for _ in range(100):
                if os.waitpid(self.child, os.WNOHANG)[0]:
                    break
                time.sleep(.02)
            else:
                os.kill(self.child, signal.SIGKILL)
                os.waitpid(self.child, 0)
        if self.master is not None:
            os.close(self.master)
        self.temp.cleanup()

    def script(self, source):
        path = self.root / "test.cs"
        path.write_text(source, encoding="utf-8")
        return path

    def run_cs(self, source, **kwargs):
        return subprocess.run([BINARY, str(self.script(source))],
                              env=self.env, text=True, capture_output=True,
                              timeout=8, **kwargs)

    def assert_program(self, source, expected):
        result = self.run_cs(source)
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertEqual(result.stdout, expected)

    def assert_error(self, source, message):
        result = self.run_cs(source)
        self.assertNotEqual(result.returncode, 0, result.stdout)
        self.assertIn(message, result.stderr)
        self.assertRegex(result.stderr, r"test\.cs:\d+:\d+:")

    def test_values_and_utf8(self):
        self.assert_program('print(42, true, false, null, "你好\\n世界")',
                            '42 true false null 你好\n世界\n')

    def test_arithmetic_and_comparison(self):
        self.assert_program('print(2+3*4, (2+3)*4, 9/2, 9%2, -3, !0)\n'
                            'print(1==1, 1!="1", 2<3, 2<=2, 4>3, 4>=4)',
                            '14 20 4 1 -3 true\ntrue true true true true true\n')

    def test_functions_recursion_and_return(self):
        self.assert_program('fn fact(n) { if n<=1 { return 1 } return n*fact(n-1) }\n'
                            'print(fact(6))', '720\n')

    def test_scope_loop_and_global_updates(self):
        self.assert_program('let sum=0 let i=0\n'
                            'while i<5 { let x=i sum=sum+x i=i+1 }\n'
                            'fn add(n) { sum=sum+n return sum }\n'
                            'print(sum, add(2), sum)\n'
                            '{ let sum=99 print(sum) } print(sum)',
                            '10 12 12\n99\n12\n')

    def test_function_reference(self):
        self.assert_program('fn twice(x) { return x*2 } let f=twice print(f(9))', '18\n')

    def test_condition_and_comments(self):
        self.assert_program('// hello\nif false { print(1) } else if true { print(2) }\n'
                            'if "" { print(3) } else { print(4) };', '2\n4\n')

    def test_parse_errors_before_side_effects(self):
        self.assert_error('play("no.mp3")\nif true {', 'unexpected token')
        self.assertFalse(self.log.exists())

    def test_undefined_variable(self):
        self.assert_error('print(missing)', 'undefined name')

    def test_block_local_variable(self):
        self.assert_error('{ let x=1 } print(x)', 'undefined name')

    def test_assignment_error(self):
        self.assert_error('x=1', 'assignment to undefined')

    def test_duplicate_variable(self):
        self.assert_error('let x=1 let x=2', 'duplicate variable')

    def test_duplicate_parameter(self):
        self.assert_error('fn f(x,x) {}', 'duplicate parameter')

    def test_malformed_function_and_expression(self):
        for source in ['fn f(x,) {}', 'fn f(x, 1) {}', 'fn () {}',
                       'let = 1', 'print(,)', 'if { }', 'print(1,)',
                       'fn f() { fn g() {} }', 'print("a\nb")']:
            with self.subTest(source=source):
                result = self.run_cs(source)
                self.assertEqual(result.returncode, 1, result.stderr)
                self.assertRegex(result.stderr, r'test\.cs:\d+:\d+:')

    def test_division_error_stack(self):
        self.assert_error('fn f() { return 1/0 } f()', 'division by zero')
        self.assertIn('called at', self.run_cs('fn f() { return 1/0 } f()').stderr)

    def test_call_error(self):
        self.assert_error('fn f(x) {} f()', 'wrong number of arguments')
        self.assert_error('let x=1 x()', 'not callable')

    def test_type_error(self):
        self.assert_error('print("a"+1)', 'expects integers')
        self.assert_error('play(3)', 'expects a string')
        self.assert_error('shell(print)', 'function with one parameter')

    def test_string_errors(self):
        self.assert_error('print("unfinished)', 'unterminated string')
        self.assert_error('print("bad\\q")', 'unknown string escape')

    def test_return_outside_function(self):
        self.assert_error('return 1', 'return outside function')

    def test_integer_limits(self):
        self.assert_error('print(9223372036854775808)', 'out of range')
        self.assert_error('print((-9223372036854775807-1)/-1)', 'division overflow')

    def test_resource_limits(self):
        self.assert_error('print(' + '(' * 100 + '1' + ')' * 100 + ')', 'nesting limit')
        self.assert_error('fn f() { return f() } f()', 'limit exceeded')

    def test_player_argument_and_relative_path(self):
        name = "a file 'quoted' ; $(touch unwanted).mp3"
        self.assert_program(f'print(play("{name}"))', 'true\n')
        self.assertEqual(self.log.read_text().splitlines(), [str(self.root / name)])
        self.assertFalse((self.root / 'unwanted').exists())

    def test_player_failure_is_recoverable(self):
        self.env['CSCRIPT_TEST_EXIT'] = '7'
        self.assert_program('print(play("missing.mp3")) print("still running")',
                            'false\nstill running\n')

    def test_player_missing(self):
        self.env['CSCRIPT_PLAYER'] = str(self.root / 'not there')
        self.assert_program('print(play("x.mp3"))', 'false\n')

    def test_standalone_interrupt_stops_player(self):
        pidfile = self.root / 'pids'
        self.env.update(CSCRIPT_TEST_SLOW='1', CSCRIPT_TEST_PID=str(pidfile))
        proc = subprocess.Popen([BINARY, str(self.script('play("long.mp3")'))],
                                env=self.env, stdout=subprocess.PIPE, stderr=subprocess.PIPE)
        try:
            self.wait_plays(1)
            time.sleep(.1)
            proc.send_signal(signal.SIGINT)
            proc.communicate(timeout=3)
            self.assertEqual(proc.returncode, 130)
            for pid in map(int, pidfile.read_text().splitlines()):
                path = Path(f'/proc/{pid}/stat')
                if path.exists():
                    self.assertEqual(path.read_text().split(') ')[1][0], 'Z')
        finally:
            if proc.poll() is None:
                proc.kill()
                proc.communicate()

    def test_shell_requires_terminal(self):
        self.assert_error('fn done(x) {} shell(done)', 'interactive terminal')

    def start_shell(self, callback='play("success.mp3")', setup=''):
        path = self.script(setup + '\nfn done(code) { ' + callback + ' }\nshell(done)\n')
        pid, master = pty.fork()
        if not pid:
            os.execve(BINARY, [BINARY, str(path)], self.env)
        self.child, self.master = pid, master
        self.read_until(b'Cscript ')
        self.read_until(b'$ ')

    def read_until(self, expected, timeout=5, forbidden=None):
        end = time.monotonic() + timeout
        while expected not in self.output:
            if time.monotonic() >= end:
                self.fail(f'timed out waiting for {expected!r}: {self.output!r}')
            if select.select([self.master], [], [], .05)[0]:
                try:
                    data = os.read(self.master, 65536)
                except OSError as exc:
                    if exc.errno == errno.EIO:
                        self.fail(f'terminal closed: {self.output!r}')
                    raise
                self.output += data
        if forbidden is not None:
            self.assertNotIn(forbidden, self.output)
        self.output = self.output.split(expected, 1)[1]

    def send(self, command):
        os.write(self.master, command.encode())

    def wait_plays(self, count):
        end = time.monotonic() + 5
        while time.monotonic() < end:
            lines = self.log.read_text().splitlines() if self.log.exists() else []
            if len(lines) >= count:
                return lines
            time.sleep(.02)
        self.fail('player not invoked enough times')

    def finish_shell(self):
        self.send('exit\n')
        end = time.monotonic() + 5
        while time.monotonic() < end:
            pid, status = os.waitpid(self.child, os.WNOHANG)
            if pid:
                self.child = None
                self.assertEqual(os.waitstatus_to_exitcode(status), 0)
                return
            time.sleep(.02)
        self.fail('shell did not exit')

    def test_bash_success_failure_and_status_preservation(self):
        self.start_shell('if code==0 { play("success.mp3") } else { play("failed.mp3") }')
        time.sleep(.15)
        self.assertFalse(self.log.exists(), 'first prompt must be silent')
        self.send('true\n')
        self.assertTrue(self.wait_plays(1)[0].endswith('/success.mp3'))
        self.read_until(b'$ ')
        self.send('false\n')
        self.assertTrue(self.wait_plays(2)[1].endswith('/failed.mp3'))
        self.read_until(b'$ ')
        self.send('printf "STATUS=%s\\n" "$?"\n')
        self.read_until(b'STATUS=1\r\n')
        self.wait_plays(3)
        self.finish_shell()

    def check_bashrc_hooks(self, hooks):
        (self.root / '.bashrc').write_text(
            "PS1='\\[\\e[32m\\]Cscript $ \\[\\e[0m\\]'\n"
            "alias rc_alias='printf BASHRC_ALIAS_OK'\n" + hooks + '\n',
            encoding='utf-8')
        self.start_shell('print("RESULT", code)')
        self.assertIn(b'\x1b[0m', self.output)
        self.send('false\n')
        self.read_until(b'HOOK=1\r\n')
        self.read_until(b'RESULT 1')
        self.send('rc_alias\n')
        self.read_until(b'BASHRC_ALIAS_OK')
        self.read_until(b'RESULT 0')
        self.finish_shell()

    def test_bashrc_scalar_prompt_command(self):
        self.check_bashrc_hooks('PROMPT_COMMAND=\'printf "HOOK=%s\\n" "$?"; :\'')

    def test_bashrc_array_prompt_command(self):
        self.check_bashrc_hooks('PROMPT_COMMAND=(\'printf "HOOK=%s\\n" "$?"\' \':\')')

    def test_shell_player_output_does_not_cover_prompt(self):
        self.player.write_text(
            '#!/bin/sh\nsleep .1\necho PLAYER_LOG\n'
            'printf "%s\\n" "$1" >> "$CSCRIPT_TEST_LOG"\n', encoding='utf-8')
        self.start_shell()
        self.send('true\n')
        self.read_until(b'$ ')
        self.wait_plays(1)
        self.send('printf "READY=%s\\n" "$?"\n')
        self.read_until(b'READY=0\r\n', forbidden=b'PLAYER_LOG')
        self.read_until(b'$ ')
        self.finish_shell()

    def test_bash_callback_state_and_ctrl_c(self):
        self.start_shell('count=count+1 print("CALLBACK", count, code)', 'let count=0')
        self.send('true\n')
        self.read_until(b'CALLBACK 1 0')
        self.send('sleep 30\n')
        time.sleep(.2)
        self.send('\x03')
        self.read_until(b'CALLBACK 2 130')
        self.send('true\n')
        self.read_until(b'CALLBACK 3 0')
        self.finish_shell()

    def test_bash_job_control(self):
        self.start_shell('print("RESULT", code)')
        self.send('sleep 30\n')
        time.sleep(.2)
        self.send('\x1a')
        self.read_until(b'Stopped')
        self.read_until(b'$ ')
        self.send('fg\n')
        time.sleep(.2)
        self.send('\x03')
        self.read_until(b'RESULT 130')
        self.finish_shell()

    def test_exit_stops_player_process_group(self):
        pidfile = self.root / 'pids'
        self.env.update(CSCRIPT_TEST_SLOW='1', CSCRIPT_TEST_PID=str(pidfile))
        self.start_shell()
        self.send('true\n')
        self.wait_plays(1)
        time.sleep(.15)
        pids = [int(p) for p in pidfile.read_text().splitlines()]
        self.finish_shell()
        for pid in pids:
            proc = Path(f'/proc/{pid}/stat')
            if proc.exists():
                self.assertEqual(proc.read_text().split(') ')[1][0], 'Z',
                                 f'player descendant {pid} still running')


if __name__ == '__main__':
    success = True
    for binary in sys.argv[1:]:
        BINARY = str(Path(binary).resolve())
        print(f'\nTesting {BINARY}', flush=True)
        suite = unittest.defaultTestLoader.loadTestsFromTestCase(CscriptTest)
        result = unittest.TextTestRunner(verbosity=2).run(suite)
        success = result.wasSuccessful() and success
    if len(sys.argv) < 2:
        raise SystemExit('usage: cscript_test.py executable [executable ...]')
    raise SystemExit(0 if success else 1)
