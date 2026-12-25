package javax.microedition.lcdui;
import java.util.Vector;
public class List extends Screen implements Choice {
    public static final Command SELECT_COMMAND = new Command("", Command.SCREEN, 0);
    Vector strs = new Vector(), imgs = new Vector(); int type, sel, top; boolean[] chk = new boolean[0]; Command selCmd = SELECT_COMMAND;
    public List(String title, int type) { this.title = title; this.type = type; }
    public List(String title, int type, String[] s, Image[] im) { this(title, type); if (s != null) for (int i = 0; i < s.length; i++) append(s[i], im == null ? null : im[i]); }
    public int size() { return strs.size(); }
    public String getString(int i) { return (String) strs.elementAt(i); }
    public Image getImage(int i) { return (Image) imgs.elementAt(i); }
    public int append(String s, Image im) { insert(strs.size(), s, im); return strs.size() - 1; }
    public void insert(int i, String s, Image im) {
        strs.insertElementAt(s, i); imgs.insertElementAt(im, i);
        boolean[] n = new boolean[strs.size()]; for (int k = 0; k < chk.length && k < n.length; k++) n[k < i ? k : k + 1 < n.length ? k + 1 : k] = chk[k]; chk = n; repaintMe();
    }
    public void delete(int i) {
        strs.removeElementAt(i); imgs.removeElementAt(i);
        boolean[] n = new boolean[strs.size()];
        for (int k = 0, j = 0; k < chk.length; k++) if (k != i && j < n.length) n[j++] = chk[k];
        chk = n;
        if (sel >= strs.size()) sel = strs.size() > 0 ? strs.size() - 1 : 0;
        repaintMe();
    }
    public void deleteAll() { strs.removeAllElements(); imgs.removeAllElements(); chk = new boolean[0]; sel = 0; repaintMe(); }
    public void set(int i, String s, Image im) { strs.setElementAt(s, i); imgs.setElementAt(im, i); repaintMe(); }
    public boolean isSelected(int i) { return type == MULTIPLE ? chk[i] : i == sel; }
    public int getSelectedIndex() { return strs.size() == 0 ? -1 : sel; }
    public void setSelectedIndex(int i, boolean s) { if (type == MULTIPLE) chk[i] = s; else if (s) sel = i; repaintMe(); }
    public int getSelectedFlags(boolean[] a) { for (int i = 0; i < a.length && i < strs.size(); i++) a[i] = isSelected(i); return strs.size(); }
    public void setSelectedFlags(boolean[] a) { for (int i = 0; i < a.length && i < chk.length; i++) chk[i] = a[i]; }
    public void setSelectCommand(Command c) { selCmd = c; }
    public void setFitPolicy(int p) {} public int getFitPolicy() { return 0; }
    public void setFont(int i, Font f) {} public Font getFont(int i) { return Font.getDefaultFont(); }
    void keyEvent(int code, boolean down) {
        if (softKey(code, down)) return;
        if (!down) return;
        int n = strs.size();
        if (code == -1 || code == -3) { if (n > 0) sel = (sel + n - 1) % n; }
        else if (code == -2 || code == -4) { if (n > 0) sel = (sel + 1) % n; }
        else if (code == -5) { if (type == IMPLICIT) fire(selCmd); else if (type == MULTIPLE && n > 0) chk[sel] = !chk[sel]; }
        repaintMe();
    }
    void paintTo(Image buf) {
        Graphics g = buf.getGraphics(); drawFrame(g, title);
        int w = Gfx.lcdW(), lh = F.getHeight() + 4, topY = F.getHeight() + 4, rows = (Gfx.lcdH() - 2 * topY) / lh, n = strs.size();
        if (sel < top) top = sel; if (sel >= top + rows) top = sel - rows + 1;
        for (int r = 0; r < rows && top + r < n; r++) {
            int i = top + r, y = topY + r * lh;
            if (i == sel) { g.setColor(0x203080); g.fillRect(0, y, w, lh); g.setColor(0xffffff); } else g.setColor(0);
            int x = 4;
            if (type != IMPLICIT) { g.drawRect(x, y + 3, 8, 8); if (isSelected(i)) g.fillRect(x + 2, y + 5, 5, 5); x += 14; }
            Image im = (Image) imgs.elementAt(i); if (im != null) { g.drawImage(im, x, y + 1, Graphics.TOP | Graphics.LEFT); x += im.getWidth() + 3; }
            g.drawString((String) strs.elementAt(i), x, y + 2, Graphics.TOP | Graphics.LEFT);
        }
    }
}
