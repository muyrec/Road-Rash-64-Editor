// Just enough JSON to read project files.
#pragma once
#include "core.h"
#include <cstdlib>
struct Json {
    enum T { Null, Num, Str, Arr, Obj } t = Null; double n = 0; std::string s; std::vector<Json> a; std::map<std::string, Json> o;
    Json &operator[](const char *k) { return o[k]; }
    static Json parse(const std::string &s) { const char *p = s.c_str(); Json j = val(p, 0); ws(p); if (*p) fail(); return j; }
private:
    [[noreturn]] static void fail() { throw Error("That is not a project file."); }
    static void ws(const char *&p) { while (*p == ' ' || *p == '\n' || *p == '\r' || *p == '\t') p++; }
    static std::string str(const char *&p) { std::string r; for (p++; *p != '"'; p++) { if (!*p) fail(); if (*p == '\\' && !*++p) fail(); r += *p; } p++; return r; }
    static Json val(const char *&p, int depth) {
        ws(p); Json j; if (depth > 8) fail();
        if (*p == '"') { j.t = Str; j.s = str(p); }
        else if (*p == '[') { j.t = Arr; p++; ws(p); if (*p == ']') { p++; return j; } for (;;) { j.a.push_back(val(p, depth + 1)); ws(p); if (*p == ',') p++; else if (*p == ']') { p++; break; } else fail(); } }
        else if (*p == '{') { j.t = Obj; p++; ws(p); if (*p == '}') { p++; return j; } for (;;) { ws(p); if (*p != '"') fail(); std::string k = str(p); ws(p); if (*p++ != ':') fail(); j.o[k] = val(p, depth + 1); ws(p); if (*p == ',') p++; else if (*p == '}') { p++; break; } else fail(); } }
        else if (!strncmp(p, "null", 4)) p += 4;
        else { char *e; j.t = Num; j.n = strtod(p, &e); if (e == p) fail(); p = e; }
        return j;
    }
};
