package javax.microedition.lcdui.game;
import javax.microedition.lcdui.*;
public class TiledLayer extends Layer {
    private int cols, rows, tw, th, ntiles; private int[][] cells; private Image img; private int[] anim = new int[4]; private int nanim;
    public TiledLayer(int cols, int rows, Image im, int tw, int th) {
        super(cols * tw, rows * th);
        if (cols < 1 || rows < 1 || tw < 1 || th < 1) throw new IllegalArgumentException();
        this.cols = cols; this.rows = rows; cells = new int[rows][cols]; setStaticTileSet(im, tw, th);
    }
    public void setStaticTileSet(Image im, int tw, int th) {
        if (im == null) throw new NullPointerException();
        if (tw < 1 || th < 1 || im.getWidth() % tw != 0 || im.getHeight() % th != 0) throw new IllegalArgumentException();
        img = im; this.tw = tw; this.th = th; w = cols * tw; h = rows * th; int n = (im.getWidth() / tw) * (im.getHeight() / th);
        if (n >= ntiles) {} else { for (int r = 0; r < rows; r++) for (int c = 0; c < cols; c++) cells[r][c] = 0; anim = new int[4]; nanim = 0; }
        ntiles = n;
    }
    public int createAnimatedTile(int st) {
        if (st < 0 || st > ntiles) throw new IndexOutOfBoundsException();
        if (nanim == anim.length) { int[] n = new int[nanim * 2]; System.arraycopy(anim, 0, n, 0, nanim); anim = n; }
        anim[nanim++] = st; return -nanim;
    }
    public void setAnimatedTile(int idx, int st) { anim[-idx - 1] = st; }
    public int getAnimatedTile(int idx) { return anim[-idx - 1]; }
    public void setCell(int c, int r, int t) { if (c < 0 || c >= cols || r < 0 || r >= rows) throw new IndexOutOfBoundsException(); cells[r][c] = t; }
    public int getCell(int c, int r) { if (c < 0 || c >= cols || r < 0 || r >= rows) throw new IndexOutOfBoundsException(); return cells[r][c]; }
    public void fillCells(int c, int r, int nc, int nr, int t) { for (int j = r; j < r + nr; j++) for (int i = c; i < c + nc; i++) setCell(i, j, t); }
    public final int getCellWidth() { return tw; } public final int getCellHeight() { return th; }
    public final int getColumns() { return cols; } public final int getRows() { return rows; }
    public final void paint(Graphics g) {
        if (!visible) return;
        int icols = img.getWidth() / tw;
        int cx0 = g.getClipX(), cy0 = g.getClipY(), cx1 = cx0 + g.getClipWidth(), cy1 = cy0 + g.getClipHeight();
        int c0 = Math.max(0, (cx0 - x) / tw), c1 = Math.min(cols - 1, (cx1 - 1 - x) / tw), r0 = Math.max(0, (cy0 - y) / th), r1 = Math.min(rows - 1, (cy1 - 1 - y) / th);
        for (int r = r0; r <= r1; r++) for (int c = c0; c <= c1; c++) {
            int t = cells[r][c]; if (t < 0) t = anim[-t - 1]; if (t == 0) continue;
            t--; g.drawRegion(img, (t % icols) * tw, (t / icols) * th, tw, th, 0, x + c * tw, y + r * th, Graphics.TOP | Graphics.LEFT);
        }
    }
}
