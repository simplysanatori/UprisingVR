package org.azaharvr.uprising;

import android.app.Activity;
import android.os.Environment;

import org.azaharvr.quest.AzaharVrActivity;

/**
 * Uprising VR's library in Azahar VR's activity. The game and the pages before it have one each, in
 * processes of their own (src/uprising_vr/android/app.h). The package's name is only the classes':
 * the app's id is the manifest's.
 */
abstract class UprisingActivity extends AzaharVrActivity {
    /** A page's result is this and its exit code: 0 would be Android's own RESULT_CANCELED. */
    static final int RESULT = Activity.RESULT_FIRST_USER;
    /** As launcher/page_process.h. */
    static final int CRASHED = -1;
    static final int QUIT = 5;

    private static native int nativeRun(Activity activity, String nativeLibDir, String filesDir,
                                        String externalDir, String sharedDir, String page,
                                        String game);
    private static native void nativeRequestQuit();

    /** The program from its command line on; its exit code. */
    final int run(String nativeLibDir, String filesDir, String externalDir, String page,
                  String game) {
        return nativeRun(this, nativeLibDir, filesDir, externalDir,
                Environment.getExternalStorageDirectory().getAbsolutePath(), page, game);
    }

    @Override
    protected void quitNative() {
        nativeRequestQuit();
    }

    @Override
    protected String nativeLibrary() {
        return "uprising_vr";
    }

    @Override
    protected String sharedFolder() {
        return "UprisingVR";
    }

    @Override
    protected boolean usesSharedFolder() {
        return hasFileAccess(); // without it even a folder that's there can't be written to
    }
}
