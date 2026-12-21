#pragma once
#include <QString>
namespace Devout {
class DesktopIntegration {
public:
    static void install(const QString &home, bool allowConfigSymlinks = false);
    static void installShortcuts(const QString &home, bool allowConfigSymlinks = false);
    static void uninstall(const QString &home);
};
}
