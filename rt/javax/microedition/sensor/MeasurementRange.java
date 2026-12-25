package javax.microedition.sensor;
public class MeasurementRange {
    private double lo, hi, res;
    public MeasurementRange(double smallest, double largest, double resolution) { lo = smallest; hi = largest; res = resolution; }
    public double getSmallestValue() { return lo; }
    public double getLargestValue() { return hi; }
    public double getResolution() { return res; }
}
