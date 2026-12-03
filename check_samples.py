#!/usr/bin/env python3
# check_samples.py — минимальный чекер для цикла "исправь-проверь"

import sys
import subprocess

# Примеры: (входная_строка, ожидаемый_результат)
SAMPLES = [
    ("зачал", "zaxal"),
    ("привет world", "ghbdtn world"),   # целевая английская
    ("ghbdtn мир", "привет мир"),      # целевая русская
    ("Hello, мир!", "Hello, мир!"),    # не меняем, если нельзя определить
    ("ПрИвЕт", "GhBdEt"),              # регистр
    ("123!@#", "123!@#"),
]

def run_converter(input_text):
    """Запускает вашу программу/функцию и возвращает вывод."""
    # Если у вас есть исполняемый файл, запускаем его:
    # result = subprocess.run(["./flamentine-switcher", "--convert", input_text],
    #                         capture_output=True, text=True)
    # return result.stdout.strip()

    # Если это библиотека, импортируйте и вызывайте:
    # from src.conversion.text_converter import convert_mixed_layout
    # return convert_mixed_layout(input_text)

    # Пока заглушка:
    return input_text  # Вместо реального вызова

def check_all():
    errors = []
    for inp, expected in SAMPLES:
        out = run_converter(inp)
        if out != expected:
            errors.append(f"Вход: '{inp}' → ожидалось '{expected}', получено '{out}'")
    if errors:
        print("\n".join(errors))
        return False
    else:
        print("Все примеры пройдены!")
        return True

if __name__ == "__main__":
    success = check_all()
    sys.exit(0 if success else 1)
