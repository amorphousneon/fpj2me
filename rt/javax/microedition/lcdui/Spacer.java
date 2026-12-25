package javax.microedition.lcdui;
public class Spacer extends Item {
    int w, h; public Spacer(int w, int h) { super(null); this.w = w; this.h = h; } public void setMinimumSize(int a, int b) { w = a; h = b; }
    int height(Graphics g, int ww) { return h; } void paintItem(Graphics g, int y, int ww, boolean sel) {}
}
