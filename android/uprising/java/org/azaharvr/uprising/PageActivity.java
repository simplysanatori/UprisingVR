package org.azaharvr.uprising;

import android.os.Bundle;
import android.os.Handler;
import android.os.Looper;
import android.os.Process;

import java.io.File;

/** A page before the game, in a process of its own (the manifest's android:process). */
public final class PageActivity extends UprisingActivity {
    static final String PAGE = "page";
    static final String GAME = "game";

    /** How long a page has to be up before it counts as opened. */
    private static final long OPENED_MS = 5000;

    private boolean mOver = false; // the page isn't to run, or has ended

    @Override
    protected void onCreate(Bundle saved) {
        // Android keeps an activity that was in the background when its process ended, and makes it
        // again. What the page was doing is gone: as any other crash.
        mOver = saved != null;
        setResult(mOver ? RESULT_CANCELED : RESULT + QUIT);
        super.onCreate(saved);
        if (mOver) {
            finish();
        }
    }

    /** There from a page's start until it has opened: left over, opening it took the app down. */
    static File opening(android.content.Context context) {
        return new File(context.getFilesDir(), "page-opening");
    }

    @Override
    protected void onResume() {
        super.onResume();
        new Handler(Looper.getMainLooper()).postDelayed(() -> opening(this).delete(), OPENED_MS);
    }

    @Override
    protected void onPause() {
        opening(this).delete(); // left, not crashed
        super.onPause();
    }

    @Override
    protected boolean waitsForFileAccess() {
        return false; // the game's activity has
    }

    @Override
    protected void startNative() {
        if (!mOver) {
            super.startNative();
        }
    }

    @Override
    protected void runNative(String nativeLibDir, String filesDir, String externalDir) {
        int code = CRASHED; // and RESULT_CANCELED then
        try {
            code = run(nativeLibDir, filesDir, externalDir, getIntent().getStringExtra(PAGE),
                    getIntent().getStringExtra(GAME));
        } finally {
            leave(code);
        }
    }

    /** The program's thread: the page has ended with this code, and its process is to go. */
    void leave(final int code) {
        runOnUiThread(() -> {
            mOver = true;
            setResult(RESULT + code);
            finish();
            // Android is in no hurry with onDestroy, and the game waits for this process to end.
            new Handler(Looper.getMainLooper()).postDelayed(
                    () -> Process.killProcess(Process.myPid()), 500);
        });
    }

    @Override
    protected void onDestroy() {
        if (mOver) { // its thread may never end (LeavePage)
            Process.killProcess(Process.myPid());
        }
        super.onDestroy();
    }
}
