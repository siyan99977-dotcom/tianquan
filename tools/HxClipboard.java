import java.lang.reflect.*;

public final class HxClipboard {
    public static void main(String[] args) {
        try {
            int userId = 0;
            try {
                userId = ((Integer) Class.forName("android.app.ActivityManager")
                    .getMethod("getCurrentUser").invoke(null)).intValue();
            } catch (Throwable ignored) { }
            Class<?> sm = Class.forName("android.os.ServiceManager");
            Object binder = sm.getMethod("getService", String.class).invoke(null, "clipboard");
            Class<?> stub = Class.forName("android.content.IClipboard$Stub");
            Object service = stub.getMethod("asInterface", Class.forName("android.os.IBinder")).invoke(null, binder);
            for (Method m : Class.forName("android.content.IClipboard").getMethods()) {
                if (!m.getName().equals("getPrimaryClip")) continue;
                Class<?>[] types = m.getParameterTypes();
                Object[] params = new Object[types.length];
                int strings = 0;
                int ints = 0;
                for (int i = 0; i < types.length; i++) {
                    if (types[i] == String.class) params[i] = strings++ == 0 ? "com.android.shell" : null;
                    else if (types[i] == int.class) params[i] = ints++ == 0 ? userId : 0;
                    else throw new IllegalStateException("Unsupported clipboard signature");
                }
                Object clip = m.invoke(service, params);
                if (clip == null) throw new IllegalStateException("Clipboard empty or access denied");
                Object item = clip.getClass().getMethod("getItemAt", int.class).invoke(clip, 0);
                Object value = item.getClass().getMethod("getText").invoke(item);
                if (value == null) throw new IllegalStateException("Clipboard has no plain text");
                String text = value.toString().trim();
                if (text.length() < 6 || text.length() > 100 || text.indexOf('\n') >= 0 || text.indexOf('\r') >= 0) throw new IllegalStateException("License must be 6-100 characters on one line");
                System.out.print(text);
                return;
            }
            System.exit(3);
        } catch (Throwable e) {
            while (e instanceof InvocationTargetException && e.getCause() != null) e=e.getCause();
            System.err.println("HXCLIP: " + e.getClass().getSimpleName() + ": " + e.getMessage());
            System.exit(3);
        }
    }
}
