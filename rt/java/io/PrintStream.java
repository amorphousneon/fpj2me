package java.io;
public class PrintStream {
    private int fd;
    public PrintStream(int fd) { this.fd = fd; }
    private static native void write0(int fd, String s);
    public void print(String s) { write0(fd, s == null ? "null" : s); }
    public void print(Object o) { write0(fd, String.valueOf(o)); }
    public void print(char c) { write0(fd, String.valueOf(c)); }
    public void print(char[] c) { write0(fd, new String(c)); }
    public void print(int i) { write0(fd, Integer.toString(i)); }
    public void print(long l) { write0(fd, Long.toString(l)); }
    public void print(boolean b) { write0(fd, b ? "true" : "false"); }
    public void print(float f) { write0(fd, Float.toString(f)); }
    public void print(double d) { write0(fd, Double.toString(d)); }
    public void println() { write0(fd, "\n"); }
    public void println(String s) { print(s); println(); }
    public void println(Object o) { print(o); println(); }
    public void println(char c) { print(c); println(); }
    public void println(char[] c) { print(c); println(); }
    public void println(int i) { print(i); println(); }
    public void println(long l) { print(l); println(); }
    public void println(boolean b) { print(b); println(); }
    public void println(float f) { print(f); println(); }
    public void println(double d) { print(d); println(); }
    public void flush() {}
    public void close() {}
}
