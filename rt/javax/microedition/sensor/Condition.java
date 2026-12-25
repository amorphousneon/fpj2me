package javax.microedition.sensor;
public interface Condition {
    String OP_EQUALS = "=", OP_GREATER_THAN = ">", OP_GREATER_THAN_OR_EQUALS = ">=", OP_LESS_THAN = "<", OP_LESS_THAN_OR_EQUALS = "<=";
    boolean isMet(double value);
    boolean isMet(Object value);
}
