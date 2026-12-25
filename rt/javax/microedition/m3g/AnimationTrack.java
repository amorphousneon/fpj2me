package javax.microedition.m3g;
public class AnimationTrack extends Object3D {
    public static final int ALPHA = 256, AMBIENT_COLOR = 257, COLOR = 258, CROP = 259, DENSITY = 260, DIFFUSE_COLOR = 261, EMISSIVE_COLOR = 262, FAR_DISTANCE = 263, FIELD_OF_VIEW = 264, INTENSITY = 265, MORPH_WEIGHTS = 266, NEAR_DISTANCE = 267, ORIENTATION = 268, PICKABILITY = 269, SCALE = 270, SHININESS = 271, SPECULAR_COLOR = 272, SPOT_ANGLE = 273, SPOT_EXPONENT = 274, TRANSLATION = 275, TRANSPARENCY = 276, VISIBILITY = 277;
    KeyframeSequence seq; AnimationController ctrl; int prop;
    public AnimationTrack(KeyframeSequence s, int property) { if (s == null) throw new NullPointerException(); if (property < 256 || property > 277) throw new IllegalArgumentException(); seq = s; prop = property; }
    public void setController(AnimationController c) { ctrl = c; }
    public AnimationController getController() { return ctrl; }
    public KeyframeSequence getKeyframeSequence() { return seq; }
    public int getTargetProperty() { return prop; }
    Object3D[] refs() { return new Object3D[] { ctrl }; }
    public int animate(int time) { return 0x7fffffff; }
}
