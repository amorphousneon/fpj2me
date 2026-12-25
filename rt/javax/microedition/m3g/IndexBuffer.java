package javax.microedition.m3g;
public abstract class IndexBuffer extends Object3D {
    int[] idx, len;
    public int getIndexCount() { int c = 0; for (int i = 0; i < len.length; i++) c += (len[i] - 2) * 3; return c; }
    public void getIndices(int[] out) {
        if (out == null) throw new NullPointerException();
        int p = 0, q = 0;
        for (int s = 0; s < len.length; s++) { int l = len[s]; for (int k = 0; k < l - 2; k++) { out[q++] = idx[p + k]; out[q++] = idx[p + k + 1]; out[q++] = idx[p + k + 2]; } p += l; }
    }
}
