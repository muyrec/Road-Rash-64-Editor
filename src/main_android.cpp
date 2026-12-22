// Joins EditorActivity.java to the editor. Everything here runs on the GL thread except init().
#include <jni.h>
#include "app.h"
static JavaVM *vm; static jobject act;
static JNIEnv *env() { JNIEnv *e = nullptr; vm->GetEnv((void **)&e, JNI_VERSION_1_6); return e; }
static jmethodID method(JNIEnv *e, const char *n, const char *s) { jclass c = e->GetObjectClass(act); jmethodID m = e->GetMethodID(c, n, s); e->DeleteLocalRef(c); return m; }
static std::string str(JNIEnv *e, jstring s) { const char *p = e->GetStringUTFChars(s, nullptr); std::string r = p ? p : ""; if (p) e->ReleaseStringUTFChars(s, p); return r; }
static void openFile(FileKind k) { JNIEnv *e = env(); e->CallVoidMethod(act, method(e, "openFile", "(I)V"), (jint)k); }
static void saveFile(const std::string &n, const std::vector<uint8_t> &d) { JNIEnv *e = env(); jbyteArray a = e->NewByteArray((jsize)d.size()); if (!a) { e->ExceptionClear(); appSaved(false, "This phone is low on memory. Close other apps and try again."); return; } e->SetByteArrayRegion(a, 0, (jsize)d.size(), (const jbyte *)d.data()); jstring s = e->NewStringUTF(n.c_str()); e->CallVoidMethod(act, method(e, "saveFile", "(Ljava/lang/String;[B)V"), s, a); e->DeleteLocalRef(s); e->DeleteLocalRef(a); }
static void askText(const std::string &t, const std::string &v, bool num) { JNIEnv *e = env(); jstring a = e->NewStringUTF(t.c_str()), b = e->NewStringUTF(v.c_str()); e->CallVoidMethod(act, method(e, "askText", "(Ljava/lang/String;Ljava/lang/String;Z)V"), a, b, (jboolean)num); e->DeleteLocalRef(a); e->DeleteLocalRef(b); }
#define J(r, n) extern "C" JNIEXPORT r JNICALL Java_com_muyrec_rr64editor_EditorActivity_##n
J(void, init)(JNIEnv *e, jobject o, jstring dir, jfloat scale) { e->GetJavaVM(&vm); if (act) e->DeleteGlobalRef(act); bool again = act; act = e->NewGlobalRef(o); if (again) return; Platform p; p.touch = true; p.dataDir = str(e, dir); p.openFile = openFile; p.saveFile = saveFile; p.askText = askText; appInit(p, scale); }
J(void, glInit)(JNIEnv *, jobject) { appGlInit(); }
J(void, resize)(JNIEnv *, jobject, jint w, jint h, jint l, jint t, jint r, jint b) { appResize(w, h, l, t, r, b); }
J(jboolean, frame)(JNIEnv *, jobject, jfloat dt) { return appFrame(dt); }
J(void, pointer)(JNIEnv *, jobject, jint a, jint i, jfloat x, jfloat y, jint b) { appPointer(a, i, x, y, b); }
J(void, wheel)(JNIEnv *, jobject, jfloat n, jfloat x, jfloat y) { appWheel(n, x, y); }
J(void, file)(JNIEnv *e, jobject, jint k, jbyteArray d) { std::vector<uint8_t> v(e->GetArrayLength(d)); if (!v.empty()) e->GetByteArrayRegion(d, 0, (jsize)v.size(), (jbyte *)v.data()); appFile((FileKind)k, v); }
J(void, saved)(JNIEnv *e, jobject, jboolean ok, jstring s) { appSaved(ok, str(e, s)); }
J(void, text)(JNIEnv *e, jobject, jstring s) { appText(str(e, s)); }
J(void, key)(JNIEnv *, jobject, jchar k) { appKey((char)k); }
J(jboolean, back)(JNIEnv *, jobject) { return appBack(); }
J(void, pause)(JNIEnv *, jobject) { appPause(); }
