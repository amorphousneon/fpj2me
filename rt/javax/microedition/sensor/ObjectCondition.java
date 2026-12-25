package javax.microedition.sensor;
public class ObjectCondition implements Condition {
    private Object limit;
    public ObjectCondition(Object limit) { if (limit == null) throw new IllegalArgumentException(); this.limit = limit; }
    public final Object getLimit() { return limit; }
    public boolean isMet(double v) { return false; }
    public boolean isMet(Object v) { return limit.equals(v); }
}
