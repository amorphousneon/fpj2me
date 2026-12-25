package javax.microedition.sensor;
public class RangeCondition implements Condition {
    private double lower, upper; private String lop, uop;
    public RangeCondition(double lowerLimit, String lowerOp, double upperLimit, String upperOp) { lower = lowerLimit; lop = lowerOp; upper = upperLimit; uop = upperOp; }
    public final double getLowerLimit() { return lower; }
    public final String getLowerOp() { return lop; }
    public final double getUpperLimit() { return upper; }
    public final String getUpperOp() { return uop; }
    public boolean isMet(double v) {
        return new LimitCondition(lower, lop).isMet(v) && new LimitCondition(upper, uop).isMet(v);
    }
    public boolean isMet(Object v) { return false; }
}
