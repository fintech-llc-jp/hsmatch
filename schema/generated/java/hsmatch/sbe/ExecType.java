/* Generated SBE (Simple Binary Encoding) message codec. */
package hsmatch.sbe;

@SuppressWarnings("all")
public enum ExecType
{
    New((short)1),

    Trade((short)2),

    Cancelled((short)3),

    Replaced((short)4),

    Rejected((short)5),

    /**
     * To be used to represent not present or null.
     */
    NULL_VAL((short)255);

    private final short value;

    ExecType(final short value)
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
    public static ExecType get(final short value)
    {
        switch (value)
        {
            case 1: return New;
            case 2: return Trade;
            case 3: return Cancelled;
            case 4: return Replaced;
            case 5: return Rejected;
            case 255: return NULL_VAL;
        }

        throw new IllegalArgumentException("Unknown value: " + value);
    }
}
