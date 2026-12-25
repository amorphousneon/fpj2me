package javax.microedition.midlet;
public abstract class MIDlet {
    static java.util.Hashtable props = new java.util.Hashtable();
    static java.util.Hashtable propsLower = new java.util.Hashtable();
    static MIDlet current;
    static boolean gameloftFallbacks = true;
    static void putProp(String k, String v) {
        props.put(k, v);
        propsLower.put(k.toLowerCase(), v);
    }
    protected MIDlet() { current = this; }
    protected abstract void startApp() throws MIDletStateChangeException;
    protected abstract void pauseApp();
    protected abstract void destroyApp(boolean unconditional) throws MIDletStateChangeException;
    public final void notifyDestroyed() { System.exit(0); }
    public final void notifyPaused() {}
    public final void resumeRequest() {}
    public final String getAppProperty(String key) {
        if (key == null) return null;
        String v = (String) props.get(key);
        if (v != null) return v;
        String lk = key.toLowerCase();
        v = (String) propsLower.get(lk);
        if (v != null) return v;
        if (gameloftFallbacks && (lk.startsWith("igp-") || lk.startsWith("url-"))) return "";
        return null;
    }
    public final boolean platformRequest(String url) throws javax.microedition.io.ConnectionNotFoundException { return false; }
    public final int checkPermission(String p) { return 1; }
    void start0() throws MIDletStateChangeException { startApp(); }
}
