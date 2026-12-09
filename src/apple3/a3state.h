/*
 * BMApple3 - saved states: one routine per part of the machine, used both
 * to save and to load (StateFile reads or writes as it was opened).
 *
 * A state is for the build that saved it: values go to the file as they
 * are in memory, and the header holds a version and the sizes of the
 * structures, so a state from another build is refused rather than
 * misread.
 *
 * Copyright (C) 2026 jhonnaker1. GNU General Public License version 3 or later.
 */
#pragma once

#include <cstdint>
#include <cstdio>
#include <string>

class StateFile {
public:
    FILE *f = nullptr;
    bool loading = false;
    bool ok = true;

    void io(void *p, size_t n)
    {
        if (!ok || n == 0) return;
        ok = loading ? fread(p, 1, n, f) == n : fwrite(p, 1, n, f) == n;
    }
    template <class T> void v(T &x) { io(&x, sizeof x); }
    void b(bool &x) { uint8_t t = x; v(t); x = t != 0; }
    void str(std::string &s)
    {
        uint32_t n = (uint32_t)s.size();
        v(n);
        if (!ok) return;
        if (loading) {
            if (n > 4096) { ok = false; return; }
            s.assign(n, '\0');
        }
        io(&s[0], n);
    }
    /* a tag between parts: a file cut short or out of step is refused */
    void tag(const char *t)
    {
        char buf[4];
        for (int i = 0; i < 4; i++) buf[i] = t[i];
        io(buf, 4);
        if (loading && ok)
            for (int i = 0; i < 4; i++)
                if (buf[i] != t[i]) {
                    fprintf(stderr, "BMApple3: the state isn't as expected at %.4s (%.4s)\n", t, buf);
                    ok = false;
                    break;
                }
    }
};

/* a bitfield: through a temporary */
#define STATE_BIT(s, field) do { bool t_ = (field); (s).b(t_); (field) = t_; } while (0)
