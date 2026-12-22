package com.muyrec.rr64editor;

import android.app.Activity;
import android.app.AlertDialog;
import android.content.ActivityNotFoundException;
import android.content.Intent;
import android.graphics.Bitmap;
import android.graphics.ImageDecoder;
import android.graphics.BitmapFactory;
import android.net.Uri;
import android.opengl.GLSurfaceView;
import android.os.Build;
import android.os.Bundle;
import android.text.InputFilter;
import android.text.InputType;
import android.view.MotionEvent;
import android.view.WindowInsets;
import android.view.WindowManager;
import android.view.inputmethod.EditorInfo;
import android.widget.EditText;
import android.widget.FrameLayout;
import java.io.ByteArrayOutputStream;
import java.io.InputStream;
import java.io.OutputStream;
import javax.microedition.khronos.egl.EGLConfig;
import javax.microedition.khronos.opengles.GL10;

/** Android shell: a GL surface plus the system's own file pickers and text box. The editor itself is native code. */
public class EditorActivity extends Activity implements GLSurfaceView.Renderer {
    static { System.loadLibrary("rr64editor"); }
    private static final int SAVE = 100;
    private GLSurfaceView view;
    private byte[] pending;
    private long last;

    private native void init(String dir, float scale);
    private native void glInit();
    private native void resize(int w, int h, int l, int t, int r, int b);
    private native boolean frame(float dt);
    private native void pointer(int action, int id, float x, float y, int button);
    private native void wheel(float n, float x, float y);
    private native void file(int kind, byte[] data);
    private native void saved(boolean ok, String what);
    private native void text(String value);
    private native void key(char k);
    private native boolean back();
    private native void pause();

    @Override protected void onCreate(Bundle b) {
        super.onCreate(b);
        view = new GLSurfaceView(this);
        view.setEGLContextClientVersion(3);
        view.setEGLConfigChooser(8, 8, 8, 0, 24, 0);
        view.setPreserveEGLContextOnPause(true);
        init(getFilesDir().getAbsolutePath() + "/", getResources().getDisplayMetrics().density);
        view.setRenderer(this);
        view.setRenderMode(GLSurfaceView.RENDERMODE_WHEN_DIRTY);
        FrameLayout f = new FrameLayout(this);
        f.addView(view);
        f.setOnApplyWindowInsetsListener((v, i) -> {      // keep clear of bars and camera holes on every version
            int l, t, r, bt;
            if (Build.VERSION.SDK_INT >= 30) { android.graphics.Insets n = i.getInsets(WindowInsets.Type.systemBars() | WindowInsets.Type.displayCutout()); l = n.left; t = n.top; r = n.right; bt = n.bottom; }
            else { l = i.getSystemWindowInsetLeft(); t = i.getSystemWindowInsetTop(); r = i.getSystemWindowInsetRight(); bt = i.getStableInsetBottom(); }
            v.setPadding(l, t, r, bt);
            return i;
        });
        if (Build.VERSION.SDK_INT >= 30) getWindow().setDecorFitsSystemWindows(false);
        else f.setSystemUiVisibility(android.view.View.SYSTEM_UI_FLAG_LAYOUT_STABLE | android.view.View.SYSTEM_UI_FLAG_LAYOUT_FULLSCREEN | android.view.View.SYSTEM_UI_FLAG_LAYOUT_HIDE_NAVIGATION);
        setContentView(f);
        view.setOnTouchListener((v, e) -> { touch(e); return true; });
        view.setOnGenericMotionListener((v, e) -> { if (e.getActionMasked() != MotionEvent.ACTION_SCROLL) return false; float n = e.getAxisValue(MotionEvent.AXIS_VSCROLL), x = e.getX(), y = e.getY(); run(() -> wheel(n, x, y)); return true; });
    }

    /** Everything the editor does happens on the drawing thread. */
    private void run(Runnable r) { view.queueEvent(r); view.requestRender(); }

    private void touch(MotionEvent e) {
        int a = e.getActionMasked(), i = e.getActionIndex();
        int b = (e.getButtonState() & (MotionEvent.BUTTON_SECONDARY | MotionEvent.BUTTON_TERTIARY)) != 0 ? 1 : 0;
        if (a == MotionEvent.ACTION_MOVE || a == MotionEvent.ACTION_CANCEL) {
            int n = e.getPointerCount(); int[] id = new int[n]; float[] x = new float[n], y = new float[n];
            for (int k = 0; k < n; k++) { id[k] = e.getPointerId(k); x[k] = e.getX(k); y[k] = e.getY(k); }
            int act = a == MotionEvent.ACTION_MOVE ? 1 : 3;
            run(() -> { for (int k = 0; k < id.length; k++) pointer(act, id[k], x[k], y[k], 0); });
        } else {
            int act = a == MotionEvent.ACTION_DOWN || a == MotionEvent.ACTION_POINTER_DOWN ? 0 : a == MotionEvent.ACTION_UP || a == MotionEvent.ACTION_POINTER_UP ? 2 : -1;
            if (act < 0) return;
            int id = e.getPointerId(i); float x = e.getX(i), y = e.getY(i);
            run(() -> pointer(act, id, x, y, b));
        }
    }

    @Override public void onSurfaceCreated(GL10 g, EGLConfig c) { glInit(); }
    @Override public void onSurfaceChanged(GL10 g, int w, int h) { resize(w, h, 0, 0, 0, 0); }
    @Override public void onDrawFrame(GL10 g) { long n = System.nanoTime(); float dt = last == 0 ? .016f : (n - last) / 1e9f; last = n; if (frame(dt)) view.requestRender(); }

    @Override protected void onPause() { super.onPause(); view.queueEvent(this::pause); view.onPause(); }
    @Override protected void onResume() { super.onResume(); view.onResume(); view.requestRender(); }
    @Override public void onBackPressed() { view.queueEvent(() -> { if (!back()) runOnUiThread(() -> moveTaskToBack(true)); }); view.requestRender(); }
    @Override public boolean onKeyDown(int k, android.view.KeyEvent e) {
        char c = e.isCtrlPressed() ? k == android.view.KeyEvent.KEYCODE_Z ? (e.isShiftPressed() ? 'y' : 'z') : k == android.view.KeyEvent.KEYCODE_Y ? 'y' : k == android.view.KeyEvent.KEYCODE_S ? 's' : 0 : k == android.view.KeyEvent.KEYCODE_FORWARD_DEL ? 'd' : k == android.view.KeyEvent.KEYCODE_ESCAPE ? 'e' : 0;
        if (c == 0) return super.onKeyDown(k, e);
        run(() -> key(c)); return true;
    }

    // ---- called from native code, on the drawing thread ----
    void openFile(int kind) {
        runOnUiThread(() -> { Intent i = new Intent(Intent.ACTION_OPEN_DOCUMENT); i.addCategory(Intent.CATEGORY_OPENABLE); i.setType(kind == 2 ? "image/*" : "*/*"); launch(i, kind); });
    }
    void saveFile(String name, byte[] data) {
        runOnUiThread(() -> { pending = data; Intent i = new Intent(Intent.ACTION_CREATE_DOCUMENT); i.addCategory(Intent.CATEGORY_OPENABLE); i.setType(name.endsWith(".png") ? "image/png" : name.endsWith(".json") ? "application/json" : "application/octet-stream"); i.putExtra(Intent.EXTRA_TITLE, name); launch(i, SAVE); });
    }
    private void launch(Intent i, int code) { try { startActivityForResult(i, code); } catch (ActivityNotFoundException e) { run(() -> saved(false, "This phone has no file picker app.")); } }
    void askText(String title, String value, boolean number) {
        runOnUiThread(() -> {
            EditText t = new EditText(this); t.setSingleLine(); t.setText(value); t.selectAll(); t.setImeOptions(EditorInfo.IME_ACTION_DONE | EditorInfo.IME_FLAG_NO_EXTRACT_UI);
            t.setInputType(number ? InputType.TYPE_CLASS_NUMBER | InputType.TYPE_NUMBER_FLAG_SIGNED | InputType.TYPE_NUMBER_FLAG_DECIMAL : InputType.TYPE_CLASS_TEXT | InputType.TYPE_TEXT_FLAG_NO_SUGGESTIONS);
            t.setFilters(new InputFilter[]{new InputFilter.LengthFilter(60)});
            FrameLayout f = new FrameLayout(this); int p = (int) (20 * getResources().getDisplayMetrics().density); f.setPadding(p, p / 2, p, 0); f.addView(t);
            AlertDialog d = new AlertDialog.Builder(this, android.R.style.Theme_Material_Dialog_Alert).setTitle(title).setView(f).setPositiveButton("OK", (q, w) -> { String s = t.getText().toString(); run(() -> text(s)); }).setNegativeButton("Cancel", null).create();
            t.setOnEditorActionListener((v, a, e) -> { d.getButton(AlertDialog.BUTTON_POSITIVE).performClick(); return true; });
            d.getWindow().setSoftInputMode(WindowManager.LayoutParams.SOFT_INPUT_STATE_ALWAYS_VISIBLE | WindowManager.LayoutParams.SOFT_INPUT_ADJUST_RESIZE); d.show(); t.requestFocus();
        });
    }

    @Override protected void onActivityResult(int code, int result, Intent data) {
        super.onActivityResult(code, result, data);
        Uri u = result == RESULT_OK && data != null ? data.getData() : null; byte[] d = pending; if (code == SAVE) pending = null;
        if (u == null) return;
        new Thread(() -> {                                 // cloud files can be slow, so not on the UI thread
            if (code == SAVE) {
                boolean ok = false; try (OutputStream o = getContentResolver().openOutputStream(u, "wt")) { if (d != null && o != null) { o.write(d); ok = true; } } catch (Exception | OutOfMemoryError e) { ok = false; }
                boolean good = ok; run(() -> saved(good, good ? name(u) : "That file could not be written. Try another folder.")); return;
            }
            byte[] b = new byte[0];
            try { b = code == 2 ? image(u) : read(u); } catch (Exception | OutOfMemoryError e) { b = new byte[0]; }
            byte[] r = b; run(() -> file(code, r));
        }).start();
    }
    private String name(Uri u) { try (android.database.Cursor c = getContentResolver().query(u, new String[]{android.provider.OpenableColumns.DISPLAY_NAME}, null, null, null)) { if (c != null && c.moveToFirst() && c.getString(0) != null) return c.getString(0); } catch (Exception e) { } return "the file"; }
    private byte[] read(Uri u) throws Exception {
        try (InputStream in = getContentResolver().openInputStream(u)) { ByteArrayOutputStream o = new ByteArrayOutputStream(); byte[] t = new byte[1 << 16]; int n; while ((n = in.read(t)) > 0) { o.write(t, 0, n); if (o.size() > 0x8000000) throw new Exception("too big"); } return o.toByteArray(); }
    }
    /** Any picture Android can open (HEIC, WebP, rotated photos) goes to the editor as a small PNG. */
    private byte[] image(Uri u) throws Exception {
        Bitmap m;
        if (Build.VERSION.SDK_INT >= 28) m = ImageDecoder.decodeBitmap(ImageDecoder.createSource(getContentResolver(), u), (d, i, s) -> { d.setAllocator(ImageDecoder.ALLOCATOR_SOFTWARE); int k = Math.max(i.getSize().getWidth(), i.getSize().getHeight()); if (k > 1024) d.setTargetSampleSize((k + 1023) / 1024); });
        else { byte[] b = read(u); m = BitmapFactory.decodeByteArray(b, 0, b.length); }
        ByteArrayOutputStream o = new ByteArrayOutputStream(); m.compress(Bitmap.CompressFormat.PNG, 100, o); return o.toByteArray();
    }
}
