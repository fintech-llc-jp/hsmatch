/* Generated SBE (Simple Binary Encoding) message codec. */
package hsmatch.sbe;

@SuppressWarnings("all")
public enum OrdType
{
    Limit((short)1),

    Market((short)2),

    /**
     * To be used to represent not present or null.
     */
    NULL_VAL((short)255);

    private final short value;

    OrdType(final short value)
    {
        this.value = value;
    }

    /**
     * The raw encoded value in the Java type representation.
     *
     * @return the raw value encoded.
     */
    public short value()
    {
        return value;
    }

    /**
     * Lookup the enum value representing the value.
     *
     * @param value encoded to be looked up.
     * @return the enum value representing the value.
     */
    public static OrdType get(final short value)
    {
        switch (value)
        {
            case 1: return Limit;
            case 2: return Market;
            case 255: return NULL_VAL;
        }

        throw new IllegalArgumentException("Unknown value: " + value);
    }
}
