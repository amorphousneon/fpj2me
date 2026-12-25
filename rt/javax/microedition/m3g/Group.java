package javax.microedition.m3g;
import java.util.Vector;
public class Group extends Node {
    Vector kids = new Vector(); Node[] karr;
    Node[] kidArray() { Node[] a = karr; if (a == null) { a = new Node[kids.size()]; for (int i = 0; i < a.length; i++) a[i] = (Node) kids.elementAt(i); karr = a; } return a; }
    public Group() {}
    public void addChild(Node n) {
        if (n == null) throw new NullPointerException();
        if (n == this || n instanceof World || n.parent != null) throw new IllegalArgumentException();
        for (Node p = this; p != null; p = p.parent) if (p == n) throw new IllegalArgumentException();
        kids.addElement(n); n.parent = this; karr = null;
    }
    public void removeChild(Node n) { if (n != null && kids.removeElement(n)) { n.parent = null; karr = null; } }
    public int getChildCount() { return kids.size(); }
    public Node getChild(int i) { if (i < 0 || i >= kids.size()) throw new IndexOutOfBoundsException(); return (Node) kids.elementAt(i); }
    Object3D[] refs() { return kidArray(); }
    void copyNode(Node o) { copyBase(o); tx = o.tx; ty = o.ty; tz = o.tz; sx = o.sx; sy = o.sy; sz = o.sz; oa = o.oa; ox = o.ox; oy = o.oy; oz = o.oz; tr.set(o.tr); hasTr = o.hasTr; renderingEnable = o.renderingEnable; pickingEnable = o.pickingEnable; alphaFactor = o.alphaFactor; scope = o.scope; }
    public Object3D duplicate() { Group g = new Group(); g.copyNode(this); for (int i = 0; i < kids.size(); i++) g.addChild((Node) ((Node) kids.elementAt(i)).duplicate()); return g; }
    public boolean pick(int scope, float x, float y, float z, float dx, float dy, float dz, RayIntersection ri) { return false; }
}
