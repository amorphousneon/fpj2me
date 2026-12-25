package javax.microedition.m3g;
public class TriangleStripArray extends IndexBuffer {
    public TriangleStripArray(int[] indices, int[] stripLengths) {
        if (indices == null || stripLengths == null) throw new NullPointerException();
        if (stripLengths.length < 1) throw new IllegalArgumentException();
        int t = 0; for (int i = 0; i < stripLengths.length; i++) { if (stripLengths[i] < 3) throw new IllegalArgumentException(); t += stripLengths[i]; }
        if (indices.length < t) throw new IllegalArgumentException();
        for (int i = 0; i < t; i++) if (indices[i] < 0 || indices[i] > 65535) throw new IllegalArgumentException();
        idx = new int[t]; System.arraycopy(indices, 0, idx, 0, t); len = (int[]) stripLengths.clone();
    }
    public TriangleStripArray(int firstIndex, int[] stripLengths) {
        if (stripLengths == null) throw new NullPointerException();
        if (stripLengths.length < 1 || firstIndex < 0) throw new IllegalArgumentException();
        int t = 0; for (int i = 0; i < stripLengths.length; i++) { if (stripLengths[i] < 3) throw new IllegalArgumentException(); t += stripLengths[i]; }
        if (firstIndex + t > 65536) throw new IllegalArgumentException();
        idx = new int[t]; for (int i = 0; i < t; i++) idx[i] = firstIndex + i; len = (int[]) stripLengths.clone();
    }
}
