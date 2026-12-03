#include "flamentine_switcher/services/autostart_service.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QSaveFile>
#include <QStandardPaths>

namespace FlamentineSwitcher::Services {
namespace {

QString quoteDesktopExecArgument(QString value) {
    value.replace(QStringLiteral("\\"), QStringLiteral("\\\\\\\\"));
    value.replace(QStringLiteral("\""), QStringLiteral("\\\""));
    value.replace(QStringLiteral("$"), QStringLiteral("\\$"));
    value.replace(QStringLiteral("`"), QStringLiteral("\\`"));
    value.replace(QStringLiteral("%"), QStringLiteral("%%"));
    return QStringLiteral("\"") + value + QStringLiteral("\"");
}

QString quoteShellArgument(QString value) {
    value.replace(QStringLiteral("'"), QStringLiteral("'\"'\"'"));
    return QStringLiteral("'") + value + QStringLiteral("'");
}

bool removeFileIfPresent(const QString& path, QString& error) {
    QFile file(path);
    if (!file.exists() || file.remove()) {
        return true;
    }
    error = file.errorString();
    return false;
}

}  // namespace

bool AutostartService::isEnabled() const {
    return QFile::exists(desktopFilePath());
}

bool AutostartService::setEnabled(const bool enabled) const {
    lastError_.clear();

    if (enabled) {
        return writeStartupScript() && writeDesktopFile();
    }

    QString error;
    if (!removeFileIfPresent(desktopFilePath(), error) || !removeFileIfPresent(startupScriptPath(), error)) {
        lastError_ = QStringLiteral("Failed to remove autostart entry: %1").arg(error);
        return false;
    }

    return true;
}

QString AutostartService::desktopFilePath() const {
    return QStandardPaths::writableLocation(QStandardPaths::ConfigLocation)
        + QStringLiteral("/autostart/org.flamentineswitcher.desktop");
}

QString AutostartService::lastError() const {
    return lastError_;
}

QString AutostartService::startupScriptPath() const {
    return QStandardPaths::writableLocation(QStandardPaths::ConfigLocation)
        + QStringLiteral("/FlamentineSwitcher/autostart-launcher.sh");
}

bool AutostartService::writeStartupScript() const {
    const QString path = startupScriptPath();
    QFileInfo info(path);
    QDir().mkpath(info.dir().absolutePath());
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Text)) {
        lastError_ = QStringLiteral("Failed to open autostart launcher: %1").arg(file.errorString());
        return false;
    }

    const QString executable = QCoreApplication::applicationFilePath();
    if (executable.isEmpty()) {
        lastError_ = QStringLiteral("Unable to determine the FlamentineSwitcher executable path");
        return false;
    }

    const QString script = QStringLiteral("#!/bin/sh\n"
                              "attempt=0\n"
                              "while [ \"$attempt\" -lt 100 ]; do\n"
                              "  plasmashell_pid=$(systemctl --user show plasma-plasmashell.service -p MainPID --value 2>/dev/null || true)\n"
                              "  if [ -n \"$plasmashell_pid\" ] && [ \"$plasmashell_pid\" -gt 0 ] && [ -r \"/proc/$plasmashell_pid/environ\" ]; then\n"
                              "    environment_file=\"/proc/$plasmashell_pid/environ\"\n"
                              "    WAYLAND_DISPLAY=$(grep -z -m 1 '^WAYLAND_DISPLAY=' \"$environment_file\" | cut -z -d= -f2- | tr -d '\\000')\n"
                              "    XDG_SESSION_TYPE=$(grep -z -m 1 '^XDG_SESSION_TYPE=' \"$environment_file\" | cut -z -d= -f2- | tr -d '\\000')\n"
                              "    DISPLAY=$(grep -z -m 1 '^DISPLAY=' \"$environment_file\" | cut -z -d= -f2- | tr -d '\\000')\n"
                              "    XDG_CURRENT_DESKTOP=$(grep -z -m 1 '^XDG_CURRENT_DESKTOP=' \"$environment_file\" | cut -z -d= -f2- | tr -d '\\000')\n"
                              "  else\n"
                              "    WAYLAND_DISPLAY=\n"
                              "    XDG_SESSION_TYPE=\n"
                              "    DISPLAY=\n"
                              "    XDG_CURRENT_DESKTOP=\n"
                              "  fi\n"
                              "  if [ -n \"$WAYLAND_DISPLAY\" ] && [ \"$XDG_SESSION_TYPE\" = wayland ]; then\n"
                              "    export WAYLAND_DISPLAY XDG_SESSION_TYPE DISPLAY XDG_CURRENT_DESKTOP\n"
                              "    exec %1\n"
                              "  fi\n"
                              "  if [ -n \"$DISPLAY\" ] && [ \"$XDG_SESSION_TYPE\" = x11 ]; then\n"
                              "    export DISPLAY XDG_SESSION_TYPE XDG_CURRENT_DESKTOP\n"
                              "    exec %1\n"
                              "  fi\n"
                              "  attempt=$((attempt + 1))\n"
                              "  sleep 0.1\n"
                              "done\n"
                              "echo 'FlamentineSwitcher: graphical session environment was not imported' >&2\n"
                              "exit 1\n")
                               .arg(quoteShellArgument(executable));
    if (file.write(script.toUtf8()) != script.toUtf8().size() || !file.commit()) {
        lastError_ = QStringLiteral("Failed to save autostart launcher: %1").arg(file.errorString());
        return false;
    }
    if (!QFile::setPermissions(path,
                               QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner |
                                   QFileDevice::ReadGroup | QFileDevice::ExeGroup |
                                   QFileDevice::ReadOther | QFileDevice::ExeOther)) {
        lastError_ = QStringLiteral("Failed to make autostart launcher executable: %1").arg(path);
        return false;
    }
    return true;
}

bool AutostartService::writeDesktopFile() const {
    const QString path = desktopFilePath();
    QFileInfo info(path);
    QDir().mkpath(info.dir().absolutePath());

    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Text)) {
        lastError_ = QStringLiteral("Failed to open autostart file: %1").arg(file.errorString());
        return false;
    }

    const QString desktopEntry = QStringLiteral(
        "[Desktop Entry]\n"
        "Type=Application\n"
        "Name=FlamentineSwitcher\n"
        "Comment=Keyboard layout switcher and text conversion utility\n"
        "Exec=%1\n"
        "Icon=input-keyboard\n"
        "OnlyShowIn=KDE;\n"
        "X-KDE-autostart-phase=2\n"
        "Terminal=false\n"
        "NoDisplay=true\n")
                                     .arg(quoteDesktopExecArgument(startupScriptPath()));
    if (file.write(desktopEntry.toUtf8()) != desktopEntry.toUtf8().size() || !file.commit()) {
        lastError_ = QStringLiteral("Failed to save autostart file: %1").arg(file.errorString());
        return false;
    }
    return true;
}

}  // namespace FlamentineSwitcher::Services
