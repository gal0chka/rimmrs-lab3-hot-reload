#!/usr/bin/env python3

import os
import pathlib
import shutil
import subprocess
import sys
import tempfile
import time


ROOT = pathlib.Path(__file__).resolve().parents[1]
APP = ROOT / "build" / "shop"
IS_MACOS = sys.platform == "darwin"
PLUGIN_EXTENSION = ".dylib" if IS_MACOS else ".so"


def compile_plugin(source: pathlib.Path, output: pathlib.Path) -> None:
    temporary_output = output.with_name(output.name + ".new")
    command = [
        os.environ.get("CXX", "c++"),
        "-std=c++17",
        "-O2",
        "-I",
        str(ROOT / "include"),
        "-dynamiclib" if IS_MACOS else "-shared",
    ]
    if not IS_MACOS:
        command.append("-fPIC")
    command.extend([str(source), "-o", str(temporary_output)])
    subprocess.run(command, check=True, cwd=ROOT)
    os.replace(temporary_output, output)


def read_until(process: subprocess.Popen, marker: str) -> str:
    lines = []
    while True:
        line = process.stdout.readline()
        if line == "":
            raise AssertionError(
                f"Программа завершилась до строки {marker!r}. Вывод:\n{''.join(lines)}"
            )
        lines.append(line)
        if marker in line:
            return "".join(lines)


def request_recalculation(process: subprocess.Popen) -> str:
    process.stdin.write("\n")
    process.stdin.flush()
    return read_until(process, "Нажмите Enter")


def main() -> int:
    with tempfile.TemporaryDirectory(prefix="rimmrs-plugin-test-") as temp_directory:
        plugin = pathlib.Path(temp_directory) / ("test_plugin" + PLUGIN_EXTENSION)
        compile_plugin(ROOT / "tests" / "fixtures" / "discount_v1.cpp", plugin)

        process = subprocess.Popen(
            [str(APP), str(plugin)],
            cwd=ROOT,
            stdin=subprocess.PIPE,
            stdout=subprocess.PIPE,
            stderr=subprocess.STDOUT,
            text=True,
            bufsize=1,
        )

        try:
            first_output = read_until(process, "Нажмите Enter")
            assert "TEST_PLUGIN_V1" in first_output, first_output
            assert "Скидка: 100.00 руб." in first_output, first_output

            time.sleep(0.02)
            compile_plugin(ROOT / "tests" / "fixtures" / "discount_v2.cpp", plugin)
            second_output = request_recalculation(process)
            assert "TEST_PLUGIN_V2" in second_output, second_output
            assert "Скидка: 250.00 руб." in second_output, second_output

            time.sleep(0.02)
            compile_plugin(ROOT / "tests" / "fixtures" / "broken_plugin.cpp", plugin)
            fallback_output = request_recalculation(process)
            assert "Ошибка загрузки расширения" in fallback_output, fallback_output
            assert "последнюю рабочую версию" in fallback_output, fallback_output
            assert "TEST_PLUGIN_V2" in fallback_output, fallback_output

            time.sleep(0.02)
            compile_plugin(ROOT / "tests" / "fixtures" / "runtime_error_plugin.cpp", plugin)
            error_output = request_recalculation(process)
            assert "Ошибка при вызове расширения: TEST_RUNTIME_ERROR" in error_output, error_output
            assert "Работа продолжается без скидки" in error_output, error_output
            assert "Скидка: 0.00 руб." in error_output, error_output

            process.stdin.write("q\n")
            process.stdin.flush()
            return_code = process.wait(timeout=5)
            assert return_code == 0, return_code
        finally:
            if process.poll() is None:
                process.kill()
                process.wait()

    print("OK: загрузка, горячая перезагрузка и откат к рабочему плагину проверены")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
