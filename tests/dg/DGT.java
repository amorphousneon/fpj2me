import javax.microedition.lcdui.*;
import com.nokia.mid.ui.*;
public class DGT {
    static int count(int[] o, int c) { int n = 0; for (int i = 0; i < o.length; i++) if ((o[i] & 0xffffff) == c) n++; return n; }
    public static void main(String[] a) {
        Image im = Image.createImage(40, 40); Graphics g = im.getGraphics();
        g.setColor(0xffffff); g.fillRect(0, 0, 40, 40);
        DirectGraphics dg = DirectUtils.getDirectGraphics(g);
        // concave "L": 20x20 square minus 10x10 corner = 300 px; drawn with alpha 50%
        int[] xs = { 5, 25, 25, 15, 15, 5 }, ys = { 5, 5, 15, 15, 25, 25 };
        dg.fillPolygon(xs, 0, ys, 0, 6, 0x80000000);
        int[] o = new int[1600]; im.getRGB(o, 0, 40, 0, 0, 40, 40);
        System.out.println("L pixels " + count(o, 0x7b7d7b) + " (want 300), white " + count(o, 0xffffff) + " (want 1300)");
        // two adjacent polygons sharing an edge: no gap, no double blend
        g.setColor(0xffffff); g.fillRect(0, 0, 40, 40);
        int[] x1 = { 2, 20, 20, 2 }, y1 = { 2, 2, 30, 30 }, x2 = { 20, 38, 38, 20 }, y2 = { 2, 2, 30, 30 };
        dg.fillPolygon(x1, 0, y1, 0, 4, 0x80000000); dg.fillPolygon(x2, 0, y2, 0, 4, 0x80000000);
        im.getRGB(o, 0, 40, 0, 0, 40, 40);
        System.out.println("pair pixels " + count(o, 0x7b7d7b) + " (want 1008), other " + (1600 - count(o, 0x7b7d7b) - count(o, 0xffffff)));
    }
}
