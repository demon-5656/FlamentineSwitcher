---
tags:
  - flamentine-switcher
  - kde
  - x11
  - wayland
---

# KDE Plasma: X11 и Wayland

## X11

Полный ручной сценарий реализуется через Xlib/XKB/XInput/XTest:

- чтение и переключение активной раскладки;
- глобальные горячие клавиши;
- определение активного окна для правил и памяти раскладки;
- `Ctrl+C` / `Ctrl+V` для копирования и замены выделения.

Точка входа реализации: `src/backends/*/x11_*`.

## Wayland

Wayland намеренно не даёт приложению прозрачно перехватывать общий ввод. Поэтому поддержан только безопасный ручной путь:

- раскладка читается и переключается через Plasma D-Bus `org.kde.KeyboardLayouts`;
- Custom Shortcut KDE запускает маленький D-Bus-клиент `--transliterate-selection`;
- backend `NoopTextInputBackend` использует `ydotool` для отправки `Ctrl+C` и `Ctrl+V`;
- буфер читается через Plasma Klipper или Qt clipboard.

Для Wayland требуется запущенный `ydotoold`; второй экземпляр демона запускать не нужно.

## Ограничения

- нет X11-подобного глобального перехвата вводимых слов;
- нет прозрачного редактирования текста в чужих приложениях;
- действие работает только если приложение принимает обычные Copy/Paste.

Ссылки: [KDE integration](../docs/kde-integration.md), [Wayland limitations](../docs/wayland-limitations.md).
