#pragma once

#include <QStringList>

// The `vibe` command: list, clone, start, stop, doctor. None of it needs a
// display, so it runs before anything of the window exists.
class Cli {
public:
    // Whether these arguments are a command to run here instead of the window.
    static bool handles(const QStringList &args);
    static int run(int argc, char **argv);
    static QString help();

private:
    static int list(bool json);
    static int clone(const QString &name);
    static int startStop(const QString &name, bool start, bool yes);
    static int doctor(bool json);
    static int installGh();
};
