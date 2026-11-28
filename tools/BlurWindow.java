import android.content.Context;
import android.graphics.Color;
import android.graphics.PixelFormat;
import android.os.Build;
import android.os.Handler;
import android.os.Looper;
import android.view.Gravity;
import android.view.View;
import android.view.WindowManager;

import java.io.BufferedReader;
import java.io.FileReader;
import java.io.FileWriter;
import java.io.PrintWriter;
import java.io.StringWriter;

/**
 * 背景模糊提供者。
 *
 * 自己不画任何东西，只创建一个透明窗口并开启系统背景模糊
 * （FLAG_BLUR_BEHIND + setBlurBehindRadius），交给 SurfaceFlinger 合成。
 * 灵动岛本体仍由 native 层绘制在它上面，透过透明处就能看到模糊背景。
 *
 * 控制文件 /data/local/shenyu/.blur_ctl：  x y w h radius visible
 * 后台线程读文件，窗口操作投递到主线程（WindowManager 需要 Looper）。
 */
public final class BlurWindow {

    private static final String CTRL = "/data/local/shenyu/.blur_ctl";
    private static final String LOG  = "/data/local/shenyu/blur.log";

    private static Context sCtx;
    private static WindowManager sWm;
    private static View sView;
    private static WindowManager.LayoutParams sLp;
    private static Handler sHandler;

    // 待应用的参数（由后台线程写，主线程读）
    private static int pX = 0, pY = 0, pW = 0, pH = 0, pR = 40;
    private static boolean pVisible = false;

    private static int lastX = Integer.MIN_VALUE, lastY = Integer.MIN_VALUE;
    private static int lastW = Integer.MIN_VALUE, lastH = Integer.MIN_VALUE;
    private static int lastR = Integer.MIN_VALUE;
    private static boolean lastVisible = false;

    static void log(String msg) {
        FileWriter fw = null;
        try {
            fw = new FileWriter(LOG, true);
            fw.write(System.currentTimeMillis() + " " + msg + "\n");
        } catch (Throwable ignored) {
        } finally {
            if (fw != null) try { fw.close(); } catch (Throwable ignored) { }
        }
    }

    /** 应用窗口参数——只能在主线程跑 */
    static final class Applier implements Runnable {
        @Override
        public void run() {
            applyWindow();
        }
    }

    /** 读控制文件的后台线程 */
    static final class Ticker extends Thread {
        @Override
        public void run() {
            for (;;) {
                try {
                    poll();
                } catch (Throwable ignored) {
                }
                try {
                    Thread.sleep(80);
                } catch (InterruptedException e) {
                    return;
                }
            }
        }
    }

    public static void main(String[] args) {
        log("=== main start ===");
        unlockHiddenApi();

        if (Build.VERSION.SDK_INT < 31) {
            log("sdk too low");
            return;
        }

        if (Looper.getMainLooper() == null) {
            Looper.prepareMainLooper();
        }

        try {
            final Class<?> at = Class.forName("android.app.ActivityThread");
            final Object thread = at.getMethod("systemMain").invoke(null);
            sCtx = (Context) at.getMethod("getSystemContext").invoke(thread);
            sWm = (WindowManager) sCtx.getSystemService(Context.WINDOW_SERVICE);
        } catch (Throwable t) {
            log("wm unavailable: " + t);
            return;
        }
        if (sWm == null) {
            log("wm is null");
            return;
        }

        sView = new View(sCtx);
        sView.setBackgroundColor(Color.TRANSPARENT);

        sLp = new WindowManager.LayoutParams();
        sLp.type = WindowManager.LayoutParams.TYPE_APPLICATION_OVERLAY;
        sLp.format = PixelFormat.TRANSLUCENT;
        sLp.gravity = Gravity.TOP | Gravity.LEFT;
        sLp.flags = WindowManager.LayoutParams.FLAG_NOT_FOCUSABLE
                  | WindowManager.LayoutParams.FLAG_NOT_TOUCHABLE
                  | WindowManager.LayoutParams.FLAG_NOT_TOUCH_MODAL
                  | WindowManager.LayoutParams.FLAG_LAYOUT_NO_LIMITS
                  | WindowManager.LayoutParams.FLAG_BLUR_BEHIND;
        sLp.width = 1;
        sLp.height = 1;
        sLp.x = 0;
        sLp.y = 0;
        try {
            sLp.setBlurBehindRadius(40);
        } catch (Throwable t) {
            log("setBlurBehindRadius failed: " + t);
        }

        sHandler = new Handler(Looper.getMainLooper());
        log("blur service ready");

        new Ticker().start();
        Looper.loop();
        log("Looper.loop() returned");
    }

    /** 后台线程：只读文件、比较、投递 */
    private static void poll() {
        final String line = readFirstLine();
        if (line == null) return;

        final String[] p = line.trim().split("\\s+");
        if (p.length < 6) return;

        final int x = parseInt(p[0], 0);
        final int y = parseInt(p[1], 0);
        final int w = parseInt(p[2], 0);
        final int h = parseInt(p[3], 0);
        final int r = parseInt(p[4], 40);
        final boolean v = parseInt(p[5], 0) != 0;

        if (x == lastX && y == lastY && w == lastW && h == lastH
                && r == lastR && v == lastVisible) {
            return;
        }
        lastX = x; lastY = y; lastW = w; lastH = h; lastR = r; lastVisible = v;

        pX = x; pY = y; pW = w; pH = h; pR = r; pVisible = v;
        sHandler.post(new Applier());
    }

    /** 主线程：真正操作窗口 */
    private static void applyWindow() {
        try {
            if (!pVisible || pW <= 0 || pH <= 0) {
                if (sView.isAttachedToWindow()) {
                    sWm.removeView(sView);
                    log("window removed");
                }
                return;
            }

            sLp.x = pX;
            sLp.y = pY;
            sLp.width = pW;
            sLp.height = pH;
            try {
                sLp.setBlurBehindRadius(pR);
            } catch (Throwable ignored) { }

            if (!sView.isAttachedToWindow()) {
                sWm.addView(sView, sLp);
                log("window added " + pX + "," + pY + " " + pW + "x" + pH + " r=" + pR);
            } else {
                sWm.updateViewLayout(sView, sLp);
                log("window updated " + pX + "," + pY + " " + pW + "x" + pH);
            }
        } catch (Throwable t) {
            StringWriter sw = new StringWriter();
            t.printStackTrace(new PrintWriter(sw));
            log("apply failed: " + sw.toString());
        }
    }

    private static void unlockHiddenApi() {
        try {
            final Class<?> vmRuntime = Class.forName("dalvik.system.VMRuntime");
            final Object rt = vmRuntime.getMethod("getRuntime").invoke(null);
            vmRuntime.getMethod("setHiddenApiExemptions", String[].class)
                     .invoke(rt, (Object) new String[]{"L"});
        } catch (Throwable ignored) {
        }
    }

    private static int parseInt(String s, int def) {
        try { return Integer.parseInt(s); } catch (Throwable t) { return def; }
    }

    private static String readFirstLine() {
        BufferedReader br = null;
        try {
            br = new BufferedReader(new FileReader(CTRL));
            return br.readLine();
        } catch (Throwable t) {
            return null;
        } finally {
            if (br != null) try { br.close(); } catch (Throwable ignored) { }
        }
    }
}
