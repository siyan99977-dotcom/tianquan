import android.content.Context;
import android.hardware.camera2.CameraCharacteristics;
import android.hardware.camera2.CameraManager;
import java.lang.reflect.Method;

/**
 * 手电筒开关（Camera2 setTorchMode）
 *
 *   app_process -Djava.class.path=/data/local/shenyu/torch.dex /system/bin TorchMain on
 *   app_process ... TorchMain off
 *   app_process ... TorchMain hold    # 常驻，反复维持点亮状态
 */
public final class TorchMain {

    private static CameraManager sCm;
    private static String sId;

    public static void main(String[] args) {
        unlockHiddenApi();
        if (args.length < 1) {
            System.out.println("usage: TorchMain on|off|hold");
            return;
        }
        final String cmd = args[0];

        try {
            init();
        } catch (Throwable t) {
            printCause(t);
            Runtime.getRuntime().halt(1);
            return;
        }

        if (sId == null) {
            System.out.println("no-flash-camera");
            System.out.flush();
            Runtime.getRuntime().halt(2);
            return;
        }

        if ("hold".equals(cmd)) {
            // 常驻：某些系统会把 torch 状态回收，这里持续重新点亮
            boolean first = true;
            while (true) {
                try {
                    sCm.setTorchMode(sId, true);
                    if (first) {
                        System.out.println("torch=1");
                        System.out.flush();
                        first = false;
                    }
                } catch (Throwable t) {
                    if (first) {
                        printCause(t);
                        Runtime.getRuntime().halt(1);
                        return;
                    }
                }
                try {
                    Thread.sleep(800);
                } catch (InterruptedException ignored) {
                }
            }
        }

        final boolean on = "on".equals(cmd);
        try {
            sCm.setTorchMode(sId, on);
            System.out.println("torch=" + (on ? "1" : "0"));
        } catch (Throwable t) {
            printCause(t);
        }
        System.out.flush();
        Runtime.getRuntime().halt(0);
    }

    private static void init() throws Exception {
        if (sCm != null) return;
        // systemMain() 内部要创建 Handler，必须先准备好主线程 Looper
        try {
            Class<?> looper = Class.forName("android.os.Looper");
            Object main = looper.getMethod("getMainLooper").invoke(null);
            if (main == null) looper.getMethod("prepareMainLooper").invoke(null);
        } catch (Throwable ignored) {
        }
        Class<?> at = Class.forName("android.app.ActivityThread");
        Object thread = at.getMethod("systemMain").invoke(null);
        Context ctx = (Context) at.getMethod("getSystemContext").invoke(thread);
        CameraManager cm = (CameraManager) ctx.getSystemService(Context.CAMERA_SERVICE);
        sCm = cm;
        sId = pickCamera(cm);
    }

    private static void unlockHiddenApi() {
        try {
            Class<?> vmRuntime = Class.forName("dalvik.system.VMRuntime");
            Object rt = vmRuntime.getMethod("getRuntime").invoke(null);
            vmRuntime.getMethod("setHiddenApiExemptions", String[].class)
                     .invoke(rt, (Object) new String[]{"L"});
        } catch (Throwable ignored) {
        }
    }

    private static String pickCamera(CameraManager cm) throws Exception {
        String fallback = null;
        for (String id : cm.getCameraIdList()) {
            CameraCharacteristics c = cm.getCameraCharacteristics(id);
            Boolean flash = (Boolean) c.get(CameraCharacteristics.FLASH_INFO_AVAILABLE);
            if (flash == null || !flash.booleanValue()) continue;
            Integer facing = (Integer) c.get(CameraCharacteristics.LENS_FACING);
            if (facing != null && facing.intValue() == CameraCharacteristics.LENS_FACING_BACK) {
                return id;
            }
            if (fallback == null) fallback = id;
        }
        return fallback;
    }

    private static void printCause(Throwable t) {
        Throwable c = t;
        int depth = 0;
        while (c != null && depth < 5) {
            System.out.println("error[" + depth + "]: " + c);
            StackTraceElement[] st = c.getStackTrace();
            for (int i = 0; i < st.length && i < 3; ++i) System.out.println("    at " + st[i]);
            c = c.getCause();
            ++depth;
        }
        System.out.flush();
    }
}
