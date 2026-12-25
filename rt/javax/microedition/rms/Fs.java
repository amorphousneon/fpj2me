package javax.microedition.rms;
final class Fs {
    static native byte[] read(String name);
    static native boolean write(String name, byte[] data);
    static native boolean delete(String name);
    static native boolean exists(String name);
}
