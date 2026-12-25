package java.lang;
public class Throwable {
    private String detailMessage;
    public Throwable() {}
    public Throwable(String m) { detailMessage = m; }
    public String getMessage() { return detailMessage; }
    public String toString() {
        String n = getClass().getName();
        String m = getMessage();
        return m != null ? n + ": " + m : n;
    }
    private static native String where0(Throwable t);
    public String fpWhere() { return where0(this); }
    public void printStackTrace() { System.err.println(this); String w = where0(this); if (w != null) System.err.print(w); }
}
