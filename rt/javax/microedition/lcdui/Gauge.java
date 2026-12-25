package javax.microedition.lcdui;
public class Gauge extends Item {
    public static final int INDEFINITE = -1, CONTINUOUS_IDLE = 0, INCREMENTAL_IDLE = 1, CONTINUOUS_RUNNING = 2, INCREMENTAL_UPDATING = 3;
    private int v, max; private boolean inter;
    public Gauge(String label, boolean interactive, int max, int v) { super(label); this.max = max; this.v = v; inter = interactive; }
    public void setValue(int x) { v = x; } public int getValue() { return v; } public void setMaxValue(int m) { max = m; } public int getMaxValue() { return max; } public boolean isInteractive() { return inter; }
    int height(Graphics g, int w) { return Screen.F.getHeight() * 2; }
    void paintItem(Graphics g, int y, int w, boolean sel) { g.setColor(0); g.drawRect(2, y + 2, w - 6, 8); if (max > 0) g.fillRect(3, y + 3, (w - 8) * v / max, 7); }
}
