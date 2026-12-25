package javax.microedition.lcdui;
import java.util.Vector;
public class Form extends Screen {
    Vector items = new Vector(); int scroll, sel; ItemStateListener isl;
    public Form(String title) { this.title = title; }
    public Form(String title, Item[] its) { this.title = title; if (its != null) for (int i = 0; i < its.length; i++) items.addElement(its[i]); }
    public int append(Item i) { items.addElement(i); repaintMe(); return items.size() - 1; }
    public int append(String s) { return append(new StringItem(null, s)); }
    public int append(Image im) { return append(new ImageItem(null, im, 0, null)); }
    public void insert(int i, Item it) { items.insertElementAt(it, i); repaintMe(); }
    public void set(int i, Item it) { items.setElementAt(it, i); repaintMe(); }
    public void delete(int i) { items.removeElementAt(i); repaintMe(); }
    public void deleteAll() { items.removeAllElements(); repaintMe(); }
    public Item get(int i) { return (Item) items.elementAt(i); }
    public int size() { return items.size(); }
    public void setItemStateListener(ItemStateListener l) { isl = l; }
    void keyEvent(int code, boolean down) {
        if (softKey(code, down)) return;
        if (!down) return;
        Item cur = sel < items.size() ? (Item) items.elementAt(sel) : null;
        if (cur instanceof TextField && ((code >= 48 && code <= 57) || code == 42 || code == 35 || code == -8 || (code == -3 && ((TextField) cur).size() > 0 && items.size() == 1))) {
            if (((TextField) cur).key(code) && isl != null) isl.itemStateChanged(cur);
        } else if (code == -2 || code == -4) { if (sel < items.size() - 1) sel++; } else if (code == -1 || code == -3) { if (sel > 0) sel--; }
        else if (code == -5) { Item it = sel < items.size() ? (Item) items.elementAt(sel) : null; if (it != null && it.icl != null && it.def != null) it.icl.commandAction(it.def, it); }
        repaintMe();
    }
    void paintTo(Image buf) {
        Graphics g = buf.getGraphics(); drawFrame(g, title);
        int w = Gfx.lcdW(), top = F.getHeight() + 4, bot = Gfx.lcdH() - F.getHeight() - 4, y = top, n = items.size();
        g.clipRect(0, top, w, bot - top);
        int first = sel > 2 ? sel - 2 : 0;
        for (int i = first; i < n && y < bot; i++) {
            Item it = (Item) items.elementAt(i); int hh = it.height(g, w);
            if (i == sel && n > 1) { g.setColor(0xc0d0ff); g.fillRect(0, y, w, hh); }
            it.paintItem(g, y, w, i == sel); y += hh + 2;
        }
    }
}
