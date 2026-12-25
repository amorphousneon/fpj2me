package javax.microedition.sensor;
public interface ConditionListener {
    void conditionMet(SensorConnection sensor, Condition condition, Data value);
}
