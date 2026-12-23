#pragma once

#include "backend.h"

// Fills Vibe with invented projects, for trying it, tests and screenshots.
// Nothing on the computer is read, and every action only says so.
class Demo {
public:
    // More than the usual count makes up extra repositories, to test long lists.
    static void fill(Backend &backend, int repositories = -1, const QString &page = {});
};
