package javax.microedition.m3g;
import java.io.IOException;
/** Minimal zlib/deflate decoder (puff-style) for compressed M3G sections. */
final class Inflate {
    private byte[] in; private int ip, iend; private int bitbuf, bitcnt;
    private byte[] out; private int op;
    private static final short[] LBASE = {3,4,5,6,7,8,9,10,11,13,15,17,19,23,27,31,35,43,51,59,67,83,99,115,131,163,195,227,258};
    private static final short[] LEXT = {0,0,0,0,0,0,0,0,1,1,1,1,2,2,2,2,3,3,3,3,4,4,4,4,5,5,5,5,0};
    private static final short[] DBASE = {1,2,3,4,5,7,9,13,17,25,33,49,65,97,129,193,257,385,513,769,1025,1537,2049,3073,4097,6145,8193,12289,16385,24577};
    private static final short[] DEXT = {0,0,0,0,1,1,2,2,3,3,4,4,5,5,6,6,7,7,8,8,9,9,10,10,11,11,12,12,13,13};
    private static final byte[] ORDER = {16,17,18,0,8,7,9,6,10,5,11,4,12,3,13,2,14,1,15};
    static byte[] zlib(byte[] src, int off, int end, int outLen) throws IOException {
        if (end - off < 6) throw new IOException("bad zlib");
        int cmf = src[off] & 255, flg = src[off + 1] & 255;
        if ((cmf & 15) != 8 || (cmf >> 4) > 7 || ((cmf << 8) | flg) % 31 != 0 || (flg & 32) != 0)
            throw new IOException("bad zlib header");
        Inflate z = new Inflate(); z.in = src; z.ip = off + 2; z.iend = end - 4; z.out = new byte[outLen];
        z.run(); return z.out;
    }
    private int bits(int need) throws IOException {
        int v = bitbuf;
        while (bitcnt < need) { if (ip >= iend) throw new IOException("zlib eof"); v |= (in[ip++] & 255) << bitcnt; bitcnt += 8; }
        bitbuf = v >>> need; bitcnt -= need; return v & ((1 << need) - 1);
    }
    private static final class H { short[] count = new short[16]; short[] sym; }
    private static H build(byte[] len, int off, int n) {
        H h = new H(); h.sym = new short[n];
        for (int i = 0; i < n; i++) h.count[len[off + i]]++;
        short[] offs = new short[16];
        for (int l = 1; l < 15; l++) offs[l + 1] = (short) (offs[l] + h.count[l]);
        for (int i = 0; i < n; i++) if (len[off + i] != 0) h.sym[offs[len[off + i]]++] = (short) i;
        return h;
    }
    private int decode(H h) throws IOException {
        int code = 0, first = 0, index = 0;
        for (int l = 1; l <= 15; l++) {
            code |= bits(1); int count = h.count[l];
            if (code - count < first) return h.sym[index + (code - first)];
            index += count; first += count; first <<= 1; code <<= 1;
        }
        throw new IOException("zlib code");
    }
    private void codes(H lh, H dh) throws IOException {
        for (;;) {
            int s = decode(lh);
            if (s < 256) { if (op >= out.length) throw new IOException("zlib overflow"); out[op++] = (byte) s; }
            else if (s == 256) return;
            else {
                s -= 257; if (s >= 29) throw new IOException("zlib sym");
                int len = LBASE[s] + bits(LEXT[s]);
                int ds = decode(dh); if (ds >= 30) throw new IOException("zlib dist");
                int dist = DBASE[ds] + bits(DEXT[ds]);
                if (dist > op || op + len > out.length) throw new IOException("zlib dist");
                for (int i = 0; i < len; i++) { out[op] = out[op - dist]; op++; }
            }
        }
    }
    private void run() throws IOException {
        int last;
        do {
            last = bits(1); int type = bits(2);
            if (type == 0) {
                bitbuf = 0; bitcnt = 0;
                if (ip + 4 > iend) throw new IOException("zlib eof");
                int len = (in[ip] & 255) | ((in[ip + 1] & 255) << 8); ip += 4;
                if (ip + len > iend || op + len > out.length) throw new IOException("zlib stored");
                System.arraycopy(in, ip, out, op, len); ip += len; op += len;
            } else if (type == 1) {
                byte[] l = new byte[288 + 30]; int i = 0;
                for (; i < 144; i++) l[i] = 8; for (; i < 256; i++) l[i] = 9; for (; i < 280; i++) l[i] = 7; for (; i < 288; i++) l[i] = 8;
                for (i = 0; i < 30; i++) l[288 + i] = 5;
                codes(build(l, 0, 288), build(l, 288, 30));
            } else if (type == 2) {
                int nlen = bits(5) + 257, ndist = bits(5) + 1, ncode = bits(4) + 4;
                if (nlen > 286 || ndist > 30) throw new IOException("zlib counts");
                byte[] lens = new byte[320]; int i;
                for (i = 0; i < ncode; i++) lens[ORDER[i]] = (byte) bits(3);
                H ch = build(lens, 0, 19);
                byte[] ll = new byte[nlen + ndist]; i = 0;
                while (i < nlen + ndist) {
                    int sym = decode(ch);
                    if (sym < 16) ll[i++] = (byte) sym;
                    else {
                        int len = 0, rep;
                        if (sym == 16) { if (i == 0) throw new IOException("zlib rep"); len = ll[i - 1]; rep = 3 + bits(2); }
                        else if (sym == 17) rep = 3 + bits(3); else rep = 11 + bits(7);
                        if (i + rep > nlen + ndist) throw new IOException("zlib rep");
                        while (rep-- > 0) ll[i++] = (byte) len;
                    }
                }
                codes(build(ll, 0, nlen), build(ll, nlen, ndist));
            } else throw new IOException("zlib type");
        } while (last == 0);
    }
}
