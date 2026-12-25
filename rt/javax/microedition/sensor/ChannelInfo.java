package javax.microedition.sensor;
public interface ChannelInfo {
    int TYPE_DOUBLE = 1, TYPE_INT = 2, TYPE_OBJECT = 4;
    int getAccuracy();
    int getDataType();
    int getScale();
    String getName();
    Unit getUnit();
    MeasurementRange[] getMeasurementRanges();
}
