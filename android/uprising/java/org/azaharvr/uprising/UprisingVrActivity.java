package org.azaharvr.uprising;

import android.app.ActivityManager;
import android.content.Intent;
import android.os.Bundle;
import android.os.Handler;
import android.os.Looper;
import android.os.Process;
import android.os.SystemClock;
import android.util.Log;

import java.io.File;
import java.io.IOException;
import java.util.List;

/** The app: its program runs here, and waits here while one of its pages is up. */
public final class UprisingVrActivity extends UprisingActivity {
    private static final String TAG = "UprisingVR";
    private static final int PAGE = 1;
    private static final String ON_PAGE = "page";
    private static final int WAITING = Integer.MIN_VALUE;
    private static final int AGAIN = WAITING + 1;
    /** How long a page's process may take to end: its window saves the settings on the way. */
    private static final long PAGE_ENDS_MS = 10000;

    private final Handler mHandler = new Handler(Looper.getMainLooper());
    private final Object mLock = new Object();
    private int mCode = WAITING;              // mLock
    private boolean mPageUp = false;          // the UI thread's, as the rest
    private boolean mStartedAgain = false;
    private boolean mLost = false;

    @Override
    protected void onCreate(Bundle saved) {
        // Android ended this process while a page was up: what the page says decides (onActivityResult).
        mLost = saved != null && saved.getBoolean(ON_PAGE);
        super.onCreate(saved);
    }

    @Override
    protected void onSaveInstanceState(Bundle out) {
        super.onSaveInstanceState(out);
        out.putBoolean(ON_PAGE, mPageUp || mLost);
    }

    @Override
    protected void startNative() {
        if (!mLost) {
            super.startNative();
        }
    }

    @Override
    protected void runNative(String nativeLibDir, String filesDir, String externalDir) {
        waitForPagesEnd(); // one of an app that was ended before
        run(nativeLibDir, filesDir, externalDir, null, null);
    }

    /** The program's thread: shows a page (launcher/page_process.h) and waits for its exit code. */
    int runPage(final String page, final String game) throws InterruptedException {
        int code;
        do {
            synchronized (mLock) {
                mCode = WAITING;
            }
            runOnUiThread(() -> showPage(page, game));
            synchronized (mLock) {
                while (mCode == WAITING) {
                    mLock.wait();
                }
                code = mCode;
            }
            waitForPagesEnd();
        } while (code == AGAIN);
        return code;
    }

    private void showPage(String page, String game) {
        if (isFinishing() || isDestroyed()) {
            pageEnded(QUIT);
            return;
        }
        // A page that took the whole app down while it opened is left out once, as after a crash the
        // app lived through: the game starts, and the page comes at the start after.
        final File opening = PageActivity.opening(this);
        if (opening.delete()) {
            Log.w(TAG, "The last page never opened, going on without it");
            pageEnded(CRASHED);
            return;
        }
        try {
            opening.createNewFile();
        } catch (IOException e) {
            Log.w(TAG, "No note of the page: " + e.getMessage());
        }
        mStartedAgain = false;
        mPageUp = true;
        try {
            startActivityForResult(new Intent(this, PageActivity.class)
                    .putExtra(PageActivity.PAGE, page).putExtra(PageActivity.GAME, game), PAGE);
        } catch (RuntimeException e) {
            Log.w(TAG, "No page: " + e.getMessage());
            opening.delete();
            mPageUp = false;
            pageEnded(CRASHED);
        }
    }

    private void pageEnded(int code) {
        synchronized (mLock) {
            if (mCode == WAITING) {
                mCode = code;
                mLock.notifyAll();
            }
        }
    }

    @Override
    protected void onActivityResult(int request, int result, Intent data) {
        super.onActivityResult(request, result, data);
        if (request != PAGE) {
            return;
        }
        mPageUp = false;
        PageActivity.opening(this).delete();
        // Without a word of its own its process is gone: a crash, or Android took its memory.
        final int code = result >= RESULT ? result - RESULT : CRASHED;
        if (mLost) {
            mLost = false;
            if (code == QUIT) {
                finish();
            } else {
                startNative();
            }
            return;
        }
        // The app's icon was pressed while the page was up: that closes the page (singleTask), and
        // onNewIntent may come after this.
        mHandler.postDelayed(
                () -> pageEnded(code == CRASHED && mStartedAgain ? AGAIN : code), 300);
    }

    @Override
    protected void onNewIntent(Intent intent) {
        super.onNewIntent(intent);
        mStartedAgain = true;
    }

    @Override
    protected void onPostResume() {
        super.onPostResume();
        if (mLost) { // and no result came
            mLost = false;
            startNative();
        }
    }

    @Override
    protected void onDestroy() {
        pageEnded(QUIT); // the program's thread may be waiting
        super.onDestroy();
    }

    private void waitForPagesEnd() {
        final long end = SystemClock.elapsedRealtime() + PAGE_ENDS_MS;
        for (int pid; (pid = pageProcess()) != 0; ) {
            if (SystemClock.elapsedRealtime() > end) {
                Log.w(TAG, "The page's process doesn't end");
                Process.killProcess(pid);
                SystemClock.sleep(500);
                return;
            }
            SystemClock.sleep(50);
        }
    }

    /** 0: none. An app sees its own processes only. */
    private int pageProcess() {
        final List<ActivityManager.RunningAppProcessInfo> all =
                getSystemService(ActivityManager.class).getRunningAppProcesses();
        if (all != null) {
            for (ActivityManager.RunningAppProcessInfo one : all) {
                if (one.processName.endsWith(":page")) {
                    return one.pid;
                }
            }
        }
        return 0;
    }
}
