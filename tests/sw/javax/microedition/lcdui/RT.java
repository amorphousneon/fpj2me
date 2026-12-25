package javax.microedition.lcdui;
public class RT {
    public static void main(String[] a) {
        int w = 60, h = 40; short[] p = new short[w*h];
        for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) {
            short c = (short) 0x0000;
            if (x < 10 && y < 10) c = (short) 0xf800;          // top-left red
            else if (x >= w-10 && y < 10) c = (short) 0x07e0;  // top-right green
            else if (x < 10 && y >= h-10) c = (short) 0x001f;  // bottom-left blue
            else if (y == 0 || x == 0 || y == h-1 || x == w-1) c = (short) 0xffff;
            p[y*w+x] = c;
        }
        Gfx.present(p, w, h);
    }
}
