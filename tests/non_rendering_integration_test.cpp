// Linked against the application objects so these exercise the actual INI,
// resource, Hunspell and PCRE2 implementations.
#include <QApplication>
#include <QDir>
#include <QFile>
#include <QTemporaryDir>
#include <future>
#include <stdexcept>

#include "Misc/SettingsStore.h"

namespace {
void require(bool ok, const char *message)
{
    if (!ok) throw std::runtime_error(message);
}

void settingsScopes(const QString &root)
{
    {
        SettingsStore outer;
        outer.beginGroup("outer");
        outer.setValue("item", 12);
        SettingsStore nested;
        require(nested.group().isEmpty() && nested.value("outer/item") == 12, "Nested settings leaked groups");
        nested.beginGroup("inner");
        nested.setValue("item", 23);
        require(outer.value("item") == 12, "Nested settings changed the outer cursor");
    }
    SettingsStore next;
    require(next.group().isEmpty() && next.value("inner/item") == 23, "Idle cursor was not reset");
    auto *idle = &next.backend();
    {
        SettingsStore other(root + "/independent.ini");
        require(!other.contains("outer/item"), "Custom file leaked preferences");
        other.setValue("outer/item", 99);
    }
    require(next.value("outer/item") == 12, "Custom settings modified defaults");
    auto write = std::async(std::launch::async, [idle] {
        SettingsStore worker;
        require(&worker.backend() != idle, "Worker borrowed GUI settings");
        worker.beginWriteArray("entries");
        worker.setArrayIndex(0);
        worker.setValue("value", 123);
        worker.endArray();
    });
    write.get();
    next.sync();
    require(next.beginReadArray("entries") == 1, "Worker array was not saved");
    next.setArrayIndex(0);
    require(next.value("value") == 123, "Worker value corrupted");
    next.endArray();
    QSettings *previous = nullptr;
    for (int i = 0; i < 1000; ++i) {
        SettingsStore settings;
        require(!previous || previous == &settings.backend(), "Repeated reads did not reuse the backend");
        previous = &settings.backend();
        require(settings.value("outer/item") == 12, "Repeated read failed");
    }
}
}

int main(int argc, char **argv)
{
    QTemporaryDir scratch;
    if (!scratch.isValid() || qEnvironmentVariableIsEmpty("SIGIL_PREFS_DIR")) return 2;
    QApplication app(argc, argv);
    try {
        settingsScopes(scratch.path());
    } catch (const std::exception &error) {
        qCritical("%s", error.what());
        return 1;
    }
    return 0;
}
