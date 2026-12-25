package javax.microedition.m3g;
public class AnimationController extends Object3D {
    float speed = 1f, weight = 1f, refSeq; int start, end, refWorld;
    public AnimationController() {}
    public void setSpeed(float s, int worldTime) { refSeq = seqTime(worldTime); refWorld = worldTime; speed = s; }
    public float getSpeed() { return speed; }
    public void setWeight(float w) { weight = w; }
    public float getWeight() { return weight; }
    public void setActiveInterval(int s, int e) { if (s > e) throw new IllegalArgumentException(); start = s; end = e; }
    public int getActiveIntervalStart() { return start; } public int getActiveIntervalEnd() { return end; }
    public void setPosition(float seq, int worldTime) { refSeq = seq; refWorld = worldTime; }
    public float getPosition(int worldTime) { return seqTime(worldTime); }
    public int getRefWorldTime() { return refWorld; }
    boolean active(int t) { return weight > 0f && (start == end || (t >= start && t < end)); }
    float seqTime(int t) { return refSeq + speed * (t - refWorld); }
}
