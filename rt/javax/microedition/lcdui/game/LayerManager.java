package javax.microedition.lcdui.game;
import javax.microedition.lcdui.*;
import java.util.Vector;
public class LayerManager {
    private Vector layers = new Vector(); private int vx, vy, vw = 0x7fffffff, vh = 0x7fffffff;
    public LayerManager() {}
    public void append(Layer l) { layers.removeElement(l); layers.addElement(l); }
    public void insert(Layer l, int i) { layers.removeElement(l); layers.insertElementAt(l, i); }
    public Layer getLayerAt(int i) { return (Layer) layers.elementAt(i); }
    public int getSize() { return layers.size(); }
    public void remove(Layer l) { layers.removeElement(l); }
    public void setViewWindow(int x, int y, int w, int h) { if (w < 0 || h < 0) throw new IllegalArgumentException(); vx = x; vy = y; vw = w; vh = h; }
    public void paint(Graphics g, int x, int y) {
        int ox = g.getTranslateX(), oy = g.getTranslateY(), cx = g.getClipX(), cy = g.getClipY(), cw = g.getClipWidth(), ch = g.getClipHeight();
        g.translate(x - vx, y - vy); g.clipRect(vx, vy, vw, vh);
        for (int i = layers.size() - 1; i >= 0; i--) { Layer l = (Layer) layers.elementAt(i); if (l.isVisible()) l.paint(g); }
        g.translate(ox - g.getTranslateX(), oy - g.getTranslateY()); g.setClip(cx, cy, cw, ch);
    }
}
