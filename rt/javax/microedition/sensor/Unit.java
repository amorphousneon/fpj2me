package javax.microedition.sensor;
public class Unit {
    private String name;
    private Unit(String n) { name = n; }
    public static Unit getUnit(String symbol) { return new Unit(symbol); }
    public String toString() { return name; }
}
