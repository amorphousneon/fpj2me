package javax.microedition.m3g;
import java.util.Vector;
public abstract class Object3D {
    boolean refd; int userID; Object userObject; Vector tracks;
    public int getUserID() { return userID; }
    public void setUserID(int id) { userID = id; }
    public Object getUserObject() { return userObject; }
    public void setUserObject(Object o) { userObject = o; }
    public Object3D duplicate() { throw new UnsupportedOperationException(); }
    // objects referenced by this one (children, components) used by find() and animate()
    Object3D[] refs() { return null; }
    public Object3D find(int id) {
        if (userID == id) return this;
        Object3D[] r = refs();
        if (r != null) for (int i = 0; i < r.length; i++) if (r[i] != null) { Object3D o = r[i].find(id); if (o != null) return o; }
        return null;
    }
    public void addAnimationTrack(AnimationTrack t) {
        if (t == null) throw new NullPointerException();
        if (tracks == null) tracks = new Vector();
        if (!tracks.contains(t)) tracks.addElement(t);
    }
    public AnimationTrack getAnimationTrack(int i) { if (tracks == null || i < 0 || i >= tracks.size()) throw new IndexOutOfBoundsException(); return (AnimationTrack) tracks.elementAt(i); }
    public int getAnimationTrackCount() { return tracks == null ? 0 : tracks.size(); }
    public void removeAnimationTrack(AnimationTrack t) { if (tracks != null) tracks.removeElement(t); }
    public int animate(int time) {
        int validity = 0x7fffffff;
        if (tracks != null) for (int i = 0; i < tracks.size(); i++) {
            AnimationTrack t = (AnimationTrack) tracks.elementAt(i);
            AnimationController c = t.ctrl; if (c == null || !c.active(time)) continue;
            float st = c.seqTime(time); float[] v = t.seq.sample(st);
            if (v != null) applyAnim(t.prop, v, c.weight);
        }
        Object3D[] r = refs();
        if (r != null) for (int i = 0; i < r.length; i++) if (r[i] != null) r[i].animate(time);
        return validity;
    }
    void applyAnim(int prop, float[] v, float w) {}
    void copyBase(Object3D o) { userID = o.userID; userObject = o.userObject; if (o.tracks != null) { tracks = new Vector(); for (int i = 0; i < o.tracks.size(); i++) tracks.addElement(o.tracks.elementAt(i)); } }
}
