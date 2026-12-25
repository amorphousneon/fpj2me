package javax.microedition.sensor;
public class LimitCondition implements Condition {
    private double limit; private String op;
    public LimitCondition(double limit, String operator) { this.limit = limit; this.op = operator; }
    public final double getLimit() { return limit; }
    public final String getOperator() { return op; }
    public boolean isMet(double v) {
        if (op.equals(OP_EQUALS)) return v == limit;
        if (op.equals(OP_GREATER_THAN)) return v > limit;
        if (op.equals(OP_GREATER_THAN_OR_EQUALS)) return v >= limit;
        if (op.equals(OP_LESS_THAN)) return v < limit;
        if (op.equals(OP_LESS_THAN_OR_EQUALS)) return v <= limit;
        return false;
    }
    public boolean isMet(Object v) { return false; }
}
