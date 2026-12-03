#!/usr/bin/env python3
"""Автономный ночной помощник для исправления текущего CMake-проекта.

Модель заменяет только явно разрешённый небольшой исходный файл. После каждого
изменения выполняется CMake-сборка и отдельное code review.
"""
from __future__ import annotations

import argparse
import json
import re
import subprocess
import sys
import time
import urllib.error
import urllib.request
from datetime import datetime
from pathlib import Path


ROOT = Path(__file__).resolve().parent
CONFIG = {
    "max_iterations": 5,
    "timeout_seconds": 3600,
    "state_dir": ROOT / "night_build",
    # Сверено с `ollama list`: у этой модели двоеточие, а не дефис.
    "model": "qwen3.6:35b-a3b",
    "build_dir": ROOT / "build-night",
    "log_file": ROOT / "night_build" / "build.log",
    # Ограничение не позволяет случайно тронуть настройки пользователя или .git.
    "allowed_prefixes": ("src/", "include/", "tests/", "CMakeLists.txt"),
}

FRAGMENTS = (
    ("autoDirection", "FlamentineSwitcher::Conversion::ConversionDirection autoDirection("),
    ("convertText", "QString TextConverter::convertText("),
)


class NightBuilder:
    def __init__(self, restart: bool = False, max_iterations: int | None = None) -> None:
        self.state_dir = CONFIG["state_dir"]
        self.state_dir.mkdir(exist_ok=True)
        self.state_file = self.state_dir / "state.json"
        self.iteration = 0
        self.finished = False
        self.success = False
        self.last_output = ""
        self.phase = "code_review"
        self.review = ""
        self.fragment_index = 0
        self.start_time = datetime.now()
        # 0 -- осознанно выбранный пользователем режим без лимита.
        self.max_iterations = CONFIG["max_iterations"] if max_iterations is None else max_iterations
        if not restart:
            self.load_state()

    def load_state(self) -> None:
        if not self.state_file.exists():
            return
        try:
            data = json.loads(self.state_file.read_text(encoding="utf-8"))
        except (OSError, json.JSONDecodeError) as error:
            print(f"Не удалось прочитать состояние: {error}", file=sys.stderr)
            return
        self.iteration = int(data.get("iteration", 0))
        self.finished = bool(data.get("finished", False))
        self.success = bool(data.get("success", False))
        self.last_output = str(data.get("last_output", ""))
        # Старые состояния содержали цикл генерации тестов. Он больше не нужен.
        saved_phase = str(data.get("phase", "code_review"))
        self.phase = "code_review" if saved_phase in {"test_plan", "test_patch"} else saved_phase
        self.review = str(data.get("review", data.get("test_plan", "")))
        self.fragment_index = int(data.get("fragment_index", 0))
        print(f"↻ Возобновление: итерация {self.iteration}, финиш={self.finished}")

    def save_state(self) -> None:
        state = {
            "iteration": self.iteration,
            "finished": self.finished,
            "success": self.success,
            "last_output": self.last_output[-12000:],
            "phase": self.phase,
            "review": self.review,
            "fragment_index": self.fragment_index,
            "timestamp": datetime.now().isoformat(),
        }
        self.state_file.write_text(json.dumps(state, ensure_ascii=False, indent=2), encoding="utf-8")

    def run(self, command: list[str]) -> tuple[bool, str]:
        try:
            result = subprocess.run(
                command, cwd=ROOT, capture_output=True, text=True,
                timeout=CONFIG["timeout_seconds"], check=False,
            )
            output = result.stdout + result.stderr
            return result.returncode == 0, output
        except subprocess.TimeoutExpired:
            return False, f"Timeout after {CONFIG['timeout_seconds']} seconds: {' '.join(command)}"
        except OSError as error:
            return False, f"Cannot run {' '.join(command)}: {error}"

    def run_build(self) -> tuple[bool, str]:
        """Техническая проверка: код должен хотя бы конфигурироваться и собираться."""
        build_dir = CONFIG["build_dir"]
        commands = [
            ["cmake", "-S", str(ROOT), "-B", str(build_dir), "-DBUILD_TESTING=ON"],
            ["cmake", "--build", str(build_dir), "--parallel"],
        ]
        transcript: list[str] = []
        for command in commands:
            ok, output = self.run(command)
            transcript.append(f"$ {' '.join(command)}\n{output}")
            if not ok:
                return False, "\n".join(transcript)
        return True, "\n".join(transcript)

    def source_context(self) -> str:
        """Даёт модели ровно нужный контекст, а не весь репозиторий."""
        files = [
            "src/conversion/text_converter.cpp",
            "src/conversion/layout_maps.cpp",
            "include/flamentine_switcher/conversion/text_converter.h",
        ]
        parts = []
        for relative in files:
            path = ROOT / relative
            if path.exists():
                parts.append(f"--- {relative} ---\n{path.read_text(encoding='utf-8')}")
        return "\n\n".join(parts)

    def ask_llm(self, prompt: str, response_path: Path, max_tokens: int) -> str:
        """Читает streaming-ответ Ollama и сразу пишет его на диск."""
        payload = json.dumps({
            "model": CONFIG["model"], "prompt": prompt, "stream": True,
            # Для диффов нужен итог, а не длинный внутренний монолог.
            "think": False,
            "options": {
                # У установленной модели по умолчанию лишь 2048 токенов контекста,
                # чего недостаточно для ТЗ вместе с фрагментами исходников.
                "num_ctx": 8192, "num_predict": max_tokens,
                "temperature": 0.2, "top_p": 0.9,
            },
        }).encode("utf-8")
        request = urllib.request.Request(
            "http://localhost:11434/api/generate", data=payload,
            headers={"Content-Type": "application/json"}, method="POST",
        )
        try:
            with urllib.request.urlopen(request, timeout=CONFIG["timeout_seconds"]) as response:
                answer_chunks: list[str] = []
                thinking_chunks: list[str] = []
                with response_path.open("w", encoding="utf-8") as output:
                    for line in response:
                        message = json.loads(line.decode("utf-8"))
                        thinking = str(message.get("thinking", ""))
                        chunk = str(message.get("response", ""))
                        if thinking:
                            thinking_chunks.append(thinking)
                            output.write(thinking)
                        if chunk:
                            answer_chunks.append(chunk)
                            output.write(chunk)
                        if thinking or chunk:
                            output.flush()
                # Патч должен извлекаться из финального ответа. Если модель по
                # какой-то причине вернула только reasoning, сохраняем и его как
                # диагностический результат, а не выдаём ложную пустоту.
                return "".join(answer_chunks) or "".join(thinking_chunks)
        except (urllib.error.URLError, json.JSONDecodeError, OSError) as error:
            error_text = f"__LLM_ERROR__: {error}"
            response_path.write_text(error_text + "\n", encoding="utf-8")
            return error_text

    @staticmethod
    def function_range(source: str, signature: str) -> tuple[int, int] | None:
        start = source.find(signature)
        if start < 0:
            return None
        opening = source.find("{", start)
        if opening < 0:
            return None
        depth = 0
        for index in range(opening, len(source)):
            if source[index] == "{":
                depth += 1
            elif source[index] == "}":
                depth -= 1
                if depth == 0:
                    return start, index + 1
        return None

    def current_function(self, name: str) -> str:
        signature = dict(FRAGMENTS)[name]
        source = (ROOT / "src/conversion/text_converter.cpp").read_text(encoding="utf-8")
        bounds = self.function_range(source, signature)
        return source[bounds[0]:bounds[1]] if bounds else "<function not found>"

    @staticmethod
    def extract_function(answer: str, name: str) -> str | None:
        match = re.search(
            rf'<function name="{re.escape(name)}">\s*\n?(.*?)\n?\s*</function>', answer, flags=re.DOTALL
        )
        return match.group(1) if match else None

    def apply_function(self, name: str, replacement: str) -> tuple[bool, str]:
        signature = dict(FRAGMENTS)[name]
        if len(replacement) < 80 or signature not in replacement:
            return False, "Неполная замена функции или неверная сигнатура."
        source_path = ROOT / "src/conversion/text_converter.cpp"
        source = source_path.read_text(encoding="utf-8")
        bounds = self.function_range(source, signature)
        if not bounds:
            return False, f"Не найдена текущая функция {name}."
        if replacement.strip() == source[bounds[0]:bounds[1]].strip():
            return False, "Модель вернула функцию без изменений."
        candidate = source[:bounds[0]] + replacement.rstrip() + source[bounds[1]:]
        (self.state_dir / f"before_iter_{self.iteration}_{name}.cpp").write_text(source, encoding="utf-8")
        source_path.write_text(candidate, encoding="utf-8")
        ok, output = self.run(["git", "diff", "--check", "--", "src/conversion/text_converter.cpp"])
        if not ok:
            source_path.write_text(source, encoding="utf-8")
            return False, output
        return True, ""

    def make_review_prompt(self, task: str) -> str:
        return f"""Ты ведущий C++20/Qt6 code reviewer. Сопоставь ТЗ с РЕАЛЬНЫМ
кодом ниже. Не придумывай тесты и не пиши diff. Найди конкретные несоответствия,
укажи точные файлы/функции и минимальные исправления. Заверши ответ ровно одной
строкой `VERDICT: NEEDS_CHANGES` либо `VERDICT: COMPLIANT`.

ТЗ:
{task}

Исходный код:
{self.source_context()}
"""

    def make_function_prompt(self, task: str, name: str, build_output: str) -> str:
        return f"""Исправь ОДНУ функцию C++20/Qt6 проекта согласно ТЗ и review.
Не пиши diff, рассуждения, markdown или другие функции. Верни только новую полную
функцию строго в формате:
<function name="{name}">
...код функции, включая сигнатуру...
</function>
Нельзя менять заголовки, CMake, тесты или другие файлы.
Нельзя добавлять новый enum. Для случая «не менять» используй уже существующий
`ConversionDirection::AutoDetect`: `autoDirection` может вернуть его при равенстве,
а `convertText` должен в таком случае вернуть исходный текст.

ТЗ:
{task}

Заключение предыдущего code review:
{self.review[-4000:]}

Текущая функция `{name}`:
{self.current_function(name)}

Последний вывод сборки:
{build_output[-2000:]}
"""

    def log(self, text: str) -> None:
        with CONFIG["log_file"].open("a", encoding="utf-8") as log:
            log.write(f"\n=== {datetime.now().isoformat()} / итерация {self.iteration} ===\n{text}\n")

    def model_response_path(self) -> Path:
        safe_phase = "".join(char if char.isalnum() or char == "_" else "_" for char in self.phase)
        return self.state_dir / f"llm_iter_{self.iteration:03d}_{safe_phase}.txt"

    def run_cycle(self, task: str) -> int:
        if self.finished:
            print("Предыдущий запуск уже завершён. Используйте --restart для нового цикла.")
            return 0 if self.success else 1

        built, output = self.run_build()
        self.last_output = output
        self.log(output)
        while self.max_iterations == 0 or self.iteration < self.max_iterations:
            self.iteration += 1
            limit = "∞" if self.max_iterations == 0 else str(self.max_iterations)
            print(f"🔄 Итерация {self.iteration}/{limit}, этап {self.phase}")
            response_path = self.model_response_path()
            if self.phase == "code_review":
                answer = self.ask_llm(self.make_review_prompt(task), response_path, max_tokens=1800)
                if not answer.startswith("__LLM_ERROR__"):
                    self.review = answer.strip()
                    (self.state_dir / "code_review.md").write_text(self.review + "\n", encoding="utf-8")
                    if "VERDICT: COMPLIANT" in self.review:
                        if built:
                            self.finished, self.success = True, True
                            self.save_state()
                            print("🎉 Code review не нашёл несоответствий, сборка успешна.")
                            return 0
                        self.phase = "function_patch"
                        self.fragment_index = 0
                    else:
                        self.phase = "function_patch"
                        self.fragment_index = 0
                    self.save_state()
                    print("🔎 Ревью кода сохранено; начинаю исправлять найденные несоответствия.")
                    continue
            else:
                name = FRAGMENTS[self.fragment_index][0]
                answer = self.ask_llm(
                    self.make_function_prompt(task, name, self.last_output), response_path, max_tokens=1200
                )
            if answer.startswith("__LLM_ERROR__"):
                self.last_output = answer
                self.log(answer)
                self.save_state()
                if self.max_iterations == 0:
                    print("⚠️ Ollama недоступна; повтор через 30 секунд.")
                    time.sleep(30)
                    continue
                break
            name = FRAGMENTS[self.fragment_index][0]
            replacement = self.extract_function(answer, name)
            if replacement is None:
                self.last_output = f"Замена отклонена: модель не вернула блок функции {name}."
                self.log(self.last_output)
                self.save_state()
                continue
            applied, details = self.apply_function(name, replacement)
            if not applied:
                self.last_output = f"Замена отклонена:\n{details}"
                self.log(self.last_output)
                self.save_state()
                continue
            built, self.last_output = self.run_build()
            self.log(self.last_output)
            self.save_state()
            if built:
                self.fragment_index += 1
                self.phase = "code_review" if self.fragment_index == len(FRAGMENTS) else "function_patch"
                self.save_state()
                print("✅ Код собирается; продолжаю следующий короткий шаг.")
            time.sleep(2)

        self.finished, self.success = True, False
        self.save_state()
        if self.max_iterations == 0:
            print("❌ Воркер остановлен до успешной проверки.")
        else:
            print("❌ Лимит итераций исчерпан; последний применённый патч и логи сохранены в night_build/.")
        return 1


def main() -> int:
    parser = argparse.ArgumentParser(description="Ночной code-review/CMake worker с Ollama")
    parser.add_argument("--restart", action="store_true", help="игнорировать сохранённое состояние")
    parser.add_argument(
        "--max-iterations", type=int, default=None,
        help="число попыток; 0 — без лимита (останавливается только на зелёных проверках)",
    )
    args = parser.parse_args()
    if args.max_iterations is not None and args.max_iterations < 0:
        parser.error("--max-iterations должен быть неотрицательным")
    task_file = ROOT / "task.txt"
    if not task_file.exists():
        print(f"Не найдено ТЗ: {task_file}", file=sys.stderr)
        return 2
    return NightBuilder(restart=args.restart, max_iterations=args.max_iterations).run_cycle(
        task_file.read_text(encoding="utf-8")
    )


if __name__ == "__main__":
    raise SystemExit(main())
