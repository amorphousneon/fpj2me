package javax.microedition.m3g;
public class VertexArray extends Object3D {
    final int n, nc, cs; short[] s; byte[] b;
    public VertexArray(int numVertices, int numComponents, int componentSize) {
        if (numVertices < 1 || numVertices > 65535 || numComponents < 2 || numComponents > 4 || componentSize < 1 || componentSize > 2) throw new IllegalArgumentException();
        n = numVertices; nc = numComponents; cs = componentSize;
        if (cs == 2) s = new short[n * nc]; else b = new byte[n * nc];
    }
    public int getVertexCount() { return n; }
    public int getComponentCount() { return nc; }
    public int getComponentType() { return cs; }
    public void set(int first, int count, byte[] v) {
        if (v == null) throw new NullPointerException();
        if (cs != 1) throw new IllegalStateException();
        if (count < 0 || first < 0 || first + count > n || v.length < count * nc) throw new IllegalArgumentException();
        System.arraycopy(v, 0, b, first * nc, count * nc);
    }
    public void set(int first, int count, short[] v) {
        if (v == null) throw new NullPointerException();
        if (cs != 2) throw new IllegalStateException();
        if (count < 0 || first < 0 || first + count > n || v.length < count * nc) throw new IllegalArgumentException();
        System.arraycopy(v, 0, s, first * nc, count * nc);
    }
    public void get(int first, int count, byte[] v) {
        if (cs != 1) throw new IllegalStateException();
        if (count < 0 || first < 0 || first + count > n || v.length < count * nc) throw new IllegalArgumentException();
        System.arraycopy(b, first * nc, v, 0, count * nc);
    }
    public void get(int first, int count, short[] v) {
        if (cs != 2) throw new IllegalStateException();
        if (count < 0 || first < 0 || first + count > n || v.length < count * nc) throw new IllegalArgumentException();
        System.arraycopy(s, first * nc, v, 0, count * nc);
    }
    void getComp(int i, short[] o) { for (int k = 0; k < nc; k++) o[k] = cs == 2 ? s[i * nc + k] : b[i * nc + k]; }
}
