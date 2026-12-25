package java.lang;
import java.io.PrintStream;
public final class System {
    public static final PrintStream out = new PrintStream(1);
    public static final PrintStream err = new PrintStream(2);
    private System() {}
    public static native void arraycopy(Object src, int sp, Object dst, int dp, int n);
    public static native long currentTimeMillis();
    public static native void exit(int code);
    public static native int identityHashCode(Object o);
    public static native void gc();
    private static native String prop0(String key);
    public static String getProperty(String key) {
        if (key == null) return null;
        String v = prop0(key);
        if (v != null) return v;
        if (key.equals("line.separator")) return "\n";
        if (key.equals("microedition.platform")) return "fpjvm";
        if (key.equals("microedition.configuration")) return "CLDC-1.1";
        if (key.equals("microedition.profiles")) return "MIDP-2.0";
        if (key.equals("microedition.locale")) return "en-US";
        if (key.equals("microedition.encoding")) return "ISO-8859-1";
        if (key.equals("microedition.media.version")) return "1.0";
        if (key.equals("microedition.m3g.version")) return "1.0";
        if (key.equals("microedition.sensor.version")) return "1.0";
        if (key.equals("microedition.jtwi.version")) return "1.0";
        if (key.equals("microedition.wma.version")) return "1.1";
        if (key.equals("microedition.chapi.version")) return "1.0";
        if (key.equals("microedition.hostname")) return "localhost";
        if (key.equals("supports.mixing")) return "false";
        if (key.equals("supports.audio.capture")) return "false";
        if (key.equals("supports.video.capture")) return "false";
        return null;
    }
}
