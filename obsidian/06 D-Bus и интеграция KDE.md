---
tags:
  - flamentine-switcher
  - dbus
  - kde
---

# D-Bus и интеграция KDE

## Идентификаторы сервиса

```text
service:   org.flamentineswitcher.Control
path:      /org/flamentineswitcher/Control
interface: org.flamentineswitcher.Control
```

Сервис работает в session bus и создаётся вместе с постоянным экземпляром приложения.

## Методы

| Метод | Результат | Действие |
| --- | --- | --- |
| `GetCurrentLayout()` | `s` | вернуть id текущей раскладки |
| `SetLayout(s)` | `b` | переключить на id раскладки |
| `ToggleLayout()` | `b` | переключить следующую раскладку |
| `ConvertLastWord()` | `s` | механически преобразовать последний токен буфера |
| `ConvertSelection()` | `s` | преобразовать активное выделение |
| `Enable()`, `Disable()` | `b` | включить/выключить приложение |
| `OpenSettings()` | `b` | открыть настройки |

## Вызов из KDE Custom Shortcuts

Команда:

```bash
flamentine-switcher --transliterate-selection
```

Это не новый демон. Аргумент вызывает `ConvertSelection()` у уже работающего сессионного сервиса и сразу завершает процесс.

## Ручной вызов через qdbus

```bash
qdbus org.flamentineswitcher.Control /org/flamentineswitcher/Control \
  org.flamentineswitcher.Control.ConvertSelection
```

См. [полное описание API](../docs/dbus-api.md) и [[05 KDE X11 и Wayland]].
