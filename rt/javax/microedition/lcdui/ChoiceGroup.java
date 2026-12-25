package javax.microedition.lcdui;
import java.util.Vector;
public class ChoiceGroup extends Item implements Choice {
    Vector strs = new Vector(), imgs = new Vector(); int sel, type;
    public ChoiceGroup(String label, int type) { super(label); this.type = type; }
    public ChoiceGroup(String label, int type, String[] s, Image[] im) { this(label, type); if (s != null) for (int i = 0; i < s.length; i++) append(s[i], im == null ? null : im[i]); }
    public int size() { return strs.size(); } public String getString(int i) { return (String) strs.elementAt(i); } public Image getImage(int i) { return (Image) imgs.elementAt(i); }
    public int append(String s, Image im) { strs.addElement(s); imgs.addElement(im); return strs.size() - 1; }
    public void insert(int i, String s, Image im) { strs.insertElementAt(s, i); imgs.insertElementAt(im, i); }
    public void delete(int i) { strs.removeElementAt(i); imgs.removeElementAt(i); if (sel >= strs.size()) sel = strs.size() > 0 ? strs.size() - 1 : 0; } public void deleteAll() { strs.removeAllElements(); imgs.removeAllElements(); sel = 0; }
    public void set(int i, String s, Image im) { strs.setElementAt(s, i); imgs.setElementAt(im, i); }
    public boolean isSelected(int i) { return strs.size() > 0 && i == sel; } public int getSelectedIndex() { return strs.size() == 0 ? -1 : sel; } public void setSelectedIndex(int i, boolean s) { if (s) sel = i; }
    int height(Graphics g, int w) { return Screen.F.getHeight() * (strs.size() + 1); }
    void paintItem(Graphics g, int y, int w, boolean s) { g.setColor(0); if (label != null) g.drawString(label, 2, y, Graphics.TOP | Graphics.LEFT); y += Screen.F.getHeight(); for (int i = 0; i < strs.size(); i++) { g.drawString((i == sel ? "> " : "  ") + strs.elementAt(i), 2, y, Graphics.TOP | Graphics.LEFT); y += Screen.F.getHeight(); } }
}
