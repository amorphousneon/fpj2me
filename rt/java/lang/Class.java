package java.lang;
public final class Class {
    int handle;
    private Class() {}
    public native String getName();
    public native boolean isAssignableFrom(Class cls);
    public native boolean isInstance(Object obj);
    public native boolean isInterface();
    public native boolean isArray();
    public static native Class forName(String name) throws ClassNotFoundException;
    public native Object newInstance() throws InstantiationException, IllegalAccessException;
    public native Object alloc0();
    public native void ctor0(Object o);
    private static native byte[] res0(String name);
    /** The whole resource as one exactly-sized array (no stream copies); null when missing. */
    public byte[] fpResourceBytes(String name) {
        if (name.startsWith("/")) name = name.substring(1);
        else {
            String n = getName(); int i = n.lastIndexOf('.');
            if (i >= 0) name = n.substring(0, i).replace('.', '/') + "/" + name;
        }
        return res0(name);
    }
    public java.io.InputStream getResourceAsStream(String name) {
        byte[] b = fpResourceBytes(name);
        return b == null ? null : new java.io.ByteArrayInputStream(b);
    }
    public String toString() { return "class " + getName(); }
}
