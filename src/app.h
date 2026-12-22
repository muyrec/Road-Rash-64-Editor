// The editor itself. A platform (Windows, Android) creates the window and calls these.
#pragma once
#include <cstdint>
#include <string>
#include <vector>
enum FileKind { FILE_ROM, FILE_PROJECT, FILE_IMAGE };
struct Platform {
    bool touch = false;                                           // finger input and native text boxes
    std::string dataDir;                                          // private folder, ends with a slash
    void (*openFile)(FileKind) = nullptr;                         // answers with appFile()
    void (*saveFile)(const std::string &name, const std::vector<uint8_t> &data) = nullptr; // answers with appSaved()
    void (*askText)(const std::string &title, const std::string &value, bool number) = nullptr; // answers with appText()
};
void appInit(const Platform &p, float scale);
void appGlInit();                                                 // new or restored graphics context
void appResize(int w, int h, int left, int top, int right, int bottom); // window size and unsafe edges
bool appFrame(float dt);                                          // true: draw again soon
void appPointer(int action, int id, float x, float y, int button); // 0 down, 1 move, 2 up, 3 cancel; button 0 left, 1 right/middle
void appWheel(float steps, float x, float y);
void appKey(char key);                                            // z, y, s (with Ctrl), d = delete, e = escape
bool appBack();                                                   // Android Back; false: nothing to close
void appFile(FileKind k, const std::vector<uint8_t> &data);
void appSaved(bool ok, const std::string &what);
void appText(const std::string &value);
void appPause();                                                  // write unsaved work now
