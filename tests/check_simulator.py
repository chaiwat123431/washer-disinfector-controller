"""Runs the simulator once and checks its exit code and JSON cycle record.

Usage: check_simulator.py <simulator> normal|<fault name>|bad-arguments
"""

import json
import subprocess
import sys

EXIT_PASS, EXIT_FAIL, EXIT_USAGE = 0, 1, 2


def fail(message):
    print(f"FAILED: {message}", file=sys.stderr)
    sys.exit(1)


def run(simulator, args):
    return subprocess.run([simulator, *args], capture_output=True, text=True, timeout=120)


def check_bad_arguments(simulator):
    for args in (["--speed", "abc"], ["--speed", "0"], ["--fault", "no_such_fault"], ["--fault"], ["--unknown"]):
        result = run(simulator, args)
        if result.returncode != EXIT_USAGE:
            fail(f"{args} gave exit code {result.returncode}, expected {EXIT_USAGE}")
        if result.stdout:
            fail(f"{args} wrote to stdout: {result.stdout!r}")


def check_cycle(simulator, case):
    args = ["--speed", "max"]
    if case != "normal":
        args += ["--fault", case]
    result = run(simulator, args)

    lines = result.stdout.splitlines()
    if len(lines) != 1:
        fail(f"expected exactly one line on stdout, got {len(lines)}: {result.stdout!r}")
    try:
        record = json.loads(lines[0])
    except json.JSONDecodeError as error:
        fail(f"stdout is not valid JSON: {error}")

    expected_result = "PASS" if case == "normal" else "FAIL"
    expected_fault = None if case == "normal" else case.upper()
    expected_exit = EXIT_PASS if case == "normal" else EXIT_FAIL

    if result.returncode != expected_exit:
        fail(f"exit code {result.returncode}, expected {expected_exit}")
    if record.get("schemaVersion") != 1:
        fail(f"schemaVersion {record.get('schemaVersion')!r}")
    if record.get("result") != expected_result:
        fail(f"result {record.get('result')!r}, expected {expected_result!r}")
    if record.get("faultCode") != expected_fault:
        fail(f"faultCode {record.get('faultCode')!r}, expected {expected_fault!r}")
    if "door unlocked" not in result.stderr:
        fail("the log does not show the door unlocking")


def main():
    if len(sys.argv) != 3:
        fail(__doc__)
    simulator, case = sys.argv[1], sys.argv[2]
    if case == "bad-arguments":
        check_bad_arguments(simulator)
    else:
        check_cycle(simulator, case)


if __name__ == "__main__":
    main()
